"""Unpack project data for offline extraction without running downloaded scripts."""

import argparse
import shutil
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path, PureWindowsPath
from tempfile import TemporaryDirectory
from zipfile import BadZipFile, ZipFile
from zlib import error as ZlibError

from mapml.h5_layout import project_marker
from mapml.workers import available_workers


def unpack(path):
    target = path.with_suffix("")
    if target.exists():
        if project_marker(target):
            return False
        raise FileExistsError(f"Destination already occupied: {target}")
    with ZipFile(path) as archive, TemporaryDirectory(dir=path.parent) as scratch:
        roots = [
            name[:name.rindex("/") + 1] for name in archive.namelist()
            if ("/" + name).endswith(("/project/data.js", "/project/project.min.js"))
            and not name.startswith("__MACOSX/")
        ]
        if not roots:
            raise ValueError("Missing H5 project data")
        prefix = min(roots, key=lambda name: (name.count("/"), name))
        staging = Path(scratch) / "work"
        for entry in archive.infolist():
            if entry.is_dir() or not entry.filename.startswith(prefix):
                continue
            relative = entry.filename[len(prefix):]
            parts = relative.split("/")
            if any(
                part in ("", ".", "..") or "\\" in part or ":" in part
                or part.endswith((" ", ".")) or PureWindowsPath(part).is_reserved()
                for part in parts
            ):
                raise ValueError(f"Invalid project member: {entry.filename!r}")
            dest = staging.joinpath("project", *parts)
            dest.parent.mkdir(parents=True, exist_ok=True)
            with archive.open(entry) as src, dest.open("xb") as out:
                shutil.copyfileobj(src, out)
        if not project_marker(staging):
            raise ValueError("Unrecognised H5 project")
        staging.rename(target)
    return True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    args = parser.parse_args()
    if not args.directory.is_dir():
        parser.error("Expected a directory of H5 tower ZIPs")
    archives = sorted(p for p in args.directory.iterdir() if p.suffix.lower() == ".zip" and p.is_file())
    if not archives:
        parser.error("No ZIP archives found")
    added = errors = 0
    with ThreadPoolExecutor(min(len(archives), available_workers())) as pool:
        tasks = [(p, pool.submit(unpack, p)) for p in archives]
        for path, task in tasks:
            try:
                added += task.result()
            except (OSError, BadZipFile, RuntimeError, ZlibError, ValueError, EOFError) as exc:
                print(f"{path}: {exc}", file=sys.stderr)
                errors += 1
    print(f"Archives: {len(archives)}, new projects: {added}, errors: {errors}")
    return int(errors > 0)


if __name__ == "__main__":
    sys.exit(main())
