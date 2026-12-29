from __future__ import annotations

import argparse
import hashlib
import json
import os
import pathlib
import platform
import sys
import tempfile

from . import server_config
from .build_tools import supports_editor_bridge
from .editor_cache import native_build_paths
from .packaging_constants import EDITOR_MODULE_LIBRARIES, PACKAGE_CACHE_DIRECTORIES, PROJECT_METADATA_DIRECTORIES
from .resource_constants import RESOURCE_GROUPS
from .windows_toolchain import project_compiler, toolchain_status


SOURCE_EXTENSIONS = {
    ".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx",
    ".inl", ".ipp", ".m", ".mm", ".cmake", ".rc",
}
EXCLUDED_DIRECTORIES = {
    "thirdparty", "thirdpartysource", "build", "build-web", "bin", ".cache",
    *PROJECT_METADATA_DIRECTORIES, ".tools", ".venv", "obj", "dist",
}
EXCLUDED_ROOT_DIRECTORIES = {
    name.lower() for name in (
        *RESOURCE_GROUPS, "Intermediate", *PACKAGE_CACHE_DIRECTORIES, "Log", "Save", "Binaries", "Server",
    )
}


def _file_state(path: pathlib.Path) -> list[int]:
    info = path.stat()
    return [info.st_size, info.st_mtime_ns, info.st_ctime_ns, info.st_mode]


def _source_paths(project: pathlib.Path) -> list[pathlib.Path]:
    paths: list[pathlib.Path] = []

    def fail(error: OSError) -> None:
        raise error

    for directory, children, names in os.walk(project, onerror=fail):
        children[:] = [
            name for name in children
            if name.lower() not in EXCLUDED_DIRECTORIES
            and not (
                pathlib.Path(directory) == project
                and name.lower() in EXCLUDED_ROOT_DIRECTORIES
            )
            and not name.lower().startswith("cmake-build-")
        ]
        for name in names:
            path = pathlib.Path(directory) / name
            if (name == "CMakeLists.txt" or path.suffix.lower() in SOURCE_EXTENSIONS
                    or (path.suffix.lower() in {".vert", ".frag"}
                        and path.is_relative_to(project / "Engine/Shaders"))):
                paths.append(path)
    if sys.platform == "win32":
        icon = project / "Assets" / "System" / "icon.ico"
        if icon.exists():
            paths.append(icon)
    return sorted(paths, key=lambda path: path.relative_to(project).as_posix())


def _inputs(project: pathlib.Path, build_configuration: str) -> dict:
    digest = hashlib.sha256()
    states = {}
    for path in _source_paths(project):
        relative = path.relative_to(project).as_posix()
        before = _file_state(path)
        with path.open("rb") as stream:
            content = hashlib.file_digest(stream, "sha256").hexdigest()
        if before != _file_state(path):
            raise ValueError(f"Native input changed while being read: {relative}")
        states[relative] = before
        digest.update(relative.encode("utf-8") + b"\0" + content.encode("ascii") + b"\n")
    project_file = project / "Main.proj"
    configuration_state = _file_state(project_file)
    with project_file.open(encoding="utf-8") as stream:
        configuration = json.load(stream)
    if configuration_state != _file_state(project_file):
        raise ValueError("Main.proj changed while being read.")
    if not isinstance(configuration, dict):
        raise ValueError("Main.proj must contain an object.")
    digest.update(b"ffmpeg:1" if configuration.get("ffmpeg") is True else b"ffmpeg:0")
    if sys.platform == "win32":
        digest.update(b"compiler:" + project_compiler(project).encode("utf-8"))
    digest.update(b"server:" + server_config.fingerprint(build_configuration, project=project).encode("ascii"))
    return {
        "digest": digest.hexdigest(),
        "files": states,
        "configurationState": configuration_state,
    }


def _artifacts(project: pathlib.Path, configuration: str, standalone: bool) -> dict:
    directory = project / "bin" / configuration
    executable = directory / ("Main.exe" if sys.platform == "win32" else "Main")
    if not executable.is_file() or not os.access(executable, os.X_OK):
        raise ValueError(f"Native executable is missing or not executable: {executable}")
    if (standalone or configuration == "Debug") and supports_editor_bridge(project):
        for name in EDITOR_MODULE_LIBRARIES[sys.platform]:
            module = directory / name
            if not module.is_file() or module.stat().st_size == 0:
                raise ValueError(f"Editor module is missing or empty: {module}")
    files = {}
    for path in sorted(directory.iterdir()):
        if path == executable or path.suffix.lower() in {".dll", ".dylib", ".so"} or ".so." in path.name:
            files[path.name] = {
                "state": _file_state(path),
                "link": os.readlink(path) if path.is_symlink() else None,
            }
    return files


def _context(configuration: str, standalone: bool) -> dict:
    return {
        "formatVersion": 1,
        "platform": sys.platform,
        "architecture": platform.machine().lower(),
        "configuration": configuration,
        "standalone": standalone,
    }


def _write(path: pathlib.Path, value: dict) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(
            mode="w", encoding="utf-8", dir=path.parent, delete=False,
        ) as stream:
            temporary = pathlib.Path(stream.name)
            json.dump(value, stream, ensure_ascii=False, separators=(",", ":"))
            stream.write("\n")
        temporary.replace(path)
    finally:
        if temporary is not None:
            temporary.unlink(missing_ok=True)


def begin(project: pathlib.Path, configuration: str, *, standalone: bool = False) -> None:
    _, pending_path = native_build_paths(project, configuration)
    context = _context(configuration, standalone)
    _write(pending_path, context)
    _write(pending_path, {**context, "inputs": _inputs(project, configuration)})


def complete(project: pathlib.Path, configuration: str, *, standalone: bool = False) -> bool:
    complete_path, pending_path = native_build_paths(project, configuration)
    pending = json.loads(pending_path.read_text(encoding="utf-8"))
    current = _inputs(project, configuration)
    context = _context(configuration, standalone)
    if pending != {**context, "inputs": current}:
        print("Native inputs changed during the build; compile the project again.", file=sys.stderr)
        return False
    _write(complete_path, {
        **context,
        "inputs": current["digest"],
        "artifacts": _artifacts(project, configuration, standalone),
    })
    pending_path.unlink(missing_ok=True)
    return True


def check(project: pathlib.Path, configuration: str, *, standalone: bool = False) -> tuple[bool, str]:
    if sys.platform == "win32" and toolchain_status(project, project_compiler(project))["needsCleanup"]:
        return False, "The Windows compiler changed; explicitly clean and rebuild the project."
    complete_path, pending_path = native_build_paths(project, configuration)
    if pending_path.exists() or not complete_path.is_file():
        return False, "Compile the project successfully before playing."
    saved = json.loads(complete_path.read_text(encoding="utf-8"))
    context = _context(configuration, standalone)
    if not isinstance(saved, dict) or any(
        type(saved.get(key)) is not type(value) or saved[key] != value for key, value in context.items()
    ):
        return False, "Compile this configuration for the current platform."
    if saved.get("inputs") != _inputs(project, configuration)["digest"]:
        return False, "Native sources changed; compile the project again."
    try:
        artifacts = _artifacts(project, configuration, standalone)
    except (OSError, ValueError):
        return False, "Native build outputs are missing; compile the project again."
    if saved.get("artifacts") != artifacts:
        return False, "Native build outputs changed; compile the project again."
    if pending_path.exists() or not complete_path.is_file():
        return False, "Compile the project successfully before playing."
    return True, ""


def main(arguments: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(prog="ludork-toolchain build native-build-state")
    parser.add_argument("operation", choices=("begin", "complete", "check"))
    parser.add_argument("project", type=pathlib.Path)
    parser.add_argument("configuration", choices=("Debug", "Release"))
    parser.add_argument("--standalone", action="store_true", help="Use the editable Standalone build state.")
    parser.add_argument("--require-current", action="store_true", help="Exit with status 1 if check reports an outdated build.")
    args = parser.parse_args(arguments)
    if args.require_current and args.operation != "check":
        parser.error("--require-current is only valid with check")
    project = args.project.expanduser().resolve()
    try:
        if not (project / "CMakeLists.txt").is_file():
            raise ValueError(f"CMakeLists.txt was not found: {project}")
        if args.operation == "begin":
            begin(project, args.configuration, standalone=args.standalone)
        elif args.operation == "complete":
            if not complete(project, args.configuration, standalone=args.standalone):
                return 1
        else:
            current, detail = check(project, args.configuration, standalone=args.standalone)
            print(json.dumps({"current": current, "detail": detail}))
            if args.require_current and not current:
                return 1
        return 0
    except (OSError, ValueError) as error:
        print(str(error), file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
