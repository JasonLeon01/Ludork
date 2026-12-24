"""Identify the source or packed data layout of an unpacked H5 project."""


def project_marker(folder):
    root = folder / "project"
    if (root / "floors").is_dir() and all(
        (root / name).is_file() for name in ("data.js", "maps.js", "enemys.js")
    ):
        return root / "data.js"
    if (root / "project.min.js").is_file() and (root / "floors.min.js").is_file():
        return root / "project.min.js"
    return None
