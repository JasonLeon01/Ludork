"""Extract RPG Maker XP/VX and HTML5 tower maps and project data as UTF-8 JSON."""

import argparse
import json
import os
import re
import sys
from collections import Counter, defaultdict
from concurrent.futures import ProcessPoolExecutor, ThreadPoolExecutor
from contextlib import contextmanager
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from tempfile import NamedTemporaryFile
from threading import Lock

from mapml import rgss, rgss_items, rgss_terrain
from mapml.workers import available_workers
from mapml.screening import screen_project
from mapml.events import EventAnalyzer
from mapml.floors import classify, extract_floor
from mapml.h5 import H5Project, floor_data, packed_assets, packed_objects, read_floor, read_source
from mapml.h5_layout import project_marker

ENGINES = {".rxproj": ".rxdata", ".rvproj": ".rvdata"}
DATA_ERRORS = (
    OSError,
    ValueError,
    TypeError,
    KeyError,
    IndexError,
    AttributeError,
    OverflowError,
    RecursionError,
)


def discover(root, output):
    def failed(error):
        raise error

    for directory, children, files in os.walk(root, onerror=failed):
        folder = Path(directory)
        children[:] = sorted(c for c in children if (folder / c).resolve() != output)
        markers = [folder / f for f in sorted(files) if Path(f).suffix.lower() in ENGINES]
        if len({p.suffix.lower() for p in markers}) > 1:
            markers = [
                m
                for m in markers
                if (folder / "Data" / ("MapInfos" + ENGINES[m.suffix.lower()])).is_file()
            ]
        if not markers:
            data = next((folder / c for c in children if c.casefold() == "data"), None)
            if data:
                index = {p.name.casefold(): p for p in data.iterdir() if p.is_file()}
                markers = [
                    index["mapinfos" + suffix]
                    for suffix in ENGINES.values()
                    if "mapinfos" + suffix in index
                    and "system" + suffix in index
                    and any(
                        re.fullmatch(r"map[0-9]+", f.stem.casefold()) and f.suffix.lower() == suffix
                        for f in index.values()
                    )
                ]
        if markers:
            children.clear()
            if len({p.suffix.lower() for p in markers}) > 1:
                raise ValueError(f"Found both XP and VX project markers in {folder}")
            yield folder, markers[0]
        elif "project" in children:
            marker = project_marker(folder)
            if marker:
                children.clear()
                yield folder, marker


@contextmanager
def output_file(path, binary=False):
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = None
    try:
        with NamedTemporaryFile(
            "wb" if binary else "w", encoding=None if binary else "utf-8", dir=path.parent, delete=False
        ) as f:
            tmp = Path(f.name)
            yield f
        tmp.replace(path)
    finally:
        if tmp is not None:
            tmp.unlink(missing_ok=True)


def write_json(path, value):
    with output_file(path) as f:
        f.write(json.dumps(value, ensure_ascii=False, allow_nan=False, separators=(",", ":")))
        f.write("\n")


def preview_renderer(marker):
    if marker.suffix == ".js":
        from mapml.h5_preview import H5Preview

        return H5Preview(marker)
    from mapml.rgss_preview import RGSSPreview

    return RGSSPreview(marker)


def write_floor(targets, doc, renderer, render_lock):
    for target in targets:
        write_json(target, doc)
    if renderer is None:
        return []
    try:
        with render_lock:
            image = renderer.render(doc)
        with image, BytesIO() as buffer:
            image.save(buffer, format="PNG")
            png = buffer.getvalue()
    except DATA_ERRORS as exc:
        return [f"{target.with_suffix('.png')}: {exc}" for target in targets]
    errors = []
    for target in targets:
        path = target.with_suffix(".png")
        try:
            with output_file(path, binary=True) as f:
                f.write(png)
        except DATA_ERRORS as exc:
            errors.append(f"{path}: {exc}")
    return errors


def read_enemies(rows, xp):
    enemies = {}
    for index, enemy in enumerate(rows):
        if enemy is None:
            continue
        key = enemy.get("id", index)
        defense = "pdef" if xp or "def" not in enemy else "def"
        enemies[key] = {
            "id": key,
            "name": enemy.get("name", ""),
            "atk": enemy["atk"],
            "pdef": enemy[defense],
            "maxhp": enemy["maxhp"],
        }
    return enemies


def load_batch(pool, files, reader=None):
    """Read independent assets concurrently, report errors in file order."""
    tasks = {
        key: pool.submit(reader or (rgss.load_scripts if key == "scripts" else rgss.load), path)
        for key, path in files.items()
    }
    for key in files:
        yield key, tasks.pop(key)


def template_map_ids(map_infos):
    children = defaultdict(list)
    pending = []
    for ident, info in map_infos.items():
        if not info:
            continue
        children[info.get("parent_id", 0)].append(ident)
        if re.search(r"魔\s*塔\s*[样樣]\s*板", info.get("name") or ""):
            pending.append(ident)

    excluded = set()
    while pending:
        ident = pending.pop()
        if ident not in excluded:
            excluded.add(ident)
            pending.extend(children[ident])
    return excluded


def read_rgss(marker, pool):
    suffix = ENGINES.get(marker.suffix.lower(), marker.suffix.lower())
    xp = suffix == ".rxdata"
    data = (
        marker.parent
        if marker.suffix.lower() in ENGINES.values()
        else next(
            (d for d in marker.parent.iterdir() if d.name.casefold() == "data" and d.is_dir()), None
        )
    )
    if data is None:
        raise ValueError("Missing Data directory")
    files = {f.stem.casefold(): f for f in sorted(data.iterdir()) if f.suffix.lower() == suffix}
    keys = ("enemies", "commonevents", "scripts", "items", "troops", "mapinfos")
    assets = {}
    errors = 0
    for key, task in load_batch(pool, {k: files[k] for k in keys if k in files}):
        try:
            assets[key] = task.result()
        except DATA_ERRORS as exc:
            print(f"{files[key]}: {exc}", file=sys.stderr)
            errors += 1
    tables = {}
    try:
        tables = rgss_terrain.load_terrain(files, xp)
    except DATA_ERRORS as exc:
        print(f"{data}: {exc}", file=sys.stderr)
        errors += 1
    rows = assets.get("enemies", [])
    if not isinstance(rows, list) or any(r is not None and not isinstance(r, dict) for r in rows):
        print(f"{data}: invalid enemy records", file=sys.stderr)
        rows = []
        errors += 1
    enemies = read_enemies(rows, xp)
    common = assets.get("commonevents", [])
    scripts = assets.get("scripts", [])
    analyzer = EventAnalyzer(
        common, scripts, enemies, assets.get("items", []), troops=assets.get("troops", []), xp=xp
    )
    map_infos = assets.get("mapinfos", {})
    templates = template_map_ids(map_infos)
    damaged_assets = errors > 0
    floors = {}
    maps = {}
    skipped = 0
    for key, path in files.items():
        if re.fullmatch(r"map[0-9]+", key):
            if int(key[3:]) in templates:
                skipped += 1
            else:
                maps[key] = path
    for key, task in load_batch(pool, maps):
        path = maps[key]
        ident = int(key[3:])
        try:
            if ident in floors:
                raise ValueError(f"Duplicate map ID {ident}")
            raw = task.result()
            name = (map_infos.get(ident) or {}).get("name", "")
            floor = extract_floor(path, raw, ident, name, xp, analyzer, tables)
            if floor.board:
                doc = floor.document
                rgss_items.annotate(doc["events"], assets.get("items", []), xp)
                if not tables or (xp and doc["tileset_id"] not in tables):
                    floor.excluded = "unknown"
                    doc["reason"] = "missing_passages"
            if floor.board and damaged_assets:
                floor.excluded = "unknown"
                floor.document["reason"] = "damaged_project_data"
            floors[ident] = floor
        except DATA_ERRORS as exc:
            print(f"{path}: {exc}", file=sys.stderr)
            errors += 1
    return floors, enemies, common, scripts, errors, skipped


def read_h5(marker, pool):
    directory = marker.parent
    if marker.name == "project.min.js":
        assets = packed_assets(marker)
        project = H5Project({k: assets[k] for k in H5Project.ASSETS if k in assets})
        skipped = 0
        floors = packed_objects(directory / "floors.min.js", r"main\.floors\.([a-zA-Z0-9_]+)\s*=")
        for name, source in floors:
            raw = floor_data(name, source)
            if raw is None:
                skipped += 1
            else:
                project.register(directory / "floors" / (name + ".js"), raw)
        return extract_h5(project, 0, skipped)

    assets = {key: directory / f"{key}.js" for key in H5Project.ASSETS}
    files = {key: path for key, path in assets.items() if path.is_file()}
    project = H5Project({key: task.result() for key, task in load_batch(pool, files, read_source)})
    files = {
        p.stem: p
        for p in sorted((directory / "floors").glob("*.js"), key=lambda p: p.stem)
        if p.is_file() and not p.name.startswith("._") and not p.name.endswith(".min.js")
    }
    errors = 0
    skipped = 0
    for key, task in load_batch(pool, files, read_floor):
        try:
            raw = task.result()
            if raw is None:
                skipped += 1
                continue
            project.register(files[key], raw)
        except DATA_ERRORS as exc:
            print(f"{files[key]}: {exc}", file=sys.stderr)
            errors += 1
    return extract_h5(project, errors, skipped)


def extract_h5(project, errors, skipped):
    floors = {}
    for ident, (path, raw) in project.floors.items():
        try:
            floors[ident] = project.extract(path, raw)
        except DATA_ERRORS as exc:
            print(f"{path}: {exc}", file=sys.stderr)
            errors += 1
    return floors, project.enemies, project.common, project.scripts, errors, skipped


def run_project(marker, project, output, source, pool, *, previews=True):
    floors, enemies, common, scripts, errors, skipped = (
        read_h5(marker, pool) if marker.suffix == ".js" else read_rgss(marker, pool)
    )
    if not floors and not skipped:
        raise ValueError("No readable maps found")
    classify(floors)
    report = screen_project(floors)
    report.update(project=source, skipped_templates=skipped, read_errors=errors)
    shared = set()
    counts = Counter()
    renderer = None
    if previews and floors:
        try:
            renderer = preview_renderer(marker)
        except ImportError as exc:
            print(
                f"{source}: Map previews require Pillow. Install the dependencies in "
                f"requirements.txt ({exc})",
                file=sys.stderr,
            )
            errors += 1
        except DATA_ERRORS as exc:
            print(f"{source}: Failed to initialize map previews ({exc})", file=sys.stderr)
            errors += 1
    render_lock = Lock()
    tasks = []
    for floor in floors.values():
        doc = floor.document
        doc["project"] = source
        size = str(floor.board.size) if floor.board else "unsized"
        targets = []
        for category in doc["categories"]:
            base = (
                output / "excluded"
                if report["excluded"] and category in ("regular", "bigmap")
                else output
            )
            directory = base / category / size / project
            if category in ("regular", "bigmap") and directory not in shared:
                write_json(directory / "Enemies.json", enemies)
                write_json(directory / "CommonEvents.json", common)
                write_json(directory / "Scripts.json", scripts)
                shared.add(directory)
            targets.append(directory / floor.path.with_suffix(".json").name)
            counts[category] += 1
        tasks.append((targets, doc))
    pending = [pool.submit(write_floor, targets, doc, renderer, render_lock) for targets, doc in tasks]
    for task in pending:
        try:
            messages = task.result()
        except DATA_ERRORS as exc:
            messages = [str(exc)]
        for message in messages:
            print(message, file=sys.stderr)
            errors += 1
    report["write_errors"] = errors - report["read_errors"]
    write_json(output / "reports" / f"{project}.json", report)
    summary = [
        f"{source}: maps={len(floors)}",
        f"dirty candidates={report['dirty']}/{report['candidates']}",
    ]
    if report["excluded"]:
        summary.append("entire project excluded")
    summary.extend(f"{k}={v}" for k, v in sorted(counts.items()))
    if skipped:
        summary.append(f"templates skipped={skipped}")
    return errors, ", ".join(summary)


def _worker_extract(job):
    marker, project, output, source, previews = job
    if sys.platform == "win32":
        sys.stdout.reconfigure(encoding="utf-8")
        sys.stderr.reconfigure(encoding="utf-8")
    try:
        with ThreadPoolExecutor(max_workers=2) as pool:
            err, line = run_project(marker, project, output, source, pool, previews=previews)
            return err, line, False
    except DATA_ERRORS as exc:
        return 1, f"{marker}: {exc}", True


def main():
    parser = argparse.ArgumentParser(
        description=(
            "Recursively extract RPG Maker XP/VX and unpacked H5 Magic Tower projects "
            "to JSON. Skip archives."
        ),
        epilog=(
            "Pillow generates a matching PNG preview beside each map JSON in every category. "
            "Existing files are overwritten, but files in previous categories remain. "
            "Use a fresh output directory after changing the filters."
        ),
    )
    parser.add_argument("input", type=Path, help="Project or collection directory")
    parser.add_argument("output", type=Path, help="JSON output directory")
    parser.add_argument("--no-previews", action="store_true", help="Write training data without rendering PNG files")
    parser.add_argument("--prefix", default="", help="Prefix work names to separate sources, e.g. H5- or RM-")
    args = parser.parse_args()
    if args.prefix and not re.fullmatch(r"[A-Za-z0-9_-]+", args.prefix):
        parser.error("Use only letters, digits, underscores and hyphens for the prefix")
    root, output = args.input.resolve(), args.output.resolve()
    if not root.is_dir():
        parser.error(f"Input directory does not exist: {root}")
    if output == root or (output.exists() and not output.is_dir()):
        parser.error("Choose an output directory different from the input directory")
    try:
        markers = list(discover(root, output))
    except (OSError, ValueError) as exc:
        parser.error(str(exc))
    if not markers:
        parser.error("No RPG Maker XP/VX or H5 Magic Tower projects found")
    names = Counter(folder.name.casefold() for folder, _ in markers)
    jobs = []
    for folder, marker in markers:
        source = marker.relative_to(root).as_posix()
        project = args.prefix + folder.name
        if names[folder.name.casefold()] > 1:
            project += "-" + sha256(source.encode("utf-8")).hexdigest()[:10]
        jobs.append((marker, project, output, source, not args.no_previews))

    errors = 0
    workers = min(available_workers(), len(jobs))
    if workers > 1:
        with ProcessPoolExecutor(max_workers=workers) as pool:
            for err, line, is_fatal in pool.map(_worker_extract, jobs):
                print(line, file=sys.stderr if is_fatal else sys.stdout, flush=True)
                errors += err
    else:
        with ThreadPoolExecutor(max_workers=available_workers()) as pool:
            for marker, project, out_dir, source, previews in jobs:
                try:
                    err, line = run_project(marker, project, out_dir, source, pool, previews=previews)
                    print(line, flush=True)
                    errors += err
                except DATA_ERRORS as exc:
                    print(f"{marker}: {exc}", file=sys.stderr)
                    errors += 1
    return int(errors > 0)


if __name__ == "__main__":
    if sys.platform == "win32":
        sys.stdout.reconfigure(encoding="utf-8")
        sys.stderr.reconfigure(encoding="utf-8")
    sys.exit(main())
