from __future__ import annotations

import os
import pathlib
import re
import subprocess
import time
from dataclasses import dataclass

from . import tool_process
from .android_sdk import host_binary
from .pack_error import PackError
from .packaging_constants import EXIT_DEVICE, EXIT_TOOLCHAIN


ADB_QUERY_TIMEOUT_SECONDS = 20.0
ADB_INSTALL_TIMEOUT_SECONDS = 180.0
ADB_LAUNCH_TIMEOUT_SECONDS = 60.0
ANDROID_PROCESS_WAIT_SECONDS = 5.0
ANDROID_PROCESS_POLL_SECONDS = 0.25
ANDROID_LAUNCH_ATTEMPTS = 2
ANDROID_DEVICE_DIAGNOSTIC_LIMIT = 2048


@dataclass(frozen=True)
class AndroidDevice:
    serial: str
    model: str
    sdk_int: int
    abis: tuple[str, ...]


def require_adb(sdk_root: pathlib.Path) -> pathlib.Path:
    adb = sdk_root / "platform-tools" / host_binary("adb")
    if not adb.is_file() or not os.access(adb, os.X_OK):
        raise PackError(
            f"Android SDK Platform-Tools adb was not found or is not executable: {adb}",
            EXIT_TOOLCHAIN,
        )
    return adb.resolve()


def redact_device_diagnostic(text: str, serial: str | None = None) -> str:
    if not serial:
        return text
    return text.replace(serial, "<device-serial>")


def _list_attached_targets(
    adb: pathlib.Path,
    environment: dict[str, str],
) -> list[tuple[str, str, str]]:
    try:
        result = tool_process.run(
            [str(adb), "devices", "-l"],
            check=False,
            capture_output=True,
            encoding="utf-8",
            errors="replace",
            timeout=ADB_QUERY_TIMEOUT_SECONDS,
            env=environment,
        )
    except (OSError, subprocess.TimeoutExpired) as exception:
        raise PackError(
            "Unable to query connected Android devices with ADB.",
            EXIT_DEVICE,
        ) from exception
    if result.returncode != 0:
        raise PackError(
            "Unable to query connected Android devices. Restart ADB and try again.",
            EXIT_DEVICE,
        )
    targets: list[tuple[str, str, str]] = []
    seen_serials: set[str] = set()
    for raw_line in result.stdout.splitlines():
        line = raw_line.strip()
        if not line or line.startswith("*") or line.casefold().startswith("list of devices attached"):
            continue
        fields = line.split()
        if len(fields) < 2:
            continue
        serial = fields[0].strip()
        if not serial or serial in seen_serials:
            continue
        seen_serials.add(serial)
        if fields[1] == "no" and len(fields) >= 3 and fields[2].startswith("permissions"):
            state = "no permissions"
            metadata_fields = fields[3:]
        else:
            state = fields[1]
            metadata_fields = fields[2:]
        model_hint = ""
        for token in metadata_fields:
            if token.startswith("model:"):
                model_hint = token.partition(":")[2].replace("_", " ").strip()
                break
        targets.append((serial, state, model_hint))
    return targets


def _read_device_property(
    adb: pathlib.Path,
    environment: dict[str, str],
    serial: str,
    name: str,
) -> str:
    try:
        result = tool_process.run(
            [str(adb), "-s", serial, "shell", "getprop", name],
            check=False,
            capture_output=True,
            encoding="utf-8",
            errors="replace",
            timeout=ADB_QUERY_TIMEOUT_SECONDS,
            env=environment,
        )
    except (OSError, subprocess.TimeoutExpired) as exception:
        raise PackError(
            "Unable to read properties from the connected Android device.",
            EXIT_DEVICE,
        ) from exception
    if result.returncode != 0:
        raise PackError(
            "Unable to read properties from the connected Android device. "
            "Unlock the device and check USB debugging.",
            EXIT_DEVICE,
        )
    return result.stdout.strip()


def _inspect_ready_device(
    adb: pathlib.Path,
    environment: dict[str, str],
    serial: str,
    model_hint: str,
) -> AndroidDevice:
    sdk_text = _read_device_property(adb, environment, serial, "ro.build.version.sdk")
    try:
        sdk_int = int(sdk_text)
    except ValueError as exception:
        raise PackError(
            "The connected Android device reported an invalid SDK version.",
            EXIT_DEVICE,
        ) from exception
    abilist_text = _read_device_property(adb, environment, serial, "ro.product.cpu.abilist")
    if not abilist_text:
        abilist_text = _read_device_property(adb, environment, serial, "ro.product.cpu.abi")
    abis = tuple(part.strip() for part in abilist_text.split(",") if part.strip())
    model_text = _read_device_property(adb, environment, serial, "ro.product.model")
    model = model_text or model_hint or "Android device"
    return AndroidDevice(
        serial=serial,
        model=model,
        sdk_int=sdk_int,
        abis=abis,
    )


def probe_android_devices(
    adb: pathlib.Path,
    environment: dict[str, str],
    min_sdk: int,
    required_abi: str,
) -> list[AndroidDevice]:
    targets = _list_attached_targets(adb, environment)
    compatible: list[AndroidDevice] = []
    for serial, state, model_hint in targets:
        if state != "device":
            continue
        try:
            device = _inspect_ready_device(adb, environment, serial, model_hint)
        except PackError:
            continue
        if device.sdk_int >= min_sdk and required_abi in device.abis:
            compatible.append(device)
    return compatible


def select_android_device(
    adb: pathlib.Path,
    environment: dict[str, str],
    min_sdk: int,
    required_abi: str,
) -> AndroidDevice:
    targets = _list_attached_targets(adb, environment)
    ready = [(serial, model_hint) for serial, state, model_hint in targets if state == "device"]
    unavailable = [(serial, state) for serial, state, _ in targets if state != "device"]
    if len(ready) > 1:
        raise PackError(
            "More than one connected Android device was found. "
            "Leave exactly one Android device connected.",
            EXIT_DEVICE,
        )
    if not ready:
        if any(state == "unauthorized" for _, state in unavailable):
            raise PackError(
                "An Android device was detected, but USB debugging is not authorized. "
                "Unlock the device, enable USB debugging in Developer options, "
                "and accept the debugging prompt.",
                EXIT_DEVICE,
            )
        if unavailable:
            states = ", ".join(sorted({state for _, state in unavailable}))
            raise PackError(
                f"An Android device was detected, but it is not ready ({states}). "
                "Unlock and reconnect the device, then check USB debugging.",
                EXIT_DEVICE,
            )
        raise PackError(
            "No connected Android device was found. "
            "Connect and unlock one Android device with Developer options and USB debugging enabled.",
            EXIT_DEVICE,
        )
    serial, model_hint = ready[0]
    device = _inspect_ready_device(adb, environment, serial, model_hint)
    if device.sdk_int < min_sdk:
        raise PackError(
            f"The connected Android device runs API {device.sdk_int}; "
            f"Android 7.0 (API {min_sdk}) or newer is required.",
            EXIT_DEVICE,
        )
    if required_abi not in device.abis:
        supported = ", ".join(device.abis) if device.abis else "unknown"
        raise PackError(
            f"The connected Android device does not support {required_abi} "
            f"(device ABIs: {supported}).",
            EXIT_DEVICE,
        )
    return device


def ensure_android_device_connected(
    adb: pathlib.Path,
    environment: dict[str, str],
    device: AndroidDevice,
    min_sdk: int,
    required_abi: str,
) -> None:
    selected = select_android_device(adb, environment, min_sdk, required_abi)
    if (
        selected.serial != device.serial
        or selected.sdk_int != device.sdk_int
        or required_abi not in selected.abis
    ):
        raise PackError(
            "The connected Android device changed during packaging. "
            "Reconnect the original device and retry.",
            EXIT_DEVICE,
        )


def _android_process_running(
    adb: pathlib.Path,
    environment: dict[str, str],
    device: AndroidDevice,
    application_id: str,
    timeout: float,
) -> bool:
    if timeout <= 0:
        return False
    try:
        result = tool_process.run(
            [str(adb), "-s", device.serial, "shell", "pidof", "-s", application_id],
            check=False,
            capture_output=True,
            encoding="utf-8",
            errors="replace",
            timeout=timeout,
            env=environment,
        )
    except (OSError, subprocess.TimeoutExpired):
        return False
    return (
        result.returncode == 0
        and re.fullmatch(r"[1-9][0-9]*", result.stdout.strip()) is not None
    )


def _wait_for_android_process(
    adb: pathlib.Path,
    environment: dict[str, str],
    device: AndroidDevice,
    application_id: str,
) -> bool:
    deadline = time.monotonic() + ANDROID_PROCESS_WAIT_SECONDS
    while True:
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            return False
        if _android_process_running(
            adb,
            environment,
            device,
            application_id,
            min(3.0, remaining),
        ):
            return True
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            return False
        time.sleep(min(ANDROID_PROCESS_POLL_SECONDS, remaining))


def _launch_android_activity(
    adb: pathlib.Path,
    environment: dict[str, str],
    device: AndroidDevice,
    application_id: str,
    activity_name: str,
) -> tuple[bool, str]:
    try:
        launch = tool_process.run(
            [
                str(adb),
                "-s",
                device.serial,
                "shell",
                "am",
                "start",
                "-W",
                "-S",
                "-a",
                "android.intent.action.MAIN",
                "-c",
                "android.intent.category.LAUNCHER",
                "-n",
                f"{application_id}/{activity_name}",
            ],
            check=False,
            capture_output=True,
            encoding="utf-8",
            errors="replace",
            timeout=ADB_LAUNCH_TIMEOUT_SECONDS,
            env=environment,
        )
    except OSError as exception:
        return False, redact_device_diagnostic(str(exception), device.serial)
    except subprocess.TimeoutExpired:
        return False, "am start timed out."
    diagnostic = redact_device_diagnostic(
        "\n".join(part.strip() for part in (launch.stdout, launch.stderr) if part.strip()),
        device.serial,
    )
    if len(diagnostic) > ANDROID_DEVICE_DIAGNOSTIC_LIMIT:
        diagnostic = (
            diagnostic[:ANDROID_DEVICE_DIAGNOSTIC_LIMIT].rstrip()
            + "\n... launch output truncated ..."
        )
    status_ok = (
        re.search(r"^\s*Status:\s*ok\s*$", diagnostic, re.IGNORECASE | re.MULTILINE)
        is not None
    )
    has_error = (
        re.search(
            r"^\s*(?:Error:|Error type\b)|Exception:",
            diagnostic,
            re.MULTILINE,
        )
        is not None
    )
    if launch.returncode != 0 or not status_ok or has_error:
        return False, diagnostic
    return _wait_for_android_process(adb, environment, device, application_id), diagnostic


def install_and_launch_apk(
    adb: pathlib.Path,
    environment: dict[str, str],
    device: AndroidDevice,
    apk: pathlib.Path,
    application_id: str,
    activity_name: str,
    min_sdk: int,
    required_abi: str,
) -> None:
    ensure_android_device_connected(adb, environment, device, min_sdk, required_abi)
    print("Installing the signed APK on the Android device.", flush=True)
    try:
        install = tool_process.run(
            [str(adb), "-s", device.serial, "install", "-r", str(apk)],
            check=False,
            capture_output=True,
            encoding="utf-8",
            errors="replace",
            timeout=ADB_INSTALL_TIMEOUT_SECONDS,
            env=environment,
        )
    except (OSError, subprocess.TimeoutExpired) as exception:
        raise PackError("Unable to install the Android APK.", EXIT_DEVICE) from exception
    diagnostic = redact_device_diagnostic(
        "\n".join(part.strip() for part in (install.stdout, install.stderr) if part.strip()),
        device.serial,
    )
    succeeded = (
        re.search(r"^\s*Success\s*$", diagnostic, re.IGNORECASE | re.MULTILINE)
        is not None
    )
    failed = re.search(r"\bFailure\s*\[", diagnostic, re.IGNORECASE) is not None
    if install.returncode != 0 or not succeeded or failed:
        message = "ADB did not confirm installation of the Android APK."
        if "INSTALL_FAILED_UPDATE_INCOMPATIBLE" in diagnostic:
            message += (
                f"\nAn existing installation of {application_id} on the device uses a different "
                "signing key. Uninstall the existing app from the device or sign with the original "
                "keystore, then retry."
            )
        elif "INSTALL_FAILED_USER_RESTRICTED" in diagnostic:
            message += (
                "\nInstallation via USB was blocked or declined on the device. "
                "Enable Install via USB in Developer options and approve the prompt on the device."
            )
        if diagnostic:
            message += "\n" + diagnostic[-ANDROID_DEVICE_DIAGNOSTIC_LIMIT:]
        raise PackError(message, EXIT_DEVICE)

    ensure_android_device_connected(adb, environment, device, min_sdk, required_abi)
    print("Launching the Android app.", flush=True)
    launch_diagnostic = ""
    for attempt in range(ANDROID_LAUNCH_ATTEMPTS):
        ensure_android_device_connected(adb, environment, device, min_sdk, required_abi)
        launched, launch_diagnostic = _launch_android_activity(
            adb,
            environment,
            device,
            application_id,
            activity_name,
        )
        if launched:
            print("The Android app is running.", flush=True)
            return
        if attempt + 1 < ANDROID_LAUNCH_ATTEMPTS:
            print("The app did not finish launching; retrying launch.", flush=True)
    message = "The Android APK was installed, but the app could not be launched."
    if launch_diagnostic:
        message += "\n" + launch_diagnostic
    raise PackError(message, EXIT_DEVICE)
