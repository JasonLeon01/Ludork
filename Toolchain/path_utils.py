from pathlib import Path

from .resource_constants import ASSET_PATH_PREFIX


def is_link(path: Path) -> bool:
    return path.is_symlink() or path.is_junction()


def asset_path(project: Path, value: object) -> Path | None:
    if value == "":
        return None
    if not isinstance(value, str) or not value.startswith(ASSET_PATH_PREFIX):
        raise ValueError(f"Expected a /Game/Assets/ path: {value!r}")
    relative = value[len("/Game/"):]
    parts = relative.split("/")
    if value != value.strip() or any(part in {"", ".", ".."} for part in parts) or any(c in value for c in "\\:\0"):
        raise ValueError(f"Invalid asset path: {value!r}")
    path = project
    for part in parts:
        if not path.is_dir() or part not in {child.name for child in path.iterdir()}:
            raise ValueError(f"Missing asset or incorrect path casing: {value}")
        path /= part
    if not path.resolve().is_relative_to((project / "Assets").resolve()) or not path.is_file():
        raise ValueError(f"Asset must be a file inside the project's Assets directory: {value}")
    return path
