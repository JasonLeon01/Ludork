from __future__ import annotations

import re


_DOC_BLOCK = re.compile(r"(?:^---[^\n]*(?:\n|$))+", re.MULTILINE)
_TAG = re.compile(
    r'''^---@(param|field)[ \t]+(\["(?:\\.|[^"\\])*"\]|\['(?:\\.|[^'\\])*'\]|\S+)[ \t]+([^\n]+)$''',
    re.MULTILINE,
)


def fits_line(text: str) -> bool:
    return len(text.encode("utf-8")) <= 120


def format_annotations(lines: list[str]) -> str:
    def align_block(block: re.Match[str]) -> str:
        widths: dict[str, int] = {}
        for tag, name, _ in _TAG.findall(block[0]):
            widths[tag] = max(widths.get(tag, 0), len(name.encode("utf-8")))

        def align_entry(entry: re.Match[str]) -> str:
            tag, name, value = entry.groups()
            padding = " " * (widths[tag] - len(name.encode("utf-8")) + 1)
            return f"---@{tag} {name}{padding}{value}"

        return _TAG.sub(align_entry, block[0])

    return _DOC_BLOCK.sub(align_block, "\n".join(lines))


def format_empty_function(header: str, parameters: list[str]) -> str:
    declaration = f"{header}({', '.join(parameters)})"
    if not parameters or fits_line(declaration):
        return declaration + " end"
    lines = [header + "("]
    line = "    " + parameters[0]
    for name in parameters[1:]:
        if not fits_line(line + ", " + name):
            lines.append(line + ",")
            line = "    " + name
        else:
            line += ", " + name
    return "\n".join([*lines, line, ") end"])
