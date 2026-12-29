from __future__ import annotations

import argparse
import hashlib
import json
import os
import pathlib
import platform
import re
import shutil
import subprocess
import sys
import tempfile
import time
from collections.abc import Iterator
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
from dataclasses import dataclass
from functools import cache

from . import tool_process
from .editor_cache import PREVIEW_BUILDING, PREVIEW_FILES, PREVIEW_MANIFEST, PREVIEW_REGISTRY
from .editor_protocols import WORKER_BUILDING, WORKER_INVALID, WORKER_MISSING, WORKER_READY, WORKER_UNCHANGED
from .file_replace import replace_path, wait_until_writable
from .file_workers import process_worker_count
from .json_utils import strict_json
from .packaging_constants import EDITOR_CACHE_DIRECTORY
from .path_utils import is_link
from .tool_paths import tool_command
from .ui_control_registry import (
    UiControlRegistry,
    UiRegistryError,
    load_registry,
    parse_ui_json,
    read_registry,
    require_fields,
)
from .ui_property_values import UiAssetError
from .windows_toolchain import project_compiler, read_state, state_path, toolchain_status
from .windows_file_locks import describe_locks


PREVIEW_DIRECTORY = pathlib.Path("Binaries")
METADATA_DIRECTORY = pathlib.Path(EDITOR_CACHE_DIRECTORY)
PREVIEW_SOURCE_DIRECTORIES = (
    pathlib.PurePosixPath("Engine/PreviewHost"),
    pathlib.PurePosixPath("Engine/UiPreviewHost"),
)
MANIFEST_FIELDS = {
    "formatVersion",
    "buildId",
    "platform",
    "architecture",
    "configuration",
    "runtimeDirectory",
    "files",
    "registryHash",
    "adapterFingerprint",
}
BUILD_INFO_FIELDS = {
    "formatVersion",
    "platform",
    "architecture",
    "configuration",
    "files",
}


def is_preview_development_file(name: str) -> bool:
    return (
        name
        in {
            "PreviewHost",
            "PreviewHost.exe",
            *PREVIEW_FILES,
            PREVIEW_BUILDING,
            "PreviewHostRuntime.dll",
            "UiPreviewHost",
            "UiPreviewHost.exe",
            "UiPreview.json",
            "UiPreview.building",
            "UiPreviewHostRuntime.dll",
        }
        or re.fullmatch(
            r"(?:lib)?(?:Ui)?PreviewHostRuntime(?:\.\d+)*\.dylib|(?:lib)?(?:Ui)?PreviewHostRuntime\.so(?:\.\d+)*|(?:Ui)?PreviewHost(?:Runtime)?\.(?:pdb|lib|exp|ilk|dSYM)",
            name,
        )
        is not None
    )


def is_preview_development_path(path: pathlib.PurePosixPath | str) -> bool:
    relative = pathlib.PurePosixPath(path)
    return (
        any(relative.is_relative_to(directory) for directory in PREVIEW_SOURCE_DIRECTORIES)
        or relative.as_posix() in {
            "Engine/Source/Core/cmake/LudorkPreviewHostRuntime.cmake",
            "Engine/Source/Core/cmake/LudorkUiPreviewHostRuntime.cmake",
        }
        or (
            relative.parent in {pathlib.PurePosixPath("."), pathlib.PurePosixPath("Binaries")}
            and is_preview_development_file(relative.name)
        )
        or re.fullmatch(r"Ludork(?:Ui)?Preview-.*\.bin", relative.name) is not None
    )


def _runtime_files(value: object) -> list[str]:
    if not isinstance(value, list) or not value:
        raise UiRegistryError("Preview files must be a non-empty array")
    seen: set[str] = set()
    for name in value:
        if (
            not isinstance(name, str)
            or not name
            or name in (".", "..")
            or name != name.strip()
            or name.endswith(".")
            or any(c in name for c in '/\\:\0<>"|?*')
            or any(ord(c) < 32 or 127 <= ord(c) <= 159 for c in name)
            or name.casefold() in seen
            or name.casefold() in (PREVIEW_MANIFEST.casefold(), PREVIEW_REGISTRY.casefold())
        ):
            raise UiRegistryError(f"Invalid or duplicate preview filename: {name!r}")
        stem = name.split(".")[0].upper()
        if stem in ("CON", "PRN", "AUX", "NUL", "CLOCK$") or re.fullmatch(
            r"(?:COM|LPT)[1-9¹²³]", stem
        ):
            raise UiRegistryError(f"Reserved preview filename: {name}")
        seen.add(name.casefold())
    return sorted(value, key=lambda name: name.encode("utf-8"))


def _artifact_root(
    project: pathlib.Path, directory: pathlib.Path = PREVIEW_DIRECTORY
) -> pathlib.Path:
    root = pathlib.Path(project).expanduser().resolve()
    current = root
    for name in directory.parts:
        current /= name
        if is_link(current):
            raise UiRegistryError(f"Preview output must not be a link: {current}")
    return current


def _runtime_directory(project: pathlib.Path, value: object) -> pathlib.Path:
    if not isinstance(value, str) or not value or "\\" in value:
        raise UiRegistryError("Preview runtimeDirectory must be a relative directory")
    parts = value.split("/")
    if parts[0].casefold() == METADATA_DIRECTORY.as_posix().casefold():
        raise UiRegistryError(f"Preview binaries must not be inside project {EDITOR_CACHE_DIRECTORY}")
    for part in parts:
        _runtime_files([part])
    return _artifact_root(project, pathlib.Path(*parts))


def _relative_runtime_directory(project: pathlib.Path, directory: pathlib.Path) -> str:
    try:
        relative = directory.absolute().relative_to(project.resolve()).as_posix()
    except ValueError as error:
        raise UiRegistryError("Preview runtime must be inside its project") from error
    if _runtime_directory(project, relative).resolve() != directory.resolve():
        raise UiRegistryError("Invalid preview runtime directory")
    return relative


class PreviewBuildRequired(UiRegistryError):
    pass


class PreviewArtifactsMissing(UiRegistryError):
    pass


def _unavailable(path: pathlib.Path, message: str) -> UiRegistryError:
    try:
        path.lstat()
    except FileNotFoundError:
        return PreviewArtifactsMissing(message)
    return UiRegistryError(message)


def _project_config(path: pathlib.Path) -> dict | None:
    if not path.is_file():
        return None
    try:
        config = strict_json(path.read_text(encoding="utf-8-sig"))
    except ValueError as error:
        raise UiRegistryError(f"Invalid Main.proj JSON: {error}") from error
    if not isinstance(config, dict):
        raise UiRegistryError("Main.proj must contain a JSON object")
    return config


def _require_not_building(project: pathlib.Path) -> None:
    marker = _artifact_root(project, METADATA_DIRECTORY) / PREVIEW_BUILDING
    if os.path.lexists(marker):
        raise PreviewBuildRequired(
            "Project preview build has not completed; rebuild the C++ project"
        )


@contextmanager
def _metadata_lock(project: pathlib.Path) -> Iterator[None]:
    identity = os.path.normcase(str(project.expanduser().resolve())).encode("utf-8")
    lock_root = pathlib.Path(tempfile.gettempdir()) / "LudorkPreviewLocks"
    if is_link(lock_root):
        raise UiRegistryError(f"Preview lock directory must not be a link: {lock_root}")
    lock_root.mkdir(exist_ok=True)
    path = lock_root / (hashlib.sha256(identity).hexdigest() + ".lock")
    if is_link(path):
        raise UiRegistryError(f"Preview lock must not be a link: {path}")
    with path.open("a+b") as lock:
        if lock.tell() == 0:
            lock.write(b"\0")
            lock.flush()
        deadline = time.monotonic() + 30
        while True:
            try:
                lock.seek(0)
                if os.name == "nt":
                    import msvcrt

                    msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
                else:
                    import fcntl

                    fcntl.flock(lock.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
                break
            except (BlockingIOError, PermissionError):
                if time.monotonic() >= deadline:
                    raise UiRegistryError(
                        "Timed out waiting for another preview metadata operation"
                    )
                time.sleep(0.1)
        try:
            yield
        finally:
            lock.seek(0)
            if os.name == "nt":
                msvcrt.locking(lock.fileno(), msvcrt.LK_UNLCK, 1)
            else:
                fcntl.flock(lock.fileno(), fcntl.LOCK_UN)


def _architecture() -> str:
    machine = platform.machine().lower()
    return {"amd64": "x64", "x86_64": "x64", "aarch64": "arm64"}.get(machine, machine)


def _host_name(target_platform: str) -> str:
    return "PreviewHost.exe" if target_platform == "win32" else "PreviewHost"


def _sha256_file(path: pathlib.Path) -> str:
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def _check_relative_link(path: pathlib.Path, root: pathlib.Path) -> str:
    target = os.readlink(path)
    normalized = target.replace("\\", "/")
    if (
        ":" in normalized
        or len(pathlib.PurePosixPath(normalized).parts) != 1
        or ".." in normalized.split("/")
    ):
        raise UiRegistryError(
            f"Preview library link must stay in its directory: {path}"
        )
    if (
        pathlib.Path(target).is_absolute()
        or pathlib.PureWindowsPath(target).is_absolute()
    ):
        raise UiRegistryError(f"Preview library link must be relative: {path}")
    try:
        path.resolve(strict=True).relative_to(root.resolve())
    except (OSError, ValueError, RuntimeError) as error:
        raise UiRegistryError(
            f"Preview library link leaves the runtime directory: {path}"
        ) from error
    if not path.is_file():
        raise UiRegistryError(f"Preview library link must target a file: {path}")
    return normalized


def runtime_digest(
    directory: pathlib.Path, files: list[str], registry_file: pathlib.Path
) -> str:
    digest = hashlib.sha256()
    names = _runtime_files(files)
    if is_link(registry_file) or not registry_file.is_file():
        raise UiRegistryError(
            f"Preview registry must be a regular file: {registry_file}"
        )

    def entry(name: str) -> bytes:
        path = registry_file if name == PREVIEW_REGISTRY else directory / name
        prefix = name.encode("utf-8") + b"\0"
        if path.is_symlink():
            target = _check_relative_link(path, directory)
            if (
                pathlib.PurePosixPath(target).name not in names
                or path.resolve().name not in names
            ):
                raise UiRegistryError(f"Preview link target is not listed: {path}")
            return prefix + b"L\0" + target.encode("utf-8") + b"\0"
        if path.is_file() and not is_link(path):
            return prefix + b"F\0" + _sha256_file(path).encode("ascii") + b"\0"
        raise _unavailable(path, f"Unexpected preview runtime entry: {path}")

    ordered = sorted(names + [PREVIEW_REGISTRY], key=lambda name: name.encode("utf-8"))
    with ThreadPoolExecutor(max_workers=min(len(ordered), process_worker_count())) as workers:
        for data in workers.map(entry, ordered):
            digest.update(data)
    return digest.hexdigest()


@dataclass(frozen=True)
class PreviewSnapshot:
    root: pathlib.Path
    runtime_directory: pathlib.Path
    host_path: pathlib.Path
    registry_path: pathlib.Path
    registry: UiControlRegistry
    manifest: dict[str, object]
    stamp: tuple | None = None


def _file_stamp(path: pathlib.Path) -> tuple:
    try:
        info = path.lstat()
    except FileNotFoundError:
        return (path, None)
    return (path, info.st_ino, info.st_mode, info.st_size, info.st_mtime_ns, info.st_ctime_ns)


@cache
def _stamp_workers() -> ThreadPoolExecutor:
    return ThreadPoolExecutor(max_workers=process_worker_count())


def _file_stamps(paths: list[pathlib.Path]) -> tuple:
    return tuple(_stamp_workers().map(_file_stamp, paths))


def _preview_stamp(project: pathlib.Path, directory: pathlib.Path, files: list[str], manifest: bytes,
                   *, check_windows_compiler: bool) -> tuple:
    metadata = _artifact_root(project, METADATA_DIRECTORY)
    paths = [project / "Main.proj", metadata / PREVIEW_REGISTRY]
    if check_windows_compiler and sys.platform == "win32" and paths[0].is_file():
        paths.extend((state_path(project), project / "build/CMakeCache.txt"))
        compiler = project_compiler(project)
        if compiler:
            paths.append(pathlib.Path(compiler))
    paths.extend(directory / name for name in files)
    return (manifest, _file_stamps(paths))


def load_preview(
    project: pathlib.Path, *, require_host_platform: bool = True, check_windows_compiler: bool = True,
    track_changes: bool = False,
) -> PreviewSnapshot:
    _require_not_building(project)
    root = _artifact_root(project, METADATA_DIRECTORY)
    current = root / PREVIEW_MANIFEST
    if is_link(root / PREVIEW_REGISTRY):
        raise UiRegistryError("Preview registry must not be a link")
    try:
        if is_link(current):
            raise UiRegistryError(f"Preview manifest must not be a link: {current}")
        data = current.read_bytes()
        manifest = require_fields(parse_ui_json(data), MANIFEST_FIELDS, "Preview manifest")
    except OSError as error:
        raise _unavailable(
            current,
            f"Project preview is unavailable: {current}. Build the C++ project or update the Standalone preview."
        ) from error
    return _read_snapshot(
        project, manifest, require_host_platform=require_host_platform, check_windows_compiler=check_windows_compiler,
        manifest_data=data if track_changes else None,
    )


def _read_snapshot(
    project: pathlib.Path,
    manifest: dict[str, object],
    *,
    require_host_platform: bool = True,
    check_windows_compiler: bool = True,
    manifest_data: bytes | None = None,
) -> PreviewSnapshot:
    project_file = project / "Main.proj"
    if check_windows_compiler and sys.platform == "win32":
        config = _project_config(project_file)
        if config is not None and config.get("Cpp") is True:
            try:
                if toolchain_status(project, project_compiler(project))["needsCleanup"]:
                    raise PreviewBuildRequired("The preview compiler differs from Main.proj. Change the project compiler and rebuild.")
            except ValueError as error:
                raise UiRegistryError(str(error)) from error
    root = _artifact_root(project, METADATA_DIRECTORY)
    if type(manifest["formatVersion"]) is not int or manifest["formatVersion"] != 1:
        raise UiRegistryError(
            "Unsupported preview manifest format; rebuild the project preview"
        )
    for name in ("buildId", "registryHash", "adapterFingerprint"):
        value = manifest[name]
        if not isinstance(value, str) or re.fullmatch(r"[0-9a-f]{64}", value) is None:
            raise UiRegistryError(f"Invalid preview {name}")
    files = _runtime_files(manifest["files"])
    if manifest["configuration"] not in ("Debug", "Release"):
        raise UiRegistryError("Invalid preview configuration")
    if manifest["platform"] not in ("win32", "darwin", "linux") or manifest[
        "architecture"
    ] not in ("x64", "arm64", "x86", "arm"):
        raise UiRegistryError("Invalid preview platform or architecture")
    if require_host_platform and (
        manifest["platform"] != sys.platform
        or manifest["architecture"] != _architecture()
    ):
        raise UiRegistryError(
            "The project preview was built for another platform or architecture; rebuild it on this machine"
        )
    directory = _runtime_directory(project, manifest["runtimeDirectory"])
    if _host_name(manifest["platform"]) not in files:
        raise UiRegistryError("Preview files must include the Host")
    registry_file = root / PREVIEW_REGISTRY
    if is_link(registry_file):
        raise UiRegistryError("Preview registry must not be a link")
    if not registry_file.is_file():
        raise _unavailable(registry_file, f"UI registry is unavailable: {registry_file}")
    stamp = _preview_stamp(project, directory, files, manifest_data,
                           check_windows_compiler=check_windows_compiler) if manifest_data is not None else None
    registry = load_registry(registry_file)
    if (
        registry.digest != manifest["registryHash"]
        or registry.fingerprint != manifest["adapterFingerprint"]
    ):
        raise UiRegistryError(
            "Preview manifest and registry do not match; rebuild the project preview"
        )
    host = directory / _host_name(manifest["platform"])
    if not directory.is_dir():
        raise _unavailable(directory, f"Preview runtime is missing: {directory}")
    if is_link(host) or not host.is_file():
        raise _unavailable(host, f"Preview Host is missing: {host}")
    if runtime_digest(directory, files, registry_file) != manifest["buildId"]:
        raise UiRegistryError(
            "Preview runtime files do not match their immutable build; rebuild the project preview"
        )
    return PreviewSnapshot(root, directory, host, registry_file, registry, manifest, stamp)


def reseal_signed_preview(
    project: pathlib.Path, snapshot: PreviewSnapshot
) -> PreviewSnapshot:
    project = project.expanduser().resolve()
    with _metadata_lock(project):
        _require_not_building(project)
        current = _artifact_root(project, METADATA_DIRECTORY) / PREVIEW_MANIFEST
        if is_link(current) or require_fields(
            parse_ui_json(current.read_bytes()), MANIFEST_FIELDS, "Preview manifest"
        ) != snapshot.manifest:
            raise UiRegistryError("Preview metadata changed during code signing")
        if (
            is_link(snapshot.registry_path)
            or snapshot.registry_path.read_bytes() != snapshot.registry.raw
        ):
            raise UiRegistryError("Preview registry changed during code signing")
        manifest = dict(snapshot.manifest)
        manifest["buildId"] = runtime_digest(
            snapshot.runtime_directory,
            _runtime_files(manifest["files"]),
            snapshot.registry_path,
        )
        result = _read_snapshot(project, manifest)
        if manifest == snapshot.manifest:
            return result
        descriptor, temporary_name = tempfile.mkstemp(
            prefix="preview-signed-", dir=current.parent
        )
        temporary = pathlib.Path(temporary_name)
        try:
            with os.fdopen(descriptor, "wb") as output:
                output.write(
                    (json.dumps(manifest, ensure_ascii=False, indent=2) + "\n").encode("utf-8")
                )
                output.flush()
                os.fsync(output.fileno())
            shutil.copymode(current, temporary)
            _replace(temporary, current)
        finally:
            temporary.unlink(missing_ok=True)
        return load_preview(project)


def verify_preview_host(project: pathlib.Path) -> None:
    project = project.expanduser().resolve()
    snapshot = load_preview(project)
    info = _build_info(snapshot.host_path, project)
    if any(
        info[name] != snapshot.manifest[name]
        for name in ("platform", "architecture", "configuration", "files")
    ):
        raise UiRegistryError("Signed preview Host build info changed")
    if describe_host(snapshot.host_path, project).raw != snapshot.registry.raw:
        raise UiRegistryError("Signed preview Host registry changed")


def registry_path(project: pathlib.Path) -> pathlib.Path:
    return ensure_preview(project).registry_path


def prepare_registry(project: pathlib.Path, toolchain_directory: pathlib.Path,
                     *, environment: dict[str, str] | None = None) -> pathlib.Path:
    project = project.expanduser().resolve()
    toolchain_directory = toolchain_directory.expanduser().resolve()
    environment = (os.environ if environment is None else environment).copy()
    environment["LUDORK_TOOLCHAIN_DIRECTORY"] = str(toolchain_directory)
    try:
        builder = tool_command(toolchain_directory, "build")
    except RuntimeError as error:
        raise UiRegistryError(str(error)) from error
    command = [*builder, "native-build", project, "Release", "--target", "PreviewHost"]
    result = tool_process.run(command, cwd=project, env=environment, check=False)
    if result.returncode:
        raise UiRegistryError(
            f"Project preview build failed with exit code {result.returncode}: {project}"
        )
    return registry_path(project)


def describe_host(host: pathlib.Path, project: pathlib.Path) -> UiControlRegistry:
    return read_registry(_query_host(host, project, "--describe"))


def _query_host(host: pathlib.Path, project: pathlib.Path, option: str) -> bytes:
    if is_link(host) or not host.is_file():
        raise UiRegistryError(
            f"Preview Host is missing or is not a regular file: {host}"
        )
    try:
        result = tool_process.run(
            [str(host), option],
            cwd=project,
            capture_output=True,
            timeout=30,
            check=False,
            creationflags=subprocess.CREATE_NO_WINDOW if os.name == "nt" else 0,
        )
    except (OSError, subprocess.TimeoutExpired) as error:
        raise UiRegistryError(
            f"Unable to describe project preview: {host}: {error}"
        ) from error
    if result.returncode:
        raise UiRegistryError(
            f"Project preview description failed ({result.returncode}): {result.stderr.decode('utf-8', errors='replace').strip()}"
        )
    return result.stdout


def _build_info(host: pathlib.Path, project: pathlib.Path) -> dict[str, object]:
    info = require_fields(
        parse_ui_json(_query_host(host, project, "--build-info")),
        BUILD_INFO_FIELDS,
        "Preview build info",
    )
    if type(info["formatVersion"]) is not int or info["formatVersion"] != 1:
        raise UiRegistryError(
            "Unsupported preview build info; update the project preview"
        )
    if info["platform"] != sys.platform or info["architecture"] != _architecture():
        raise UiRegistryError(
            "Preview build info does not match this platform or architecture"
        )
    if info["configuration"] not in ("Debug", "Release"):
        raise UiRegistryError("Invalid preview build configuration")
    info["files"] = _runtime_files(info["files"])
    if host.name not in info["files"]:
        raise UiRegistryError("Preview build info must include the Host")
    return info


def _replace(source: pathlib.Path, destination: pathlib.Path) -> None:
    replace_path(source, destination)


def _wait_for_runtime_release(
    directory: pathlib.Path, files: list[pathlib.Path] | None = None
) -> None:
    try:
        wait_until_writable(directory, files)
    except OSError as error:
        locks = describe_locks(pathlib.Path(error.filename)) if error.filename else ""
        if not locks:
            raise
        raise UiRegistryError(
            f"{error}\nFiles are in use by: {locks}\n"
            "Close these processes and rebuild the C++ project."
        ) from error


def _temporary_root(project: pathlib.Path) -> pathlib.Path:
    root = _artifact_root(project, METADATA_DIRECTORY)
    root.mkdir(parents=True, exist_ok=True)
    return root


def _remove_legacy_output(project: pathlib.Path) -> None:
    tools = project / "Tools"
    legacy = tools / "UiPreview"
    if not os.path.lexists(legacy):
        return
    if is_link(tools) or is_link(legacy) or not legacy.is_dir():
        raise UiRegistryError(
            f"Obsolete preview output is not a regular directory: {legacy}"
        )
    shutil.rmtree(legacy)
    if tools.is_dir() and not any(tools.iterdir()):
        tools.rmdir()


def _copy_entry(source: pathlib.Path, destination: pathlib.Path) -> None:
    if os.path.lexists(destination):
        if destination.is_dir() and not destination.is_symlink():
            raise UiRegistryError(
                f"Preview file conflicts with a directory: {destination}"
            )
        destination.unlink()
    if source.is_symlink():
        destination.symlink_to(os.readlink(source))
    elif source.is_file() and not is_link(source):
        shutil.copy2(source, destination)
    else:
        raise UiRegistryError(f"Unexpected preview runtime dependency: {source}")


def _remove_obsolete_project_binaries(
    project: pathlib.Path, snapshot: PreviewSnapshot
) -> None:
    config = _project_config(project / "Main.proj")
    if config is None or config.get("Cpp") is not True:
        return
    old_root = _artifact_root(project)
    if (
        old_root == snapshot.runtime_directory
        or not (old_root / _host_name(sys.platform)).is_file()
    ):
        return
    removable = []
    for name in snapshot.manifest["files"]:
        old = old_root / name
        if not os.path.lexists(old):
            continue
        if is_preview_development_file(name) or _entry_identity(old) == _entry_identity(
            snapshot.runtime_directory / name
        ):
            removable.append(old)
    _wait_for_runtime_release(old_root, removable)
    for path in removable:
        path.unlink()
    if not any(old_root.iterdir()):
        old_root.rmdir()


def _entry_identity(path: pathlib.Path) -> tuple[str, str]:
    if path.is_symlink():
        return ("L", os.readlink(path).replace("\\", "/"))
    if path.is_file() and not is_link(path):
        return ("F", _sha256_file(path))
    raise UiRegistryError(f"Unexpected runtime dependency: {path}")


def _install_snapshot(
    project: pathlib.Path,
    source_directory: pathlib.Path,
    registry: UiControlRegistry,
    manifest: dict[str, object],
    *,
    shared_game_files: bool,
) -> PreviewSnapshot:
    root = _runtime_directory(project, manifest["runtimeDirectory"])
    copy_binaries = root.resolve() != source_directory.resolve()
    metadata_root = _artifact_root(project, METADATA_DIRECTORY)
    files = _runtime_files(manifest["files"])
    data = (json.dumps(manifest, ensure_ascii=False, indent=2) + "\n").encode("utf-8")
    current = metadata_root / PREVIEW_MANIFEST
    for name in reversed(PREVIEW_FILES):
        path = metadata_root / name
        if os.path.lexists(path) and (is_link(path) or not path.is_file()):
            raise UiRegistryError(f"Preview metadata must be a regular file: {path}")
    if current.is_file() and current.read_bytes() == data:
        try:
            existing = _read_snapshot(project, manifest)
        except (UiRegistryError, OSError):
            if shared_game_files:
                raise
        else:
            _remove_legacy_output(project)
            return existing
    transaction = pathlib.Path(
        tempfile.mkdtemp(prefix="preview-publish-", dir=_temporary_root(project))
    )
    staging = transaction / "runtime" if copy_binaries else root
    backup = transaction / "previous"
    preserve_transaction = False
    installed: list[pathlib.Path] = []
    backups: list[tuple[pathlib.Path, pathlib.Path]] = []
    try:
        if copy_binaries and root.exists():
            if not root.is_dir():
                raise UiRegistryError(f"Binaries is not a directory: {root}")
            for path in root.rglob("*"):
                if path.is_junction():
                    raise UiRegistryError(f"Binaries contains a junction: {path}")
            shutil.copytree(root, staging, symlinks=True)
        elif copy_binaries:
            staging.mkdir()
        for name in reversed(PREVIEW_FILES) if copy_binaries else ():
            obsolete = staging / name
            if os.path.lexists(obsolete):
                if is_link(obsolete) or not obsolete.is_file():
                    raise UiRegistryError(
                        f"Obsolete preview metadata is not a regular file: {obsolete}"
                    )
                obsolete.unlink()
        for name in files if copy_binaries else ():
            source = source_directory / name
            destination = staging / name
            if source.is_symlink():
                _check_relative_link(source, source_directory)
            if os.path.lexists(destination):
                same = _entry_identity(source) == _entry_identity(destination)
                if same:
                    continue
                if shared_game_files and not is_preview_development_file(name):
                    raise UiRegistryError(
                        f"Game and preview dependency do not match: {name}. Build them together."
                    )
            _copy_entry(source, destination)
        registry_file = transaction / PREVIEW_REGISTRY
        registry_file.write_bytes(registry.raw)
        if runtime_digest(staging, files, registry_file) != manifest["buildId"]:
            raise UiRegistryError("Preview files changed while preparing Binaries")
        if (
            describe_host(staging / _host_name(manifest["platform"]), project).raw
            != registry.raw
        ):
            raise UiRegistryError(
                "Shared preview runtime does not describe the same registry"
            )
        manifest_file = transaction / PREVIEW_MANIFEST
        with manifest_file.open("wb") as output:
            output.write(data)
            output.flush()
            os.fsync(output.fileno())
        metadata_root.mkdir(parents=True, exist_ok=True)
        try:
            if current.exists():
                previous = transaction / ("previous-" + PREVIEW_MANIFEST)
                _replace(current, previous)
                backups.append((previous, current))
            if copy_binaries and root.exists():
                _replace(root, backup)
                backups.append((backup, root))
                _wait_for_runtime_release(backup)
            if copy_binaries:
                root.parent.mkdir(parents=True, exist_ok=True)
                _replace(staging, root)
                installed.append(root)
            destination = metadata_root / PREVIEW_REGISTRY
            if destination.exists():
                previous = transaction / ("previous-" + PREVIEW_REGISTRY)
                _replace(destination, previous)
                backups.append((previous, destination))
            _replace(registry_file, destination)
            installed.append(destination)
            result = _read_snapshot(project, manifest)
            _replace(manifest_file, current)
            installed.append(current)
        except (OSError, UiRegistryError):
            try:
                for destination in reversed(installed):
                    if destination == root:
                        shutil.rmtree(destination)
                    else:
                        destination.unlink()
                for previous, destination in reversed(backups):
                    _replace(previous, destination)
            except OSError as rollback_error:
                preserve_transaction = True
                raise UiRegistryError(
                    f"Preview installation rollback failed; original files are at {transaction}"
                ) from rollback_error
            raise
    finally:
        if not preserve_transaction:
            shutil.rmtree(transaction)
    _remove_legacy_output(project)
    return result


def publish_preview(
    project: pathlib.Path,
    runtime_directory: pathlib.Path,
    configuration: str,
) -> PreviewSnapshot:
    if configuration not in ("Debug", "Release"):
        raise UiRegistryError("Invalid preview configuration")
    project = project.expanduser().resolve()
    runtime_directory = runtime_directory.expanduser().absolute()
    with _metadata_lock(project):
        marker = _artifact_root(project, METADATA_DIRECTORY) / PREVIEW_BUILDING
        if os.path.lexists(marker):
            if is_link(marker) or not marker.is_file():
                raise UiRegistryError(
                    f"Preview build marker is not a regular file: {marker}"
                )
            if parse_ui_json(marker.read_bytes()) != {
                "configuration": configuration,
                "runtimeDirectory": _relative_runtime_directory(
                    project, runtime_directory
                ),
            }:
                raise UiRegistryError(
                    "Another preview build configuration is in progress"
                )
        snapshot = _describe_snapshot(project, runtime_directory, configuration)
        result = _install_snapshot(
            project,
            runtime_directory,
            snapshot.registry,
            snapshot.manifest,
            shared_game_files=False,
        )
        _remove_obsolete_project_binaries(project, result)
        if os.path.lexists(marker):
            if is_link(marker) or not marker.is_file():
                raise UiRegistryError(
                    f"Preview build marker is not a regular file: {marker}"
                )
            marker.unlink()
        return result


def _describe_snapshot(
    project: pathlib.Path,
    runtime_directory: pathlib.Path,
    configuration: str | None = None,
) -> PreviewSnapshot:
    relative = _relative_runtime_directory(project, runtime_directory)
    host = runtime_directory / _host_name(sys.platform)
    info = _build_info(host, project)
    if configuration is not None and info["configuration"] != configuration:
        raise UiRegistryError(
            "The compiled preview configuration does not match the requested build"
        )
    registry = describe_host(host, project)
    temporary = pathlib.Path(
        tempfile.mkdtemp(prefix="preview-describe-", dir=_temporary_root(project))
    )
    try:
        registry_file = temporary / PREVIEW_REGISTRY
        registry_file.write_bytes(registry.raw)
        manifest = {
            "formatVersion": 1,
            "buildId": runtime_digest(runtime_directory, info["files"], registry_file),
            "platform": info["platform"],
            "architecture": info["architecture"],
            "configuration": info["configuration"],
            "runtimeDirectory": relative,
            "registryHash": registry.digest,
            "adapterFingerprint": registry.fingerprint,
            "files": info["files"],
        }
        root = _artifact_root(project, METADATA_DIRECTORY)
        return PreviewSnapshot(
            root, runtime_directory, host, root / PREVIEW_REGISTRY, registry, manifest
        )
    finally:
        shutil.rmtree(temporary)


def copy_preview(
    source: pathlib.Path, destination: pathlib.Path, runtime_directory: str = "Binaries"
) -> PreviewSnapshot:
    snapshot = load_preview(source)
    destination = destination.expanduser().resolve()
    _runtime_directory(destination, runtime_directory)
    with _metadata_lock(destination):
        _require_not_building(destination)
        return _install_snapshot(
            destination,
            snapshot.runtime_directory,
            snapshot.registry,
            dict(snapshot.manifest, runtimeDirectory=runtime_directory),
            shared_game_files=True,
        )


def begin_build(
    project: pathlib.Path, runtime_directory: pathlib.Path, configuration: str
) -> None:
    project = project.expanduser().resolve()
    runtime_directory = runtime_directory.expanduser().absolute()
    relative = _relative_runtime_directory(project, runtime_directory)
    with _metadata_lock(project):
        root = _temporary_root(project)
        marker = root / PREVIEW_BUILDING
        if os.path.lexists(marker) and (is_link(marker) or not marker.is_file()):
            raise UiRegistryError(
                f"Preview build marker is not a regular file: {marker}"
            )
        marker.write_text(
            json.dumps({"configuration": configuration, "runtimeDirectory": relative}),
            encoding="utf-8",
        )
        current = root / PREVIEW_MANIFEST
        if os.path.lexists(current):
            if is_link(current) or not current.is_file():
                raise UiRegistryError(
                    f"Preview manifest must be a regular file: {current}"
                )
        _wait_for_runtime_release(runtime_directory)


def ensure_preview(project: pathlib.Path, *, track_changes: bool = False) -> PreviewSnapshot:
    project = project.expanduser().resolve()
    _require_not_building(project)
    root = _artifact_root(project, METADATA_DIRECTORY)
    paths = [root / name for name in PREVIEW_FILES]
    try:
        return load_preview(project, track_changes=track_changes)
    except (UiRegistryError, OSError):
        config = _project_config(project / "Main.proj")
        if config is None or config.get("Cpp") is not False:
            raise
    with _metadata_lock(project):
        _require_not_building(project)
        try:
            return load_preview(project, track_changes=track_changes)
        except (UiRegistryError, OSError):
            pass
        for path in paths:
            if os.path.lexists(path) and (is_link(path) or not path.is_file()):
                raise UiRegistryError(
                    f"Preview metadata must be a regular file: {path}"
                )
        snapshot = _describe_snapshot(project, _artifact_root(project))
        installed = _install_snapshot(
            project,
            snapshot.runtime_directory,
            snapshot.registry,
            snapshot.manifest,
            shared_game_files=False,
        )
        return load_preview(project, track_changes=True) if track_changes else installed


class PreviewState:
    def __init__(self, project: pathlib.Path, *, xcode_project: bool = False):
        self.project = project
        self.xcode_project = xcode_project and sys.platform == "win32"
        self.snapshot: PreviewSnapshot | None = None
        self.failed_stamp: tuple | None = None
        self.error = ""

    def _recovery_stamp(self) -> tuple:
        directory = _artifact_root(self.project)
        metadata = _artifact_root(self.project, METADATA_DIRECTORY)
        paths = [self.project / "Main.proj", *(metadata / name for name in PREVIEW_FILES)]
        if directory.is_dir():
            paths.extend(sorted(directory.iterdir()))
        return _file_stamps(paths)

    def _current_stamp(self, snapshot: PreviewSnapshot, manifest: pathlib.Path) -> tuple:
        directory = _runtime_directory(self.project, snapshot.manifest["runtimeDirectory"])
        files = _runtime_files(snapshot.manifest["files"])
        return _preview_stamp(self.project, directory, files, manifest.read_bytes(),
                              check_windows_compiler=not self.xcode_project)

    def _read(self) -> dict:
        project = self.project
        metadata = _artifact_root(project, METADATA_DIRECTORY)
        config = project / "Main.proj"
        manifest = metadata / PREVIEW_MANIFEST
        registry = metadata / PREVIEW_REGISTRY
        for path in (config, manifest, registry):
            if is_link(path):
                raise UiRegistryError(f"Preview input must not be a link: {path}")
        settings = _project_config(config)
        if self.xcode_project and (settings is None or settings.get("Cpp") is not True):
            raise UiRegistryError("Xcode export requires a C++ Source project.")
        windows_cpp = sys.platform == "win32" and settings is not None and settings.get("Cpp") is True
        if windows_cpp and is_link(state_path(project)):
            raise UiRegistryError("The Windows toolchain record must not be a link")
        if self.snapshot is not None and manifest.is_file():
            if self.snapshot.stamp == self._current_stamp(self.snapshot, manifest):
                return {"status": WORKER_UNCHANGED}
        self.snapshot = None
        if windows_cpp and not self.xcode_project:
            compiler = project_compiler(project)
            if not isinstance(read_state(project).get("compiler"), str) or (compiler and not pathlib.Path(compiler).is_file()):
                return {"status": WORKER_BUILDING}
        standalone = settings is not None and settings.get("Cpp") is False
        if standalone:
            if self.failed_stamp is not None and self._recovery_stamp() == self.failed_stamp:
                return {"status": WORKER_INVALID, "detail": self.error}
        elif not manifest.is_file() or not registry.is_file():
            return {"status": WORKER_MISSING}
        self.failed_stamp = None
        try:
            snapshot = (load_preview(project, check_windows_compiler=False, track_changes=True)
                        if self.xcode_project else ensure_preview(project, track_changes=True))
            if snapshot.stamp != self._current_stamp(snapshot, manifest):
                raise PreviewBuildRequired("Preview files changed during validation.")
        except (UiAssetError, OSError, ValueError) as error:
            if standalone:
                self.failed_stamp = self._recovery_stamp()
                self.error = str(error)
            raise
        self.snapshot = snapshot
        return {
            "status": WORKER_READY,
            "snapshot": {
                "buildId": snapshot.manifest["buildId"],
                "configuration": snapshot.manifest["configuration"],
                "runtimeDirectory": snapshot.manifest["runtimeDirectory"],
                "hostPath": str(snapshot.host_path),
                "registryHash": snapshot.registry.digest,
                "adapterFingerprint": snapshot.registry.fingerprint,
                "controls": snapshot.registry.controls,
                "files": snapshot.manifest["files"],
            },
        }

    def read(self) -> dict:
        try:
            _require_not_building(self.project)
            result = self._read()
            _require_not_building(self.project)
            return result
        except PreviewBuildRequired:
            self.snapshot = None
            self.failed_stamp = None
            return {"status": WORKER_BUILDING}
        except (UiAssetError, OSError, ValueError, subprocess.SubprocessError) as error:
            self.snapshot = None
            return {"status": WORKER_INVALID, "detail": str(error)}


def main(arguments: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(prog="ludork-toolchain build preview")
    commands = parser.add_subparsers(dest="operation", required=True)
    for operation in ("publish", "begin-build"):
        command = commands.add_parser(operation)
        command.add_argument("project_root", type=pathlib.Path)
        command.add_argument("runtime_directory", type=pathlib.Path)
        command.add_argument(
            "--configuration", choices=("Debug", "Release"), required=True
        )
    copy = commands.add_parser("copy")
    copy.add_argument("project_root", type=pathlib.Path)
    copy.add_argument("destination", type=pathlib.Path)
    copy.add_argument("--runtime-directory", default="Binaries")
    for operation in ("validate", "registry", "ensure"):
        command = commands.add_parser(operation)
        command.add_argument("project_root", type=pathlib.Path)
    parsed = parser.parse_args(arguments)
    try:
        if parsed.operation == "begin-build":
            begin_build(
                parsed.project_root, parsed.runtime_directory, parsed.configuration
            )
            print("Project preview is paused for native compilation")
            return 0
        if parsed.operation == "publish":
            snapshot = publish_preview(
                parsed.project_root,
                parsed.runtime_directory,
                parsed.configuration,
            )
        elif parsed.operation == "copy":
            snapshot = copy_preview(
                parsed.project_root, parsed.destination, parsed.runtime_directory
            )
        elif parsed.operation in ("ensure", "registry"):
            snapshot = ensure_preview(parsed.project_root)
        else:
            snapshot = load_preview(parsed.project_root)
        if parsed.operation == "registry":
            print(snapshot.registry_path)
        else:
            print(
                f"Project preview {parsed.operation} completed: {snapshot.manifest['buildId']}"
            )
    except (UiAssetError, OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")
    return 0
