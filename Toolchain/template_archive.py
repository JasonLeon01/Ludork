from __future__ import annotations

import argparse
import gzip
import os
import pathlib
import shutil
import stat
import sys
import tarfile
import zipfile

from .configure_project_template import require_empty_template
from .packaging_constants import CPP_TEMPLATE_NAMES, RUNTIME_SETTINGS_FILES, TEMPLATE_NAMES
from .project_entry import ENTRY_SCRIPT, read_entry_template


ARCHIVE_TIMESTAMP = 315532800


def _entries(root: pathlib.Path, platform: str) -> list[pathlib.Path]:
    entries = sorted(root.rglob("*"), key=lambda path: path.relative_to(root).as_posix().encode("utf-8"))
    for path in entries:
        if getattr(path, "is_junction", lambda: False)():
            raise ValueError(f"Template contains a directory junction: {path}")
        mode = path.lstat().st_mode
        if stat.S_ISLNK(mode):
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
        if path.relative_to(root).is_relative_to("Assets/Shaders/MaterialGenerated"):
            raise ValueError(f"Generated materials must not be in a template: {path}")
    return entries


def archive_template(root: pathlib.Path, destination: pathlib.Path, platform: str) -> None:
    if root.is_symlink() or not root.is_dir() or not (root / "Main.proj").is_file():
        raise ValueError(f"Project template was not found: {root}")
    root = root.resolve()
    require_empty_template(root / "Main.proj")
    if os.path.lexists(root / "Server"):
        raise ValueError(f"Game templates must exclude Server: {root}")
    if (root / ENTRY_SCRIPT).exists() or (root / "Scripts/Entry.luac").exists():
        raise ValueError(f"Project template must not contain an initialised entry: {root}")
    read_entry_template(root)
    if destination.resolve().is_relative_to(root):
        raise ValueError("Template archives must be outside their input template.")
    entries = _entries(root, platform)
    write_archive(root, destination, entries, platform)
    print(destination, flush=True)


def write_archive(root: pathlib.Path, destination: pathlib.Path, entries: list[pathlib.Path], platform: str) -> None:
    destination.parent.mkdir(parents=True, exist_ok=True)
    if platform == "windows":
        with zipfile.ZipFile(destination, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as package:
            for path in entries:
                directory = path.is_dir()
                name = path.relative_to(root).as_posix() + ("/" if directory else "")
                entry = zipfile.ZipInfo(name, date_time=(1980, 1, 1, 0, 0, 0))
                entry.create_system = 3
                mode = 0o755 if directory or path.name == "build_linux.sh" else 0o644
                entry.external_attr = ((stat.S_IFDIR if directory else stat.S_IFREG) | mode) << 16
                entry.compress_type = zipfile.ZIP_DEFLATED
                entry._compresslevel = 6
                if directory:
                    entry.external_attr |= 0x10
                    package.writestr(entry, b"")
                else:
                    entry.file_size = path.stat().st_size
                    with path.open("rb") as source, package.open(entry, "w") as target:
                        shutil.copyfileobj(source, target)
        with zipfile.ZipFile(destination) as package:
            if package.testzip() is not None:
                raise ValueError(f"Template ZIP failed validation: {destination}")
    else:
        with destination.open("wb") as output, gzip.GzipFile(
            filename="", mode="wb", fileobj=output, mtime=ARCHIVE_TIMESTAMP,
        ) as compressed, tarfile.open(fileobj=compressed, mode="w", format=tarfile.PAX_FORMAT, dereference=False) as package:
            for path in entries:
                entry = package.gettarinfo(str(path), arcname=path.relative_to(root).as_posix())
                entry.uid = entry.gid = 0
                entry.uname = entry.gname = ""
                entry.mtime = ARCHIVE_TIMESTAMP
                entry.pax_headers = {}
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
            suffix = ".zip" if parsed.platform == "windows" else ".tar.gz"
            archive_template(
                parsed.templates / name,
                parsed.output / f"game-{kind}{variant}{suffix}",
                parsed.platform,
            )
        return 0
    except (OSError, ValueError, tarfile.TarError, zipfile.BadZipFile) as exception:
        print(f"Error: {exception}", file=sys.stderr, flush=True)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
