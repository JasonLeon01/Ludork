from __future__ import annotations

import argparse
import json
import pathlib

from .editor_versions import read_editor_versions


def require_empty_template(project_file: pathlib.Path) -> None:
    data = json.loads(project_file.read_text(encoding="utf-8-sig"))
    if not isinstance(data, dict) or data.get("gameTemplate") != "EMPTY":
        raise ValueError(f"Project base must declare gameTemplate EMPTY: {project_file}")


def configure_project(project_file: pathlib.Path, versions_config: pathlib.Path, *, cpp: bool,
                      ffmpeg: bool, template: bool, version: str | None = None) -> None:
    data: dict[str, object] = {}
    if project_file.is_file():
        data = json.loads(project_file.read_text(encoding="utf-8-sig"))
    data["Cpp"] = cpp
    if template:
        data["gameTemplate"] = "EMPTY"
    data["IncludeServer"] = False
    data["RunLocalServer"] = False
    data.pop("compiler", None)
    data["version"] = read_editor_versions(versions_config, version).game_version
    data["packaging"] = {"version": "1.0.0", "dev": False}
    if ffmpeg:
        data["ffmpeg"] = True
    else:
        data.pop("ffmpeg", None)
    project_file.write_text(
        json.dumps(data, ensure_ascii=False, indent=2) + "\n",
        encoding="utf-8",
        newline="\n",
    )


def main(arguments: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(prog="ludork-pack configure-project-template")
    parser.add_argument("project_file", type=pathlib.Path)
    parser.add_argument("cpp", choices=("true", "false"))
    parser.add_argument("ffmpeg", choices=("true", "false"))
    parser.add_argument("--versions-config", type=pathlib.Path, required=True)
    parser.add_argument("--version")
    parsed = parser.parse_args(arguments)
    configure_project(parsed.project_file, parsed.versions_config, cpp=parsed.cpp == "true",
                      ffmpeg=parsed.ffmpeg == "true", template=True, version=parsed.version)
    return 0
