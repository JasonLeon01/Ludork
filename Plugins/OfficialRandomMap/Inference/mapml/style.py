"""Compare designs across board sizes without storing any reference layouts."""

import numpy as np

from . import labels as L

# First eight values condition hybrid_v2 models. Legacy v0.1.0/v0.1.1 profiles use 15 fields.
FIELDS = (
    "wall",
    "rim_wall",
    "junctions",
    "room_empty",
    "corridor_empty",
    "items",
    "enemies",
    "corridor_enemy_adj",
    "doors",
    "empty",
    "empty_run",
    "empty_squares",
    "wall_squares",
    "open_squares",
    "empty_ends",
    "unserved",
    "corridor_actor_adj",
    "key_door_excess",
)
CONDITIONS = 8
LEGACY_FIELDS = (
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
LEGACY_CONDITIONS = 7
_FIELD_INDEX = {name: i for i, name in enumerate(FIELDS)}


def _adj_pairs(mask_a, mask_b, cond_a, cond_b, both=False):
    h_match = mask_a[:, :, :-1] & mask_b[:, :, 1:]
    v_match = mask_a[:, :-1, :] & mask_b[:, 1:, :]
    if both:
        h_cond = cond_a[:, :, :-1] & cond_b[:, :, 1:]
        v_cond = cond_a[:, :-1, :] & cond_b[:, 1:, :]
    else:
        h_cond = cond_a[:, :, :-1] | cond_b[:, :, 1:]
        v_cond = cond_a[:, :-1, :] | cond_b[:, 1:, :]
    return (h_match & h_cond).sum((1, 2)) + (v_match & v_cond).sum((1, 2))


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
    items = (boards >= L.YKEY) & (boards <= L.HP)
    all_items = (boards >= L.YKEY) & (boards <= L.REWARD)
    enemies = (boards == L.ENEMY) | (boards == L.BLOCKER)
    doors = (boards >= L.YDOOR) & (boards <= L.OTHER_DOOR)
    actors = enemies | all_items
    corr_enemy_adj = _adj_pairs(enemies, enemies, corridor, corridor, both=False) / area
    corr_actor_adj = _adj_pairs(actors, actors, corridor, corridor, both=True) / area

    total_keys = np.zeros(len(boards), dtype=np.float64)
    excess_keys = np.zeros(len(boards), dtype=np.float64)
    for k_lbl, d_lbl in ((L.YKEY, L.YDOOR), (L.BKEY, L.BDOOR), (L.RKEY, L.RDOOR)):
        kc = count(boards == k_lbl).astype(np.float64)
        dc = count(boards == d_lbl).astype(np.float64)
        total_keys += kc
        excess_keys += np.maximum(0.0, kc - dc) + np.where(dc == 0, 0.5 * kc, 0.0)
    key_door_excess = np.where(total_keys > 0, np.minimum(1.5, excess_keys / np.maximum(1.0, total_keys)), 0.0)

    near = enemies | doors | all_items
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
            corr_enemy_adj,
            count(doors) / area,
            count(empty) / area,
            longest,
            square_count(empty),
            square_count(walls),
            square_count(walk) * 100 / (boards.shape[1] - 1) ** 2,
            count(empty & ends) / count(ends).clip(1),
            count(empty & ~near) / area,
            corr_actor_adj,
            key_door_excess,
        )
    )


def match(boards, reference):
    metrics = features(boards)
    ref_fields = tuple(reference["fields"])
    if ref_fields != FIELDS:
        idx = [_FIELD_INDEX[key] for key in ref_fields]
        metrics = metrics[:, idx]
    error = np.abs(metrics - reference["target"]) / reference["scale"]
    focus = {
        "room_empty": 2.0,
        "corridor_empty": 2.0,
        "items": 2.5,
        "corridor_enemy_adj": 3.0,
        "corridor_actor_adj": 2.0,
        "key_door_excess": 2.5,
        "empty_run": 1.5,
        "doors": 1.8,
    }
    weights = [focus.get(key, 1.0) for key in ref_fields]
    return np.exp(-np.average(np.minimum(error, 4), axis=1, weights=weights))
