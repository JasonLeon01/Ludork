"""Extract RPG Maker XP/VX and HTML5 tower maps and project data as UTF-8 JSON."""

import argparse
import json
import os
import re
import sys
from collections import Counter, defaultdict
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from tempfile import NamedTemporaryFile
from threading import Lock

from mapml import rgss
from mapml.events import EventAnalyzer
from mapml.floors import classify, extract_floor
from mapml.h5 import H5Project, read_floor, read_source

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
        if markers:
            children.clear()
            if len({p.suffix.lower() for p in markers}) > 1:
                raise ValueError(f"同一工程同时存在 XP 和 VX 标记: {folder}")
            yield folder, markers[0]
        elif "project" in children:
            project = folder / "project"
            if (project / "floors").is_dir() and all(
                (project / file).is_file() for file in ("data.js", "maps.js", "enemys.js")
            ):
                children.clear()
                yield folder, project / "data.js"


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
    # Only composition uses the project's mutable sprite caches. Each encoder
    # owns its canvas and shares the encoded result across categories.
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


def available_workers():
    cpus = getattr(os, "process_cpu_count", os.cpu_count)() or 1
    if sys.platform == "win32":
        import ctypes

        mask, system = ctypes.c_size_t(), ctypes.c_size_t()
        if (
            ctypes.windll.kernel32.GetProcessAffinityMask(
                ctypes.c_void_p(-1), ctypes.byref(mask), ctypes.byref(system)
            )
            and mask.value
            and mask.value != system.value
        ):
            return min(cpus, mask.value.bit_count())
    elif hasattr(os, "sched_getaffinity"):
        return min(cpus, len(os.sched_getaffinity(0)) or 1)
    return cpus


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
    suffix = ENGINES[marker.suffix.lower()]
    xp = suffix == ".rxdata"
    data = next((d for d in marker.parent.iterdir() if d.name.casefold() == "data" and d.is_dir()), None)
    if data is None:
        raise ValueError("缺少 Data 目录")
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
    enemies = read_enemies(assets.get("enemies", []), xp)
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
                raise ValueError(f"重复地图编号 {ident}")
            raw = task.result()
            name = (map_infos.get(ident) or {}).get("name", "")
            floor = extract_floor(path, raw, ident, name, xp, analyzer)
            if floor.board and damaged_assets:
                floor.excluded = "unknown"
                floor.document["reason"] = "damaged_project_data"
            floors[ident] = floor
        except DATA_ERRORS as exc:
            print(f"{path}: {exc}", file=sys.stderr)
            errors += 1
    return floors, enemies, common, scripts, errors, skipped


def read_h5(directory, pool):
    assets = {key: directory / f"{key}.js" for key in H5Project.ASSETS}
    files = {key: path for key, path in assets.items() if path.is_file()}
    project = H5Project({key: task.result() for key, task in load_batch(pool, files, read_source)})
    files = {
        p.stem: p
        for p in sorted((directory / "floors").glob("*.js"))
        if p.is_file() and not p.name.endswith(".min.js")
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
    floors = {}
    for ident, (path, raw) in project.floors.items():
        try:
            floors[ident] = project.extract(path, raw)
        except DATA_ERRORS as exc:
            print(f"{path}: {exc}", file=sys.stderr)
            errors += 1
    return floors, project.enemies, project.common, project.scripts, errors, skipped


def run_project(marker, project, output, source, pool):
    floors, enemies, common, scripts, errors, skipped = (
        read_h5(marker.parent, pool) if marker.suffix == ".js" else read_rgss(marker, pool)
    )
    if not floors and not skipped:
        raise ValueError("没有可读取的地图")
    classify(floors)
    shared = set()
    counts = Counter()
    renderer = None
    if floors:
        try:
            renderer = preview_renderer(marker)
        except ImportError as exc:
            print(
                f"{source}: 预览图需要 Pillow，请安装 requirements.txt 中的依赖（{exc}）",
                file=sys.stderr,
            )
            errors += 1
        except DATA_ERRORS as exc:
            print(f"{source}: 无法初始化地图预览（{exc}）", file=sys.stderr)
            errors += 1
    render_lock = Lock()
    tasks = []
    for floor in floors.values():
        doc = floor.document
        doc["project"] = source
        size = str(floor.board.size) if floor.board else "unsized"
        targets = []
        for category in doc["categories"]:
            directory = output / category / size / project
            if category in ("regular", "bigmap") and directory not in shared:
                write_json(directory / "Enemies.json", enemies)
                write_json(directory / "CommonEvents.json", common)
                write_json(directory / "Scripts.json", scripts)
                shared.add(directory)
            targets.append(directory / floor.path.with_suffix(".json").name)
            counts[category] += 1
        tasks.append((targets, doc))
    # Finish shared files before starting independent per-map writes.
    pending = [pool.submit(write_floor, targets, doc, renderer, render_lock) for targets, doc in tasks]
    for task in pending:
        try:
            messages = task.result()
        except DATA_ERRORS as exc:
            messages = [str(exc)]
        for message in messages:
            print(message, file=sys.stderr)
            errors += 1
    summary = [f"{source} — {len(floors)} 张地图"]
    summary.extend(f"{k}={v}" for k, v in sorted(counts.items()))
    if skipped:
        summary.append(f"已排除 {skipped} 张样板地图")
    print("，".join(summary))
    return errors


def main():
    parser = argparse.ArgumentParser(
        description="递归提取 RPG Maker XP / VX 和已解压的 H5 魔塔工程为 JSON，跳过压缩包。",
        epilog="所有分类的地图 JSON 旁都会生成同名 PNG 预览图（需要 Pillow）。同名文件会更新，旧分类文件不会自动删除。调整筛选参数后建议使用新目录。",
    )
    parser.add_argument("input", type=Path, help="工程或合集目录")
    parser.add_argument("output", type=Path, help="JSON 输出目录")
    args = parser.parse_args()
    root, output = args.input.resolve(), args.output.resolve()
    if not root.is_dir():
        parser.error(f"输入目录不存在: {root}")
    if output == root or (output.exists() and not output.is_dir()):
        parser.error("输出路径必须是区别于输入根目录的目录")
    try:
        markers = list(discover(root, output))
    except (OSError, ValueError) as exc:
        parser.error(str(exc))
    if not markers:
        parser.error("没有找到 .rxproj、.rvproj 或 H5 魔塔工程")
    names = Counter(folder.name.casefold() for folder, _ in markers)
    errors = 0
    with ThreadPoolExecutor(max_workers=available_workers()) as pool:
        for folder, marker in markers:
            source = marker.relative_to(root).as_posix()
            project = folder.name
            if names[project.casefold()] > 1:
                project += "-" + sha256(source.encode("utf-8")).hexdigest()[:10]
            try:
                errors += run_project(marker, project, output, source, pool)
            except DATA_ERRORS as exc:
                print(f"{marker}: {exc}", file=sys.stderr)
                errors += 1
    return int(errors > 0)


if __name__ == "__main__":
    if sys.platform == "win32":
        sys.stdout.reconfigure(encoding="utf-8")
        sys.stderr.reconfigure(encoding="utf-8")
    sys.exit(main())
