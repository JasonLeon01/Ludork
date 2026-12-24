"""Static first-frame rendering of a mota-js floor using the project's sheets."""

import re

from PIL import Image

from .h5 import _object, packed_assets, read_object
from .preview import Assets, canvas, fallback_tile, marker_icon, with_opacity


def _autotile(sheet, layer, x, y):
    def joins(dx, dy):
        i, j = x + dx, y + dy
        return not (0 <= j < len(layer) and 0 <= i < len(layer[j])) or layer[j][i] == layer[y][x]

    if not any(joins(dx, dy) for dx, dy in ((0, 1), (0, -1), (1, 0), (-1, 0))):
        return sheet.crop((0, 0, 32, 32))
    cell = Image.new("RGBA", (32, 32))
    for i, dx in enumerate((-1, 1)):
        for j, dy in enumerate((-1, 1)):
            horizontal, vertical = joins(dx, 0), joins(0, dy)
            if horizontal and vertical and not joins(dx, dy):
                sx, sy = 64, 0
            else:
                sx = 32 if horizontal else i * 64
                sy = 64 if vertical else 32 + j * 64
            sx += i * 16
            sy += j * 16
            cell.paste(sheet.crop((sx, sy, sx + 16, sy + 16)), (i * 16, j * 16))
    return cell


class H5Preview:
    def __init__(self, marker):
        project = marker.parent
        self.assets = Assets(project)
        packed = packed_assets(marker) if marker.name == "project.min.js" else None

        def asset(key):
            if packed is not None:
                return _object(packed[key])
            return read_object(project / (key + ".js"))

        self.sheets = asset("data")["main"].get("tilesets", [])
        self.tiles = {int(k): v for k, v in asset("maps").items() if k.isdigit()}
        self.numbers = {v["id"]: k for k, v in self.tiles.items()}
        self.cache = {}
        try:
            self.icons = asset("icons")
        except (OSError, ValueError, KeyError):
            self.icons = {}

    def _sprite(self, num, info):
        cls = info.get("cls")
        name = info.get("id", "")
        if num == 17:
            return self.assets.image("materials", "airwall")
        if num >= 10000 or cls == "tileset":
            sheet_id, offset = divmod(int(name[1:]) if re.fullmatch(r"X[0-9]+", name) else num, 10000)
            if 1 <= sheet_id <= len(self.sheets):
                sheet = self.assets.image("tilesets", self.sheets[sheet_id - 1])
                if sheet and sheet.width >= 32:
                    row, col = divmod(offset, sheet.width // 32)
                    if (row + 1) * 32 <= sheet.height:
                        return sheet.crop((col * 32, row * 32, col * 32 + 32, row * 32 + 32))
            return None
        row = self.icons.get(cls, {}).get(name)
        if isinstance(row, int) and row >= 0:
            sheet = self.assets.image("materials", cls)
            height = 48 if cls in ("npc48", "enemy48") else 32
            if sheet and (row + 1) * height <= sheet.height:
                return sheet.crop((0, row * height, 32, (row + 1) * height))
        return None

    def _tile(self, num, layer=None, x=0, y=0):
        info = self.tiles.get(num, {})
        cls = info.get("cls", "")
        if cls == "autotile":
            sheet = self.assets.image("autotiles", info["id"])
            if sheet:
                if layer is None or sheet.height < 128 or sheet.width < 96:
                    return sheet.crop((0, 0, 32, 32))
                return _autotile(sheet, layer, x, y)
        if num not in self.cache:
            image = self._sprite(num, info)
            if not image:
                if cls.startswith("enemy"):
                    image = marker_icon("enemy")
                elif cls == "items":
                    image = marker_icon("item")
                elif info.get("trigger") == "openDoor":
                    image = marker_icon("door")
                else:
                    image = fallback_tile(num)
            self.cache[num] = image
        return self.cache[num]

    def _pictures(self, result, images, plane):
        for entry in images:
            if (
                not isinstance(entry, dict)
                or entry.get("canvas") not in (plane, "auto")
                or entry.get("disable")
            ):
                continue
            sheet = self.assets.image("images", entry.get("name"))
            if not sheet:
                continue
            x, y = entry.get("x", 0), entry.get("y", 0)
            sx, sy = entry.get("sx", 0), entry.get("sy", 0)
            w = (entry.get("w") or sheet.width) // (entry.get("frame") or 1)
            h = entry.get("h") or sheet.height
            if entry["canvas"] == "auto":
                if plane == "bg":
                    offset = max(0, h - 32)
                    y, sy, h = y + offset, sy + offset, h - offset
                else:
                    h -= 32
            if w > 0 and h > 0:
                result.alpha_composite(
                    sheet.crop((sx, sy, min(sheet.width, sx + w), min(sheet.height, sy + h))), (x, y)
                )

    def render(self, doc):
        if "raw_map" in doc:
            meta = doc["raw_map"]
            layers = [meta.get(key) or [] for key in ("bgmap", "map", "fgmap")]
            events = meta.get("events", {})
        else:
            meta = doc["floor_data"]
            layers = doc["layers"]
            events = {e["id"]: e.get("actions") for e in doc["events"]}
        width = meta.get("width") or len(layers[1][0])
        height = meta.get("height") or len(layers[1])
        result = canvas(width, height)
        name = meta.get("defaultGround") or "ground"
        if isinstance(name, int):
            number = name
        else:
            number = int(name[1:]) if re.fullmatch(r"X[0-9]+", name) else self.numbers.get(name)
        ground = self._tile(number) if number is not None else self.assets.image("materials", "ground")
        if ground:
            for y in range(height):
                for x in range(width):
                    result.alpha_composite(ground, (x * 32, y * 32))
        for plane, layer in zip(("bg", "event", "fg"), layers, strict=True):
            if plane != "event":
                self._pictures(result, meta.get("images") or [], plane)
            for y, row in enumerate(layer):
                for x, num in enumerate(row):
                    if not num:
                        continue
                    entry = events.get(f"{x},{y}") if plane == "event" else None
                    if isinstance(entry, dict) and entry.get("enable") is False:
                        continue
                    sprite = self._tile(num, layer, x, y)
                    if isinstance(entry, dict):
                        sprite = with_opacity(sprite, entry.get("opacity"))
                    result.alpha_composite(sprite, (32 * x, 32 * y + 32 - sprite.height))
        return result
