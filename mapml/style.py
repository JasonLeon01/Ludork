"""Compare designs across board sizes without storing any reference layouts."""

import numpy as np

from . import labels as L

# First eight values condition the model. The remaining values measure layout fit.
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
_FIELD_INDEX = {name: i for i, name in enumerate(FIELDS)}
_MIN_SCALE = np.array(
    [
        0.04, 0.08, 0.06, 0.12, 0.10, 0.045, 0.05, 0.015,
        0.04, 0.07, 1.0, 1.0, 1.0, 2.0, 0.10, 0.02, 0.04, 0.15,
    ]
)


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
    # Supported palette pickups (keys, atk/def gems, healing); excludes special rewards.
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


def profile(data, name, size_counts=None):
    q1, median, q3 = np.percentile(data, [25, 50, 75], axis=0)
    out = dict(
        work=name,
        examples=len(data),
        fields=list(FIELDS),
        target=median.tolist(),
        scale=np.maximum(_MIN_SCALE, q3 - q1).tolist(),
    )
    if size_counts is not None:
        out["size_counts"] = {str(k): int(v) for k, v in size_counts.items()}
    return out


def distance(metrics, reference, *, rank=False):
    ref_fields = tuple(reference["fields"])
    if ref_fields != FIELDS:
        idx = [_FIELD_INDEX[key] for key in ref_fields]
        metrics = metrics[:, idx]
    error = np.abs(metrics - reference["target"]) / reference["scale"]
    error = np.minimum(error, 4)
    if rank:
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
        return np.average(error, axis=1, weights=[focus.get(key, 1.0) for key in ref_fields])
    return error.mean(1)


def conditions(data, item_scale=1.0):
    # Vary vacancy around clean central profiles without oversampling cramped layouts.
    pooled = data[:, :CONDITIONS]
    q1, center, q3 = np.percentile(pooled, [25, 50, 75], axis=0)
    scale = np.maximum(q3 - q1, _MIN_SCALE[:CONDITIONS])
    result = []
    for percentile in (40, 55, 70):
        target = center.copy()
        target[3:5] = np.percentile(pooled[:, 3:5], percentile, axis=0)
        delta = (pooled - target) / scale
        nearest = np.argsort((delta * delta).sum(1))[: min(9, len(data))]
        row = np.median(pooled[nearest], axis=0).tolist()
        if item_scale != 1.0:
            freed = row[5] * (1.0 - item_scale)
            row[5] *= item_scale
            row[3] = min(0.92, row[3] + freed * 0.65)
            row[4] = min(0.85, row[4] + freed * 0.85)
        row[7] = min(row[7], 0.004)
        result.append(row)
    return result


def adapt_profile(reference, group_boards, size, item_scale=1.0):
    """Adapt a style profile to the target board size and calibrate item/spacing targets."""
    if reference is None:
        return None
    adapted = {
        k: (list(v) if isinstance(v, list) else dict(v) if isinstance(v, dict) else v)
        for k, v in reference.items()
    }
    adapted["densities"] = [list(row) for row in reference["densities"]]
    target = list(adapted["target"])
    scale = list(adapted["scale"])

    # If the style work has fewer than 25 floors of this board size, adapt wall & rim_wall
    # toward this group's natural proportions rather than stretching 11x11 walls to 13x13.
    size_counts = reference.get("size_counts") or {}
    if len(group_boards) and size_counts.get(str(size), 0) < 25:
        gfeat = features(group_boards)
        gq1, gmed, gq3 = np.percentile(gfeat[:, :2], [25, 50, 75], axis=0)
        for idx in (0, 1):
            target[idx] = float(gmed[idx])
            scale[idx] = float(max(_MIN_SCALE[idx], gq3[idx] - gq1[idx]))
            for row in adapted["densities"]:
                row[idx] = float(gmed[idx])

    if item_scale != 1.0:
        freed = target[5] * (1.0 - item_scale)
        target[5] = float(target[5] * item_scale)
        target[3] = float(min(0.92, target[3] + freed * 0.65))
        target[4] = float(min(0.85, target[4] + freed * 0.85))
        target[9] = float(min(0.85, target[9] + freed))
        for row in adapted["densities"]:
            row_freed = row[5] * (1.0 - item_scale)
            row[5] = float(row[5] * item_scale)
            row[3] = float(min(0.92, row[3] + row_freed * 0.65))
            row[4] = float(min(0.85, row[4] + row_freed * 0.85))

    # Encourage clean corridor spacing and balanced key-to-door stock.
    target[7] = float(min(target[7], 0.004))
    target[17] = float(min(target[17], 0.15))
    for row in adapted["densities"]:
        row[7] = float(min(row[7], 0.004))

    adapted["target"] = target
    adapted["scale"] = scale
    adapted["item_scale"] = float(item_scale)
    return adapted
