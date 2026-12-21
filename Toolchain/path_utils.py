from pathlib import Path


def is_link(path: Path) -> bool:
    return path.is_symlink() or path.is_junction()
