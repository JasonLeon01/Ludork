"""Per-request checks for the editor's generation policy and independent layout metrics."""

from collections import Counter
from random import Random

import numpy as np

from . import labels as L
from . import quality, style
from .screening import generated_layout, reasons

CANDIDATES = 128


def _failure(board, anchors, blocker, reserved):
    if np.any((board < L.EMPTY) | (board > L.PORTAL)):
        return "label"
    if not np.array_equal(np.where(board >= L.UP, board, L.EMPTY), anchors):
        return "entrance"
    if not quality.valid_terrain(board):
        return "terrain"
    if np.count_nonzero(board == L.BLOCKER) != int(blocker):
        return "missing_or_extra_blocker"
    if not quality._doors_valid(board):
        return "door_or_key"
    if blocker and not quality.guard_valid(board):
        return "blocker_route"
    if not ((board >= L.YKEY) & (board <= L.REWARD)).any():
        return "no_pickups"
    tags = reasons(generated_layout(board))
    if tags:
        return "+".join(tags)
    if reserved is not None:
        closed = board.copy()
        closed[quality._door_mask(board)] = L.WALL
        starts = np.flatnonzero((board == L.DOWN) | (board == L.PORTAL))
        if (quality._steps(closed, starts, blocked=True)[reserved] < 0).any():
            return "reserved_unreachable"
    return None


def _terrain_keys(walls):
    views = np.stack([np.rot90(a, i, axes=(1, 2)) for a in (walls, walls[:, ::-1]) for i in range(4)])
    packed = np.packbits(views.reshape(8, len(walls), -1), axis=-1)
    return [min(view.tobytes() for view in row) for row in packed.transpose(1, 0, 2)]


def _corridors(walk):
    longest = np.zeros(len(walk), dtype=int)
    covered = np.zeros(len(walk), dtype=int)
    counts = []
    for grid in (walk, walk.transpose(0, 2, 1)):
        padded = np.pad(grid, ((0, 0), (1, 1), (0, 0)))
        narrow = grid & ~padded[:, :-2] & ~padded[:, 2:]
        edges = np.diff(narrow.astype(np.int8), axis=2, prepend=0, append=0)
        rows, _, starts = np.nonzero(edges == 1)
        ends = np.nonzero(edges == -1)[2]
        lengths = ends - starts
        np.maximum.at(longest, rows, lengths)
        long = lengths >= 6
        counts.append(np.bincount(rows[long], minlength=len(grid)))
        np.add.at(covered, rows[long], lengths[long])
    across, down = counts
    return dict(
        long_corridors=across + down,
        multi_corridor=across + down >= 3,
        parallel_corridors=(across >= 2) | (down >= 2),
        longest_corridor=longest,
        corridor_share=covered / walk.sum((1, 2)).clip(1),
    )


def _actor_spacing_metrics(boards):
    ee_both, ee_either, orphan, surplus, it_per_en = [], [], [], [], []
    for b in boards:
        eb, ee, orp, sur = quality._corridor_spacing_and_keys(b)
        ee_both.append(eb)
        ee_either.append(ee)
        orphan.append(orp)
        surplus.append(sur)
        n_it = int(((b >= L.YKEY) & (b <= L.HP)).sum())
        n_en = max(1, int(((b == L.ENEMY) | (b == L.BLOCKER)).sum()))
        it_per_en.append(n_it / n_en)
    ee_both = np.asarray(ee_both, dtype=float)
    ee_either = np.asarray(ee_either, dtype=float)
    return dict(
        corridor_enemy_both_pairs=ee_both,
        corridor_enemy_either_pairs=ee_either,
        corridor_enemy_any=(ee_either > 0).astype(float),
        orphan_key_rate=np.asarray(orphan, dtype=float),
        excess_key_rate=np.asarray(surplus, dtype=float),
        items_per_enemy=np.asarray(it_per_en, dtype=float),
    )


def _rank_metrics(grids):
    board, enemy, pickup = grids.transpose(1, 0, 2, 3)
    strong = (board == L.ENEMY) & (enemy >= 3)
    near = (board >= L.ATK) & (board <= L.HP) & (pickup >= 2)
    for _ in range(2):
        p = np.pad(near, ((0, 0), (1, 1), (1, 1)))
        near |= (board != L.WALL) & (
            p[:, 1:-1, :-2] | p[:, 1:-1, 2:] | p[:, :-2, 1:-1] | p[:, 2:, 1:-1]
        )
    out = {
        "strong_enemies": strong.sum((1, 2)),
        "strong_near_high_pickup": (strong & near).sum((1, 2)),
    }
    for label, key, plane, tiers in (
        (L.ENEMY, "enemy", enemy, 5),
        (L.ATK, "attack", pickup, 3),
        (L.DEF, "defense", pickup, 3),
        (L.HP, "healing", pickup, 4),
    ):
        cells = board == label
        if (cells & ((plane < 0) | (plane >= tiers))).any():
            raise ValueError(f"Out-of-range {key} rank")
        for k in range(tiers):
            out[f"{key}_rank_{k}"] = (cells & (plane == k)).sum((1, 2))
    return out


def _guarded(board):
    reward = (board.ravel() >= L.ATK) & (board.ravel() <= L.HP)
    return any((lost & reward).any() for _, lost in quality.gate_regions(board, quality._door_mask(board)))


def evaluate(case, anchors, grids, profile):
    """Apply the same hard checks and 70/30 tie-breaking order as the editor."""
    boards = grids[:, 0]
    if grids.shape != (CANDIDATES, 3, *anchors.shape):
        raise ValueError("Unexpected candidate batch shape")
    compatible = np.ones(len(grids), dtype=bool)
    for key in ("lockedWalls", "lockedGround", "reserved"):
        for x, y in case[key]:
            cells = boards[:, y, x]
            if key == "reserved":
                compatible &= cells == L.EMPTY
            elif key == "lockedWalls":
                compatible &= cells == L.WALL
            else:
                compatible &= cells != L.WALL
    reserved = [y * len(anchors) + x for x, y in case["reserved"]] or None
    failed = Counter()
    valid = []
    for slot, board in enumerate(boards):
        reason = _failure(board, anchors, case["blocker"], reserved) if compatible[slot] else "locked"
        if reason is None:
            valid.append(slot)
        else:
            failed[reason] += 1

    result = dict(
        **case,
        passed=len(valid),
        failures=dict(failed),
        unique=0,
        selected=None,
        sample=None,
        candidate_metrics=None,
        selected_metrics=None,
    )
    if not valid:
        return result
    passed = grids[valid]
    boards = passed[:, 0]
    features = style.features(boards)
    placement = np.array([quality.placement_score(b) for b in boards])
    scores = 0.70 * np.exp(-style.distance(features, profile, rank=True)) + 0.30 * placement
    selected = int(scores.argmax())
    sampled = Random(case["seed"] ^ 0xF9E3).randrange(len(valid))
    keys = _terrain_keys(boards == L.WALL)
    metrics = {key: features[:, i] for i, key in enumerate(style.FIELDS)}
    metrics.update(_corridors(boards != L.WALL))
    metrics.update(_actor_spacing_metrics(boards))
    metrics.update(_rank_metrics(passed))
    metrics["guarded_reward"] = np.array([_guarded(b) for b in boards])
    result.update(
        unique=len(set(keys)),
        selected=passed[selected].tolist(),
        selected_index=valid[selected],
        selected_terrain=keys[selected].hex(),
        sample=passed[sampled].tolist(),
        sample_index=valid[sampled],
        candidate_metrics={name: float(values.mean()) for name, values in metrics.items()},
        selected_metrics={name: float(values[selected]) for name, values in metrics.items()},
    )
    return result


def nearest(board, reference):
    """Compare selected semantic layouts against the same packed, frozen gallery."""
    variants = [np.rot90(a, k) for a in (board, board[::-1]) for k in range(4)]
    sample = quality._pack(np.stack(variants))[:, :, :, None]
    known = sample[0] & reference[0, :, None, :]
    diff = sample[1] ^ reference[1, :, None, :]
    for i in range(2, 6):
        diff |= sample[i] ^ reference[i, :, None, :]
    compared = np.bitwise_count(known).sum(axis=0, dtype=np.uint16)
    different = np.bitwise_count(diff & known).sum(axis=0, dtype=np.uint16)
    if not compared.any():
        return None
    distance = different / np.where(compared, compared, 1)
    distance[compared == 0] = np.inf
    pos = np.unravel_index(distance.argmin(), distance.shape)
    return dict(
        index=int(pos[1]),
        compared=int(compared[pos]),
        differences=int(different[pos]),
        distance=float(distance[pos]),
    )
