from __future__ import annotations

import argparse
import json
import os
import pathlib
import platform
import plistlib
import shutil
import sys
import tempfile
import zipfile
from dataclasses import dataclass

from .apple_signing import (
    IOS_DEVELOPMENT_TEAM_ENVIRONMENT,
    IOS_PROVISIONING_PROFILE_ENVIRONMENT,
    IOS_SIGNING_CERTIFICATE_ENVIRONMENT,
    IOS_SIGNING_IDENTITY_ENVIRONMENT,
    OptionSource,
    TemporaryKeychain,
    absolute_path,
    read_secret_lines,
    select_identity,
)
from .apple_build import build_application
from .apple_project import add_resource_arguments, resolve_project
from .apple_xcode import ios_bundle_identifier
from .tool_process import cancellation_signals
from .pack_error import PackError
from .packaging_constants import (
    EXIT_DEVICE,
    EXIT_PROJECT,
    EXIT_SIGNING,
    EXIT_TOOLCHAIN,
)
from .packaging_metadata import PackageMetadata, add_package_arguments, read_package_metadata
from .performance_monitor_pack import add_monitor_argument
from .ldpak import validate_runtime_ldpak_layout
from .ios_device import device_identifier
from .ios_device import has_available_iphone
from .ios_device import install_and_launch as install_and_launch_on_device
from .ios_device import require_device_tools
from .ios_device import select_iphone
from .ios_toolchain import ProvisioningProfile
from .ios_toolchain import install_provisioning_profile
from .ios_toolchain import read_provisioning_profile
from .ios_toolchain import require_cmake
from .ios_toolchain import require_xcode_tools
from .ios_toolchain import resolve_cmake
from .ios_toolchain import resolve_developer_dir
from .ios_toolchain import run_capture
from .ios_toolchain import run_streaming
from .ios_toolchain import select_team_id
from .ios_toolchain import validate_provisioning_profile


UNSIGNED_TEAM = "unsigned"


@dataclass(frozen=True)
class IOSSigningOptions:
    certificate: pathlib.Path
    certificate_password: str
    provisioning_profile: pathlib.Path
    signing_identity: str


class ManualSigningSession:
    def __init__(self, options: IOSSigningOptions) -> None:
        self.options = options
        self.identity = ""
        self.profile: ProvisioningProfile | None = None
        self._keychain: TemporaryKeychain | None = None
        self._installed_profile: pathlib.Path | None = None
        self._profile_existed = True

    def __enter__(self) -> ManualSigningSession:
        keychain = TemporaryKeychain()
        try:
            keychain.__enter__()
            keychain.add_certificate(
                self.options.certificate,
                self.options.certificate_password,
            )
            self.identity = select_identity(
                keychain.identities(),
                self.options.signing_identity,
            ).identifier
        except BaseException:
            keychain.close()
            raise
        self._keychain = keychain
        return self

    def __exit__(self, exception_type: object, exception: object, traceback: object) -> None:
        if self._keychain is not None:
            self._keychain.close()
            self._keychain = None
        if self._installed_profile is not None and not self._profile_existed:
            self._installed_profile.unlink(missing_ok=True)
            self._installed_profile = None

    def prepare(self, team_id: str, bundle_identifier: str) -> None:
        profile = read_provisioning_profile(self.options.provisioning_profile)
        validate_provisioning_profile(profile, team_id, bundle_identifier)
        self.profile = profile
        self._installed_profile, self._profile_existed = install_provisioning_profile(
            self.options.provisioning_profile,
            profile,
        )
        print(f"Provisioning profile: {profile.name}", flush=True)

    @property
    def keychain_path(self) -> pathlib.Path:
        if self._keychain is None:
            raise PackError("The iOS signing keychain is unavailable.", EXIT_SIGNING)
        return self._keychain.path

    @property
    def profile_name(self) -> str:
        if self.profile is None:
            raise PackError("The iOS provisioning profile was not prepared.", EXIT_SIGNING)
        return self.profile.name


@dataclass(frozen=True)
class PackContext:
    project_dir: pathlib.Path
    dist_dir: pathlib.Path
    developer_dir: pathlib.Path
    cmake: pathlib.Path
    team_id: str
    bundle_identifier: str
    use_ldpak: bool
    metadata: PackageMetadata
    signing: ManualSigningSession | None
    sign: bool

    @property
    def environment(self) -> dict[str, str]:
        environment = os.environ.copy()
        environment["DEVELOPER_DIR"] = str(self.developer_dir)
        return environment


def parse_arguments(arguments: list[str] | None = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(prog="ludork-toolchain pack ios-pack")
    add_package_arguments(parser)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--probe-device", action="store_true")
    add_resource_arguments(parser)
    parser.add_argument("--enable-virtual-joystick", action="store_true")
    add_monitor_argument(parser)
    parser.add_argument("--sign", action="store_true")
    parser.add_argument("--export-to-iphone", action="store_true")
    parser.add_argument("--team-id")
    parser.add_argument("--certificate", type=pathlib.Path)
    parser.add_argument("--provisioning-profile", type=pathlib.Path)
    parser.add_argument("--signing-identity")
    parser.add_argument(
        "--ignore-environment",
        action="store_true",
        help="Ignore the LUDORK_* signing environment variables and use only the command-line options",
    )
    parser.add_argument("project_folder", nargs="?")
    parser.add_argument("dist_folder", nargs="?")
    parsed = parser.parse_args(arguments)
    if not parsed.probe_device and not parsed.project_folder:
        parser.error("the following arguments are required: project_folder")
    if not parsed.sign and not parsed.probe_device and (
        parsed.team_id or parsed.certificate or parsed.provisioning_profile or parsed.signing_identity
        or parsed.export_to_iphone
    ):
        parser.error("iOS signing and device export arguments require --sign")
    return parsed


def resolve_signing_options(
    arguments: argparse.Namespace,
    source: OptionSource,
) -> IOSSigningOptions | None:
    if not arguments.sign:
        return None
    certificate_text = source.value(
        IOS_SIGNING_CERTIFICATE_ENVIRONMENT,
        str(arguments.certificate) if arguments.certificate is not None else None,
    )
    profile_text = source.value(
        IOS_PROVISIONING_PROFILE_ENVIRONMENT,
        str(arguments.provisioning_profile)
        if arguments.provisioning_profile is not None
        else None,
    )
    if not certificate_text and not profile_text:
        return None
    if not certificate_text or not profile_text:
        raise PackError(
            "Manual iOS signing requires both a signing certificate and a provisioning profile.",
            EXIT_SIGNING,
        )
    certificate = absolute_path(
        certificate_text,
        "The iOS signing certificate",
        IOS_SIGNING_CERTIFICATE_ENVIRONMENT,
    )
    provisioning_profile = absolute_path(
        profile_text,
        "The iOS provisioning profile",
        IOS_PROVISIONING_PROFILE_ENVIRONMENT,
    )
    password = read_secret_lines(sys.stdin, 1, "iOS signing")[0]
    return IOSSigningOptions(
        certificate,
        password,
        provisioning_profile,
        source.value(IOS_SIGNING_IDENTITY_ENVIRONMENT, arguments.signing_identity),
    )


def create_context(
    arguments: argparse.Namespace,
    signing: ManualSigningSession | None,
    source: OptionSource,
) -> PackContext:
    if sys.platform != "darwin" or platform.machine() != "arm64":
        raise PackError("iOS packaging requires Apple Silicon macOS.", EXIT_TOOLCHAIN)
    project_dir = resolve_project(arguments.project_folder, arguments)
    metadata = read_package_metadata(project_dir, arguments.version, arguments.dev)
    dist_dir = (
        pathlib.Path(arguments.dist_folder).expanduser().resolve()
        if arguments.dist_folder
        else project_dir / "dist"
    )
    developer_dir = resolve_developer_dir()
    cmake = resolve_cmake()
    cmake_version = require_cmake(cmake)
    game_name = metadata.display_name
    tools = require_xcode_tools(developer_dir)
    if arguments.sign:
        team_id = select_team_id(
            source.value(IOS_DEVELOPMENT_TEAM_ENVIRONMENT, arguments.team_id),
            signing is not None,
        )
    else:
        team_id = UNSIGNED_TEAM
    identifier = ios_bundle_identifier(team_id, metadata.app_name)
    print(f"Xcode: {tools['xcodebuild'].splitlines()[0]}")
    print(f"CMake: {cmake_version}")
    print(f"Developer directory: {developer_dir}")
    if arguments.sign:
        print(f"Signing team: {team_id}")
    mode = "none" if not arguments.sign else "manual" if signing is not None else "automatic"
    print(f"Code signing: {mode}")
    print(f"Game name: {game_name}")
    print(f"Bundle identifier: {identifier}")
    if signing is not None:
        signing.prepare(team_id, identifier)
        print(f"Signing identity: {signing.identity}")
    return PackContext(project_dir, dist_dir, developer_dir, cmake, team_id, identifier,
                       arguments.use_ldpak, metadata, signing, arguments.sign)


def configure_and_build(context: PackContext, args: argparse.Namespace, workspace: pathlib.Path,
                        device: dict[str, object] | None) -> pathlib.Path:
    destination = "generic/platform=iOS"
    if device is not None:
        destination = f"platform=iOS,id={device_identifier(device)}"
    settings = [f"PRODUCT_BUNDLE_IDENTIFIER={context.bundle_identifier}"]
    if not context.sign:
        settings.extend(("CODE_SIGNING_ALLOWED=NO", "CODE_SIGNING_REQUIRED=NO", "CODE_SIGN_IDENTITY="))
        return build_application(context.project_dir, workspace, "ios", context.metadata, args,
                                 developer_dir=context.developer_dir, cmake=context.cmake,
                                 destination=destination, settings=settings)
    settings.append(f"DEVELOPMENT_TEAM={context.team_id}")
    if context.signing is None:
        settings.extend(("-allowProvisioningUpdates", "CODE_SIGN_STYLE=Automatic"))
        if device is not None:
            settings.append("-allowProvisioningDeviceRegistration")
    else:
        settings.extend(
            [
                "CODE_SIGN_STYLE=Manual",
                f"CODE_SIGN_IDENTITY={context.signing.identity}",
                f"PROVISIONING_PROFILE_SPECIFIER={context.signing.profile_name}",
            ]
        )
    return build_application(context.project_dir, workspace, "ios", context.metadata, args,
                             developer_dir=context.developer_dir, cmake=context.cmake,
                             destination=destination, settings=settings)


def verify_app(context: PackContext, app_path: pathlib.Path) -> None:
    if context.sign:
        result = run_capture(
            ["codesign", "--verify", "--deep", "--strict", str(app_path)],
            environment=context.environment,
            timeout=60,
        )
        if result.returncode != 0:
            raise PackError("Code signature verification failed.\n" + result.stdout.strip())
    with (app_path / "Info.plist").open("rb") as stream:
        info = plistlib.load(stream)
    if info.get("CFBundleDisplayName") != context.metadata.display_name:
        raise PackError("The built app does not contain the configured game name.")
    if (
        info.get("CFBundleName") != context.metadata.display_name
        or info.get("CFBundleShortVersionString") != context.metadata.version
        or info.get("CFBundleVersion") != context.metadata.apple_build_version
    ):
        raise PackError("The built app does not contain the configured name and version.")
    if info.get("CFBundleIdentifier") != context.bundle_identifier:
        raise PackError("The built app does not contain the configured bundle identifier.")
    validate_runtime_ldpak_layout(app_path, context.use_ldpak)


def create_ipa(context: PackContext, app_path: pathlib.Path) -> pathlib.Path:
    context.dist_dir.mkdir(parents=True, exist_ok=True)
    suffix = "" if context.sign else "-unsigned"
    ipa_path = context.dist_dir / f"{context.metadata.package_name}{suffix}.ipa"
    with tempfile.TemporaryDirectory(prefix=".ludork-ipa-", dir=context.dist_dir) as temporary:
        stage = pathlib.Path(temporary)
        temporary_ipa = stage / ipa_path.name
        shutil.copytree(app_path, stage / "Payload" / app_path.name, symlinks=True)
        run_streaming(
            ["/usr/bin/ditto", "-c", "-k", "--norsrc", "--keepParent", "Payload", str(temporary_ipa)],
            environment=context.environment,
            cwd=stage,
        )
        if not temporary_ipa.is_file():
            raise PackError(f"IPA was not generated: {temporary_ipa}")
        with zipfile.ZipFile(temporary_ipa) as archive:
            expected_info = f"Payload/{app_path.name}/Info.plist"
            if expected_info not in archive.namelist():
                raise PackError(f"IPA is missing {expected_info}")
        os.replace(temporary_ipa, ipa_path)
    print(f"IPA: {ipa_path}", flush=True)
    return ipa_path


def install_and_launch(
    context: PackContext,
    app_path: pathlib.Path,
    device: dict[str, object],
) -> None:
    install_and_launch_on_device(
        device,
        app_path,
        context.bundle_identifier,
        context.metadata.display_name,
        environment=context.environment,
    )


def package(
    arguments: argparse.Namespace,
    signing: ManualSigningSession | None,
    source: OptionSource,
) -> int:
    context = create_context(arguments, signing, source)
    device: dict[str, object] | None = None
    if arguments.export_to_iphone:
        require_device_tools(context.environment)
        device = select_iphone(context.environment)
        identifier = device_identifier(device)
        print(
            f"iPhone: {str(device.get('name', 'iPhone')).strip()} ({identifier})",
            flush=True,
        )
    if arguments.check:
        print("iOS packaging prerequisites are ready.", flush=True)
        return 0
    with cancellation_signals(), tempfile.TemporaryDirectory(prefix="ludork-ios-") as folder:
        app_path = configure_and_build(context, arguments, pathlib.Path(folder).resolve(), device)
        verify_app(context, app_path)
        create_ipa(context, app_path)
        if device is not None:
            install_and_launch(context, app_path, device)
            print("iOS packaging, installation, and launch completed.", flush=True)
        else:
            print("iOS packaging completed.", flush=True)
    return 0


def main(arguments: list[str] | None = None) -> int:
    arguments = parse_arguments(arguments)
    try:
        if arguments.probe_device:
            if sys.platform != "darwin" or platform.machine() != "arm64":
                raise PackError("iOS packaging requires Apple Silicon macOS.", EXIT_TOOLCHAIN)
            developer_dir = resolve_developer_dir()
            environment = os.environ.copy()
            environment["DEVELOPER_DIR"] = str(developer_dir)
            require_device_tools(environment)
            if not has_available_iphone(environment):
                raise PackError("No available physical iPhone was found.", EXIT_DEVICE)
            print(json.dumps({"connected": True}), flush=True)
            return 0
        source = OptionSource(arguments.ignore_environment)
        signing = resolve_signing_options(arguments, source)
        if signing is None:
            return package(arguments, None, source)
        with ManualSigningSession(signing) as session:
            return package(arguments, session, source)
    except PackError as exception:
        print(f"Error: {exception}", file=sys.stderr, flush=True)
        return exception.exit_code
    except (OSError, RuntimeError, ValueError) as exception:
        print(f"Error: {exception}", file=sys.stderr, flush=True)
        return EXIT_PROJECT
    except KeyboardInterrupt:
        print("iOS packaging cancelled.", file=sys.stderr, flush=True)
        return 130


if __name__ == "__main__":
    raise SystemExit(main())
