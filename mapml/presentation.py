"""Resolve generated semantics against one player and a local mota-js art set."""

import json
from concurrent.futures import ThreadPoolExecutor
from functools import lru_cache
from pathlib import Path
from random import Random

from PIL import Image, ImageDraw, ImageFont

from extract import available_workers, output_file

from . import labels as L
from .h5 import read_object
from .h5_preview import H5Preview
from .items import ItemTable
from .preview import marker_icon

_TILES = {
    L.EMPTY: (".", "empty", "ground"),
    L.WALL: ("#", "wall", "whiteWall"),
    L.YDOOR: ("YD", "door", "yellowDoor"),
    L.BDOOR: ("BD", "door", "blueDoor"),
    L.RDOOR: ("RD", "door", "redDoor"),
    L.YKEY: ("YK", "key", "yellowKey"),
    L.BKEY: ("BK", "key", "blueKey"),
    L.RKEY: ("RK", "key", "redKey"),
    L.UP: ("U", "up", "upFloor"),
    L.DOWN: ("D", "down", "downFloor"),
    L.PORTAL: ("P", "portal", "ground"),
}
_PICKUPS = {
    L.ATK: ("A", "atk", ("I395", "redGem", "I365")),
    L.DEF: ("D", "pdef", ("I396", "blueGem", "I366")),
    L.HP: ("H", "hp", ("redPotion", "bluePotion", "greenPotion", "superWine")),
}
_COLORS = ("#75e6c5", "#9add87", "#ffdc72", "#ffa466", "#ffa5ce")
_DANGER = "#ff706a"
_PORTAL = "#63ddff"


def _stats(row, health, name):
    if not isinstance(row, dict) or any(
        type(row.get(k)) is not int or row[k] < int(k == health) for k in (health, "atk", "pdef")
    ):
        raise ValueError(
            f"{name} requires a positive integer for {health} and nonnegative integers "
            "for atk and pdef"
        )
    return {k: row[k] for k in (health, "atk", "pdef")}


def _roster(enemies, hero, rng, blocker_id, has_blocker):
    if not isinstance(enemies, dict):
        raise ValueError("Expected an object keyed by enemy ID")
    groups, threats = {}, {}
    for ident, row in sorted(enemies.items()):
        if not ident.strip():
            raise ValueError("Enemy IDs cannot be empty")
        enemy = _stats(row, "maxhp", ident)
        hit = hero["atk"] - enemy["pdef"]
        damage = None
        if hit > 0:
            counters = (enemy["maxhp"] - 1) // hit
            damage = counters * max(0, enemy["atk"] - hero["pdef"])
        record = {"id": ident, **enemy, "damage": damage}
        if damage is None or damage >= hero["hp"]:
            threats[ident] = dict(record, kind="blocker", reason="no_damage" if hit <= 0 else "lethal")
        else:
            groups.setdefault(damage, []).append(record)
    if blocker_id is not None:
        if blocker_id not in enemies:
            raise ValueError(f"Unknown blocker ID {blocker_id}")
        if blocker_id not in threats:
            raise ValueError(f"Invalid blocker {blocker_id}: the reference player can defeat it")
        if not has_blocker:
            raise ValueError("The layout has no slot for the requested blocker")
    if has_blocker and not threats:
        raise ValueError("No enemy is strong enough to be a blocker")
    if not groups:
        raise ValueError("The reference player cannot defeat any ordinary enemy")
    ranks = {}
    for index, damage in enumerate(sorted(groups)):
        tier = round(index * 4 / max(1, len(groups) - 1)) + 1
        ranks.setdefault(tier, []).extend(groups[damage])
    chosen = {tier: dict(rng.choice(rows), kind="enemy", tier=tier) for tier, rows in ranks.items()}
    result = {i: chosen[min(chosen, key=lambda t: abs(t - i - 1))] for i in range(5)}
    if has_blocker:
        result["!"] = (
            threats[blocker_id] if blocker_id is not None else rng.choice(list(threats.values()))
        )
    return result


def _resolve(label, rank, pickup, roster, items):
    if label == L.BLOCKER:
        return "!", roster["!"]
    if label == L.ENEMY:
        if rank not in range(5):
            raise ValueError(f"Invalid ordinary enemy strength tier: {rank}")
        enemy = roster[rank]
        return f"E{enemy['tier']}", enemy
    if label in _PICKUPS:
        prefix, kind, ids = _PICKUPS[label]
        if pickup not in range(len(ids)):
            raise ValueError(f"Invalid item tier for {kind}: {pickup}")
        ident = ids[pickup]
        _, amount = items.pickup(ident, 1)
        return f"{prefix}{pickup + 1}", dict(kind=kind, id=ident, tier=pickup + 1, amount=amount)
    if label not in _TILES:
        raise ValueError(f"Unsupported layout label {label}")
    key, kind, ident = _TILES[label]
    return key, dict(kind=kind, id=ident)


def export(
    grid,
    output: Path,
    metadata: dict,
    enemies_path: Path,
    reference_path: Path,
    project: Path,
    blocker_id: str | None = None,
) -> None:
    hero = _stats(
        json.loads(reference_path.read_text(encoding="utf-8-sig")), "hp", "Reference player"
    )
    enemies = json.loads(enemies_path.read_text(encoding="utf-8-sig"))
    labels, ranks, pickups = grid.tolist()
    has_blocker = any(L.BLOCKER in row for row in labels)
    roster = _roster(enemies, hero, Random(metadata["seed"]), blocker_id, has_blocker)
    preview = H5Preview(project / "data.js")
    definitions = read_object(project / "enemys.js")
    items = ItemTable(read_object(project / "items.js"), read_object(project / "data.js"))
    doc = {**metadata, "reference": hero, "up": [], "down": [], "portals": [], "rows": [], "legend": {}}
    positions = {L.UP: doc["up"], L.DOWN: doc["down"], L.PORTAL: doc["portals"]}
    tiles, symbols, sprites = [], [], {}
    for y, row in enumerate(labels):
        numbers, tokens = [], []
        for x, label in enumerate(row):
            key, entry = _resolve(label, ranks[y][x], pickups[y][x], roster, items)
            ident = entry["id"]
            if label in positions:
                positions[label].append([x, y])
            if label in (L.ENEMY, L.BLOCKER):
                entry["name"] = definitions.get(ident, {}).get("name") or ident
            if key not in sprites:
                number = preview.numbers.get(ident)
                if label in (L.ENEMY, L.BLOCKER) and ident not in definitions:
                    number = None
                sprite = preview._sprite(number, preview.tiles[number]) if number is not None else None
                if sprite is None:
                    if label not in (L.ENEMY, L.BLOCKER):
                        raise ValueError(f"Missing tile asset {ident} in the local project")
                    sprite, number = marker_icon("enemy"), None
                sprites[key] = sprite
                doc["legend"][key] = dict(entry, tile_id=number)
            numbers.append(0 if label in (L.EMPTY, L.PORTAL) else doc["legend"][key]["tile_id"])
            tokens.append(key)
        tiles.append(numbers)
        symbols.append(tokens)
        doc["rows"].append(" ".join(f"{key:<2}" for key in tokens).rstrip())
    raw = preview.render({"raw_map": {"map": tiles, "defaultGround": "ground"}})
    for y, row in enumerate(tiles):
        for x, tile in enumerate(row):
            if tile is None:
                raw.alpha_composite(sprites[symbols[y][x]], (32 * x, 32 * y))
    annotated = _annotate(raw, symbols, doc, sprites)
    text = json.dumps(doc, indent=2, ensure_ascii=False, allow_nan=False)
    output.parent.mkdir(parents=True, exist_ok=True)

    def write(suffix):
        path = output.with_name(output.name + suffix)
        with output_file(path, binary=suffix != ".json") as stream:
            if suffix == ".json":
                stream.write(text + "\n")
            else:
                (raw if suffix == ".png" else annotated).save(stream, format="PNG")

    suffixes = [".json", ".png", "_annotated.png"]
    with ThreadPoolExecutor(max_workers=min(available_workers(), len(suffixes))) as pool:
        list(pool.map(write, suffixes))


@lru_cache(maxsize=12)
def _font(size, bold=False):
    for face, index in (
        ("msyhbd.ttc" if bold else "msyh.ttc", 0),
        ("PingFang.ttc", 0),
        ("Hiragino Sans GB.ttc", 2 if bold else 0),
        ("NotoSansCJK-Regular.ttc", 0),
    ):
        try:
            return ImageFont.truetype(face, size, index=index)
        except OSError:
            continue
    return ImageFont.load_default(size=size)


def _annotate(raw, symbols, doc, sprites):
    board = raw.width * 2
    ink, light, muted = "#101823", "#f3f6fa", "#a4b6c8"
    left, right = board + 52, board + 352
    image = Image.new("RGB", (right + 28, board + 48), ink)
    image.paste(raw.resize((board, board), Image.Resampling.NEAREST), (24, 24))
    draw = ImageDraw.Draw(image)
    draw.rectangle((23, 23, board + 24, board + 24), outline="#506172")

    def text(x, y, value, size=16, color=light, anchor="lm", bold=False):
        draw.text((x, y), str(value), fill=color, font=_font(size, bold), anchor=anchor)

    def badge(x, y, label, color):
        draw.rounded_rectangle(
            (x - 11, y - 11, x + 11, y + 11), radius=6, fill=color, outline=ink, width=2
        )
        text(x, y - 1, label, 14, ink, "mm", True)

    for y, row in enumerate(symbols):
        for x, key in enumerate(row):
            px, py = 24 + x * 64, 24 + y * 64
            entry = doc["legend"][key]
            if key in ("P", "!"):
                color = _PORTAL if key == "P" else _DANGER
                draw.rounded_rectangle(
                    (px + 2, py + 2, px + 61, py + 61), radius=10, outline=color, width=3
                )
                badge(px + 32 if key == "P" else px + 53, py + 32 if key == "P" else py + 11, key, color)
            elif entry["kind"] == "enemy":
                badge(px + 53, py + 11, entry["tier"], _COLORS[entry["tier"] - 1])
            elif "tier" in entry:
                draw.text(
                    (px + 59, py + 61),
                    str(entry["tier"]),
                    font=_font(16, True),
                    fill=light,
                    anchor="rb",
                    stroke_width=2,
                    stroke_fill=ink,
                )

    text(left, 42, "普通楼层" if doc["kind"] == "regular" else "平面区域", 26, bold=True)
    text(right, 42, f"{len(symbols)} × {len(symbols)}", 20, _PORTAL, "rm", True)
    text(left, 78, f"生成种子   {doc['seed']}", 15, muted)
    draw.rounded_rectangle((left, 105, right, 179), radius=12, fill="#1d2b3d")
    for index, (name, value) in enumerate(doc["reference"].items()):
        x = left + 50 + index * 100
        text(x, 125, name.upper(), 13, muted, "mm", True)
        text(x, 152, value, 21, light, "mm", True)

    text(left, 217, "强度  /  怪物", 16, muted)
    text(right, 217, "单战损血", 16, muted, "rm")
    keys = [k for k in sorted(sprites) if k.startswith("E")]
    if "!" in sprites:
        keys.append("!")
    for i, key in enumerate(keys):
        entry, sprite = doc["legend"][key], sprites[key]
        y = 268 + i * 58
        draw.line((left, y - 29, right, y - 29), "#293c50")
        badge(left + 13, y, key[-1], _DANGER if key == "!" else _COLORS[entry["tier"] - 1])
        sprite = sprite.resize((40, sprite.height * 40 // sprite.width), Image.Resampling.NEAREST)
        image.paste(sprite, (left + 36, y - sprite.height // 2), sprite)
        name = entry["name"]
        if len(name) > 7:
            name = name[:6] + "…"
        text(left + 89, y, name, 17)
        damage = entry["damage"]
        text(
            right,
            y,
            "不破防" if damage is None else damage,
            17,
            _DANGER if key == "!" else light,
            "rm",
            True,
        )
    for i, (key, label, color) in enumerate([("P", "传送点", _PORTAL), ("!", "临时挡路怪", _DANGER)]):
        x = left + i * 138
        badge(x + 13, board - 42, key, color)
        text(x + 35, board - 42, label, 16)
    text(left, board + 5, "怪物右上角为强度，道具右下角为档位", 15, muted)
    return image
