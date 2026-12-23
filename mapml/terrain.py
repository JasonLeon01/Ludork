"""Locate the right-hand tower board and preserve the original RGSS tile IDs."""

from collections import Counter
from dataclasses import dataclass


@dataclass(frozen=True)
class Board:
    x: int
    y: int
    size: int

    def contains(self, x: int, y: int) -> bool:
        return self.x <= x < self.x + self.size and self.y <= y < self.y + self.size

    def ring(self, offset: int):
        left, top = self.x - offset, self.y - offset
        right, bottom = self.x + self.size - 1 + offset, self.y + self.size - 1 + offset
        for x in range(left, right + 1):
            yield x, top
            yield x, bottom
        for y in range(top + 1, bottom):
            yield left, y
            yield right, y


def read_layers(raw: dict) -> list:
    w, h, table = raw["width"], raw["height"], raw["data"]
    depth, data = table["zsize"], table["data"]
    if (w, h) != (table["xsize"], table["ysize"]) or min(w, h, depth) < 1 or len(data) != w * h * depth:
        raise ValueError("Map dimensions do not match the RGSS Table")
    return [
        [data[i : i + w] for i in range(start, start + w * h, w)] for start in range(0, len(data), w * h)
    ]


def _tile_kind(tile: int, xp: bool) -> int:
    # Variants of the same autotile can differ on every edge and corner.
    if xp and 48 <= tile < 384:
        return tile // 48 * 48
    if not xp and tile >= 2048:
        return 2048 + (tile - 2048) // 48 * 48
    return tile


def _contrast(layer, board, xp):
    def tile(x, y):
        return _tile_kind(layer[y][x], xp)

    border = [tile(x, y) for x, y in board.ring(1)]
    wall, count = Counter(border).most_common(1)[0]
    coverage = count / len(border)
    if coverage < 0.72:
        return 0
    contrast = sum(
        tile(x, y) != wall
        for y in range(board.y, board.y + board.size)
        for x in range(board.x, board.x + board.size)
    ) / (board.size**2)
    if contrast < 0.12:
        return 0
    # With a double wall, both candidate borders can be uniform. The
    # innermost wall should have playable cells immediately inside it.
    opening = sum(tile(x, y) != wall for x, y in board.ring(0)) / (4 * board.size - 4)
    return coverage + 0.45 * opening + 0.25 * contrast


def locate(layers: list, events: list, xp: bool) -> Board | None:
    height, width = len(layers[0]), len(layers[0][0])
    # The right-hand panel normally occupies a 15x15 square. VX also has
    # shorter canvases. Avoid treating an arbitrary large world as one panel.
    if height not in (13, 14, 15, 16, 17) or width < 13:
        return None
    objects = [(e["x"], e["y"]) for e in events if e["kind"] in ("door", "enemy", "item")]
    scores = []
    for size in (13, 11):
        if size + 2 > min(width, height):
            continue
        for top in (1, 2):
            if top + size >= height:
                continue
            for right in (1, 2):
                left = width - right - size
                if left < 1:
                    continue
                board = Board(left, top, size)
                best = max(_contrast(layer, board, xp) for layer in layers)
                if not best:
                    continue
                inside = sum(board.contains(*p) for p in objects)
                margin = (15 - size) // 2
                score = best + 0.35 * inside / max(1, len(objects))
                score -= 0.055 * (abs(top - min(margin, height - size - 1)) + abs(right - margin))
                scores.append((score, board))
    scores.sort(key=lambda pair: pair[0], reverse=True)
    if not scores or (len(scores) > 1 and scores[0][0] - scores[1][0] < 0.045):
        return None
    return scores[0][1]


def crop(layers: list, board: Board) -> list:
    return [
        [row[board.x : board.x + board.size] for row in layer[board.y : board.y + board.size]]
        for layer in layers
    ]
