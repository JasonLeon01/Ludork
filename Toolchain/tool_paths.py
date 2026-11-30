from __future__ import annotations

import os
from pathlib import Path
import shutil
import sys


TOOL_ROLES = ("build", "codegen", "assets", "pack", "editor", "check")


def executable_name(role: str) -> str:
    if role not in TOOL_ROLES:
        raise ValueError(f"Unknown toolchain role: {role}")
    return f"ludork-{role}" + (".exe" if os.name == "nt" else "")


def resolve_tool(directory: Path, role: str) -> Path:
    tool = directory.expanduser().resolve() / executable_name(role)
    if not tool.is_file() or not os.access(tool, os.X_OK):
        raise RuntimeError(f"Toolchain executable was not found: {tool}")
    return tool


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
    for role in TOOL_ROLES:
        resolve_tool(root, role)
    return root
