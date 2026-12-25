"""Apply layout quality decisions once per original floor, before splitting by style."""

from collections import Counter
from functools import lru_cache

from . import labels as L


@lru_cache(maxsize=2)
def _windows(size):
    return [
        frozenset((x, y) for x in range(a, a + side) for y in range(b, b + side))
        for side in (3, 4, 5)
        for a in range(size - side + 1)
        for b in range(size - side + 1)
    ]


def _neighbors(cell, n):
    x, y = cell
    for a, b in ((x - 1, y), (x + 1, y), (x, y - 1), (x, y + 1)):
        if 0 <= a < n and 0 <= b < n:
            yield a, b


def _treasures(items, walls, gates, n):
    # A room packed with rewards behind a gate is a deliberate local pattern.
    barriers = walls | gates
    pending = items.copy()
    protected = set()
    while pending:
        room = {pending.pop()}
        stack = list(room)
        boundary = set()
        while stack:
            for p in _neighbors(stack.pop(), n):
                if p in pending:
                    stack.append(p)
                    room.add(p)
                    pending.remove(p)
                elif p not in room and p in barriers:
                    boundary.add(p)
        if not boundary & gates or len(room) < 4:
            continue
        approaches = {
            p for c in room for p in _neighbors(c, n) if p not in room and p not in boundary
        }
        if len(approaches) <= 1:
            protected.update(room)
    return protected


def _empty_run(ground, n):
    longest = 0
    for i in range(n):
        across = down = 0
        for j in range(n):
            across = across + 1 if (j, i) in ground else 0
            down = down + 1 if (i, j) in ground else 0
            longest = max(longest, across, down)
    return longest


def _has_pickup(doc):
    for e in doc["events"]:
        if e["kind"] != "item" or not e.get("enabled", True):
            continue
        if doc["engine"] == "H5":
            if e.get("item_id") or e.get("rewards"):
                return True
        elif L.YKEY <= e.get("rm_label", L.UNKNOWN) <= L.REWARD:
            return True
    return False


def measure(doc):
    n = doc["size"]
    events = {(e["x"], e["y"]): e["kind"] for e in doc["events"] if e.get("enabled", True)}
    for edge in doc["exits"]:
        if "anchor" in edge:
            events[tuple(edge["anchor"])] = "exit"
    occupied = {p for p, kind in events.items() if kind in ("enemy", "item", "door")}
    enemies = {p for p in occupied if events[p] == "enemy"}
    items = {p for p in occupied if events[p] == "item"}
    gates = {p for p in occupied if events[p] == "door"}
    terrain = {
        (x, y): v
        for y, row in enumerate(doc["terrain"])
        for x, v in enumerate(row)
        if (x, y) not in events
    }
    walls = {p for p, v in terrain.items() if v == "wall"}
    ground = {p for p, v in terrain.items() if v == "ground"}
    void = {p for p, v in terrain.items() if v == "void"}
    walkable = ground | set(events)
    degree = {p: sum(q in walkable for q in _neighbors(p, n)) for p in walkable}
    corridor_enemy_adj = sum(
        1
        for x, y in enemies
        for a, b in ((x + 1, y), (x, y + 1))
        if (a, b) in enemies and (degree.get((x, y), 0) <= 2 or degree.get((a, b), 0) <= 2)
    )
    protected = _treasures(items, walls, gates, n)
    objects = occupied - protected
    broad = set()
    unused = set()
    peak = {9: 0, 16: 0, 25: 0}
    for window in _windows(n):
        area = len(window)
        if area == 9:
            if window <= ground:
                broad.update(window)
            elif window <= void:
                unused.update(window)
        # Large solid blocks can be unused backdrop even when they block movement.
        # A thin partition must retain its wall label and contributes no blank area.
        if area == 16 and window <= walls:
            unused.update(window)
        hits = len(objects & window)
        if hits > peak[area] and not window & walls:
            peak[area] = hits
    neighbors = sum(sum(p in objects for p in _neighbors(c, n)) >= 2 for c in objects)
    return dict(
        size=n,
        events=len(occupied),
        enemies=len(enemies),
        corridor_enemy_adj=corridor_enemy_adj,
        protected=len(protected),
        dense=neighbors,
        peak3=peak[9],
        peak4=peak[16],
        peak5=peak[25],
        empty_run=_empty_run(ground, n),
        empty_squares=sum(
            (x + 1, y) in ground and (x, y + 1) in ground and (x + 1, y + 1) in ground
            for x, y in ground
        ),
        open_area=len(broad),
        void_area=len(unused),
        unknown=sum(v == "unknown" for v in terrain.values()),
    )


def reasons(m):
    n = m["size"]
    count = m["events"] - m["protected"]
    tags = []
    area = n * n
    concentrated = (
        m["peak3"] == 9
        or (m["peak3"] >= 8 and (m["peak3"] >= count * 0.40 or count >= area * 0.33))
        or (m["peak4"] >= 13 and m["peak4"] >= count * 0.30)
        or m["peak5"] >= 18
    )
    clustered = (
        (count >= area * 0.25 and m["dense"] >= count * 0.55)
        or (count >= area * 0.36 and m["dense"] >= count * 0.45)
        or m["dense"] >= max(8, count * 0.80)
    )
    corr_enemies = m.get("corridor_enemy_adj", 0)
    enemies = m.get("enemies", 0)
    monster_wall = corr_enemies >= 6 or (enemies >= 8 and corr_enemies >= enemies * 0.45)
    if concentrated or clustered or monster_wall:
        tags.append("crowded")
    if (
        m["open_area"] + m["void_area"] >= area * 0.20
        or m["empty_run"] >= 7
        or m["empty_squares"] >= 4
        or (m["empty_run"] >= 6 and m["empty_squares"] >= 2)
    ):
        tags.append("empty")
    return tags


def screen_project(floors):
    records = []
    no_items = []
    counts = Counter()
    for ident, floor in floors.items():
        doc = floor.document
        groups = doc["categories"]
        if not {"regular", "bigmap"}.intersection(groups):
            counts.update(groups)
            continue
        metrics = measure(doc)
        if metrics["unknown"] * 2 > metrics["size"] ** 2:
            doc["categories"] = ["unknown"]
            doc["reason"] = "unresolved_terrain"
            counts["unknown"] += 1
            continue
        if not _has_pickup(doc):
            reason = "unconfirmed_pickups" if doc["counts"].get("item") else "no_pickups"
            doc.update(categories=["no_items"], reason=reason, original_categories=groups)
            no_items.append(dict(map_id=ident, reason=reason, size=doc["size"]))
            counts["no_items"] += 1
            continue
        tags = reasons(metrics)
        records.append(dict(map_id=ident, categories=groups, reasons=tags, **metrics))
        doc["layout"] = metrics
        if tags:
            doc["original_categories"] = groups
            doc["categories"] = ["dirty"]
            doc["dirty_reasons"] = tags
            counts["dirty"] += 1
        else:
            counts["clean"] += 1
    dirty, total = counts["dirty"], len(records)
    return dict(
        candidates=total,
        dirty=dirty,
        ratio=dirty / total if total else None,
        excluded=5 * dirty > 2 * total,
        counts=dict(counts),
        no_items=no_items,
        floors=records,
    )


def generated_layout(board):
    events = []
    terrain = []
    for y, row in enumerate(board.tolist()):
        terrain.append(["wall" if label == L.WALL else "ground" for label in row])
        for x, label in enumerate(row):
            if label in (L.EMPTY, L.WALL):
                continue
            if label in (L.ENEMY, L.BLOCKER):
                kind = "enemy"
            elif L.YDOOR <= label <= L.OTHER_DOOR:
                kind = "door"
            elif L.YKEY <= label <= L.REWARD:
                kind = "item"
            else:
                kind = "exit"
            events.append(dict(x=x, y=y, kind=kind))
    return measure(dict(size=len(board), events=events, terrain=terrain, exits=[]))
