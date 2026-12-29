from __future__ import annotations

import importlib
import sys

from ..tool_paths import EXECUTABLE_STEM, TOOL_ROLES
from .catalogue import COMMANDS


def dispatch(role: str, arguments: list[str] | None = None) -> int:
    args = sys.argv[1:] if arguments is None else arguments
    commands = COMMANDS[role]
    if not args or args[0] not in commands:
        help_requested = bool(args) and args[0] in ("-h", "--help")
        print(
            f"Usage: {EXECUTABLE_STEM} {role} <command> [arguments]\nCommands: {', '.join(sorted(commands))}",
            file=sys.stdout if help_requested else sys.stderr,
        )
        return 0 if help_requested else 2
    module = importlib.import_module("Toolchain." + commands[args[0]])
    return module.main(args[1:])


def main(arguments: list[str] | None = None) -> int:
    args = sys.argv[1:] if arguments is None else arguments
    if not args or args[0] not in COMMANDS:
        help_requested = bool(args) and args[0] in ("-h", "--help")
        print(
            f"Usage: {EXECUTABLE_STEM} <role> <command> [arguments]\nRoles: {', '.join(TOOL_ROLES)}",
            file=sys.stdout if help_requested else sys.stderr,
        )
        return 0 if help_requested else 2
    return dispatch(args[0], args[1:])
