from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import tempfile
import uuid
from pathlib import Path

from .file_replace import replace_path
from .json_utils import strict_json
from .pack_error import PackError
from .packaging_constants import EXIT_PROJECT
from .path_utils import is_link
from .project_config_lock import project_config_lock


def add_monitor_argument(parser: argparse.ArgumentParser) -> None:
    parser.add_argument("--enable-performance-monitor", action="store_true",
                        help="Allow the editor to monitor this project's running game on a connected device")


def _read_config(project: Path) -> tuple[bytes, dict[str, object], str | None]:
    path = project / "Main.proj"
    if is_link(path):
        raise PackError("Performance monitoring requires an unlinked Main.proj.", EXIT_PROJECT)
    try:
        content = path.read_bytes()
        config = strict_json(content.decode("utf-8-sig"))
    except OSError as error:
        raise PackError(f"Cannot read Main.proj: {error}", EXIT_PROJECT) from error
    except ValueError as error:
        raise PackError(f"Invalid Main.proj: {error}", EXIT_PROJECT) from error
    if not isinstance(config, dict) or config.get("Cpp") is not True:
        raise PackError("Performance monitoring requires a C++ Source project.", EXIT_PROJECT)
    if "projectId" not in config:
        return content, config, None
    value = config["projectId"]
    if isinstance(value, str) and re.fullmatch(r"[\da-f]{8}(?:-[\da-f]{4}){3}-[\da-f]{12}", value, re.ASCII | re.I):
        if uuid.UUID(value).int:
            return content, config, value.lower()
    raise PackError("Main.proj projectId must be a non-zero UUID in 8-4-4-4-12 format.", EXIT_PROJECT)


def check_monitor_project(project: Path) -> None:
    module = project / "Engine/Source/Global"
    runtime = module / "src/System/Diagnostics/PerformanceMonitor.cpp"
    definition = module / "CMakeLists.txt"
    root = project / "CMakeLists.txt"
    for path in (root, definition, runtime):
        try:
            current = project
            for part in path.relative_to(project).parts:
                current /= part
                if is_link(current):
                    raise PackError(f"Performance monitoring requires unlinked inputs: {current}", EXIT_PROJECT)
            if not path.is_file() or (path != runtime and "LUDORK_ENABLE_PERFORMANCE_MONITOR"
                                      not in path.read_text(encoding="utf-8-sig")):
                raise PackError("Update this project's C++ runtime and CMake files before enabling "
                                f"mobile performance monitoring. Missing or outdated: {path}", EXIT_PROJECT)
        except (OSError, UnicodeError) as error:
            raise PackError(f"Cannot check performance monitoring support in {path}: {error}", EXIT_PROJECT) from error
    _read_config(project)


def _project_id(project: Path) -> str:
    _, _, identifier = _read_config(project)
    if identifier is not None:
        return identifier
    try:
        with project_config_lock(project):
            return _initialize_project_id(project)
    except OSError as error:
        raise PackError(f"Cannot assign a project ID in Main.proj: {error}", EXIT_PROJECT) from error


def _initialize_project_id(project: Path) -> str:
    path = project / "Main.proj"
    content, config, identifier = _read_config(project)
    if identifier is not None:
        return identifier
    identifier = str(uuid.uuid4())
    config["projectId"] = identifier
    with tempfile.TemporaryDirectory(prefix=".ludork-config-", dir=project) as temporary:
        updated = Path(temporary) / path.name
        with updated.open("w", encoding="utf-8", newline="\n") as stream:
            json.dump(config, stream, ensure_ascii=False, indent=2)
            stream.write("\n")
            stream.flush()
            os.fsync(stream.fileno())
        shutil.copymode(path, updated)
        if is_link(path) or path.read_bytes() != content:
            raise PackError("Main.proj changed while assigning the project ID. Retry packaging.", EXIT_PROJECT)
        replace_path(updated, path)
    return identifier


def monitor_settings(project: Path, enabled: bool, version: str, app_id: str = "") -> dict[str, str]:
    return {
        "LUDORK_ENABLE_PERFORMANCE_MONITOR": "ON" if enabled else "OFF",
        "LUDORK_MONITOR_PROJECT_ID": _project_id(project) if enabled else "",
        "LUDORK_MONITOR_APP_ID": app_id if enabled else "",
        "LUDORK_MONITOR_VERSION": version if enabled else "",
    }


def monitor_cmake(project: Path, enabled: bool, version: str, app_id: str = "") -> list[str]:
    settings = monitor_settings(project, enabled, version, app_id)
    return [
        f'set({key} "{value}" CACHE {"BOOL" if key == "LUDORK_ENABLE_PERFORMANCE_MONITOR" else "STRING"} "" FORCE)'
        for key, value in settings.items()
    ]
