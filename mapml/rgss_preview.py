"""Static first-frame previews of XP and VX maps."""

from pathlib import Path

from PIL import Image

from . import rgss
from .preview import Assets, canvas, fallback_tile, marker_icon, with_opacity
from .terrain import read_layers


def _cell(sheet, x, y, w=32, h=32):
    if (
        sheet is not None
        and w > 0
        and h > 0
        and 0 <= x < sheet.width // w
        and 0 <= y < sheet.height // h
    ):
        return sheet.crop((x * w, y * h, (x + 1) * w, (y + 1) * h))


def _edges(shape):
    # Outer edges W/N/E/S and inward corners NW/NE/SE/SW, clockwise from bit zero.
    if shape < 16:
        return 0, shape
    if shape < 32:
        side, corners = divmod(shape - 16, 4)
        corners <<= side + 1
        return 1 << side, (corners | (corners >> 4)) & 15
    if 34 <= shape < 42:
        side, corner = divmod(shape - 34, 2)
        return (3, 6, 12, 9)[side], corner << ((side + 2) % 4)
    return {32: 5, 33: 10, 42: 7, 43: 11, 44: 13, 45: 14, 46: 15}[shape], 0


def _auto(sheet, shape, x=0, y=0, kind="xp"):
    if sheet is None:
        return None
    if kind == "xp" and (sheet.height == 32 or shape == 47):
        return _cell(sheet, 0, 0)
    if kind == "wall":
        edges, corners = shape, 0
    elif kind == "fall":
        edges, corners = (shape & 1) | ((shape & 2) << 1), 0
    else:
        edges, corners = _edges(shape if shape < 47 else 46)
    result = Image.new("RGBA", (32, 32))
    for i, (col, row) in enumerate(((0, 0), (1, 0), (1, 1), (0, 1))):
        h_edge, v_edge = edges & (1 << (2 * col)), edges & (2 << (2 * row))
        if corners & (1 << i):
            u, v = (4 if kind == "xp" else 2) + col, row
        elif kind == "xp":
            u, v = 5 * col if h_edge else 2 + col, 2 + 5 * row if v_edge else 4 + row
        else:
            u = 3 * col if h_edge else 2 - col
            v = 3 * row if v_edge else 2 - row
            if kind == "floor":
                v += 2
            elif kind == "fall":
                v = row
        part = _cell(sheet, 2 * x + u, 2 * y + v, 16, 16)
        if part is None:
            return None
        result.paste(part, (16 * col, 16 * row))
    return result


def _active(page):
    condition = page.get("condition") or {}
    for key, enabled in condition.items():
        if not enabled or not key.endswith("_valid"):
            continue
        if key != "variable_valid" or condition.get("variable_value", 0) > 0:
            return False
    return True


class RGSSPreview:
    def __init__(self, marker: Path):
        root = (
            marker.parent.parent
            if marker.suffix.lower() in (".rxdata", ".rvdata")
            else marker.parent
        )
        self.assets = Assets(root)
        self.xp = marker.suffix.lower() in (".rxproj", ".rxdata")
        self.tilesets = []
        if self.xp:
            try:
                rows = rgss.load(root / "Data" / "Tilesets.rxdata")
                if isinstance(rows, list):
                    self.tilesets = [row if isinstance(row, dict) else {} for row in rows]
            except (OSError, ValueError):
                pass

    def _xp_tile(self, tile, tileset):
        if tile >= 384:
            sheet = self.assets.image("Graphics/Tilesets", tileset.get("tileset_name"))
            return _cell(sheet, tile % 8, (tile - 384) // 8)
        slot, shape = divmod(tile, 48)
        names = tileset.get("autotile_names") or []
        if 1 <= slot <= len(names):
            return _auto(self.assets.image("Graphics/Autotiles", names[slot - 1]), shape)

    def _vx_tile(self, tile):
        def sheet(name):
            return self.assets.image("Graphics/System", "Tile" + name)

        if 0 < tile < 1024:
            return _cell(sheet("BCDE"[tile // 256]), tile % 8 + tile // 128 % 2 * 8, tile // 8 % 16)
        if 1536 <= tile < 1664:
            return _cell(sheet("A5"), tile % 8, (tile - 1536) // 8)
        if not 2048 <= tile < 8192:
            return None
        index, shape = divmod(tile - 2048, 48)
        row, col = divmod(index, 8)
        if index < 4:
            return _auto(sheet("A1"), shape, 6 * (index // 2), 3 * (index % 2), "floor")
        if index < 16:
            x = 8 * (col // 4) + 6 * (col % 2)
            y = 6 * row + 3 * (col // 2 % 2)
            return _auto(sheet("A1"), shape, x, y, "fall" if col % 2 else "floor")
        if index < 48:
            return _auto(sheet("A2"), shape, col * 2, (row - 2) * 3, "floor")
        if index < 80:
            return _auto(sheet("A3"), shape, col * 2, (row - 6) * 2, "wall")
        y = (row - 10) // 2 * 5 + row % 2 * 3
        return _auto(sheet("A4"), shape, col * 2, y, "wall" if row % 2 else "floor")

    def _character(self, graphic):
        name = graphic.get("character_name")
        sheet = self.assets.image("Graphics/Characters", name)
        if sheet is None:
            return None
        single = self.xp or name.lstrip("!").startswith("$")
        frames = 4 if self.xp else 3
        w = sheet.width // (frames if single else 12)
        h = sheet.height // (4 if single else 8)
        index = 0 if single else graphic.get("character_index", 0)
        x = index % 4 * frames + graphic.get("pattern", 0 if self.xp else 1)
        y = index // 4 * 4 + graphic.get("direction", 2) // 2 - 1
        return _cell(sheet, x, y, w, h)

    def render(self, doc: dict) -> Image.Image:
        raw = doc.get("raw_map")
        layers = read_layers(raw) if raw else doc["layers"]
        events = raw["events"].values() if raw else doc["events"]
        ts = (raw or doc).get("tileset_id") or 0
        tileset = self.tilesets[ts] if self.xp and 0 <= ts < len(self.tilesets) else None
        result = canvas(len(layers[0][0]), len(layers[0]))
        tiles = {}

        def tile_image(tile):
            if tile not in tiles:
                tiles[tile] = self._xp_tile(tile, tileset or {}) if self.xp else self._vx_tile(tile)
            return tiles[tile]

        for layer in layers:
            for y, row in enumerate(layer):
                for x, tile in enumerate(row):
                    if tile:
                        result.alpha_composite(tile_image(tile) or fallback_tile(tile), (32 * x, 32 * y))
        for event in sorted(filter(None, events), key=lambda e: e["y"]):
            page = next((p for p in reversed(event.get("pages", [])) if _active(p)), None)
            if not page or not event.get("enabled", True):
                continue
            graphic = page.get("graphic") or {}
            opacity = graphic.get("opacity", 255)
            if not opacity:
                continue
            tile = graphic.get("tile_id")
            sprite = tile_image(tile) if tile else self._character(graphic)
            if sprite is None:
                sprite = marker_icon(event.get("kind", "unknown"))
            sprite = with_opacity(sprite, opacity / 255)
            x = 32 * event["x"] + 16 - sprite.width // 2
            y = 32 * (event["y"] + 1) - sprite.height
            result.alpha_composite(sprite, (x, y))
        return result
