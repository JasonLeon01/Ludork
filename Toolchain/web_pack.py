from __future__ import annotations

import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
import pathlib
import re
import shutil
import sys

from . import server_config
from .compile_lua import resolve_luac
from .file_workers import process_worker_count
from .finalize_package import validate_asset_exports
from .pack_error import PackError
from .package_process import run
from .package_resources import copy_package_legal_files, prepare_runtime_resources
from .package_staging import package_staging
from .packaging_constants import EXIT_PROJECT, EXIT_TOOLCHAIN
from .packaging_metadata import add_package_arguments, read_package_metadata
from .path_utils import asset_path, is_link
from .resource_constants import ASSET_PATH_PREFIX, RESOURCE_GROUPS
from .preview import prepare_registry
from .tool_paths import repository_for_tools, resolve_toolchain_directory, resolve_tools_directory
from .tool_process import cancellation_signals
from .ui_asset_generation import generate_assets
from .ui_property_values import UiAssetError
from .web_h5mota import H5MOTA_PLACEHOLDER, H5MotaPackage, read_h5mota_package
from .web_toolchain import ffmpeg_tools, resolve_web_toolchain

_WEB_ASSETS_PATTERN = re.compile(r"/\*LUDORK_WEB_ASSETS\*/.*?/\*LUDORK_WEB_ASSETS\*/", re.DOTALL)
_HASHED_RUNTIME_FILES = ("Main.js", "Main.wasm", "Main.data")
_WEB_EXCLUDED_PATHS = frozenset({
    "Assets/System/icon.icns",
    "Assets/System/icon.ico",
})


def create_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(prog="ludork-toolchain pack web-pack")
    parser.add_argument("project", type=pathlib.Path)
    parser.add_argument("dist", type=pathlib.Path, nargs="?")
    parser.add_argument("--tools-directory", type=pathlib.Path)
    parser.add_argument("--emsdk", type=pathlib.Path)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--compile-lua", action="store_true")
    parser.add_argument("--enable-virtual-joystick", action="store_true")
    parser.add_argument("--enable-h5mota-api", action="store_true",
                        help="Enable h5mota statistics and score submission using the project's APP_NAME.")
    parser.add_argument("--initial-heap-mib", type=int, metavar="MIB",
                        help="Set the initial dynamic Wasm heap in MiB. The heap can still grow.")
    add_package_arguments(parser)
    return parser


def _ordinary_path(path: pathlib.Path) -> None:
    for parent in (path, *path.parents):
        if is_link(parent):
            raise PackError(f"Web package paths must not contain links: {parent}", EXIT_PROJECT)


def _validate_output(project: pathlib.Path, destination: pathlib.Path) -> None:
    _ordinary_path(destination)
    if project == destination or project.is_relative_to(destination):
        raise PackError("Web package output must not replace the source project or an ancestor.", EXIT_PROJECT)
    if destination.is_relative_to(project) and not destination.is_relative_to(project / "dist"):
        raise PackError("An output inside the source project must be below dist.", EXIT_PROJECT)
    if destination.exists() and not destination.is_dir():
        raise PackError(f"Web package output is not a directory: {destination}", EXIT_PROJECT)


def _validate_project(project: pathlib.Path, *, enable_h5mota_api: bool = False) -> bool:
    _ordinary_path(project)
    data = json.loads((project / "Main.proj").read_text(encoding="utf-8-sig"))
    if not isinstance(data, dict) or data.get("Cpp") is not True:
        raise PackError("WebGL packaging requires a C++ Source project.", EXIT_PROJECT)
    required = ("CMakeLists.txt", "Scripts/Entry.lua", "Data/Configs/System.json",
                "Engine/PlatformHosts/Web/index.html", "Engine/cmake/LudorkWebApplication.cmake",
                "Engine/ThirdParty/SFML/CMakeLists.txt", "Engine/ThirdParty/SFML/src/SFML/Window/Emscripten/WindowImplWeb.cpp",
                "Engine/ThirdParty/LuaSF/CMakeLists.txt", "Engine/ThirdParty/LuaGlue/CMakeLists.txt",
                "Engine/ThirdParty/Lua/src/lua.h", "Engine/ThirdParty/lua-cjson/lua_cjson.c",
                "Engine/ThirdParty/zlib/CMakeLists.txt")
    for relative in required:
        if not (project / relative).is_file():
            raise PackError(f"Web project input is missing: {relative}. Update project sources and dependencies explicitly before packaging.", EXIT_PROJECT)
    index_html = (project / "Engine/PlatformHosts/Web/index.html").read_text(encoding="utf-8-sig")
    if len(_WEB_ASSETS_PATTERN.findall(index_html)) != 1:
        raise PackError(
            "Engine/PlatformHosts/Web/index.html is outdated and lacks the web asset placeholder. Update project sources before packaging.",
            EXIT_PROJECT,
        )
    if enable_h5mota_api:
        if index_html.count(H5MOTA_PLACEHOLDER) != 1:
            raise PackError("Update Engine/PlatformHosts/Web/index.html before enabling the h5mota API.", EXIT_PROJECT)
        for relative in ("Engine/PlatformHosts/Web/main.js", "Engine/Standard/src/Bindings/H5MotaBinding.cpp",
                         "Engine/Standard/src/Bindings/H5Mota.js"):
            path = project / relative
            _ordinary_path(path)
            if not path.is_file() or path.stat().st_size == 0:
                raise PackError(f"Missing h5mota input: {relative}. Update project sources before packaging.", EXIT_PROJECT)
    for name in RESOURCE_GROUPS:
        root = project / name
        if not root.is_dir():
            raise PackError(f"Project resource directory is missing: {root}", EXIT_PROJECT)
        for path in (root, *root.rglob("*")):
            if is_link(path):
                raise PackError(f"Web package resources must not contain links: {path}", EXIT_PROJECT)
    dependencies = project / "Engine/ThirdParty"
    sfml = (dependencies / "SFML/CMakeLists.txt").read_text(encoding="utf-8-sig")
    if not re.search(r"^\s*(?:sfml_set_option|option)\s*\(\s*SFML_WEB_USE_JSPI\b", sfml, re.MULTILINE):
        raise PackError("The installed SFML-ME source does not support Web JSPI. Update or locally import SFML-ME, then regenerate LuaSF and LuaGlue before packaging.", EXIT_PROJECT)
    for dependency in ("LuaSF", "LuaGlue"):
        cmake = (dependencies / dependency / "CMakeLists.txt").read_text(encoding="utf-8-sig")
        if not re.search(r"^\s*if\s*\([^#\n)]*\bSFML_WEB_USE_JSPI\b", cmake, re.MULTILINE):
            raise PackError(f"The installed {dependency} source does not support Web JSPI. Regenerate LuaSF and LuaGlue with the updated generator and the project's Web JSPI-capable SFML-ME headers before packaging.", EXIT_PROJECT)
    enabled = data.get("ffmpeg") is True
    if enabled:
        for relative in ("Engine/ThirdParty/ffmpeg/configure", "Engine/cmake/FFmpeg/build_web.sh"):
            if not (project / relative).is_file():
                raise PackError(f"FFmpeg Web build input is missing: {relative}", EXIT_PROJECT)
    return enabled


def _web_icon(resources: pathlib.Path) -> pathlib.Path | None:
    system = json.loads((resources / "Data/Configs/System.json").read_text(encoding="utf-8-sig"))
    icon = system.get("icon")
    path = asset_path(resources, icon.get("value", "") if isinstance(icon, dict) else "")
    if path is not None and path.suffix.lower() != ".png":
        raise PackError("The WebGL system icon must be a PNG file.", EXIT_PROJECT)
    return path


def _file_content_hash(path: pathlib.Path) -> str:
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()[:12]


def _stage_web_runtime(output: pathlib.Path, staging: pathlib.Path, icon: pathlib.Path | None,
                       h5mota: H5MotaPackage | None = None) -> None:
    files = {name: output / name for name in _HASHED_RUNTIME_FILES}
    if icon is not None:
        files["favicon.png"] = icon

    def stage_file(name: str) -> tuple[str, str]:
        source = files[name]
        stem, suffix = os.path.splitext(name)
        hashed_name = f"{stem}.{_file_content_hash(source)}{suffix}"
        shutil.copy2(source, staging / hashed_name)
        return name, hashed_name

    with ThreadPoolExecutor(max_workers=min(len(files), process_worker_count())) as workers:
        asset_map = dict(workers.map(stage_file, files))
    favicon = asset_map.pop("favicon.png", None)
    index_source = (output / "index.html").read_text(encoding="utf-8-sig")
    replacement = json.dumps(asset_map, separators=(",", ":"))
    index_text, count = _WEB_ASSETS_PATTERN.subn(lambda _: replacement, index_source)
    if count != 1:
        raise PackError("Engine/PlatformHosts/Web/index.html must contain exactly one web asset placeholder.", EXIT_PROJECT)
    if favicon is not None:
        link = f'  <link rel="icon" type="image/png" href="{favicon}">\n'
        index_text, count = re.subn(r"</head\s*>", link + "</head>", index_text, count=1, flags=re.IGNORECASE)
        if not count:
            raise PackError("Engine/PlatformHosts/Web/index.html is missing </head>.", EXIT_PROJECT)
    if h5mota is not None:
        index_text = h5mota.stage(staging, index_text)
    (staging / "index.html").write_text(index_text, encoding="utf-8")


def _write_animation_inputs(resources: pathlib.Path) -> None:
    sources = sorted((resources / "Data/Animations").rglob("*.json"))
    inputs: dict[str, str] = {}
    declared: set[str] = set()

    def read_source(path: pathlib.Path) -> tuple[str, str, list[str]]:
        content = path.read_bytes()
        document = json.loads(content)
        assets = document.get("assets") if isinstance(document, dict) else None
        names = [name for name in assets if isinstance(name, str)] if isinstance(assets, list) else []
        return "/Game/" + path.relative_to(resources).as_posix(), hashlib.sha256(content).hexdigest(), names

    if sources:
        with ThreadPoolExecutor(max_workers=min(len(sources), process_worker_count())) as workers:
            for name, digest, assets in workers.map(read_source, sources):
                inputs[name] = digest
                declared.update(assets)
    paths = [path for path in (resources / "Assets").rglob("*")
             if ASSET_PATH_PREFIX + path.relative_to(resources / "Assets").as_posix() in declared and path.is_file()]

    def hash_asset(path: pathlib.Path) -> tuple[str, str]:
        with path.open("rb") as stream:
            return "/Game/" + path.relative_to(resources).as_posix(), hashlib.file_digest(stream, "sha256").hexdigest()

    if paths:
        with ThreadPoolExecutor(max_workers=min(len(paths), process_worker_count())) as workers:
            inputs.update(workers.map(hash_asset, paths))
    (resources / "WebAnimationInputs.json").write_text(
        json.dumps(inputs, sort_keys=True, ensure_ascii=False, separators=(",", ":")) + "\n", encoding="utf-8")


def pack(args: argparse.Namespace) -> pathlib.Path:
    if sys.platform not in ("win32", "darwin"):
        raise PackError("WebGL packaging supports Windows and macOS hosts.", EXIT_TOOLCHAIN)
    if args.initial_heap_mib is not None and args.initial_heap_mib < 1:
        raise PackError("--initial-heap-mib must be a positive integer.", EXIT_PROJECT)
    project = pathlib.Path(os.path.abspath(args.project.expanduser()))
    ffmpeg = _validate_project(project, enable_h5mota_api=args.enable_h5mota_api)
    if not args.check:
        validate_asset_exports(project)
    metadata = read_package_metadata(project, args.version, args.dev)
    h5mota = read_h5mota_package(project, metadata.app_name) if args.enable_h5mota_api else None
    dist = pathlib.Path(os.path.abspath(args.dist.expanduser())) if args.dist else project / "dist"
    destination = dist / (metadata.package_name + "-webgl")
    _validate_output(project, destination)
    sdk = resolve_web_toolchain(args.emsdk)
    toolchain = resolve_toolchain_directory()
    tools = resolve_tools_directory(args.tools_directory, toolchain=toolchain)
    repository = repository_for_tools(tools)
    native_tools = ffmpeg_tools(sdk, tools) if ffmpeg else None
    server_config.load("Release", target="web")
    if args.compile_lua or os.environ.get("LUDORK_PACK_COMPILE_LUA_DIRECTORIES", ""):
        resolve_luac()
    if args.check:
        _web_icon(project)
        print("WebGL project and Emscripten prerequisites are ready.", flush=True)
        return destination
    preview_environment = os.environ.copy()
    preview_environment["LUDORK_SERVER_ENABLED"] = "0"
    for name in ("LUDORK_SERVER_URL", "LUDORK_SERVER_KEY", "LUDORK_SERVER_CONFIG_FILE"):
        preview_environment.pop(name, None)
    registry = prepare_registry(project, toolchain, environment=preview_environment)
    changes = generate_assets(project, check=True)
    if changes:
        raise PackError("UI export is missing or outdated. Run editor Export before packaging:\n" + "\n".join(changes), EXIT_PROJECT)
    build = project / "build-web"
    _ordinary_path(build)
    resources = build / "resources"
    prepare_runtime_resources(project, resources, metadata=metadata, registry=registry, licenses=False,
                              compile_lua=args.compile_lua, encrypt_shaders=False,
                              encrypt_data=False, use_ldpak=False, excluded_paths=_WEB_EXCLUDED_PATHS)
    icon = _web_icon(resources)
    _write_animation_inputs(resources)
    output = build / "bin" / "Release"
    configure = [sdk.cmake, "-S", project, "-B", build, "-G", "Ninja",
                 "-DCMAKE_BUILD_TYPE=Release", f"-DCMAKE_MAKE_PROGRAM={sdk.ninja.as_posix()}",
                 f"-DCMAKE_TOOLCHAIN_FILE={(sdk.emscripten / 'cmake/Modules/Platform/Emscripten.cmake').as_posix()}",
                 f"-DLUDORK_TOOLCHAIN_DIRECTORY={toolchain.as_posix()}",
                 "-DLUDORK_BUILD_PREVIEW_HOST=OFF", "-DLUDORK_BUILD_STANDALONE=OFF",
                 f"-DLUDORK_UI_REGISTRY_PATH={registry.as_posix()}",
                 f"-DLUDORK_WEB_RESOURCE_DIRECTORY={resources.as_posix()}",
                 f"-DLUDORK_RUNTIME_OUTPUT_DIRECTORY={(build / 'bin').as_posix()}",
                 "-DLUDORK_SAVE_AS_LDC=OFF",
                 f"-DLUDORK_ENABLE_VIRTUAL_JOYSTICK={'ON' if args.enable_virtual_joystick else 'OFF'}",
                 f"-DLUDORK_ENABLE_H5MOTA_API={'ON' if args.enable_h5mota_api else 'OFF'}",
                 f"-DLUDORK_WEB_APP_NAME={metadata.app_name}"]
    if args.initial_heap_mib is None:
        configure.append("-ULUDORK_WEB_INITIAL_HEAP_MIB")
    else:
        configure.append(f"-DLUDORK_WEB_INITIAL_HEAP_MIB={args.initial_heap_mib}")
    if native_tools:
        shell, make, host_cc = native_tools
        configure.extend([f"-DLUDORK_WEB_SHELL={shell.as_posix()}",
                          f"-DLUDORK_GNU_MAKE_EXECUTABLE={make.as_posix()}",
                          f"-DLUDORK_FFMPEG_HOST_CC={host_cc}"])
    try:
        print("Building the WebGL runtime…", flush=True)
        run(configure, cwd=project, env=sdk.environment)
        run([sdk.cmake, "--build", build, "--target", "Main", "--parallel",
             sdk.environment.get("CMAKE_BUILD_PARALLEL_LEVEL", str(os.cpu_count() or 1))],
            cwd=project, env=sdk.environment)
        required = ("index.html", "Main.js", "Main.wasm", "Main.data")
        for name in required:
            if not (output / name).is_file() or (output / name).stat().st_size == 0:
                raise PackError(f"The Web build did not produce {output / name}.")
        if (output / "Main.wasm").read_bytes()[:4] != b"\0asm":
            raise PackError("The Web runtime output is not a WebAssembly module.")
        with package_staging(destination) as staging:
            staging.mkdir()
            _stage_web_runtime(output, staging, icon, h5mota)
            copy_package_legal_files(project, staging, ffmpeg, repository)
    finally:
        server_config.cleanup(project)
    print(f"WebGL package complete: {destination}", flush=True)
    return destination


def main(arguments: list[str] | None = None) -> int:
    args = create_parser().parse_args(arguments)
    try:
        with cancellation_signals():
            pack(args)
        return 0
    except KeyboardInterrupt:
        print("WebGL packaging cancelled.", file=sys.stderr, flush=True)
        return 130
    except PackError as error:
        print(f"Error: {error}", file=sys.stderr, flush=True)
        return error.exit_code
    except (OSError, ValueError, RuntimeError, UiAssetError) as error:
        print(f"Error: {error}", file=sys.stderr, flush=True)
        return EXIT_PROJECT
