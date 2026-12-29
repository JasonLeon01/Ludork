from __future__ import annotations

import argparse
import hashlib
import json
import os
import pathlib
import re
import sys
import tempfile
from contextlib import contextmanager

from . import server_config
from .compile_lua import resolve_luac
from .fetchcontent_cache import cached_dependency_sources
from .file_replace import replace_path
from .ldpak import validate_ldpak_source
from .linux_wsl import WslDistribution, create_appimage, prepare_linux_tools, resolve_wsl
from .finalize_package import validate_asset_exports
from .pack_error import PackError
from .package_resources import copy_package_legal_files, prepare_runtime_resources
from .packaging_constants import COMPILE_LUA_DIRECTORIES_ENVIRONMENT, EXIT_PROJECT, EXIT_TOOLCHAIN
from .packaging_metadata import add_package_arguments, read_package_metadata
from .path_utils import is_link
from .preview import load_preview
from .tool_paths import repository_for_tools, resolve_toolchain_directory, resolve_tools_directory
from .tool_process import cancellation_signals
from .ui_asset_generation import generate_assets


def create_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(prog="ludork-toolchain pack linux-pack")
    parser.add_argument("project", type=pathlib.Path, nargs="?")
    parser.add_argument("dist", type=pathlib.Path, nargs="?")
    mode = parser.add_mutually_exclusive_group()
    for name in ("probe", "prepare", "check"):
        mode.add_argument("--" + name, action="store_true")
    parser.add_argument("--distribution", help="Use this registered x86_64 WSL2 distribution")
    parser.add_argument("--tools-directory", type=pathlib.Path)
    for name in ("compile-lua", "encrypt-shaders", "encrypt-data", "encrypt-saves", "use-ldpak"):
        parser.add_argument("--" + name, action="store_true")
    add_package_arguments(parser)
    return parser


def _validate_paths(project: pathlib.Path, destination: pathlib.Path) -> None:
    for path in (destination, *destination.parents):
        if is_link(path):
            raise PackError(f"Package output path must not contain a link: {path}", EXIT_PROJECT)
    if destination.is_relative_to(project) and not destination.is_relative_to(project / "dist"):
        raise PackError("An output inside the source project must be below dist.", EXIT_PROJECT)
    if destination.is_dir() or any(path.is_file() for path in destination.parents):
        raise PackError(f"The package output path is unavailable: {destination}", EXIT_PROJECT)


def _validate_project(project: pathlib.Path) -> bool:
    data = json.loads((project / "Main.proj").read_text(encoding="utf-8-sig"))
    if not isinstance(data, dict) or data.get("Cpp") is not True:
        raise PackError("Linux packaging requires a C++ Source project.", EXIT_PROJECT)
    required = ["CMakeLists.txt", "Engine/cmake/LudorkLinuxPlayer.cmake", "Engine/ThirdParty/SFML/CMakeLists.txt",
                "Engine/ThirdParty/LuaSF/CMakeLists.txt", "Scripts/Entry.lua"]
    ffmpeg = data.get("ffmpeg") is True
    if ffmpeg:
        required.extend(("Engine/cmake/FFmpeg/build_linux.sh", "Engine/ThirdParty/ffmpeg/configure"))
    for name in required:
        if not (project / name).is_file():
            raise PackError(f"Missing Linux build input: {project / name}. Update the project's C++ sources.", EXIT_PROJECT)
    if not any((project / "Assets/System" / name).is_file() for name in ("icon.png", "icon.icns")):
        raise PackError("A project icon is required in Assets/System (icon.png or icon.icns).", EXIT_PROJECT)
    return ffmpeg


def _prepare_icon(project: pathlib.Path, scratch: pathlib.Path) -> pathlib.Path:
    png = project / "Assets/System/icon.png"
    if png.is_file():
        return png
    from PIL import IcnsImagePlugin
    destination = scratch / "icon.png"
    with IcnsImagePlugin.IcnsImageFile(project / "Assets/System/icon.icns") as image:
        image.convert("RGBA").save(destination)
    return destination


@contextmanager
def _guest_staging(wsl: WslDistribution):
    result = wsl.run(["sh", "-ec", 'base="${XDG_CACHE_HOME:-$HOME/.cache}/ludork/linux-staging"; mkdir -p -- "$base"; '
                      'mktemp -d "$base/appimage.XXXXXXXXXX"'], capture=True)
    directory = result.stdout.decode("utf-8").strip()
    if not re.fullmatch(r"/.+/ludork/linux-staging/appimage\.[A-Za-z0-9]{10}", directory):
        raise PackError(f"Unexpected WSL staging path: {directory}")
    try:
        yield directory
    finally:
        wsl.run(["rm", "-rf", "--", directory])


def _build_environment() -> dict[str, str]:
    environment = os.environ.copy()
    shared = [name for name in environment.get("WSLENV", "").split(":") if name]
    # CMake invokes Windows code generators from Linux. Forward only the Release
    # settings used by that generator, without putting their values in argv.
    names = ("LUDORK_SERVER_ENABLED", "LUDORK_SERVER_URL", "LUDORK_SERVER_KEY", "CMAKE_BUILD_PARALLEL_LEVEL")
    shared = [entry for entry in shared if entry.split("/")[0] not in names]
    shared.extend(name for name in names if name in environment)
    environment["WSLENV"] = ":".join(shared)
    return environment


def pack(args: argparse.Namespace, wsl: WslDistribution) -> None:
    project = args.project.expanduser().resolve()
    ffmpeg = _validate_project(project)
    if not args.check and not args.prepare:
        validate_asset_exports(project)
    metadata = read_package_metadata(project, args.version, args.dev)
    dist = pathlib.Path(os.path.abspath(args.dist.expanduser())) if args.dist else project / "dist"
    destination = dist / f"{metadata.package_name}-linux-x86_64.AppImage"
    _validate_paths(project, destination)
    server_config.load("Release")
    if args.compile_lua or os.environ.get(COMPILE_LUA_DIRECTORIES_ENVIRONMENT):
        resolve_luac()
    if args.use_ldpak:
        validate_ldpak_source(project)
    toolchain = resolve_toolchain_directory()
    tools = resolve_tools_directory(args.tools_directory, toolchain=toolchain)
    for name in ("linux_appimage_project.sh", "linux_host_tool.sh", "linux_appimage_build.sh"):
        if not (tools / name).is_file():
            raise PackError(f"Missing Linux packaging helper: {tools / name}", EXIT_TOOLCHAIN)
    system = wsl.run(["sh", "-c", '. /etc/os-release; printf "%s, %s, %s" "$PRETTY_NAME" "$(uname -m)" "$(getconf GNU_LIBC_VERSION)"'],
                     capture=True).stdout.decode("utf-8").strip()
    print(f"WSL2 distribution: {wsl.name} ({system})", flush=True)
    cmake = prepare_linux_tools(wsl, tools, install=not args.check, ffmpeg=ffmpeg)
    if args.check or args.prepare:
        print("Linux packaging prerequisites are ready.", flush=True)
        return

    registry = load_preview(project, check_windows_compiler=False).registry_path
    changes = generate_assets(project, check=True)
    if changes:
        raise PackError("UI export is missing or outdated. Run editor Export before packaging:\n" + "\n".join(changes), EXIT_PROJECT)
    identity = hashlib.sha256(os.path.normcase(str(project)).encode("utf-8")).hexdigest()[:24]
    with tempfile.TemporaryDirectory(prefix="ludork-linux-") as temporary, _guest_staging(wsl) as guest:
        scratch = pathlib.Path(temporary)
        resources = scratch / "resources"
        prepare_runtime_resources(project, resources, metadata=metadata, registry=registry, licenses=False,
                                  compile_lua=args.compile_lua, encrypt_shaders=args.encrypt_shaders,
                                  encrypt_data=args.encrypt_data, use_ldpak=args.use_ldpak)
        copy_package_legal_files(project, resources, ffmpeg, repository_for_tools(tools))
        icon = _prepare_icon(project, scratch)
        appdir = guest + "/Game.AppDir"
        guest_tools = wsl.path(tools)
        command = ["bash", guest_tools + "/linux_appimage_project.sh", wsl.path(project), identity, guest_tools,
                   wsl.path(toolchain), wsl.path(registry), wsl.path(resources), appdir,
                   "ON" if args.encrypt_saves else "OFF", metadata.display_name, wsl.path(icon), cmake]
        for name, directory in cached_dependency_sources(project).items():
            command.extend((name, wsl.path(directory.resolve())))
        wsl.run(command, env=_build_environment(), supervise=True)
        image = guest + "/Game.AppImage"
        create_appimage(wsl, tools, appdir, image)
        wsl.run(["sh", "-ec", 'cd "$1"; "$2" --appimage-extract >/dev/null; test -x squashfs-root/AppRun; '
                 'cmp "$3/usr/game/Main" squashfs-root/usr/game/Main', "verify-appimage", guest, image, appdir])
        # Write beside the destination so publication is a single rename, even across drives.
        dist.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix=".ludork-linux-", dir=dist) as publishing:
            ready = pathlib.Path(publishing) / destination.name
            guest_ready = wsl.path(ready)
            wsl.run(["install", "-m", "755", "--", image, guest_ready])
            wsl.run(["test", "-x", guest_ready])
            with ready.open("rb") as stream:
                header = stream.read(20)
            if header[:6] != b"\x7fELF\x02\x01" or header[8:11] != b"AI\x02" or header[18:20] != b"\x3e\x00":
                raise PackError("The packaged file is not an x86_64 Type 2 AppImage.")
            replace_path(ready, destination)
    print(f"Pack complete: {destination}", flush=True)


def main(arguments: list[str] | None = None) -> int:
    parser = create_parser()
    args = parser.parse_args(arguments)
    if args.project is None and not args.probe:
        parser.error("a project directory is required")
    try:
        with cancellation_signals():
            wsl = resolve_wsl(args.distribution)
            if args.probe:
                print(json.dumps({"distribution": wsl.name}))
            else:
                pack(args, wsl)
        return 0
    except KeyboardInterrupt:
        print("Linux packaging cancelled.", file=sys.stderr)
        return 130
    except PackError as error:
        print(error, file=sys.stderr)
        return error.exit_code
    except (OSError, RuntimeError, ValueError) as error:
        print(error, file=sys.stderr)
        return EXIT_PROJECT


if __name__ == "__main__":
    raise SystemExit(main())
