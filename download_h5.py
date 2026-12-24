"""Download public H5 tower ZIPs from the plaza in popularity order."""

import argparse
import json
import re
import sys
import time
from collections import Counter
from concurrent.futures import FIRST_COMPLETED, ThreadPoolExecutor, wait
from http.client import HTTPException
from pathlib import Path
from tempfile import NamedTemporaryFile
from urllib.error import HTTPError
from urllib.parse import urlencode
from urllib.request import Request, urlopen
from zipfile import BadZipFile, ZipFile
from zlib import error as ZlibError

from mapml.h5_layout import project_marker
from mapml.workers import available_workers

MAX_WORKS = 2000
MIN_FLOORS = 10
COLORS = {1: "orange", 2: "blue", 3: "green", 4: "red"}
SECTIONS = (0, 1)  # Original towers and small towers
BASE = "https://h5mota.com"
WORKERS = 4


def fetch(url, read):
    for attempt in range(3):
        try:
            request = Request(url, headers={"User-Agent": "MapML/1.0", "Referer": BASE + "/play/"})
            with urlopen(request, timeout=120) as response:
                return read(response)
        except HTTPError as exc:
            exc.close()
            if exc.code not in (408, 429, 500, 502, 503, 504) or attempt == 2:
                raise
            delay = exc.headers.get("Retry-After", "")
            time.sleep(int(delay) if delay.isdecimal() else 2 ** (attempt + 1))
        except (HTTPException, OSError):
            if attempt == 2:
                raise
            time.sleep(2 ** (attempt + 1))


def check_archive(path):
    with ZipFile(path) as archive:
        if not archive.namelist() or archive.testzip() is not None:
            raise BadZipFile("Empty ZIP archive or failed CRC check")


def inventory(directory):
    projects = set()
    archives = {}
    occupied = set()
    for path in directory.iterdir():
        if path.is_dir():
            ident = path.name.casefold()
            occupied.add(ident)
            if project_marker(path):
                projects.add(ident)
        elif path.suffix.casefold() == ".zip":
            ident = path.stem.casefold()
            occupied.add(ident)
            archives.setdefault(ident, []).append(path)

    def validate(ident):
        for path in archives[ident]:
            try:
                check_archive(path)
                return ident
            except (OSError, BadZipFile, RuntimeError, ZlibError, ValueError, EOFError) as exc:
                print(f"Invalid archive retained: {path} ({exc})", file=sys.stderr)
        return None

    pending = sorted(archives.keys() - projects)
    if pending:
        with ThreadPoolExecutor(max_workers=min(len(pending), available_workers())) as pool:
            projects.update(filter(None, pool.map(validate, pending)))
    for name in sorted(occupied - projects):
        print(f"Unrecognised entry retained: {name}", file=sys.stderr)
    return projects, occupied


def candidates(directory, occupied):
    seen = set()
    page = 1
    listed = 0
    eligible = Counter()
    while True:
        query = urlencode(
            {
                "page": page,
                "sortmode": "hot",
                "scope": "section",
                "colors": json.dumps(list(COLORS), separators=(",", ":")),
                "sections": json.dumps(SECTIONS, separators=(",", ":")),
            }
        )
        result = fetch(f"{BASE}/backend/towers/list.php?{query}", json.load)
        if result.get("code") != 0:
            raise ValueError(f"Could not fetch the tower list (response code {result.get('code')})")
        towers = result["towers"]
        previous = len(seen)
        for tower in towers:
            name = tower.get("name")
            if not isinstance(name, str) or not re.fullmatch(r"[A-Za-z0-9_-]+", name):
                continue
            if name.casefold() in seen or (directory / name).is_reserved():
                continue
            seen.add(name.casefold())
            floors, color, section = tower.get("floors"), tower.get("color"), tower.get("section")
            if (
                type(floors) is not int
                or floors < MIN_FLOORS
                or type(color) is not int
                or color not in COLORS
                or type(section) is not int
                or section not in SECTIONS
                or tower.get("mod_of")
            ):
                continue
            eligible[COLORS[color]] += 1
            if name.casefold() in occupied:
                continue
            yield name, floors, color
        listed += len(towers)
        if listed >= result["total"]:
            break
        if len(seen) == previous:
            raise ValueError(f"Tower list did not advance on page {page}")
        page += 1
    print(f"Listed: {listed}, eligible: {sum(eligible.values())}, by colour: {dict(eligible)}", flush=True)


def download(directory, name):
    target = directory / f"{name}.zip"
    tmp = None
    try:
        with NamedTemporaryFile(dir=directory, suffix=".part", delete=False) as out:
            tmp = Path(out.name)

            def save(response):
                out.seek(0)
                out.truncate()
                while chunk := response.read(1024 * 1024):
                    out.write(chunk)
                length = response.headers.get("Content-Length")
                if length and out.tell() != int(length):
                    raise ConnectionError("Incomplete download")

            fetch(f"{BASE}/games/{name}/{name}.zip", save)
        check_archive(tmp)
        if target.exists() or (directory / name).exists():
            raise FileExistsError(target)
        tmp.rename(target)
    finally:
        if tmp is not None:
            tmp.unlink(missing_ok=True)


def run(directory):
    directory.mkdir(parents=True, exist_ok=True)
    projects, occupied = inventory(directory)
    existing = completed = len(projects)
    print(f"Existing works: {existing}/{MAX_WORKS}", flush=True)
    choices = candidates(directory, occupied)
    pending = {}
    with ThreadPoolExecutor(max_workers=WORKERS) as pool:
        while completed < MAX_WORKS:
            # Reserve one slot for every in-flight request, including retries.
            while len(pending) < min(WORKERS, MAX_WORKS - completed):
                entry = next(choices, None)
                if entry is None:
                    break
                pending[pool.submit(download, directory, entry[0])] = entry
            if not pending:
                break
            done, _ = wait(pending, return_when=FIRST_COMPLETED)
            for task in done:
                name, floors, color = pending.pop(task)
                try:
                    task.result()
                except (
                    OSError,
                    HTTPException,
                    BadZipFile,
                    RuntimeError,
                    ZlibError,
                    ValueError,
                    EOFError,
                ) as exc:
                    print(f"Skipping {name}: {exc}", file=sys.stderr, flush=True)
                    continue
                completed += 1
                print(
                    f"[{completed}/{MAX_WORKS}] {name}.zip  {floors} floors  {COLORS[color]}",
                    flush=True,
                )
    print(
        f"Downloaded ZIP archives: {completed - existing}; "
        f"total works: {completed}/{MAX_WORKS} (directory: {directory})"
    )


def main():
    parser = argparse.ArgumentParser(
        description=(
            f"Top up the library to {MAX_WORKS} orange, red, green or blue towers with at least "
            f"{MIN_FLOORS} floors each. Skip mods and towers with an existing ZIP archive "
            "or project directory of the same name."
        )
    )
    parser.add_argument("directory", type=Path, help="Download directory")
    args = parser.parse_args()
    try:
        run(args.directory.expanduser().resolve())
    except (OSError, HTTPException, ValueError, KeyError) as exc:
        parser.exit(1, f"Download failed: {exc}\n")


if __name__ == "__main__":
    if sys.platform == "win32":
        sys.stdout.reconfigure(encoding="utf-8")
        sys.stderr.reconfigure(encoding="utf-8")
    main()
