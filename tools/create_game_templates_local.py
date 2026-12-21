"""Build or update editable Source projects with video playback and independent local servers."""

from __future__ import annotations

import argparse
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from Toolchain.configure_project_template import configure_project
from Toolchain.cpp_dependencies.catalog import dependency
from Toolchain.cpp_dependencies.prepare import RecoveryError, publish_sources
from Toolchain.cpp_dependencies.session import PreparationSession, project_lock
from Toolchain.file_replace import remove_tree
from Toolchain.file_workers import process_worker_count
from Toolchain.game_template import check_placeholder, content_files, discover, is_content_file
from Toolchain.packaging_constants import (
    NATIVE_BUILD_DIRECTORIES, NATIVE_ENUM_DIRECTORIES, NATIVE_LUA_FILES, PACKAGE_CACHE_DIRECTORIES,
    SERVER_COMMON_LINK, SERVER_COMMON_TARGET,
)
from Toolchain.path_utils import is_link
from tools.locale_xlsx_merge import diff_workbook, is_locale_workbook_path, merge_workbooks
from Toolchain.project_entry import APP_NAME_TOKEN, ENTRY_SCRIPT, ENTRY_TEMPLATE, read_entry_template
from Toolchain.resource_constants import RESOURCE_GROUPS, RESOURCE_PACKAGES
from Toolchain.template_contents import (
    FFMPEG_LICENSE_FILES, GENERATED_IDE_PATHS, RUNTIME_STATE_PATHS, authored_paths, copy_tree, validate_server_source,
)
from Toolchain.versions import read_versions


_CONTENT_ROOTS = {name.casefold() for name in RESOURCE_GROUPS}
_LOCAL_STATE = {name.casefold() for name in (
    *RUNTIME_STATE_PATHS, *PACKAGE_CACHE_DIRECTORIES, *GENERATED_IDE_PATHS, *RESOURCE_PACKAGES,
    "Main.proj", "Main.sln", "Binaries", *NATIVE_BUILD_DIRECTORIES, "build-web", "obj",
    "dist", "dist-luac", "ThirdPartySource",
)}
_BUILD_DIRS = {"thirdparty", "__pycache__", "build", "bin", "obj"}
_PROJECT_DOTFILES = {".clang-format", ".clang-tidy", ".emmyrc.json", ".gitignore", ".luafmt.toml"}


def digest(path: Path) -> str | None:
    if not path.exists():
        return None
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def batch(items, operation):
    if not items:
        return []
    with ThreadPoolExecutor(max_workers=min(len(items), process_worker_count())) as executor:
        return list(executor.map(operation, items))


def safe_path(root: Path, name: str) -> Path:
    relative = Path(name)
    if relative.is_absolute() or relative.drive or ".." in relative.parts or relative.as_posix() != name:
        raise ValueError(f"Invalid project path: {name}")
    target = root / relative
    if target.resolve() != target or is_link(target):
        raise ValueError(f"Linked project files cannot be synchronized: {target}")
    return target


def link_common(project: Path) -> None:
    lua = safe_path(project, "Server/lua")
    common = safe_path(project, "Scripts/Common")
    if not lua.is_dir() or not common.is_dir():
        raise ValueError(f"Missing Server/lua or Scripts/Common in {project}")
    entry = lua / "Common"
    target = Path(SERVER_COMMON_TARGET)
    if not os.path.lexists(entry):
        entry.symlink_to(target, target_is_directory=True)
        return
    if not is_link(entry) or entry.resolve(strict=True) != common:
        raise ValueError(f"Unexpected Common path: {entry}")
    if entry.is_symlink() and entry.readlink() == target:
        return
    with tempfile.TemporaryDirectory(dir=lua) as temporary:
        backup = entry.rename(Path(temporary) / "old")
        try:
            entry.symlink_to(target, target_is_directory=True)
        except BaseException:
            backup.rename(entry)
            raise


def export_outputs(project: Path) -> set[str]:
    record = safe_path(project, "EditorCache/ProjectExport.json")
    if not record.is_file():
        return set()
    try:
        outputs = json.loads(record.read_text(encoding="utf-8-sig"))["snapshot"]["outputs"]
        return {name.casefold() for name in outputs}
    except (AttributeError, KeyError, TypeError, ValueError) as error:
        raise ValueError(f"Cannot identify generated files from {record}: {error}") from error


def is_authored_file(relative: Path, exported: set[str]) -> bool:
    root = relative.parts[0].casefold()
    if root in _LOCAL_STATE or relative.as_posix().casefold() in exported:
        return False
    if root == "server":
        return not relative.is_relative_to(SERVER_COMMON_LINK)
    if root in _CONTENT_ROOTS:
        return is_content_file(relative)
    if relative.as_posix() in _PROJECT_DOTFILES:
        return True
    parts = relative.parts[1:] if relative.parts[0] == ".vscode" else relative.parts
    if any(part.startswith((".", "~$")) for part in parts):
        return False
    if any(part.casefold() in _BUILD_DIRS for part in relative.parts[:-1]):
        return False
    return not relative.name.casefold().endswith((".o", ".obj", ".pdb", ".pyc", ".log"))


def authored_base(game: Path, exported: set[str]) -> dict[str, Path]:
    result = {}
    for name in authored_paths(game):
        if is_authored_file(Path(name), exported):
            path = safe_path(game, name)
            if path.is_file():
                check_placeholder(Path(name), path)
                result[name] = path
    return result


def local_files(project: Path, known: set[str], exported: set[str]) -> dict[str, Path]:
    files = {name: path for name in known if (path := safe_path(project, name)).is_file()}
    roots = [*sorted(RESOURCE_GROUPS), "Application", "Engine", "Server/lua"]
    for name in roots:
        directory = safe_path(project, name)
        for folder, directories, names in os.walk(directory):
            parent = Path(folder)
            # Build products and prepared native dependencies are outside authored sources.
            directories[:] = [part for part in directories if part.casefold() not in _BUILD_DIRS
                              and not part.startswith(".") and not is_link(parent / part)]
            for filename in names:
                relative = (parent / filename).relative_to(project)
                if name == "Server/lua" and (relative.suffix != ".lua" or filename.startswith((".", "~$"))):
                    continue
                if is_authored_file(relative, exported):
                    key = relative.as_posix()
                    path = safe_path(project, key)
                    check_placeholder(relative, path)
                    files[key] = path
    return files


def hashes(files: dict[str, Path]) -> dict[str, str | None]:
    return dict(zip(files, batch(list(files.values()), digest)))


def write_state(path: Path, values: dict[str, str], entry_hash: str) -> None:
    data = {"files": values, "generatedEntry": entry_hash}
    path.write_text(json.dumps(data, ensure_ascii=False, sort_keys=True, indent=2) + "\n", encoding="utf-8")


def entry_bytes(template: str, name: str) -> bytes:
    if template.count(APP_NAME_TOKEN) != 1:
        raise ValueError(f"{ENTRY_TEMPLATE} must contain exactly one {APP_NAME_TOKEN}.")
    return template.replace(APP_NAME_TOKEN, json.dumps("LudorkSample_" + name.upper())).encode("utf-8")


def project_settings(content: bytes, path: Path) -> bytes:
    config = json.loads(content)
    if not isinstance(config, dict) or config.get("Cpp") is not True:
        raise ValueError(f"Expected a C++ Source project: {path}")
    if config.get("IncludeServer") is not True or not isinstance(config.get("RunLocalServer"), bool):
        config.update(IncludeServer=True, RunLocalServer=True)
    elif config.get("ffmpeg") is True:
        return content
    config["ffmpeg"] = True
    return (json.dumps(config, ensure_ascii=False, indent=2) + "\n").encode("utf-8")


def sync_ffmpeg(game: Path, project: Path) -> None:
    spec = dependency("ffmpeg", read_versions(game.parent / "versions.conf"))
    sources = "Engine/ThirdParty/ffmpeg"
    archive = f"ThirdPartySource/{spec.archive_name}"
    files = {archive: game / archive}
    for name in FFMPEG_LICENSE_FILES:
        relative = f"Licenses/FFmpeg/{name}"
        files[relative] = game.parent / relative
    markers = {f"{sources}/{name}": game / sources / name for name in spec.targets[0].required_files}
    checks = files | markers
    required = hashes(checks)
    for name, checksum in required.items():
        if checksum is None:
            raise ValueError(f"Missing FFmpeg input: {checks[name]}")
    if (game / sources / "RELEASE").read_text(encoding="utf-8").strip() != spec.release_version:
        raise ValueError(f"Expected FFmpeg {spec.release_version} in {game / sources}")

    current = hashes({name: safe_path(project, name) for name in checks})
    changed = {name for name in checks if current[name] != required[name]}
    if not changed:
        return
    pending = {name: source for name, source in files.items() if name in changed}
    if archive in changed or changed.intersection(markers):
        pending[sources] = game / sources

    work = Path(tempfile.mkdtemp(prefix=".ffmpeg-", dir=project.parent))

    def prepare(name: str) -> tuple[Path, Path]:
        staged = work / name
        staged.parent.mkdir(parents=True, exist_ok=True)
        if name == sources:
            copy_tree(pending[name], staged, platform=sys.platform)
        else:
            shutil.copy2(pending[name], staged)
        return staged, safe_path(project, name)

    preserve_work = False
    try:
        publish_sources(batch(list(pending), prepare), work, PreparationSession())
    except RecoveryError:
        preserve_work = True
        raise
    finally:
        if not preserve_work:
            remove_tree(work)


def copy_support(game: Path, project: Path) -> None:
    third_party = game / "Engine/ThirdParty"
    if third_party.is_dir():
        def ignore(directory: str, names: list[str]) -> set[str]:
            omitted = {".git", ".DS_Store", "__pycache__"}
            if Path(directory) == third_party:
                # sync_ffmpeg installs this tree together with its source archive and licences.
                omitted.add("ffmpeg")
            if Path(directory) == third_party / "SFML":
                omitted.add("test")
            return omitted.intersection(names)
        copy_tree(third_party, project / "Engine/ThirdParty", platform=sys.platform, ignore=ignore)
    for name in NATIVE_LUA_FILES:
        source = game / "Scripts" / name
        if source.is_file():
            target = project / "Scripts" / name
            target.parent.mkdir(exist_ok=True, parents=True)
            shutil.copy2(source, target)
    for name in NATIVE_ENUM_DIRECTORIES:
        source = game / "Scripts" / name
        if source.is_dir():
            shutil.copytree(source, project / "Scripts" / name, dirs_exist_ok=True)


def create(repository: Path, project: Path, inputs: dict[str, Path], state: Path) -> None:
    with tempfile.TemporaryDirectory(dir=project.parent) as temporary:
        staging = Path(temporary) / project.name
        staging.mkdir()
        def copy(item: tuple[str, Path]) -> tuple[str, str]:
            relative, source = item
            target = staging / relative
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source, target)
            return relative, digest(target)
        values = dict(batch(list(inputs.items()), copy))
        copy_support(repository / "Game", staging)
        sync_ffmpeg(repository / "Game", staging)
        project_file = staging / "Main.proj"
        configure_project(project_file, repository / "versions.conf", cpp=True, ffmpeg=True, template=False)
        project_file.write_bytes(project_settings(project_file.read_bytes(), project_file))
        entry = entry_bytes(read_entry_template(staging), project.name)
        (staging / ENTRY_SCRIPT).write_bytes(entry)
        link_common(staging)
        write_state(Path(temporary) / "state", values, hashlib.sha256(entry).hexdigest())
        staging.rename(project)
        try:
            (Path(temporary) / "state").replace(state)
        except BaseException:
            project.rename(staging)
            raise


@dataclass(frozen=True)
class Change:
    target: Path
    before: str | None
    source: Path | None
    after: str | None


def publish(changes: list[Change], state: Path, values: dict[str, str], entry_hash: str,
            project: Path | None) -> None:
    with tempfile.TemporaryDirectory(dir=state.parent) as temporary:
        staging = Path(temporary)
        def prepare(item: tuple[int, Change]) -> None:
            index, change = item
            if change.source is not None:
                uploaded = staging / str(index)
                shutil.copy2(change.source, uploaded)
                if digest(uploaded) != change.after:
                    raise ValueError(f"File changed during synchronization: {change.source}")
            if digest(change.target) != change.before:
                raise ValueError(f"File changed during synchronization: {change.target}")
        batch(list(enumerate(changes)), prepare)
        write_state(staging / "state", values, entry_hash)
        installed: list[tuple[Path, Path | None]] = []
        try:
            for index, change in enumerate(changes):
                change.target.parent.mkdir(parents=True, exist_ok=True)
                backup = staging / f"{index}.old"
                if change.before is not None:
                    change.target.replace(backup)
                installed.append((change.target, backup))
                if change.source is not None:
                    (staging / str(index)).replace(change.target)
            if project is not None:
                entry = project / SERVER_COMMON_LINK
                link_common(project)
                installed.append((entry, None))
            (staging / "state").replace(state)
        except BaseException:
            for target, backup in reversed(installed):
                if backup is not None and backup.exists():
                    backup.replace(target)
                else:
                    target.unlink(missing_ok=True)
            raise


def update(project: Path, base: dict[str, Path], inputs: dict[str, Path], game: Path, overlay: Path | None,
           state: Path, write_back: bool, exported: set[str],
           merged_locale_keys: set[str]) -> None:
    record = json.loads(state.read_text(encoding="utf-8"))
    previous = {name: value for name, value in record["files"].items() if is_authored_file(Path(name), exported)}
    if not write_back and not (project / "Server").exists():
        previous = {name: value for name, value in previous.items() if not name.startswith("Server/")}
    files = local_files(project, set(previous) | set(inputs), exported)
    upstream = hashes(inputs)
    local = hashes(files)
    changes = []
    conflicts = []
    values = dict(previous)
    with tempfile.TemporaryDirectory(dir=state.parent) as temporary:
        for name in sorted(previous.keys() | local.keys() | upstream.keys()):
            old, current, source = previous.get(name), local.get(name), upstream.get(name)
            if current == source:
                settled = current
            elif current == old:
                changes.append(Change(safe_path(project, name), current, inputs.get(name), source))
                settled = source
            elif source != old:
                conflicts.append(f"{name}: changed in both the project and authoring sources")
                continue
            elif not write_back:
                continue
            else:
                if overlay is not None:
                    if not is_content_file(Path(name)):
                        conflicts.append(f"{name}: belongs to the source project, not a gameplay overlay")
                        continue
                    if current is None and name in base:
                        conflicts.append(f"{name}: inherited from Game and cannot be deleted by an overlay")
                        continue
                target = safe_path(overlay or game, name)
                if overlay is not None and name in merged_locale_keys and files.get(name) is not None:
                    delta_file = Path(temporary) / ("delta_" + Path(name).name)
                    diff_workbook(base[name], files[name], delta_file)
                    before = digest(target)
                    changes.append(Change(target, before, delta_file, digest(delta_file)))
                    settled = current
                else:
                    before = source if inputs.get(name) == target else None
                    changes.append(Change(target, before, files.get(name), current))
                    settled = current
            if settled is None:
                values.pop(name, None)
            else:
                values[name] = settled
        if conflicts:
            raise ValueError(f"{project.name}:\n" + "\n".join(conflicts))
        entry = safe_path(project, ENTRY_SCRIPT)
        template = safe_path(project, ENTRY_TEMPLATE)
        pending_template = next((change for change in changes if change.target == template), None)
        if pending_template:
            template = pending_template.source
        if template is None or not template.is_file():
            raise ValueError(f"{ENTRY_TEMPLATE} is required by {project.name}.")
        entry_content = entry_bytes(template.read_text(encoding="utf-8-sig"), project.name)
        entry_hash = hashlib.sha256(entry_content).hexdigest()
        current_entry = digest(entry)
        if current_entry in (None, record["generatedEntry"]) and current_entry != entry_hash:
            prepared = Path(temporary) / "Entry.lua"
            prepared.write_bytes(entry_content)
            changes.append(Change(entry, current_entry, prepared, entry_hash))
        if not write_back:
            project_file = safe_path(project, "Main.proj")
            content = project_file.read_bytes()
            settings = project_settings(content, project_file)
            sync_ffmpeg(game, project)
            if settings != content:
                prepared = Path(temporary) / "Main.proj"
                prepared.write_bytes(settings)
                changes.append(Change(project_file, hashlib.sha256(content).hexdigest(), prepared, digest(prepared)))
        needs_link = not write_back and not os.path.lexists(project / SERVER_COMMON_LINK)
        if not write_back and not needs_link:
            link_common(project)
        if needs_link or changes or values != record["files"] or record["generatedEntry"] != entry_hash:
            publish(changes, state, values, entry_hash, project if needs_link else None)
            if not write_back:
                lua = project / "Server/lua"
                removed = {change.target.parent for change in changes
                           if change.source is None and change.target.parent.is_relative_to(lua)}
                for directory in removed:
                    if directory != lua and directory.is_dir() and not any(directory.iterdir()):
                        directory.rmdir()
    print(f"{project.name}: {len(changes) + int(needs_link)} file change(s) applied.")


def run(repository: Path, selection: str | None = None, *, write_back: bool = False) -> None:
    repository = repository.resolve()
    game = repository / "Game"
    sources = discover(repository)
    choices = {"EMPTY": None, **sources}
    if selection:
        key = selection.upper()
        if key not in choices:
            raise ValueError("Unknown template. Available: " + ", ".join(choices))
        choices = {key: choices[key]}
    output = safe_path(repository, ".GameTemplatesLocal")
    states = safe_path(output, ".state")
    states.mkdir(parents=True, exist_ok=True)
    with project_lock(output):
        validate_server_source(game / "Server")
        base_exports = export_outputs(game)
        base = authored_base(game, base_exports)
        for source in choices.values():
            project = safe_path(output, source.name if source else "Empty")
            state = safe_path(states, project.name + ".json")
            exported = base_exports | export_outputs(project)
            overlay_files = content_files(source) if source else {}
            merged_locale_keys: set[str] = set()
            with tempfile.TemporaryDirectory(dir=states) as merge_temp:
                inputs = {name: path for name, path in (base | overlay_files).items()
                          if name.casefold() not in exported}
                if source is not None:
                    for name, overlay_path in overlay_files.items():
                        if name in base and name in inputs and is_locale_workbook_path(name):
                            merged_path = Path(merge_temp) / Path(name).name
                            merge_workbooks(base[name], overlay_path, merged_path)
                            inputs[name] = merged_path
                            merged_locale_keys.add(name)
                if not project.exists() and not state.exists() and not write_back:
                    create(repository, project, inputs, state)
                    print(f"Created {project / 'Main.proj'}")
                elif state.is_file() and project.is_dir():
                    entry = safe_path(project, "Server")
                    if write_back and not entry.is_dir():
                        raise ValueError(f"Missing Server directory, refresh the project first: {entry}")
                    update(project, base, inputs, game, source, state, write_back, exported, merged_locale_keys)
                else:
                    raise ValueError(f"Project and synchronization record must exist together: {project} and {state}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("template", nargs="?", help="Refresh one template (default: all)")
    parser.add_argument("--write-back", metavar="TEMPLATE", help="Publish local edits to this template's authoring directory")
    options = parser.parse_args()
    if options.template and options.write_back:
        parser.error("Choose a refresh or --write-back.")
    try:
        run(ROOT, options.write_back or options.template, write_back=bool(options.write_back))
    except (OSError, RuntimeError, ValueError, subprocess.CalledProcessError) as error:
        sys.exit(str(error))
