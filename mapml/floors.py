"""Per-map screening and independent vertical / horizontal connection analysis."""

import re
from collections import Counter, defaultdict
from dataclasses import dataclass
from pathlib import Path

from .rgss_terrain import classify_terrain
from .terrain import Board, crop, locate, read_layers

MIN_VALID_EVENTS = 5
MAX_SUPPLY_ENEMIES = 2
MIN_SUPPLY_ITEMS = 8

# Relative to the next strongest distinct type outside the exceptional group.
STAT_GAP = 3
HP_ASSISTED_GAP = 2


def blockers(events, enemies):
    ids = {
        ident
        for ident in {e["enemy_id"] for e in events}
        if ident in enemies
        and all(type(enemies[ident].get(key)) in (int, float) for key in ("atk", "pdef", "maxhp"))
    }
    if len(ids) < 2:
        return set()
    result = set()
    for stat in ("atk", "pdef"):
        ranked = sorted(ids, key=lambda i: enemies[i][stat], reverse=True)
        for cut in range(1, len(ids) // 2 + 1):
            low = enemies[ranked[cut]][stat]
            high = enemies[ranked[cut - 1]][stat]
            # A low defence like 0 or 1 is common on early floors.
            scale = max(5, low)
            hp = max(enemies[i]["maxhp"] for i in ranked[cut:])
            if high >= STAT_GAP * scale:
                result.update(ranked[:cut])
            elif high >= HP_ASSISTED_GAP * scale:
                result.update(i for i in ranked[:cut] if enemies[i]["maxhp"] >= 2 * max(1, hp))
    return result


def screen(counts):
    monsters, items, doors = (counts[k] for k in ("enemy", "item", "door"))
    unknown = counts["unknown"]
    total = monsters + items + doors
    if total < MIN_VALID_EVENTS:
        if total + unknown >= MIN_VALID_EVENTS:
            return "unknown", "unresolved_events"
        return "story", "few_events"
    if monsters <= MAX_SUPPLY_ENEMIES and items + unknown >= MIN_SUPPLY_ITEMS:
        if items < MIN_SUPPLY_ITEMS or monsters + unknown > MAX_SUPPLY_ENEMIES:
            return "unknown", "unresolved_events"
        return "supply", "few_enemies_many_items"
    return None, None


@dataclass
class Floor:
    path: Path
    board: Board | None
    document: dict
    exits: list
    excluded: str | None


def extract_floor(path, raw, map_id, name, xp, analyzer, tables):
    layers = read_layers(raw)
    events = []
    for key, event in raw["events"].items():
        if event is not None:
            entry = {**event, "id": key, **analyzer.analyze(event)}
            if entry["kind"] == "stairs" and entry["transfers"]:
                # An explicit stair name disambiguates a shared up/down common event.
                direction = re.fullmatch(r"([上下])[楼樓](?:梯)?", event.get("name", "").strip())
                if direction:
                    for target in entry["transfers"]:
                        target["direction"] = "up" if direction[1] == "上" else "down"
            events.append(entry)
    board = locate(layers, events, xp)
    doc = {"map_id": map_id, "name": name, "source": path.name, "engine": "XP" if xp else "VX"}
    if board is None:
        doc.update(raw_map=raw, reason="unresolved_bounds")
        return Floor(path, None, doc, [], "unknown")

    doc.update(size=board.size, tileset_id=raw.get("tileset_id"), layers=crop(layers, board))
    terrain = classify_terrain(doc, tables)
    if board.size == 13 and all(terrain[y][x] == "wall" for x, y in Board(0, 0, 13).ring(0)):
        inner = Board(board.x + 1, board.y + 1, 11)
        if not any(
            not inner.contains(e["x"], e["y"])
            and (board.contains(e["x"], e["y"]) or e["transfers"])
            for e in events
        ):
            board = inner
            terrain = crop([terrain], Board(1, 1, 11))[0]
            doc["layers"] = crop(layers, board)
    doc["terrain"] = terrain
    return build_floor(path, doc, board, doc["layers"], events, analyzer.enemies, doc["tileset_id"])


def build_floor(path, doc, board, layers, events, enemies, tileset_id=None):
    local, exits = [], []
    for event in events:
        x, y = event["x"] - board.x, event["y"] - board.y
        # An edge transfer can sit on the outer wall, outside the cropped grid.
        if event.get("enabled", True) and -1 <= x <= board.size and -1 <= y <= board.size:
            for target in event["transfers"]:
                exits.append(
                    {
                        "event_id": event["id"],
                        "stairs": event["kind"] == "stairs",
                        "x": x,
                        "y": y,
                        "target": target,
                    }
                )
        if 0 <= x < board.size and 0 <= y < board.size:
            event.update(x=x, y=y)
            local.append(event)
    active = [event for event in local if event.get("enabled", True)]
    if doc["engine"] in ("XP", "VX"):
        occupied = {(e["x"], e["y"]) for e in active}
        adjacent = []
        for edge in exits:
            x, y = edge["x"], edge["y"]
            if 0 <= x < board.size and 0 <= y < board.size:
                adjacent.append(edge)
                continue
            # Project an external trigger onto the adjoining walkable cell, never
            # across a diagonal, through a wall or on top of an existing event.
            a, b = (min(max(v, 0), board.size - 1) for v in (x, y))
            if abs(x - a) + abs(y - b) != 1 or doc["terrain"][b][a] != "ground":
                continue
            # A removable object may precede a real transfer. Keep the link for
            # classification, but give the object its original training label.
            adjacent.append(edge)
            if (a, b) not in occupied:
                edge["anchor"] = [a, b]
        exits = adjacent
    exceptional = blockers(active, enemies)
    for event in active:
        if event["kind"] == "enemy":
            event["temporary_blocker"] = event["enemy_id"] in exceptional
    counts = Counter(e["kind"] for e in active)
    excluded, reason = screen(counts)
    doc.update(
        origin=[board.x, board.y],
        size=board.size,
        tileset_id=tileset_id,
        layers=layers,
        events=local,
        exits=exits,
        counts=dict(counts),
    )
    if reason:
        doc["reason"] = reason
    return Floor(path, board, doc, exits, excluded)


def _side(exit, size, dest):
    """Match a border crossing with the opposite edge in destination-local space."""
    target = exit["target"]
    if target["x"] is None or target["y"] is None:
        return None
    x, y = exit["x"], exit["y"]
    tx, ty = target["x"] - dest.x, target["y"] - dest.y
    if abs(y - ty) <= 1:
        if x <= 0 and dest.size - 2 <= tx <= dest.size:
            return "left"
        if x >= size - 1 and -1 <= tx <= 1:
            return "right"
    if abs(x - tx) <= 1:
        if y <= 0 and dest.size - 2 <= ty <= dest.size:
            return "top"
        if y >= size - 1 and -1 <= ty <= 1:
            return "bottom"
    return None


def classify(floors):
    sides = defaultdict(set)
    horizontal = set()
    vertical = defaultdict(dict)
    regular = set()
    opposite = {"left": "right", "right": "left", "top": "bottom", "bottom": "top"}
    for src, floor in floors.items():
        if floor.excluded:
            continue
        if floor.document["engine"] in ("XP", "VX"):
            directions = {
                e["target"]["direction"]
                for e in floor.exits
                if e["stairs"] and e["target"]["map_id"] is None
            }
            if {"up", "down"} <= directions:
                regular.add(src)
        for edge in floor.exits:
            target = edge["target"]
            dst = target["map_id"]
            if not dst or dst == src or dst not in floors or floors[dst].excluded:
                continue
            if edge["stairs"]:
                vertical[src].setdefault(dst, set()).add(target["direction"])
            else:
                # A directional portal may lead around a corner. Require a
                # return crossing between the exact same two cells in that case.
                at_edge = (
                    min(edge["x"], edge["y"]) <= 0
                    or max(edge["x"], edge["y"]) >= floor.board.size - 1
                )
                if (target.get("portal") or (floor.document["engine"] != "H5" and at_edge)) and any(
                    not back["stairs"]
                    and (back["x"] + floors[dst].board.x, back["y"] + floors[dst].board.y)
                    == (target["x"], target["y"])
                    and back["target"]["map_id"] == src
                    and (back["target"]["x"], back["target"]["y"])
                    == (edge["x"] + floor.board.x, edge["y"] + floor.board.y)
                    for back in floors[dst].exits
                ):
                    horizontal.update((src, dst))
                side = _side(edge, floor.board.size, floors[dst].board)
                if side:
                    sides[src, dst].add(side)

    for (src, dst), directions in sides.items():
        if any(opposite[d] in sides.get((dst, src), ()) for d in directions):
            horizontal.update((src, dst))
    for src, neighbors in vertical.items():
        if len(neighbors) >= 2 and {"up", "down"} <= set().union(*neighbors.values()):
            regular.add(src)
        # A reciprocal staircase link also identifies the ends of a tower.
        for dst, directions in neighbors.items():
            back = vertical.get(dst, {}).get(src)
            if back and (None in directions or None in back or {"up", "down"} <= directions | back):
                regular.update((src, dst))
    for ident, floor in floors.items():
        if floor.excluded:
            groups = [floor.excluded]
        else:
            groups = []
            if ident in regular:
                groups.append("regular")
            if ident in horizontal:
                groups.append("bigmap")
            if not groups:
                groups.append("unknown")
                floor.document["reason"] = "unresolved_connections"
        floor.document["categories"] = groups
