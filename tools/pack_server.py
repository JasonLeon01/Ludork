from __future__ import annotations

import argparse
import gzip
import json
from pathlib import Path, PurePosixPath
import subprocess
import sys
import tarfile
import tempfile


ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

from Toolchain.server_template import DIRECTORIES, FILES, validate_source


ARCHIVE_TIMESTAMP = 315532800
PREFIX = PurePosixPath("LudorkServer")
ENTRIES = {(PREFIX / name).as_posix(): name in DIRECTORIES for name in FILES | DIRECTORIES}


def entry_mode(name: str) -> int:
    return 0o755 if ENTRIES[name] or name.endswith(".sh") else 0o644


def verify(archive: Path) -> None:
    remaining = set(ENTRIES)
    size = 0
    with tarfile.open(archive, "r:gz") as package:
        for entry in package:
            if (entry.name not in remaining or not (entry.isdir() if ENTRIES[entry.name] else entry.isfile())
                    or entry.mode != entry_mode(entry.name) or entry.size < 0 or (entry.size == 0) != entry.isdir()):
                raise ValueError(f"Unexpected Server template entry: {entry.name}")
            remaining.remove(entry.name)
            size += entry.size
            if size > 128 * 1024 * 1024:
                raise ValueError("Server template exceeds its packaging limit.")
            if entry.isfile():
                with package.extractfile(entry) as content:
                    while content.read(1024 * 1024):
                        pass
        if remaining:
            raise ValueError(f"Missing Server template entries: {sorted(remaining)}")
        with package.extractfile("LudorkServer/package.json") as stream:
            manifest = json.load(stream)
        with package.extractfile("LudorkServer/package-lock.json") as stream:
            lock = json.load(stream)
        if manifest.get("scripts", {}).get("build") != "node tools/build.mjs":
            raise ValueError("The Server template must provide its source build command.")
        for field in ("dependencies", "devDependencies"):
            if not manifest.get(field) or manifest[field] != lock.get("packages", {}).get("", {}).get(field):
                raise ValueError(f"The Server template lock does not match {field}.")


def build(source: Path | None, output: Path, revision: str | None) -> None:
    source = source or ROOT / "Server"
    validate_source(source)
    if revision is not None:
        head = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=source, text=True).strip()
        status = subprocess.check_output(["git", "status", "--porcelain", "--", "."], cwd=source)
        if head != revision or status:
            raise ValueError("Server sources must be clean and match the workflow revision.")
        tracked = set(subprocess.check_output(["git", "ls-files", "-z", "--", "."], cwd=source)
                      .decode("utf-8").rstrip("\0").split("\0"))
        if tracked != FILES:
            raise ValueError(f"Update the Server template manifest for: {sorted(tracked ^ FILES)}")
    if output.resolve().is_relative_to(source.resolve()):
        raise ValueError("The archive must be outside the Server source directory.")
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as temporary:
        archive = Path(temporary) / "server.tar.gz"
        with archive.open("wb") as output_stream, gzip.GzipFile(
            filename="", mode="wb", fileobj=output_stream, mtime=ARCHIVE_TIMESTAMP,
        ) as compressed, tarfile.open(fileobj=compressed, mode="w", format=tarfile.PAX_FORMAT) as package:
            for name in sorted(ENTRIES):
                entry = tarfile.TarInfo(name)
                entry.mtime = ARCHIVE_TIMESTAMP
                entry.mode = entry_mode(name)
                if ENTRIES[name]:
                    entry.type = tarfile.DIRTYPE
                    package.addfile(entry)
                else:
                    path = source / PurePosixPath(name).relative_to(PREFIX)
                    entry.size = path.stat().st_size
                    with path.open("rb") as stream:
                        package.addfile(entry, stream)
        verify(archive)
        archive.replace(output)
    print(output)


def main() -> None:
    parser = argparse.ArgumentParser(description="Build and validate Ludork Server source templates.")
    commands = parser.add_subparsers(dest="command", required=True)
    build_parser = commands.add_parser("build")
    build_parser.add_argument("--source", type=Path)
    build_parser.add_argument("--output", type=Path, required=True)
    build_parser.add_argument("--revision")
    verify_parser = commands.add_parser("verify")
    verify_parser.add_argument("archive", type=Path)
    arguments = parser.parse_args()
    if arguments.command == "build":
        build(arguments.source, arguments.output, arguments.revision)
    else:
        verify(arguments.archive)
        print(f"Verified Server source template: {arguments.archive}")


if __name__ == "__main__":
    main()
