"""Shared drawing primitives for static 32-pixel map previews."""

from functools import lru_cache
from pathlib import Path

from PIL import Image, ImageDraw


def canvas(width, height):
    if width <= 0 or height <= 0 or width * height > 131072:
        raise ValueError(f"Cannot render a map of size {width}x{height}")
    return Image.new("RGBA", (32 * width, 32 * height), "#202839")


def with_opacity(sprite, opacity):
    if opacity is None or opacity >= 1:
        return sprite
    result = sprite.copy()
    result.putalpha(sprite.getchannel("A").point(lambda a: a * opacity))
    return result


class Assets:
    def __init__(self, directory: Path):
        self.root = directory.resolve()
        self.images = {}

    def image(self, subdir, name):
        if not name:
            return None
        key = (subdir, name)
        if key not in self.images:
            self.images[key] = self._read(subdir, name)
        return self.images[key]

    def _read(self, subdir, name):
        path = self.root / subdir / name
        for suffix in ("", ".png", ".jpg", ".bmp"):
            candidate = Path(str(path) + suffix).resolve()
            if not candidate.is_relative_to(self.root) or not candidate.is_file():
                continue
            try:
                with Image.open(candidate) as image:
                    return image.convert("RGBA")
            except (OSError, Image.DecompressionBombError):
                continue
        return None


@lru_cache(maxsize=512)
def fallback_tile(tile_id):
    # Keep differing tile IDs distinguishable even without a project's RTP.
    shade = 43 + int(tile_id) * 37 % 70
    cell = Image.new("RGBA", (32, 32), (shade, shade + 12, shade + 27))
    draw = ImageDraw.Draw(cell)
    draw.rectangle((0, 0, 31, 31), outline="#243044")
    draw.text((16, 16), str(tile_id), anchor="mm", fill="white", stroke_width=1, stroke_fill="#202839")
    return cell


@lru_cache(maxsize=8)
def marker_icon(kind):
    colors = {
        "enemy": "#fb6861",
        "item": "#ffd262",
        "door": "#d49655",
        "stairs": "#89dcff",
        "transfer": "#85e3b7",
        "other": "#cfa5ff",
    }
    cell = Image.new("RGBA", (32, 32))
    draw = ImageDraw.Draw(cell)
    color = colors.get(kind, "#c0c7d4")
    ink = "#151c2a"
    if kind == "item":
        draw.polygon([(16, 3), (28, 15), (16, 29), (4, 15)], fill=color, outline=ink, width=2)
        draw.line((10, 15, 16, 9), fill="white", width=2)
    elif kind == "door":
        draw.rounded_rectangle((6, 3, 25, 29), radius=3, fill=color, outline=ink, width=2)
        draw.ellipse((18, 14, 21, 17), fill=ink)
    else:
        draw.ellipse((3, 3, 28, 28), fill=color, outline=ink, width=2)
        if kind == "enemy":
            for x in (9, 19):
                draw.rectangle((x, 12, x + 3, 16), fill=ink)
            draw.line((11, 21, 20, 21), fill=ink, width=2)
        elif kind == "stairs":
            draw.line((8, 20, 13, 20, 13, 15, 18, 15, 18, 10, 23, 10), fill=ink, width=3)
        elif kind == "transfer":
            draw.ellipse((10, 10, 21, 21), outline=ink, width=3)
        else:
            draw.text((16, 16), "?" if kind == "unknown" else "!", anchor="mm", fill=ink)
    return cell
