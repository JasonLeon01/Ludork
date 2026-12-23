"""Compare designs across board sizes without storing any reference layouts."""

import numpy as np

from . import labels as L

# First seven values condition the model. The remaining values measure layout fit.
FIELDS = (
    "wall",
    "rim_wall",
    "junctions",
    "room_empty",
    "corridor_empty",
    "items",
    "enemies",
    "doors",
    "empty",
    "empty_run",
    "empty_squares",
    "wall_squares",
    "open_squares",
    "empty_ends",
    "unserved",
)
CONDITIONS = 7


def features(boards):
    """Ignore unknown labels in all occupancy ratios. Entrances are fixed, not empty."""

    def count(mask):
        return mask.sum((1, 2))

    def square_count(mask):
        return count(mask[:, 1:, 1:] & mask[:, :-1, 1:] & mask[:, 1:, :-1] & mask[:, :-1, :-1])

    def adjacent(mask):
        pad = np.pad(mask, ((0, 0), (1, 1), (1, 1)))
        return (
            pad[:, :-2, 1:-1].astype(np.int8)
            + pad[:, 2:, 1:-1]
            + pad[:, 1:-1, :-2]
            + pad[:, 1:-1, 2:]
        )

    known = boards >= 0
    walls = boards == L.WALL
    empty = boards == L.EMPTY
    walk = known & ~walls
    available = walk & (boards < L.UP)
    area = count(available).clip(1)
    degree = adjacent(walk)
    room = available & (degree >= 3)
    corridor = available & ~room
    items = (boards >= L.YKEY) & (boards <= L.REWARD)
    enemies = (boards == L.ENEMY) | (boards == L.BLOCKER)
    doors = (boards >= L.YDOOR) & (boards <= L.OTHER_DOOR)
    near = enemies | doors | items
    for _ in range(2):
        near |= (adjacent(near) > 0) & walk
    rim = np.ones(boards.shape[1:], dtype=bool)
    rim[1:-1, 1:-1] = False
    longest = np.zeros(len(boards), dtype=int)
    for axis in (1, 2):
        line = np.zeros(boards.shape[:2], dtype=int)
        for row in np.moveaxis(empty, axis, 0):
            line = (line + 1) * row
            longest = np.maximum(longest, line.max(1))
    ends = available & (degree == 1)
    return np.column_stack(
        (
            count(walls) / count(known).clip(1),
            count(walls & rim) / count(known & rim).clip(1),
            count(room) / area,
            count(empty & room) / count(room).clip(1),
            count(empty & corridor) / count(corridor).clip(1),
            count(items) / area,
            count(enemies) / area,
            count(doors) / area,
            count(empty) / area,
            longest,
            square_count(empty),
            square_count(walls),
            square_count(walk) * 100 / (boards.shape[1] - 1) ** 2,
            count(empty & ends) / count(ends).clip(1),
            count(empty & ~near) / area,
        )
    )


def match(boards, reference):
    error = np.abs(features(boards) - reference["target"]) / reference["scale"]
    focus = {"room_empty": 2.5, "corridor_empty": 2.5, "empty_run": 2.5, "doors": 2.0}
    weights = [focus.get(key, 1) for key in FIELDS]
    return np.exp(-np.average(np.minimum(error, 4), axis=1, weights=weights))
