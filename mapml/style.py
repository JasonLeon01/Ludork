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
_MIN_SCALE = np.array(
    [0.04, 0.08, 0.06, 0.12, 0.10, 0.055, 0.05, 0.04, 0.07, 1, 1, 1, 2, 0.1, 0.02]
)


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


def profile(data, name):
    q1, median, q3 = np.percentile(data, [25, 50, 75], axis=0)
    return dict(
        work=name,
        examples=len(data),
        fields=list(FIELDS),
        target=median.tolist(),
        scale=np.maximum(_MIN_SCALE, q3 - q1).tolist(),
    )


def distance(metrics, reference, *, rank=False):
    error = np.abs(metrics - reference["target"]) / reference["scale"]
    error = np.minimum(error, 4)
    if rank:
        # Two layouts can have the same total vacancy but very different empty stretches.
        focus = {"room_empty": 2.5, "corridor_empty": 2.5, "empty_run": 2.5, "doors": 2.0}
        return np.average(error, axis=1, weights=[focus.get(key, 1) for key in FIELDS])
    return error.mean(1)


def conditions(data):
    # Vary vacancy independently of the board's wall fraction. Select real, paired
    # statistics close to the center so that room and hall targets stay consistent.
    pooled = data[:, :CONDITIONS]
    q1, center, q3 = np.percentile(pooled, [25, 50, 75], axis=0)
    scale = np.maximum(q3 - q1, _MIN_SCALE[:CONDITIONS])
    result = []
    for percentile in (25, 50, 65):
        target = center.copy()
        target[3:5] = np.percentile(pooled[:, 3:5], percentile, axis=0)
        delta = (pooled - target) / scale
        nearest = np.argsort((delta * delta).sum(1))[: min(9, len(data))]
        result.append(np.median(pooled[nearest], axis=0).tolist())
    return result
