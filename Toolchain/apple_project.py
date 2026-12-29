from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import shutil
import sys
from concurrent.futures import ThreadPoolExecutor

from PIL import IcnsImagePlugin, Image

from .apple_codegen import prepare_generated_sources
from .apple_xcode import write_project
from .compile_lua import resolve_luac
from .file_workers import process_worker_count
from .finalize_package import validate_asset_exports
from .ldpak import validate_ldpak_source
from .pack_error import PackError
from .package_resources import prepare_runtime_resources
from .package_staging import package_staging
from .packaging_constants import EXIT_PROJECT, MOBILE_PROJECT_DIRECTORIES
from .packaging_metadata import PackageMetadata, add_package_arguments, read_package_metadata
from .packaging_names import validate_output_directory
from .path_utils import is_link
from .performance_monitor_pack import add_monitor_argument, check_monitor_project, monitor_cmake
from .preview import PreviewArtifactsMissing, load_preview, prepare_registry
from .tool_paths import resolve_toolchain_directory
from .ui_property_values import UiAssetError


_PROJECT_FILES = ("CMakeLists.txt", "Engine/AppleProject/Build.sh", "Engine/AppleProject/ServerConfig.cmake")
_SIGNING_FILES = {".cer", ".crt", ".key", ".mobileprovision", ".p8", ".p12", ".pem", ".pfx", ".provisionprofile"}
_NATIVE_BINARIES = {".a", ".dll", ".dylib", ".exe", ".framework", ".metallib", ".o", ".so", ".xcframework"}


def add_resource_arguments(parser: argparse.ArgumentParser) -> None:
    parser.add_argument("--compile-lua", action="store_true")
    parser.add_argument("--encrypt-shaders", action="store_true")
    parser.add_argument("--encrypt-data", action="store_true")
    parser.add_argument("--encrypt-saves", action="store_true")
    parser.add_argument("--use-ldpak", action="store_true")


def resolve_project(folder: str | Path, args: argparse.Namespace) -> Path:
    project = Path(folder).expanduser().resolve()
    for name in ("Main.proj", "Engine", "Engine/ThirdParty", "Engine/AppleProject", *_PROJECT_FILES):
        if is_link(project / name):
            raise PackError(f"Xcode export requires unlinked inputs: {project / name}", EXIT_PROJECT)
    config = json.loads((project / "Main.proj").read_text(encoding="utf-8-sig"))
    if not isinstance(config, dict) or config.get("Cpp") is not True:
        raise PackError("Apple Xcode projects require a C++ Source project.", EXIT_PROJECT)
    for name in (*MOBILE_PROJECT_DIRECTORIES, "Engine/cmake", "Engine/Shaders"):
        if not (project / name).is_dir():
            raise PackError(f"Required project directory was not found: {project / name}", EXIT_PROJECT)
    for name in _PROJECT_FILES:
        if not (project / name).is_file():
            raise PackError(f"Update the C++ Source project for Xcode export. Missing: {project / name}", EXIT_PROJECT)
    if args.enable_performance_monitor:
        check_monitor_project(project)
    if not any((project / "Assets/System" / name).is_file() for name in ("icon.icns", "icon.png")):
        raise PackError("Missing Assets/System/icon.icns or icon.png.", EXIT_PROJECT)
    if config.get("ffmpeg") is True and not (project / "Engine/ThirdParty/ffmpeg/configure").is_file():
        raise PackError("The project's FFmpeg sources are incomplete.", EXIT_PROJECT)
    if args.use_ldpak:
        validate_ldpak_source(project)
    if args.compile_lua:
        resolve_luac()
    return project


def _copy_sources(project: Path, root: Path, ffmpeg: bool) -> None:
    sources = [project / "CMakeLists.txt"]
    directories = [project / name for name in MOBILE_PROJECT_DIRECTORIES if name not in ("Assets", "Scripts", "Data")]
    directories.extend((project / "Engine/cmake", project / "Engine/Shaders"))
    if ffmpeg:
        directories.append(project / "Engine/ThirdParty/ffmpeg")
    excluded = {".git", ".idea", ".vs", ".vscode", "__pycache__", ".DS_Store", "CMakeFiles", "CMakeCache.txt"}
    ignored_paths = {project / "Engine/ThirdParty" / name for name in
                     ("IXWebSocket/test", "IXWebSocket/Dockerfile", "SFML/test")}
    while directories:
        directory = directories.pop()
        if is_link(directory):
            raise PackError(f"Linked source directories cannot be exported: {directory}", EXIT_PROJECT)
        (root / directory.relative_to(project)).mkdir(parents=True, exist_ok=True)
        for path in directory.iterdir():
            if path.name in excluded or path in ignored_paths or path.name.startswith(".env"):
                continue
            if is_link(path):
                raise PackError(f"Linked project sources cannot be exported: {path}", EXIT_PROJECT)
            suffix = path.suffix.lower()
            if suffix in _SIGNING_FILES:
                raise PackError(f"Keep signing material outside the exported source tree: {path}", EXIT_PROJECT)
            if suffix in _NATIVE_BINARIES:
                raise PackError(f"Cannot include a prebuilt binary in a portable Xcode project: {path}", EXIT_PROJECT)
            if path.is_dir():
                directories.append(path)
            elif path.is_file():
                sources.append(path)

    def copy(source: Path) -> None:
        shutil.copyfile(source, root / source.relative_to(project))

    with ThreadPoolExecutor(max_workers=min(len(sources), process_worker_count())) as executor:
        for _ in executor.map(copy, sources):
            pass


def _write_icon(project: Path, root: Path, platform: str) -> None:
    assets = project / "Assets/System"
    icns = assets / "icon.icns"
    if platform == "macos" and icns.is_file():
        shutil.copyfile(icns, root / "AppIcon.icns")
        return
    with (IcnsImagePlugin.IcnsImageFile(icns) if icns.is_file() else Image.open(assets / "icon.png")) as icon:
        if platform == "ios":
            icon.convert("RGBA").resize((180, 180), Image.Resampling.LANCZOS).save(root / "AppIcon.png")
        else:
            icon.convert("RGBA").save(root / "AppIcon.icns", format="ICNS")


def _export_registry(project: Path) -> Path:
    try:
        return load_preview(project, check_windows_compiler=False).registry_path
    except (UiAssetError, OSError, ValueError) as error:
        raise PackError(
            f"{error}\nRun Construct and then Export before exporting an Xcode project.", EXIT_PROJECT
        ) from error


def _build_registry(project: Path) -> Path:
    try:
        return load_preview(project).registry_path
    except PreviewArtifactsMissing:
        environment = {key: value for key, value in os.environ.items() if not key.startswith("LUDORK_SERVER_")}
        environment["LUDORK_SERVER_ENABLED"] = "0"
        return prepare_registry(project, resolve_toolchain_directory(), environment=environment)


def generate_project(project: Path, root: Path, platform: str, metadata: PackageMetadata,
                     args: argparse.Namespace, *, direct_build: bool = False) -> None:
    validate_asset_exports(project)
    registry = _build_registry(project) if direct_build else _export_registry(project)
    config = json.loads((project / "Main.proj").read_text(encoding="utf-8-sig"))
    ffmpeg = config.get("ffmpeg") is True
    root.mkdir(parents=True, exist_ok=True)
    print(f"Preparing {platform} Xcode project...", flush=True)
    _copy_sources(project, root, ffmpeg)
    (root / "Main.proj").write_text(json.dumps({"Cpp": True, "ffmpeg": ffmpeg}), encoding="utf-8")
    scripts = project / "Engine/AppleProject"
    for name in ("Build.sh", "ServerConfig.cmake"):
        (root / name).write_text((scripts / name).read_text(encoding="utf-8"), encoding="utf-8", newline="\n")
    options = {
        "LUDORK_BUILD_STANDALONE": False,
        "LUDORK_SAVE_AS_LDC": args.encrypt_saves,
        "LUDORK_ENABLE_VIRTUAL_JOYSTICK": args.enable_virtual_joystick,
    }
    lines = [
        f'set({name} {"ON" if enabled else "OFF"} CACHE BOOL "" FORCE)'
        for name, enabled in options.items()
    ]
    if platform == "ios":
        lines.extend(monitor_cmake(project, args.enable_performance_monitor, metadata.full_version))
    (root / "Options.cmake").write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    prepare_generated_sources(project, root)
    prepare_runtime_resources(
        project, root / "Resources", metadata=metadata, registry=registry, licenses=True,
        third_party=platform == "macos", compile_lua=args.compile_lua, encrypt_shaders=args.encrypt_shaders,
        encrypt_data=args.encrypt_data, use_ldpak=args.use_ldpak,
    )
    _write_icon(project, root, platform)
    write_project(root, platform, metadata)


def main(arguments: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(prog="ludork-toolchain pack xcode-project")
    parser.add_argument("--platform", choices=("macos", "ios"), required=True)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--enable-virtual-joystick", action="store_true")
    add_monitor_argument(parser)
    add_package_arguments(parser)
    add_resource_arguments(parser)
    parser.add_argument("project", type=Path)
    parser.add_argument("dist", type=Path, nargs="?")
    args = parser.parse_args(arguments)
    if args.enable_virtual_joystick and args.platform != "ios":
        parser.error("--enable-virtual-joystick requires --platform ios")
    if args.enable_performance_monitor and args.platform != "ios":
        parser.error("--enable-performance-monitor requires --platform ios")
    try:
        project = resolve_project(args.project, args)
        metadata = read_package_metadata(project, args.version, args.dev)
        dist = args.dist or project / "dist"
        output = validate_output_directory(project, dist / f"{metadata.package_name}-{args.platform}-xcode")
        if args.check:
            _export_registry(project)
            print("Xcode project prerequisites are ready.")
            return 0
        with package_staging(output) as root:
            generate_project(project, root, args.platform, metadata, args)
        print(f"Xcode project: {output / 'Main.xcodeproj'}", flush=True)
        return 0
    except PackError as error:
        print(f"Error: {error}", file=sys.stderr)
        return error.exit_code
    except (OSError, RuntimeError, ValueError) as error:
        print(f"Error: {error}", file=sys.stderr)
        return EXIT_PROJECT
    except KeyboardInterrupt:
        print("Xcode export cancelled.", file=sys.stderr)
        return 130


if __name__ == "__main__":
    raise SystemExit(main())
