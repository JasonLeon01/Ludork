from __future__ import annotations

import argparse
import json
import os
import re
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path, PurePosixPath
import shutil
import sys
import tempfile

from .file_workers import process_worker_count
from .packaging_constants import (
    EXIT_PROJECT, NATIVE_ENUM_DIRECTORIES, NATIVE_LUA_FILES, RUNTIME_SETTINGS_FILES, TEMPLATE_NAMES,
)
from .path_utils import is_link
from .resource_constants import GENERATED_MATERIAL_DIRECTORY, RESOURCE_GROUPS, SCRIPT_ENTRY_PATHS, SCRIPT_PATH_PREFIX
from .template_archive import write_archive
from .template_contents import (
    EXPORT_DIRECTORIES, EXPORT_FILES, GENERAL_DATA_ENUM_DIRECTORY, validate_asset_notices, validate_project_template,
)


CONTENT_FILES = {".emmyrc.json", "THIRD_PARTY_NOTICES.md", "THIRD_PARTY_NOTICES_zh_CN.md"}
_GENERATED_DIRECTORIES = tuple(PurePosixPath(name.casefold()) for name in (
    *EXPORT_DIRECTORIES, GENERAL_DATA_ENUM_DIRECTORY, GENERATED_MATERIAL_DIRECTORY,
    *("Scripts/" + name for name in NATIVE_ENUM_DIRECTORIES),
))
_GENERATED_FILES = {name.casefold() for name in (
    *EXPORT_FILES, *RUNTIME_SETTINGS_FILES, *(SCRIPT_PATH_PREFIX + name for name in SCRIPT_ENTRY_PATHS),
    "Data/BuildInfo.json", *("Scripts/" + name for name in NATIVE_LUA_FILES),
)}
PLACEHOLDERS = {"Assets/Musics/.gitkeep", "Scripts/Common/.gitkeep"}


def is_content_file(relative: Path) -> bool:
    spelling = relative.as_posix()
    folded = PurePosixPath(spelling.casefold())
    if spelling in CONTENT_FILES or spelling in PLACEHOLDERS:
        return True
    if any(part.startswith((".", "~$")) for part in relative.parts):
        return False
    if spelling.startswith("Server/lua/"):
        return (relative.suffix == ".lua" and folded.parts[2] not in {"framework", "common"}
                and "stub" not in folded.parts[2:] and not folded.name.endswith(".d.lua"))
    if not relative.parts or relative.parts[0] not in RESOURCE_GROUPS:
        return False
    if folded.as_posix() in _GENERATED_FILES or any(folded.is_relative_to(path) for path in _GENERATED_DIRECTORIES):
        return False
    if folded.is_relative_to("scripts/source/locale"):
        return spelling == "Scripts/Source/Locale/Core.lua"
    if folded.is_relative_to("data/locale"):
        return len(folded.parts) == 3 and folded.suffix == ".xlsx"
    return not folded.name.endswith((".anim.json", ".luac", ".pyc", ".log"))


def check_placeholder(relative: Path, source: Path) -> None:
    if relative.as_posix() in PLACEHOLDERS and source.stat().st_size:
        raise ValueError(f"Game template directory placeholder must be empty: {source}")


def content_files(source: Path) -> dict[str, Path]:
    if is_link(source) or not source.is_dir():
        raise ValueError(f"Game template directory was not found: {source}")
    files = {}
    spellings = set()
    for parent, directories, names in os.walk(source, onerror=raise_error):
        directory = Path(parent)
        for name in directories:
            if name.startswith((".", "~$")):
                raise ValueError(f"Unexpected game template directory: {directory / name}")
        for name in [*directories, *names]:
            item = directory / name
            if is_link(item):
                raise ValueError(f"Game template contains a link: {item}")
            spelling = item.relative_to(source).as_posix().casefold()
            if spelling in spellings:
                raise ValueError(f"Case-insensitive game template path collision: {item}")
            spellings.add(spelling)
        for name in names:
            if name.casefold() == ".ds_store" or name.startswith("~$"):
                continue
            item = directory / name
            relative = item.relative_to(source)
            if not is_content_file(relative) or not item.is_file():
                raise ValueError(f"Unexpected game template file: {item}")
            check_placeholder(relative, item)
            files[relative.as_posix()] = item
    if not files:
        raise ValueError(f"Game template is empty: {source}")
    validate_asset_notices(source)
    return files


def raise_error(error: OSError) -> None:
    raise error


def discover(repository: Path) -> dict[str, Path]:
    cards = {}
    for path in sorted((repository / "Editor/Assets/GameTemplates").iterdir()):
        if not path.is_file() or path.suffix.lower() != ".png":
            continue
        key = path.stem.upper()
        if key in cards or not re.fullmatch(r"[A-Za-z0-9_-]+", path.stem):
            raise ValueError(f"Invalid or duplicate game template preview: {path}")
        cards[key] = path.stem
    if cards.get("EMPTY") != "EMPTY":
        raise ValueError("Game template previews require EMPTY.png.")
    sources = {}
    for folder in sorted((repository / "GameTemplates").iterdir()):
        if folder.name == ".DS_Store":
            continue
        key = folder.name.upper()
        if not folder.is_dir() or is_link(folder) or key == "EMPTY" or key in sources:
            raise ValueError(f"Invalid game template source: {folder}")
        sources[key] = folder
    expected = set(cards) - {"EMPTY"}
    if expected != set(sources):
        raise ValueError(f"Game template previews and sources differ: {sorted(expected ^ set(sources))}")
    return sources


def apply(source: Path, project: Path, *, skip: tuple[str, ...] = (), include_server: bool = False) -> None:
    if is_link(project) or not project.is_dir():
        raise ValueError(f"Missing destination project directory: {project}")
    root = project.resolve()
    if root.is_relative_to(source.resolve()) or source.resolve().is_relative_to(root):
        raise ValueError("The game template and destination must not overlap.")
    skipped = {PurePosixPath(path.replace("\\", "/")).as_posix().casefold() for path in skip if path}
    entries = {
        name: item for name, item in content_files(source).items()
        if name.casefold() not in skipped and (include_server or not name.startswith("Server/"))
    }
    for name in entries:
        target = root / name
        if target.resolve() != target or is_link(target) or target.is_dir():
            raise ValueError(f"Game template file conflicts with a directory or link: {target}")
        for parent in target.parents:
            if parent == root:
                break
            if parent.exists() and not parent.is_dir():
                raise ValueError(f"Game template directory conflicts with a file: {parent}")

    def copy(entry: tuple[str, Path]) -> None:
        name, item = entry
        target = root / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(item, target)

    if entries:
        with ThreadPoolExecutor(max_workers=min(len(entries), process_worker_count())) as workers:
            list(workers.map(copy, entries.items()))


def archive(repository: Path, destination: Path) -> None:
    destination.mkdir(parents=True, exist_ok=True)
    for key, source in discover(repository).items():
        if destination.resolve().is_relative_to(source.resolve()):
            raise ValueError("Game template archives must be outside the source.")
        target = destination / f"GT_{key}.tar.gz"
        with tempfile.TemporaryDirectory(dir=destination) as temporary:
            staged = Path(temporary) / target.name
            files = content_files(source)
            write_archive(source, staged, [files[name] for name in sorted(files)])
            staged.replace(target)
        print(target, flush=True)


def main(arguments: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(prog="ludork-toolchain pack game-template")
    commands = parser.add_subparsers(dest="command", required=True)
    apply_parser = commands.add_parser("apply", help="Replace project files with authored game template files")
    apply_parser.add_argument("source", type=Path)
    apply_parser.add_argument("project", type=Path)
    apply_parser.add_argument("--include-server", action="store_true")
    apply_parser.add_argument("--skip", action="append", default=[], help="Project-relative path handled by an external merge hook")
    validation = commands.add_parser("validate", help="Validate an extracted game template")
    validation.add_argument("source", type=Path)
    project = commands.add_parser("validate-project", help="Validate the project template before or after overlays")
    project.add_argument("source", type=Path)
    project.add_argument("--template", choices=TEMPLATE_NAMES, required=True)
    project.add_argument("--stage", choices=("base", "composed"), required=True)
    project.add_argument("--include-server", action="store_true")
    archive_parser = commands.add_parser("archive", help="Archive the game templates listed by the editor previews")
    archive_parser.add_argument("repository", type=Path)
    archive_parser.add_argument("destination", type=Path)
    options = parser.parse_args(arguments)
    try:
        if options.command == "apply":
            apply(options.source, options.project, skip=tuple(options.skip), include_server=options.include_server)
        elif options.command == "validate":
            content_files(options.source)
        elif options.command == "validate-project":
            entry = validate_project_template(
                options.source, name=options.template, include_server=options.include_server,
                composed=options.stage == "composed",
            )
            print(json.dumps(entry))
        else:
            archive(options.repository, options.destination)
    except (ValueError, OSError) as error:
        print(error, file=sys.stderr)
        if options.command in ("validate", "validate-project") and isinstance(error, ValueError):
            return EXIT_PROJECT
        return 1
    return 0
