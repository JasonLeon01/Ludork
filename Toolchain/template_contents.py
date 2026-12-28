from __future__ import annotations

import fnmatch
import os
import pathlib
import shutil
from collections.abc import Callable

from .configure_project_template import require_empty_template
from .editor_cache import PREVIEW_FILES
from .file_replace import remove_file, remove_tree
from .legal_resources import copy_resources
from .ldpak import validate_ldpak_source
from .package_process import run
from .packaging_constants import (
    CPP_TEMPLATE_NAMES,
    EDITOR_CACHE_DIRECTORY,
    EDITOR_MODULE_LIBRARIES,
    IDE_DIRECTORIES,
    NATIVE_BUILD_DIRECTORIES,
    NATIVE_ENUM_DIRECTORIES,
    NATIVE_LUA_FILES,
    PACKAGE_CACHE_DIRECTORIES,
    RUNTIME_LEGAL_FILES,
    RUNTIME_SETTINGS_FILES,
    SERVER_COMMON_LINK,
    SERVER_COMMON_TARGET,
    SERVER_PROTOCOL_SOURCE,
    SERVER_TEMPLATE_EXCLUDED_NAMES,
    SERVER_TEMPLATE_REQUIRED_FILES,
    TEMPLATE_NAMES,
)
from .path_utils import is_link
from .preview import load_preview
from .project_entry import ENTRY_TEMPLATE, read_entry_template
from .resource_constants import GENERATED_MATERIAL_DIRECTORY, SCRIPT_ENTRY_PATHS, SCRIPT_GROUP, SCRIPT_PATH_PREFIX


RUNTIME_LICENSE_DIRECTORIES = (
    "Lua", "LuaSF", "SFML", "LuaGlue", "lua-cjson", "zlib", "IXWebSocket",
    "NativeDependencies",
)
RUNTIME_LICENSE_FILES = (
    "README.md", "README_zh_CN.md", "Lua/LICENSE.txt", "LuaSF/LICENSE.txt",
    "SFML/LICENSE.txt", "LuaGlue/LICENSE", "lua-cjson/LICENSE.txt", "zlib/LICENSE.txt",
    "IXWebSocket/LICENSE.txt", "IXWebSocket/THIRD-PARTY.txt",
    "NativeDependencies/FLAC-COPYING.Xiph.txt", "NativeDependencies/FreeType-FTL.txt",
    "NativeDependencies/FreeType-LICENSE.txt", "NativeDependencies/Glad-CC0-1.0.txt",
    "NativeDependencies/HarfBuzz-COPYING.txt", "NativeDependencies/libssh2-COPYING.txt",
    "NativeDependencies/MbedTLS-LICENSE.txt", "NativeDependencies/Ogg-COPYING.txt",
    "NativeDependencies/SFML-THIRD-PARTY.md",
    "NativeDependencies/glslang-LICENSE.txt", "NativeDependencies/SPIRV-Cross-LICENSE.txt", "NativeDependencies/SheenBidi-LICENSE.txt",
    "NativeDependencies/Vorbis-COPYING.txt", "NativeDependencies/Wine-DInput-LGPLv2.1.txt",
)
FFMPEG_LICENSE_FILES = (
    "COPYING.GPLv2.txt", "COPYING.GPLv3.txt", "COPYING.LGPLv2.1.txt",
    "COPYING.LGPLv3.txt", "README.md", "UPSTREAM-LICENSE.md",
)
NON_RUNTIME_LICENSE_DIRECTORIES = (
    "Avalonia", "DotNet", "DotNetPackages", "EditorPackages", "GNUMake",
    "HarmonyOSSans", "MicrosoftVisualCppRuntime", "Toolchain",
)
RUNTIME_STATE_PATHS = (
    "Log", "Save", "Main.ini", "Main.plist", "Ludork.ini", "Ludork.plist",
    "Ludork-startup-error.log",
)
_GENERATED_IDE_DIRECTORIES = (*IDE_DIRECTORIES, "cmake-build-ludork-debug")
GENERATED_IDE_PATHS = (*_GENERATED_IDE_DIRECTORIES, "CMakeUserPresets.json")
SOURCE_IDE_FILES = ("generate_vs2022.bat", "generate_clion.bat", "generate_clion.sh")
EXPORT_DIRECTORIES = (
    "Scripts/Internal/UI", "Scripts/stub/Internal/UI", "Scripts/stub/Internal/UIWindows",
    "Scripts/stub/Enums",
)
EXPORT_FILES = (
    "Scripts/Enums/Animation.lua", "Scripts/Enums/Particle.lua", "Scripts/Enums/GeneralDataKey.lua",
    "Scripts/Source/Configs/GeneralDataTypes.lua", "Scripts/stub/Source/Configs/GeneralDataTypes.d.lua",
)
GENERAL_DATA_ENUM_DIRECTORY = "Scripts/Enums/GeneralData"
ANDROID_WRAPPER_FILES = (
    "gradlew", "gradle/wrapper/gradle-wrapper.jar", "gradle/wrapper/gradle-wrapper.properties",
    "gradle/wrapper/LICENSE.txt", "gradle/wrapper/NOTICE.md",
)
_ROOT_EXCLUDED_DIRECTORIES = (
    "Binaries", *PACKAGE_CACHE_DIRECTORIES, "Save", "dist", "Engine/ThirdParty/SFML/test",
    GENERATED_MATERIAL_DIRECTORY,
    *EXPORT_DIRECTORIES,
)
_BUILD_DIRECTORY_NAMES = (
    ".venv", *NATIVE_BUILD_DIRECTORIES, "build-web", "Log", *_GENERATED_IDE_DIRECTORIES, "ThirdPartySource",
)
_EXCLUDED_FILE_PATTERNS = (
    "*.anim.json", "*.py", "*.pyc", "*.pyo", "*.log", "BuildInfo.json", "Main.ini",
    "Main.plist", "Ludork.ini", "Ludork.plist", "CMakeUserPresets.json",
    "standalone-launch.json", "standalone-extensions.json",
)


def _present(path: pathlib.Path) -> bool:
    return os.path.lexists(path)


def _remove(path: pathlib.Path) -> None:
    if path.is_symlink() or path.is_file():
        remove_file(path)
    elif path.exists():
        remove_tree(path)


def _matches(value: str, pattern: str, platform: str) -> bool:
    if platform == "win32":
        value, pattern = value.casefold(), pattern.casefold()
    return fnmatch.fnmatchcase(value, pattern)


def is_source_entry_excluded(
    relative: pathlib.PurePosixPath,
    *,
    is_directory: bool,
    platform: str,
    include_ffmpeg: bool,
) -> bool:
    path = relative.as_posix()
    name = relative.name
    if _matches(path, "Main.proj", platform):
        return True
    if platform != "win32" and name == ".DS_Store":
        return True
    if any(_matches(path, excluded, platform) for excluded in (*RUNTIME_SETTINGS_FILES, *EXPORT_FILES)):
        return True
    if _matches(relative.parent.as_posix(), GENERAL_DATA_ENUM_DIRECTORY, platform) and _matches(name, "*.lua", platform):
        return True
    if any(_matches(path, SCRIPT_PATH_PREFIX + entry, platform) for entry in SCRIPT_ENTRY_PATHS):
        return True
    locale_path = path.casefold() if platform == "win32" else path
    locale_prefix = "scripts/source/locale/" if platform == "win32" else "Scripts/Source/Locale/"
    if locale_path.startswith(locale_prefix):
        return locale_path != locale_prefix + ("core.lua" if platform == "win32" else "Core.lua")
    data_locale_prefix = "data/locale/" if platform == "win32" else "Data/Locale/"
    if locale_path.startswith(data_locale_prefix):
        remainder = locale_path[len(data_locale_prefix):]
        if is_directory or "/" in remainder or not remainder.casefold().endswith(".xlsx"):
            return True
    if is_directory:
        if _matches(name, "__pycache__", platform):
            return True
        if platform == "win32" and _matches(path, "Scripts/Source/Locale", platform):
            return True
        paths = _ROOT_EXCLUDED_DIRECTORIES
        if platform == "win32":
            paths += _BUILD_DIRECTORY_NAMES
            if not include_ffmpeg:
                paths += ("Engine/ThirdParty/ffmpeg",)
        elif name in _BUILD_DIRECTORY_NAMES or not include_ffmpeg and name == "ffmpeg":
            return True
        return any(_matches(path, excluded, platform) for excluded in paths)
    patterns = _EXCLUDED_FILE_PATTERNS + (
        ("generate_clion.sh",) if platform == "win32"
        else ("generate_vs2022.bat", "generate_clion.bat")
    )
    return any(_matches(name, pattern, platform) for pattern in patterns)


def _follow_link(path: pathlib.Path) -> pathlib.Path:
    seen: set[str] = set()
    current = path
    while current.is_symlink():
        identity = os.path.normcase(os.path.abspath(current))
        if identity in seen:
            raise OSError(f"Symbolic link loop: {path}")
        seen.add(identity)
        target = pathlib.Path(os.readlink(current))
        current = target if target.is_absolute() else current.parent / target
    return current


def copy_tree(
    source: pathlib.Path,
    destination: pathlib.Path,
    *,
    platform: str,
    ignore: Callable[[str, list[str]], set[str]] | None = None,
    dirs_exist_ok: bool = False,
    directory_link: pathlib.Path | None = None,
) -> None:
    if platform != "win32":
        shutil.copytree(source, destination, dirs_exist_ok=dirs_exist_ok, symlinks=True, ignore=ignore)
        return
    # Opening a Windows symlink fails with WinError 123 when its target contains '/'.
    _copy_tree_following_links(source, source, destination, ignore=ignore, dirs_exist_ok=dirs_exist_ok,
                               directory_link=directory_link)


def _copy_tree_following_links(
    logical: pathlib.Path,
    physical: pathlib.Path,
    destination: pathlib.Path,
    *,
    ignore: Callable[[str, list[str]], set[str]] | None,
    dirs_exist_ok: bool,
    directory_link: pathlib.Path | None,
) -> None:
    if not dirs_exist_ok and destination.exists():
        raise FileExistsError(destination)
    destination.mkdir(parents=True, exist_ok=True)
    with os.scandir(physical) as iterator:
        names = [entry.name for entry in iterator]
    ignored = ignore(os.fspath(logical), names) if ignore is not None else set()
    for name in names:
        if name in ignored:
            continue
        child = destination / name
        if logical / name == directory_link:
            child.symlink_to(directory_link.readlink(), target_is_directory=True)
            continue
        followed = _follow_link(physical / name)
        if followed.is_dir():
            _copy_tree_following_links(
                logical / name, followed, child, ignore=ignore, dirs_exist_ok=dirs_exist_ok, directory_link=directory_link,
            )
        else:
            shutil.copy2(followed, child)


def authored_paths(game: pathlib.Path, scope: str = ".") -> list[str]:
    files = run(["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard", "--", scope],
                cwd=game, capture=True).stdout
    return files.decode("utf-8").split("\0")[:-1]


def copy_cpp_template(
    source: pathlib.Path,
    destination: pathlib.Path,
    *,
    platform: str,
    include_ffmpeg: bool,
    ffmpeg_version: str,
) -> None:
    server_entries = {pathlib.Path("Server")}
    for name in authored_paths(source, "Server"):
        path = pathlib.Path(name)
        server_entries.add(path)
        server_entries.update(path.parents)

    def ignore(directory: str, names: list[str]) -> set[str]:
        parent = pathlib.Path(directory)
        relative = parent.relative_to(source)
        if relative.is_relative_to("Server"):
            return {name for name in names if relative / name not in server_entries}
        return {
            name for name in names
            if is_source_entry_excluded(
                pathlib.PurePosixPath((relative / name).as_posix()),
                is_directory=(parent / name).is_dir(),
                platform=platform,
                include_ffmpeg=include_ffmpeg,
            )
        }

    validate_server_source(source / "Server")
    for entry in server_entries:
        path = source / entry
        if entry.as_posix() != SERVER_COMMON_LINK and is_link(path):
            raise ValueError(f"Linked Server source: {path}")
    copy_tree(source, destination, platform=platform, ignore=ignore, dirs_exist_ok=True,
              directory_link=source / SERVER_COMMON_LINK)
    if platform == "win32":
        locale_core = source / "Scripts/Source/Locale/Core.lua"
        if locale_core.is_file():
            target = destination / "Scripts/Source/Locale/Core.lua"
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(locale_core, target)
    if include_ffmpeg:
        archive = source / "ThirdPartySource" / f"ffmpeg-{ffmpeg_version}.tar.gz"
        (destination / "ThirdPartySource").mkdir(parents=True, exist_ok=True)
        shutil.copy2(archive, destination / "ThirdPartySource" / archive.name)


def copy_runtime_legal_files(
    repository: pathlib.Path,
    source: pathlib.Path,
    destination: pathlib.Path,
    *,
    platform: str,
    include_ffmpeg: bool,
) -> None:
    _remove(destination / "Licenses")
    copy_resources(repository, destination, "template-index")
    names = RUNTIME_LICENSE_DIRECTORIES + (("FFmpeg",) if include_ffmpeg else ())
    for name in names:
        copy_tree(
            repository / "Licenses" / name,
            destination / "Licenses" / name,
            platform=platform,
            ignore=shutil.ignore_patterns(".DS_Store") if platform != "win32" else None,
        )
    for name in RUNTIME_LEGAL_FILES:
        shutil.copy2(source / name, destination / name)


def copy_standalone_files(
    source_template: pathlib.Path,
    destination: pathlib.Path,
    original_source: pathlib.Path,
) -> None:
    (destination / ".vscode").mkdir(parents=True, exist_ok=True)
    files = (
        (source_template / ".vscode/settings.json", ".vscode/settings.json"),
        (original_source / ".vscode/standalone-launch.json", ".vscode/launch.json"),
        (original_source / ".vscode/standalone-extensions.json", ".vscode/extensions.json"),
        (source_template / ".emmyrc.json", ".emmyrc.json"),
        (source_template / ".luafmt.toml", ".luafmt.toml"),
        (source_template / ".gitignore", ".gitignore"),
    )
    for source, name in files:
        shutil.copy2(source, destination / name)


def copy_prebuilt_templates(source: pathlib.Path, destination: pathlib.Path, *, platform: str) -> None:
    source = source.resolve()
    target = destination.resolve()
    if source == target or source.is_relative_to(target) or target.is_relative_to(source):
        raise ValueError("Prepared template source and destination must not overlap")
    for name in TEMPLATE_NAMES:
        validate_template_server(source / name, required=name in CPP_TEMPLATE_NAMES)
        copy_tree(
            source / name, destination / name, platform=platform, dirs_exist_ok=True,
            ignore=shutil.ignore_patterns(".DS_Store") if platform != "win32" else None,
            directory_link=source / name / SERVER_COMMON_LINK if name in CPP_TEMPLATE_NAMES else None,
        )


def purge_template_runtime_state(
    templates: pathlib.Path,
    names: tuple[str, ...] = TEMPLATE_NAMES,
) -> None:
    for name in names:
        for relative in RUNTIME_STATE_PATHS:
            _remove(templates / name / relative)


def _require_file(path: pathlib.Path, *, executable: bool = False) -> None:
    if not path.is_file() or executable and not os.access(path, os.X_OK):
        raise ValueError(f"Required template {'executable' if executable else 'file'} was not found: {path}")


def _require_absent(path: pathlib.Path) -> None:
    if _present(path):
        raise ValueError(f"Forbidden template entry was found: {path}")


def validate_common_link(project: pathlib.Path) -> None:
    entry = project / SERVER_COMMON_LINK
    target = project / "Scripts/Common"
    if (not entry.is_symlink() or os.readlink(entry).replace(os.sep, "/") != SERVER_COMMON_TARGET
            or not entry.is_dir() or entry.resolve(strict=True) != project.resolve() / "Scripts/Common"
            or is_link(target)):
        raise ValueError(f"Expected relative directory symlink {entry} -> {SERVER_COMMON_TARGET}")


def validate_server_source(server: pathlib.Path) -> None:
    if is_link(server) or not server.is_dir():
        raise ValueError(f"Expected a Server source directory: {server}")
    validate_common_link(server.parent)
    for name in (*SERVER_TEMPLATE_REQUIRED_FILES, SERVER_PROTOCOL_SOURCE):
        path = server / name
        if not path.is_file() or path.stat().st_size == 0:
            raise ValueError(f"Missing or empty Server template file: {path}")


def validate_template_server(template: pathlib.Path, *, required: bool, base: bool = True) -> None:
    server = template / "Server"
    if not required:
        _require_absent(server)
        return
    validate_server_source(server)
    if base:
        _require_file(template / "Scripts/Common/.gitkeep")
    for entry in server.rglob("*"):
        if entry == template / SERVER_COMMON_LINK:
            continue
        name = entry.name.casefold()
        if (is_link(entry) or name in SERVER_TEMPLATE_EXCLUDED_NAMES
                or name.startswith(".env.")):
            raise ValueError(f"Forbidden Server template entry: {entry}")


def validate_project_template(
    template: pathlib.Path, *, name: str, include_server: bool, composed: bool = False,
) -> str:
    if name not in TEMPLATE_NAMES or include_server and name not in CPP_TEMPLATE_NAMES:
        raise ValueError(f"Invalid project template or Server selection: {name}")
    scripts = template / SCRIPT_GROUP
    if is_link(template) or is_link(scripts) or is_link(template / ENTRY_TEMPLATE):
        raise ValueError(f"Template entry must be an ordinary file inside the project: {template / ENTRY_TEMPLATE}")
    if composed or include_server or name not in CPP_TEMPLATE_NAMES:
        validate_template_server(template, required=include_server, base=not composed)
    for entry in SCRIPT_ENTRY_PATHS:
        _require_absent(scripts / entry)
    _require_file(template / ENTRY_TEMPLATE)
    return read_entry_template(template)


def validate_asset_notices(project: pathlib.Path) -> None:
    font = project / "Assets/Fonts/HarmonyOS_SansSC_Medium.ttf"
    notice = font.with_name("LICENSE.txt")
    if font.is_file() and (not notice.is_file() or notice.stat().st_size == 0):
        raise ValueError(f"Game asset {font} requires its notice: {notice}")


def _runtime_library(path: pathlib.Path) -> bool:
    return path.suffix.lower() in (".dll", ".so", ".dylib") or ".so." in path.name


def validate_standalone_runtime_layout(
    template: pathlib.Path,
    *,
    platform: str,
    verify_native: bool = True,
) -> None:
    windows = platform == "win32"
    main = template / ("Main.exe" if windows else "Main")
    _require_file(main, executable=not windows)
    binaries = template / "Binaries"
    if not binaries.is_dir():
        raise ValueError(f"Standalone runtime directory was not found: {binaries}")
    for name in EDITOR_MODULE_LIBRARIES[platform]:
        _require_file(binaries / name)
    if windows:
        _require_file(binaries / "Main.exe")
    else:
        _require_absent(binaries / "Main")
    for path in template.iterdir():
        if (path.is_file() or path.is_symlink()) and _runtime_library(path):
            raise ValueError(f"Standalone runtime library exists outside Binaries: {path}")
    if not any(
        (path.is_file() or path.is_symlink())
        and (path.suffix.lower() == ".dll" if windows else path.suffix in (".so", ".dylib") or ".so." in path.name)
        for path in binaries.iterdir()
    ):
        raise ValueError(f"Standalone template contains no runtime libraries in Binaries: {template}")
    if verify_native:
        load_preview(template)
        if platform == "darwin":
            details = run(["otool", "-l", main], capture=True).stdout.decode("utf-8", errors="replace")
            if "path @loader_path/Binaries " not in details:
                raise ValueError(f"Standalone Main is missing the Binaries runtime search path: {main}")
            if "path @loader_path/../Frameworks " in details or "path @loader_path " in details:
                raise ValueError(f"Standalone Main contains an app-only or development runtime search path: {main}")
            run(["codesign", "--verify", "--strict", main])
    cache = template / EDITOR_CACHE_DIRECTORY
    if cache.is_dir():
        for path in cache.iterdir():
            if path.name not in PREVIEW_FILES:
                raise ValueError(f"Unexpected template {EDITOR_CACHE_DIRECTORY} entry: {path}")


def validate_templates(
    templates: pathlib.Path,
    *,
    platform: str,
    ffmpeg_version: str,
    names: tuple[str, ...] = TEMPLATE_NAMES,
    verify_native: bool = True,
) -> None:
    for name in names:
        if name not in TEMPLATE_NAMES:
            raise ValueError(f"Unknown project template: {name}")
        template = templates / name
        require_empty_template(template / "Main.proj")
        _require_file(template / ".luafmt.toml")
        validate_project_template(template, name=name, include_server=name in CPP_TEMPLATE_NAMES)
        validate_ldpak_source(template, expected_entry=pathlib.PurePosixPath(ENTRY_TEMPLATE).name)
        for relative in RUNTIME_LEGAL_FILES:
            _require_file(template / relative)
        for relative in RUNTIME_LICENSE_FILES:
            _require_file(template / "Licenses" / relative)
        validate_asset_notices(template)
        for directory in NON_RUNTIME_LICENSE_DIRECTORIES:
            _require_absent(template / "Licenses" / directory)
        for relative in (*RUNTIME_STATE_PATHS, *EXPORT_DIRECTORIES, *EXPORT_FILES, *RUNTIME_SETTINGS_FILES,
                         GENERATED_MATERIAL_DIRECTORY, "Cache", "BuildInfo.json", "Data/BuildInfo.json"):
            _require_absent(template / relative)
        locale = template / "Scripts/Source/Locale"
        if locale.is_dir():
            for path in locale.iterdir():
                if path.name != "Core.lua":
                    raise ValueError(f"Generated locale output was found in a template: {path}")
        data_locale = template / "Data/Locale"
        if data_locale.is_dir():
            for path in data_locale.iterdir():
                if not path.is_file() or path.suffix.casefold() != ".xlsx" or path.name.startswith((".", "~$")):
                    raise ValueError(f"Generated locale output was found in a template: {path}")
        for path in (template / GENERAL_DATA_ENUM_DIRECTORY).glob("*.lua"):
            _require_absent(path)
        for relative in (*NATIVE_LUA_FILES, "Source/Configs/GameVariables.lua", "Source/Configs/GameVariables_meta.lua"):
            _require_file(template / "Scripts" / relative)
        for relative in NATIVE_ENUM_DIRECTORIES:
            if not (template / "Scripts" / relative).is_dir():
                raise ValueError(f"Native enum directory was not found: {template / 'Scripts' / relative}")
        if name.endswith("-ffmpeg"):
            for relative in FFMPEG_LICENSE_FILES:
                _require_file(template / "Licenses/FFmpeg" / relative)
            _require_file(template / "ThirdPartySource" / f"ffmpeg-{ffmpeg_version}.tar.gz")
        else:
            _require_absent(template / "Licenses/FFmpeg")
        if name in CPP_TEMPLATE_NAMES:
            for relative in ("Binaries", EDITOR_CACHE_DIRECTORY, *NATIVE_BUILD_DIRECTORIES,
                             "build-web", "dist", *GENERATED_IDE_PATHS):
                _require_absent(template / relative)
            _require_file(template / "Engine/PreviewHost/CMakeLists.txt")
            _require_file(template / "Engine/EditorBridge/CMakeLists.txt")
            _require_file(template / "Engine/LiveDebug/CMakeLists.txt")
            _require_file(template / "Engine/cmake/ValidateEditorModuleConfiguration.cmake")
            _require_file(template / "Engine/AppleProject/Build.sh")
            _require_file(template / "Engine/AppleProject/ServerConfig.cmake")
            _require_file(template / "Engine/PlatformHosts/Web/index.html")
            _require_file(template / "Engine/PlatformHosts/Web/main.js")
            _require_file(template / "Engine/Standard/src/Bindings/H5MotaBinding.cpp")
            _require_file(template / "Engine/Standard/src/Bindings/H5Mota.js")
            _require_file(template / "Engine/cmake/LudorkWebApplication.cmake")
            if platform == "win32":
                _require_file(template / "Engine/cmake/LudorkLinuxPlayer.cmake")
            if name.endswith("-ffmpeg"):
                _require_file(template / "Engine/cmake/FFmpeg/build_apple.sh")
                _require_file(template / "Engine/cmake/FFmpeg/build_web.sh")
                if platform == "win32":
                    _require_file(template / "Engine/cmake/FFmpeg/build_linux.sh")
            wrapper_files = ANDROID_WRAPPER_FILES + (("gradlew.bat",) if platform == "win32" else ())
            for relative in wrapper_files:
                _require_file(template / "Engine/PlatformHosts/Android" / relative)
            if platform == "win32":
                for relative in SOURCE_IDE_FILES[:2]:
                    _require_file(template / relative)
                _require_absent(template / "generate_clion.sh")
            else:
                _require_file(template / "generate_clion.sh", executable=True)
                for relative in SOURCE_IDE_FILES[:2]:
                    _require_absent(template / relative)
        else:
            for relative in SOURCE_IDE_FILES:
                _require_absent(template / relative)
            validate_standalone_runtime_layout(template, platform=platform, verify_native=verify_native)
