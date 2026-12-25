"""Build one deterministic training group from the extracted map documents."""

import json
import math
from collections import Counter, defaultdict
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np

from . import labels as L
from . import style
from .quality import full_size
from .h5 import _object
from .items import ItemTable, door

_SHARED = {"Enemies.json", "Scripts.json", "CommonEvents.json"}
_ITEM_BINS = {L.ATK: 3, L.DEF: 3, L.HP: 4}


def _read(path):
    return json.loads(path.read_bytes())


def _ranks(values, bins):
    ordered = sorted(set(values))
    if len(ordered) <= 1:
        return {}
    return {v: round(i * (bins - 1) / (len(ordered) - 1)) for i, v in enumerate(ordered)}


def _enemy_ranks(events, enemies):
    # Each unique monster contributes once. Use rank rather than raw HP to
    # keep large HP scales from dominating attack and defence.
    stats = {}
    for e in events:
        if e["kind"] != "enemy" or e.get("temporary_blocker"):
            continue
        ident = str(e.get("enemy_id"))
        row = enemies.get(ident, {})
        values = tuple(row.get(k) for k in ("atk", "pdef", "maxhp"))
        if all(type(v) in (float, int) and math.isfinite(v) for v in values) and values[2] > 0:
            stats[ident] = values
    scores = Counter()
    for i, weight in enumerate((2, 2, 1)):
        ordered = {v: r for r, v in enumerate(sorted({s[i] for s in stats.values()}))}
        for ident, values in stats.items():
            scores[ident] += weight * ordered[values[i]]
    tiers = _ranks(scores.values(), 5)
    return {ident: tiers.get(score, L.UNKNOWN) for ident, score in scores.items()}


def _exit(e, kind, ident):
    links = [t for t in e.get("transfers", ()) if t.get("map_id") not in (None, ident)]
    if e["kind"] == "transfer":
        return L.PORTAL if kind == "bigmap" and links else L.EMPTY
    if kind != "regular":
        return L.EMPTY
    directions = {t.get("direction") for t in e["transfers"] if t.get("map_id") != ident}
    if len(directions) == 1:
        return {"up": L.UP, "down": L.DOWN}.get(directions.pop(), L.UNKNOWN)
    return L.UNKNOWN


def _encode(doc, kind, size, enemies, tiles, items):
    grid = np.full((3, size, size), L.UNKNOWN, dtype=np.int16)
    events = [e for e in doc["events"] if e.get("enabled", True)]
    ranks = _enemy_ranks(events, enemies)
    ratio = doc.get("floor_data", {}).get("ratio", 1)
    labels = {"wall": L.WALL, "void": L.WALL, "ground": L.EMPTY, "unknown": L.UNKNOWN}
    grid[0] = [[labels[value] for value in row] for row in doc["terrain"]]
    amounts = []
    for e in events:
        x, y = e["x"], e["y"]
        label = L.UNKNOWN
        if e["kind"] == "enemy":
            if e.get("temporary_blocker"):
                label = L.BLOCKER
            else:
                label = L.ENEMY
                grid[1, y, x] = ranks.get(str(e.get("enemy_id")), L.UNKNOWN)
        elif doc["engine"] != "H5" and e["kind"] in ("item", "door"):
            label = e.get("rm_label", L.UNKNOWN)
            if label in _ITEM_BINS and e.get("rm_amount") is not None:
                amounts.append((y, x, label, e["rm_amount"]))
        elif e["kind"] == "item":
            label, amount = items.pickup(e.get("item_id"), ratio)
            if amount is not None:
                amounts.append((y, x, label, amount))
        elif e["kind"] == "door":
            label = door(e.get("block_id"), tiles.get(str(e.get("tile")), {}))
        elif e["kind"] in ("stairs", "transfer"):
            if doc["engine"] != "H5" and e["kind"] == "stairs" and not e["transfers"]:
                # An arrival marker just inside the board can share a staircase
                # with a transfer trigger on the outer ring. Use the trigger's direction.
                links = [
                    edge["target"]
                    for edge in doc["exits"]
                    if edge["stairs"]
                    and not (0 <= edge["x"] < size and 0 <= edge["y"] < size)
                    and abs(edge["x"] - x) + abs(edge["y"] - y) == 1
                ]
                e = {**e, "transfers": links}
            label = _exit(e, kind, doc["map_id"])
        grid[0, y, x] = label
    for edge in doc["exits"]:
        if "anchor" not in edge:
            continue
        x, y = edge["anchor"]
        event = {"kind": "stairs" if edge["stairs"] else "transfer", "transfers": [edge["target"]]}
        label = _exit(event, kind, doc["map_id"])
        if label >= L.UP and grid[0, y, x] == L.EMPTY:
            grid[0, y, x] = label
    return grid, amounts


def _project(directory, kind, size):
    enemies = _read(directory / "Enemies.json")
    scripts = _read(directory / "Scripts.json")
    data = {s["id"]: _object(s["source"]) for s in scripts if s["id"] in ("maps", "items", "data")}
    items = ItemTable(data.get("items", {}), data.get("data", {}))
    matrices = []
    strengths = defaultdict(set)
    for path in sorted(directory.glob("*.json"), key=lambda p: p.name):
        if path.name in _SHARED:
            continue
        grid, amounts = _encode(_read(path), kind, size, enemies, data.get("maps", {}), items)
        if not np.any((grid[0] >= L.YKEY) & (grid[0] <= L.REWARD)):
            raise ValueError(
                f"No encoded pickups in {path}. Re-extract the source into a fresh dataset."
            )
        for _, _, label, amount in amounts:
            strengths[label].add(amount)
        matrices.append((path, grid, amounts))
    ranks = {label: _ranks(values, _ITEM_BINS[label]) for label, values in strengths.items()}
    for _, grid, amounts in matrices:
        for y, x, label, amount in amounts:
            grid[2, y, x] = ranks[label].get(amount, L.UNKNOWN)
    return [(path, grid) for path, grid, _ in matrices]


def _coverage(grids):
    def count(mask):
        return int(np.count_nonzero(mask))

    classes, enemy, item = grids.transpose(1, 0, 2, 3)
    return {
        "maps": len(grids),
        "cells": int(classes.size),
        "known_cells": count(classes >= 0),
        "enemy_cells": count(classes == L.ENEMY),
        "ranked_enemies": count(enemy >= 0),
        "rankable_items": count(np.isin(classes, list(_ITEM_BINS))),
        "ranked_items": count(item >= 0),
        "labels": {name: count(classes == value) for name, value in vars(L).items() if name.isupper()},
    }


def reference_profile(root, work):
    if not work or Path(work).name != work or work in (".", ".."):
        raise ValueError("Specify one extracted work directory name for --style-work")
    rows = []
    seen = set()
    size_counts = Counter()
    for size in (11, 13):
        for kind in ("regular", "bigmap"):
            folder = root / kind / str(size) / work
            if not folder.is_dir():
                continue
            boards = []
            for path, grid in _project(folder, kind, size):
                if path.name not in seen and (grid[0] >= 0).mean() >= 0.95:
                    boards.append(grid[0])
                    seen.add(path.name)
            if boards:
                values = np.stack(boards)
                kept = values[full_size(values)]
                if len(kept):
                    size_counts[size] += len(kept)
                    rows.extend(style.features(kept))
    if not rows:
        raise ValueError(f"No suitable full-size layouts for style work {work!r}")
    data = np.stack(rows)
    return dict(**style.profile(data, work, size_counts=size_counts), densities=style.conditions(data))


def load_group(root: Path, kind: str, size: int, workers: int, style_work=None, *, holdout=()):
    if kind not in ("regular", "bigmap") or size not in (11, 13):
        raise ValueError(f"Unsupported training group {kind}/{size}")
    folder = root / kind / str(size)
    excluded = {name.casefold() for name in holdout}
    if style_work and style_work.casefold() in excluded:
        raise ValueError("The reference work cannot be a test work")
    projects = sorted(
        (p for p in folder.iterdir() if p.is_dir() and p.name.casefold() not in excluded),
        key=lambda p: p.name,
    )
    if not projects:
        raise ValueError(f"No project directories found in {folder}")
    nval = len(projects) // 10
    if style_work is not None:
        # A requested style is training input and must not be held out.
        projects.sort(key=lambda p: p.name.casefold() == style_work.casefold())
    records, arrays = [], []
    with ThreadPoolExecutor(max_workers=min(len(projects), workers)) as pool:
        tasks = [pool.submit(_project, p, kind, size) for p in projects]
        for index, (project, task) in enumerate(zip(projects, tasks, strict=True)):
            split = "val" if index < nval else "train"
            for path, grid in task.result():
                records.append(
                    dict(project=project.name, file=path.relative_to(root).as_posix(), split=split)
                )
                arrays.append(grid)
    if not arrays:
        raise ValueError(f"No maps found in {folder}")
    grids = np.stack(arrays)
    val_count = sum(r["split"] == "val" for r in records)
    manifest = {
        "kind": kind,
        "size": size,
        "train_projects": [p.name for p in projects[nval:]],
        "val_projects": [p.name for p in projects[:nval]],
        "coverage": {"train": _coverage(grids[val_count:]), "val": _coverage(grids[:val_count])},
        "records": records,
    }
    return grids, manifest
