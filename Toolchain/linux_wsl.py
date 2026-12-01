from __future__ import annotations

import os
import pathlib
import re
import subprocess
from collections.abc import Mapping, Sequence
from dataclasses import dataclass

from .pack_error import PackError
from .package_process import run
from .packaging_constants import EXIT_TOOLCHAIN


# Losing the Windows launcher sends HUP to its guest shell. Ninja jobs can have
# their own process groups, so supervise the whole build in a private session.
_SUPERVISE = """
worker=
cancelled=0
stop() {
    cancelled=1
    [ -n "$worker" ] || return 0
    trap '' HUP INT TERM
    kill -TERM "$worker" 2>/dev/null || :
    pkill -TERM -s "$worker" || :
    sleep 1
    pkill -KILL -s "$worker" || :
    exit 130
}
trap stop HUP INT TERM
setsid "$@" <&0 &
worker=$!
[ "$cancelled" = 0 ] || stop
wait "$worker"
"""


def _text(output: bytes) -> str:
    encoding = "utf-16-le" if b"\0" in output or output.startswith(b"\xff\xfe") else "utf-8"
    return output.decode(encoding, errors="replace").lstrip("\ufeff").strip()


@dataclass(frozen=True)
class WslDistribution:
    name: str
    executable: pathlib.Path

    def run(self, arguments: Sequence[str], *, capture: bool = False, check: bool = True,
            env: Mapping[str, str] | None = None, input: bytes | None = None,
            timeout: float | None = None, root: bool = False,
            supervise: bool = False) -> subprocess.CompletedProcess[bytes]:
        command = [str(self.executable), "--distribution", self.name]
        if root:
            command.extend(("--user", "root"))
        command.append("--exec")
        if supervise:
            command.extend(("sh", "-c", _SUPERVISE, "ludork-linux-supervisor"))
        command.extend(arguments)
        result = run(command, env=env, input=input, capture=capture, check=False, timeout=timeout)
        if check and result.returncode:
            detail = _text(result.stderr or result.stdout)
            raise PackError(f"{self.name}: {arguments[0]} failed with exit code {result.returncode}."
                            + (f"\n{detail}" if detail else ""), EXIT_TOOLCHAIN)
        return result

    def path(self, path: pathlib.Path) -> str:
        result = self.run(["wslpath", "-a", "-u", str(path.absolute())], capture=True)
        translated = result.stdout.decode("utf-8").rstrip("\r\n")
        if not translated.startswith("/"):
            raise PackError(f"Unable to access {path} from WSL2 distribution {self.name}.", EXIT_TOOLCHAIN)
        return translated


def _candidates(names: str, table: str) -> list[str]:
    installed = sorted(names.splitlines(), key=len, reverse=True)
    candidates: list[str] = []
    for line in table.splitlines():
        entry = line.lstrip()
        default = entry.startswith("*")
        if default:
            entry = entry[1:].lstrip()
        for name in installed:
            if not name or not entry.startswith(name) or not entry[len(name):len(name) + 1].isspace():
                continue
            if re.fullmatch(r"\s+.+?\s+2\s*", entry[len(name):]):
                if default:
                    candidates.insert(0, name)
                else:
                    candidates.append(name)
            break
    return candidates


def resolve_wsl(distribution: str | None = None) -> WslDistribution:
    if os.name != "nt":
        raise PackError("Linux packaging requires a Windows host with WSL2.", EXIT_TOOLCHAIN)
    system = pathlib.Path(os.environ["SystemRoot"]) / "System32"
    executable = system / "wsl.exe"
    if not executable.is_file():
        raise PackError("WSL was not found. Install WSL2 and an x86_64 Linux distribution.", EXIT_TOOLCHAIN)
    try:
        names = run([executable, "--list", "--quiet"], capture=True, check=False, timeout=15)
        table = run([executable, "--list", "--verbose"], capture=True, check=False, timeout=15)
    except (OSError, subprocess.TimeoutExpired) as error:
        raise PackError("Unable to list WSL2 distributions.", EXIT_TOOLCHAIN) from error
    if names.returncode or table.returncode:
        raise PackError("Unable to list installed WSL2 distributions.", EXIT_TOOLCHAIN)
    candidates = _candidates(_text(names.stdout), _text(table.stdout))
    if distribution is not None:
        candidates = [name for name in candidates if name.casefold() == distribution.casefold()]
    for name in candidates:
        if name.casefold() in {"docker-desktop", "docker-desktop-data"}:
            continue
        guest = WslDistribution(name, executable)
        try:
            result = guest.run(["sh", "-c", 'test "$(uname -m)" = x86_64 && '
                                'host=$(wslpath -u "$1") && "$host" /d /c "exit 0"',
                                "ludork-wsl-probe", str(system / "cmd.exe")],
                               capture=True, check=False, timeout=20)
        except (OSError, subprocess.TimeoutExpired):
            continue
        if not result.returncode:
            return guest
    requested = f" {distribution!r}" if distribution is not None else ""
    raise PackError(f"No usable x86_64 WSL2 distribution{requested} with Windows interoperability.",
                    EXIT_TOOLCHAIN)


def _helper(wsl: WslDistribution, tools_directory: pathlib.Path) -> list[str]:
    helper = tools_directory / "linux_appimage_tools.sh"
    if not helper.is_file():
        raise PackError(f"The Linux packaging helper is missing: {helper}", EXIT_TOOLCHAIN)
    return ["sh", wsl.path(helper)]


def prepare_linux_tools(wsl: WslDistribution, tools_directory: pathlib.Path, *, install: bool,
                        ffmpeg: bool = False) -> str:
    helper = _helper(wsl, tools_directory)
    check_packages = [*helper, "missing", "ffmpeg" if ffmpeg else "plain"]
    missing = _text(wsl.run(check_packages, capture=True).stdout).splitlines()
    if missing:
        detail = f"Missing Linux packages in {wsl.name}: " + ", ".join(missing) + "."
        apt = wsl.run([*helper, "has-apt"], capture=True, check=False)
        if apt.returncode:
            raise PackError(f"{detail} Install their equivalents in this distribution.", EXIT_TOOLCHAIN)
        if not install:
            raise PackError(f"{detail} Packaging can install them using apt-get.", EXIT_TOOLCHAIN)
        print(detail + " Installing with apt-get.", flush=True)
        apt_command = ["env", "DEBIAN_FRONTEND=noninteractive", "apt-get", "-o", "DPkg::Lock::Timeout=120"]
        wsl.run([*apt_command, "update"], root=True)
        wsl.run([*apt_command, "install", "--yes", "--no-install-recommends", "--", *missing], root=True)
        remaining = _text(wsl.run(check_packages, capture=True).stdout)
        if remaining:
            raise PackError("Linux dependencies are still missing:\n" + remaining, EXIT_TOOLCHAIN)
    if install:
        curl = pathlib.Path(os.environ["SystemRoot"]) / "System32" / "curl.exe"
        wsl.run([*helper, "fetch", wsl.path(curl)], supervise=True)
    result = wsl.run([*helper, "check"], capture=True)
    return _text(result.stdout)


def create_appimage(wsl: WslDistribution, tools_directory: pathlib.Path, appdir: str, destination: str) -> None:
    wsl.run([*_helper(wsl, tools_directory), "pack", appdir, destination], supervise=True)
