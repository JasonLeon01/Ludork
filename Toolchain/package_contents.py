from __future__ import annotations

import os
import pathlib
import shutil
from collections.abc import Callable
from fnmatch import fnmatchcase

from .pack_error import DataCodecError
from .packaging_constants import (
    EDITOR_MODULE_NAMES,
    GAME_BUILD_TOOL_FILES,
    PACKAGE_CACHE_DIRECTORIES,
    PROJECT_METADATA_DIRECTORIES,
    RUNTIME_LEGAL_FILES,
)
from .path_utils import is_link
from .preview import PREVIEW_DIRECTORY, is_preview_development_path
from .project_entry import ENTRY_TEMPLATE
from .resource_constants import (
    ANIMATION_CACHE_SUFFIX, DATA_EXTENSION, DATA_GROUP, DEFAULT_MATERIAL_FILE, GENERATED_MATERIAL_DIRECTORY,
    MAP_ORDER_FILE, RESOURCE_GROUPS,
)


PACKAGE_RESOURCE_DIRECTORIES = RESOURCE_GROUPS
PACKAGE_LICENSE_DIRECTORY = "Licenses"
PACKAGE_THIRD_PARTY_DIRECTORY = "ThirdPartySource"
PACKAGE_LEGAL_FILES = RUNTIME_LEGAL_FILES
EDITOR_MODULE_PREFIXES = tuple(
    prefix + name.casefold() + "." for name in EDITOR_MODULE_NAMES for prefix in ("", "lib")
)
LEGACY_LIVE_DEBUG_PATHS = (
    "Scripts/Internal/LiveDebug.lua",
    "Scripts/Internal/LiveDebug.luac",
    "Scripts/Internal/LiveDebug",
    "Engine/Runtime/include/Runtime/EditorLiveDebug.hpp",
    "Engine/Standard/src/Runtime/EditorLiveDebugImpl.cpp",
)

EXCLUDED_NAMES = (
    ".DS_Store",
    *PROJECT_METADATA_DIRECTORIES,
    ".vscode",
    ".emmyrc.json",
    ".luafmt.toml",
    ".gitignore",
    ".gitkeep",
    "*" + ANIMATION_CACHE_SUFFIX,
)
EXCLUDED_PATHS = (
    *PACKAGE_CACHE_DIRECTORIES,
    "Intermediate",
    "Server",
    "Log",
    "Engine/EditorBridge",
    "Engine/LiveDebug",
    *LEGACY_LIVE_DEBUG_PATHS,
    "Scripts/stub",
    ENTRY_TEMPLATE,
    GENERATED_MATERIAL_DIRECTORY,
    *(f"{PREVIEW_DIRECTORY.as_posix()}/{name}" for name in GAME_BUILD_TOOL_FILES),
    f"{DATA_GROUP}/Locale",
    f"{DATA_GROUP}/Maps/{MAP_ORDER_FILE}",
    f"{DATA_GROUP}/Maps/*/{MAP_ORDER_FILE}",
)


def reject_legacy_live_debug(project: pathlib.Path) -> None:
    for relative in LEGACY_LIVE_DEBUG_PATHS:
        path = project / relative
        if not is_link(path) and path.is_dir() and not any(child.suffix in (".lua", ".luac") for child in path.iterdir()):
            continue
        if os.path.lexists(path):
            raise DataCodecError(
                f"Legacy Live Debug implementation found at {relative}. "
                "Update the project scripts and native runtime together before packaging."
            )


def is_editor_module_file(name: str) -> bool:
    return name.casefold().startswith(EDITOR_MODULE_PREFIXES)


def _matches_path(parts: tuple[str, ...], pattern: str) -> bool:
    pattern_parts = pattern.split("/")
    return len(parts) == len(pattern_parts) and all(
        fnmatchcase(part, expected) for part, expected in zip(parts, pattern_parts)
    )


def _is_copy_excluded(path: pathlib.PurePosixPath) -> bool:
    return (
        any(fnmatchcase(path.name, pattern) for pattern in EXCLUDED_NAMES)
        or any(_matches_path(path.parts, pattern) for pattern in EXCLUDED_PATHS)
        or (is_editor_module_file(path.name) and path.parent.as_posix() in (".", "Binaries"))
        or is_preview_development_path(path)
    )


def _relative_directory(directory: str, root: pathlib.Path) -> pathlib.PurePosixPath:
    return pathlib.PurePosixPath(pathlib.PurePath(os.path.relpath(directory, root)).as_posix())


def is_excluded(relative_path: pathlib.PurePath | str) -> bool:
    parts = pathlib.PurePosixPath(pathlib.PurePath(relative_path).as_posix()).parts
    return any(_is_copy_excluded(pathlib.PurePosixPath(*parts[:count])) for count in range(1, len(parts) + 1))


def excluded_entries(root: pathlib.Path) -> list[pathlib.Path]:
    entries: list[pathlib.Path] = []
    for directory, directories, files in os.walk(root):
        relative = _relative_directory(directory, root)
        entries.extend(
            pathlib.Path(directory, name) for name in (*directories, *files) if _is_copy_excluded(relative / name)
        )
        directories[:] = [name for name in directories if not _is_copy_excluded(relative / name)]
    return entries


def copy_ignore(source_root: pathlib.Path, excluded_paths: frozenset[str]) -> Callable[[str, list[str]], set[str]]:
    def ignore(directory: str, names: list[str]) -> set[str]:
        relative = _relative_directory(directory, source_root)
        return {
            name for name in names
            if _is_copy_excluded(relative / name) or (relative / name).as_posix() in excluded_paths
        }

    return ignore


def reject_asset_link(path: pathlib.Path) -> None:
    if is_link(path):
        raise DataCodecError(f"Compiled assets must not contain links or junctions: {path}")


def compiled_asset_files(data_root: pathlib.Path) -> list[pathlib.Path]:
    reject_asset_link(data_root)
    default = data_root / DEFAULT_MATERIAL_FILE
    reject_asset_link(default)
    if not default.is_file():
        raise DataCodecError(f"Missing {default}. Run editor Export first.")
    files = [default]
    for section in ("Blueprints", "CommonFunctions", "General", "Materials"):
        directory = data_root / section
        reject_asset_link(directory)
        if not directory.exists():
            continue
        pending = [directory]
        while pending:
            for path in pending.pop().iterdir():
                reject_asset_link(path)
                if path.is_dir():
                    pending.append(path)
                elif path.suffix.lower() == DATA_EXTENSION and path.is_file():
                    files.append(path)
    return sorted(files)


def copy_package_inputs(
    project_dir: pathlib.Path,
    destination: pathlib.Path,
    licenses: bool = True,
    third_party: bool = False,
    excluded_paths: frozenset[str] = frozenset(),
) -> None:
    reject_legacy_live_debug(project_dir)
    compiled_asset_files(project_dir / DATA_GROUP)
    ignore = copy_ignore(project_dir, excluded_paths)
    for name in PACKAGE_RESOURCE_DIRECTORIES:
        source = project_dir / name
        if not source.is_dir():
            raise RuntimeError(f"Project is missing {name}: {source}")
        shutil.copytree(source, destination / name, ignore=ignore)
    optional = (
        *((PACKAGE_LICENSE_DIRECTORY,) if licenses else ()),
        *((PACKAGE_THIRD_PARTY_DIRECTORY,) if third_party else ()),
    )
    for name in optional:
        source = project_dir / name
        if source.is_dir():
            shutil.copytree(source, destination / name, ignore=ignore)
    if licenses:
        for name in PACKAGE_LEGAL_FILES:
            source = project_dir / name
            if source.is_file():
                shutil.copy2(source, destination / name)
