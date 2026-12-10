"""Build or update editable Source projects for the checkout's game templates."""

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
from Toolchain.cpp_dependencies.session import project_lock
from Toolchain.file_workers import process_worker_count
from Toolchain.game_template import CONTENT_DIRECTORIES, content_files, discover, is_content_file, link
from Toolchain.packaging_constants import NATIVE_ENUM_DIRECTORIES, NATIVE_LUA_FILES
from Toolchain.project_entry import APP_NAME_TOKEN, ENTRY_SCRIPT, ENTRY_TEMPLATE, read_entry_template
from Toolchain.template_contents import copy_tree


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
    if target.resolve() != target or link(target):
        raise ValueError(f"Linked project files cannot be synchronized: {target}")
    return target


def authored_base(game: Path) -> dict[str, Path]:
    output = subprocess.check_output(["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard", "--", "."], cwd=game)
    result = {}
    for name in output.decode("utf-8").split("\0"):
        if not name or name == "Main.proj":
            continue
        relative = Path(name)
        if relative.parts[0] in CONTENT_DIRECTORIES and not is_content_file(relative):
            continue
        path = safe_path(game, name)
        if path.is_file():
            result[name] = path
    return result


def local_files(project: Path, known: set[str]) -> dict[str, Path]:
    files = {name: path for name in known if (path := safe_path(project, name)).is_file()}
    record = safe_path(project, "EditorCache/ProjectExport.json")
    exported = set()
    if record.is_file():
        try:
            exported.update(json.loads(record.read_text(encoding="utf-8-sig"))["snapshot"]["outputs"])
        except (KeyError, TypeError, ValueError) as error:
            raise ValueError(f"Cannot identify generated files from {record}: {error}") from error
    roots = [*sorted(CONTENT_DIRECTORIES), "Application", "Engine"]
    for name in roots:
        directory = safe_path(project, name)
        for folder, directories, names in os.walk(directory):
            parent = Path(folder)
            # Build products and prepared native dependencies are outside authored sources.
            directories[:] = [part for part in directories if part not in {
                "ThirdParty", "__pycache__", "build", "bin", "obj", ".git", ".vs",
            } and not part.startswith(".") and not link(parent / part)]
            for filename in names:
                relative = (parent / filename).relative_to(project)
                if relative.parts[0] in CONTENT_DIRECTORIES:
                    if not is_content_file(relative):
                        continue
                elif filename.startswith(".") or filename.endswith((".o", ".obj", ".pdb", ".log")):
                    continue
                key = relative.as_posix()
                if key not in exported:
                    files[key] = safe_path(project, key)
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


def copy_support(game: Path, project: Path) -> None:
    third_party = game / "Engine/ThirdParty"
    if third_party.is_dir():
        def ignore(directory: str, names: list[str]) -> set[str]:
            omitted = {".git", ".DS_Store", "__pycache__"}
            if Path(directory) == third_party:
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
        configure_project(staging / "Main.proj", repository / "versions.conf", cpp=True, ffmpeg=False, template=False)
        entry = entry_bytes(read_entry_template(staging), project.name)
        (staging / ENTRY_SCRIPT).write_bytes(entry)
        write_state(Path(temporary) / "state", values, hashlib.sha256(entry).hexdigest())
        staging.rename(project)
        try:
            (Path(temporary) / "state").replace(state)
        except OSError:
            project.rename(staging)
            raise


@dataclass(frozen=True)
class Change:
    target: Path
    before: str | None
    source: Path | None
    after: str | None


def publish(changes: list[Change], state: Path, values: dict[str, str], entry_hash: str) -> None:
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
        installed = []
        try:
            for index, change in enumerate(changes):
                change.target.parent.mkdir(parents=True, exist_ok=True)
                backup = staging / f"{index}.old"
                if change.before is not None:
                    change.target.replace(backup)
                installed.append((change.target, backup))
                if change.source is not None:
                    (staging / str(index)).replace(change.target)
            (staging / "state").replace(state)
        except BaseException:
            for target, backup in reversed(installed):
                if backup.exists():
                    backup.replace(target)
                else:
                    target.unlink(missing_ok=True)
            raise


def update(project: Path, base: dict[str, Path], inputs: dict[str, Path], game: Path, overlay: Path | None,
           state: Path, write_back: bool) -> None:
    record = json.loads(state.read_text(encoding="utf-8"))
    previous = record["files"]
    files = local_files(project, set(previous) | set(inputs))
    upstream = hashes(inputs)
    local = hashes(files)
    changes = []
    conflicts = []
    values = dict(previous)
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
    with tempfile.TemporaryDirectory(dir=state.parent) as temporary:
        entry_content = entry_bytes(template.read_text(encoding="utf-8-sig"), project.name)
        entry_hash = hashlib.sha256(entry_content).hexdigest()
        current_entry = digest(entry)
        if current_entry in (None, record["generatedEntry"]) and current_entry != entry_hash:
            prepared = Path(temporary) / "Entry.lua"
            prepared.write_bytes(entry_content)
            changes.append(Change(entry, current_entry, prepared, entry_hash))
        if changes or values != previous or record["generatedEntry"] != entry_hash:
            publish(changes, state, values, entry_hash)
    print(f"{project.name}: {len(changes)} file change(s) applied.")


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
        base = authored_base(game)
        for source in choices.values():
            project = safe_path(output, source.name if source else "Empty")
            state = safe_path(states, project.name + ".json")
            inputs = base | (content_files(source) if source else {})
            if not project.exists() and not state.exists() and not write_back:
                create(repository, project, inputs, state)
                print(f"Created {project / 'Main.proj'}")
            elif state.is_file() and project.is_dir():
                update(project, base, inputs, game, source, state, write_back)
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
