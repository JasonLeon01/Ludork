from __future__ import annotations

import os
from pathlib import Path
import shutil
import sys


EXECUTABLE_STEM = "ludork-toolchain"
TOOL_ROLES = ("build", "codegen", "assets", "pack", "editor", "check")


def executable_name() -> str:
    return f"{EXECUTABLE_STEM}.exe" if os.name == "nt" else EXECUTABLE_STEM


def resolve_executable(directory: Path) -> Path:
    tool = directory.expanduser().resolve() / executable_name()
    if not tool.is_file() or not os.access(tool, os.X_OK):
        raise RuntimeError(f"Toolchain executable was not found: {tool}")
    return tool


def tool_command(directory: Path, role: str) -> list[str | Path]:
    if role not in TOOL_ROLES:
        raise ValueError(f"Unknown toolchain role: {role}")
    return [resolve_executable(directory), role]


def resolve_tools_directory(directory: Path | None = None, *, toolchain: Path | None = None) -> Path:
    if directory is not None:
        return directory.expanduser().resolve()
    parent = (toolchain if toolchain is not None else _invoked_toolchain_directory()).parent
    return parent.parent / "tools" if parent.name == ".tools" else parent


def repository_for_tools(tools: Path) -> Path | None:
    return tools.parent if (tools.parent / "Ludork.csproj").is_file() else None


def _invoked_toolchain_directory() -> Path:
    configured = os.environ.get("LUDORK_TOOLCHAIN_DIRECTORY", "").strip()
    if configured:
        return Path(configured).expanduser().resolve()
    invocation = sys.argv[0]
    if not Path(invocation).is_absolute():
        invocation = shutil.which(invocation) or os.path.abspath(invocation)
    return Path(invocation).parent.resolve()


def resolve_toolchain_directory(directory: Path | None = None) -> Path:
    root = directory.expanduser().resolve() if directory is not None else _invoked_toolchain_directory()
    resolve_executable(root)
    return root
