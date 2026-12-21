from __future__ import annotations

import argparse
import gzip
import os
import pathlib
import stat
import sys
import tarfile

from .configure_project_template import require_empty_template
from .packaging_constants import (
    CPP_TEMPLATE_NAMES, RUNTIME_SETTINGS_FILES, SERVER_COMMON_LINK, SERVER_COMMON_TARGET, TEMPLATE_NAMES,
)
from .project_entry import ENTRY_SCRIPT, read_entry_template
from .resource_constants import GENERATED_MATERIAL_DIRECTORY
from .template_contents import validate_template_server


ARCHIVE_TIMESTAMP = 315532800


def _entries(root: pathlib.Path, platform: str) -> list[pathlib.Path]:
    entries = sorted(root.rglob("*"), key=lambda path: path.relative_to(root).as_posix().encode("utf-8"))
    for path in entries:
        if path.is_junction():
            raise ValueError(f"Template contains a directory junction: {path}")
        mode = path.lstat().st_mode
        if stat.S_ISLNK(mode):
            if path == root / SERVER_COMMON_LINK and root.name in CPP_TEMPLATE_NAMES:
                continue
            target = pathlib.PurePosixPath(os.readlink(path))
            if platform != "macos" or target.is_absolute() or "\\" in str(target):
                raise ValueError(f"Unsupported template link: {path}")
            if not path.resolve(strict=True).is_relative_to(root) or not path.is_file():
                raise ValueError(f"Template link must target a file inside the template: {path}")
        elif not stat.S_ISDIR(mode) and not stat.S_ISREG(mode):
            raise ValueError(f"Unsupported template entry: {path}")
        if path.relative_to(root).as_posix() in ("BuildInfo.json", "Data/BuildInfo.json"):
            raise ValueError(f"Generated build information must not be in a template: {path}")
        if path.relative_to(root).as_posix() in RUNTIME_SETTINGS_FILES:
            raise ValueError(f"Package runtime settings must not be in a template: {path}")
        if path.relative_to(root).is_relative_to(GENERATED_MATERIAL_DIRECTORY):
            raise ValueError(f"Generated materials must not be in a template: {path}")
    return entries


def archive_template(root: pathlib.Path, destination: pathlib.Path, platform: str) -> None:
    if root.is_symlink() or not root.is_dir() or not (root / "Main.proj").is_file():
        raise ValueError(f"Project template was not found: {root}")
    root = root.resolve()
    require_empty_template(root / "Main.proj")
    validate_template_server(root)
    if (root / ENTRY_SCRIPT).exists() or (root / "Scripts/Entry.luac").exists():
        raise ValueError(f"Project template must not contain an initialised entry: {root}")
    read_entry_template(root)
    if destination.resolve().is_relative_to(root):
        raise ValueError("Template archives must be outside their input template.")
    entries = _entries(root, platform)
    write_archive(root, destination, entries)
    print(destination, flush=True)


def write_archive(root: pathlib.Path, destination: pathlib.Path, entries: list[pathlib.Path]) -> None:
    destination.parent.mkdir(parents=True, exist_ok=True)
    with destination.open("wb") as output, gzip.GzipFile(
        filename="", mode="wb", fileobj=output, mtime=ARCHIVE_TIMESTAMP,
    ) as compressed, tarfile.open(fileobj=compressed, mode="w", format=tarfile.PAX_FORMAT, dereference=False) as package:
        for path in entries:
            entry = package.gettarinfo(str(path), arcname=path.relative_to(root).as_posix())
            entry.uid = entry.gid = 0
            entry.uname = entry.gname = ""
            entry.mtime = ARCHIVE_TIMESTAMP
            entry.pax_headers = {}
            if entry.issym() and entry.name == SERVER_COMMON_LINK:
                entry.linkname = SERVER_COMMON_TARGET
                entry.pax_headers["LIBARCHIVE.symlinktype"] = "dir"
            executable = path.name == "build_linux.sh" or path.stat().st_mode & 0o111
            entry.mode = 0o777 if entry.issym() else 0o755 if entry.isdir() or executable else 0o644
            if entry.isfile() or entry.islnk():
                entry.type = tarfile.REGTYPE
                entry.linkname = ""
                entry.size = path.stat().st_size
                with path.open("rb") as stream:
                    package.addfile(entry, stream)
            else:
                package.addfile(entry)
    with tarfile.open(destination, "r:gz") as package:
        for entry in package:
            if entry.isfile():
                with package.extractfile(entry) as stream:
                    while stream.read(1024 * 1024):
                        pass


def main(arguments: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(prog="ludork-pack template-archive")
    parser.add_argument("templates", type=pathlib.Path)
    parser.add_argument("output", type=pathlib.Path)
    parser.add_argument("--platform", choices=("windows", "macos"), required=True)
    parsed = parser.parse_args(arguments)
    try:
        for name in TEMPLATE_NAMES:
            kind = "source" if name in CPP_TEMPLATE_NAMES else "standalone"
            variant = "-ffmpeg" if name.endswith("-ffmpeg") else ""
            suffix = "" if kind == "source" else "-windows-x64" if parsed.platform == "windows" else "-macos-arm64"
            archive_template(parsed.templates / name, parsed.output / f"game-{kind}{variant}{suffix}.tar.gz", parsed.platform)
        return 0
    except (OSError, ValueError, tarfile.TarError) as exception:
        print(f"Error: {exception}", file=sys.stderr, flush=True)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
