"""Check map constraints and rank valid placements without a training corpus."""

from functools import lru_cache
from math import exp

import numpy as np

from . import style
from .screening import reasons
from .labels import (
    ATK,
    BLOCKER,
    DEF,
    DOWN,
    EMPTY,
    ENEMY,
    HP,
    OTHER_DOOR,
    PORTAL,
    RDOOR,
    REWARD,
    RKEY,
    UP,
    WALL,
    YDOOR,
    YKEY,
)


@lru_cache(maxsize=4)
def _neighbors(size):
    return [
        [
            y * size + x
            for x, y in ((c - 1, r), (c + 1, r), (c, r - 1), (c, r + 1))
            if 0 <= x < size and 0 <= y < size
        ]
        for r in range(size)
        for c in range(size)
    ]


def _steps(board, starts, blocked=False):
    """Four-way distances. Ordinary fights and door costs are outside this check."""
    neighbors = _neighbors(board.shape[0])
    cells = board.ravel().tolist()
    distance = [-1] * len(cells)
    queue = list(starts)
    for pos in queue:
        distance[pos] = 0
    for pos in queue:
        for other in neighbors[pos]:
            if (
                distance[other] < 0
                and cells[other] != WALL
                and not (blocked and cells[other] == BLOCKER)
            ):
                distance[other] = distance[pos] + 1
                queue.append(other)
    return np.asarray(distance)


def footprint(maps):
    """Count usable rim cells once, excluding fixed exits and unknown cells."""
    usable = (maps >= EMPTY) & (maps < UP) & (maps != WALL)
    sides = np.stack((usable[:, 0], usable[:, -1], usable[:, :, 0], usable[:, :, -1]), axis=1)
    edge = sides[:, :2].sum((1, 2)) + sides[:, 2:, 1:-1].sum((1, 2))
    active_sides = (sides[:, :, 1:-1].sum(2) >= 3).sum(1)
    return edge, active_sides


def full_size(maps):
    edge, sides = footprint(maps)
    return (edge * 3 >= 4 * (maps.shape[-1] - 1)) & (sides >= 3)


def _door_mask(board):
    return (board >= YDOOR) & (board <= OTHER_DOOR)


def gate_regions(board, candidates):
    """Find straight one-cell gates that cut off loot even with all other doors open."""
    starts = np.flatnonzero(board >= UP)
    reachable = _steps(board, starts) >= 0
    loot = (board.ravel() >= YKEY) & (board.ravel() <= REWARD)
    walk = np.pad(board != WALL, 1)
    horizontal = walk[1:-1, 2:] & walk[1:-1, :-2] & ~walk[:-2, 1:-1] & ~walk[2:, 1:-1]
    vertical = walk[:-2, 1:-1] & walk[2:, 1:-1] & ~walk[1:-1, 2:] & ~walk[1:-1, :-2]
    closed = board.copy()
    for pos in np.flatnonzero(candidates & (horizontal | vertical)):
        closed.flat[pos] = WALL
        lost = reachable & (_steps(closed, starts) < 0)
        closed.flat[pos] = board.flat[pos]
        lost[pos] = False
        if (lost & loot).any():
            yield pos, lost


def keys_available(board):
    """Check the stock of each colour reachable with all gates and the blocker closed."""
    closed = board.copy()
    closed[_door_mask(board)] = WALL
    starts = np.flatnonzero((board == DOWN) | (board == PORTAL))
    free = _steps(closed, starts, blocked=True) >= 0
    supply = np.bincount(board.ravel()[free], minlength=RKEY + 1)
    need = np.bincount(board.ravel(), minlength=RDOOR + 1)
    return bool((supply[YKEY : RKEY + 1] >= need[YDOOR : RDOOR + 1]).all())


def _doors_valid(board):
    mask = _door_mask(board)
    if not mask.any() or (board == OTHER_DOOR).any():
        return False
    regions = list(gate_regions(board, mask))
    if len(regions) != mask.sum() or any((area & mask.ravel()).any() for _, area in regions):
        return False
    return keys_available(board)


def valid(board, anchors, blocker: bool) -> bool:
    """Check the locked cells, exact blocker count and eventual and current routes."""
    board, anchors = np.asarray(board), np.asarray(anchors)
    if board.ndim != 2 or board.shape[0] != board.shape[1] or anchors.shape != board.shape:
        return False
    if np.any((board < EMPTY) | (board > PORTAL)) or np.count_nonzero(board == BLOCKER) != int(blocker):
        return False
    if not np.array_equal(np.where(board >= UP, board, EMPTY), anchors):
        return False
    if not valid_terrain(board) or not _doors_valid(board):
        return False
    return not blocker or guard_valid(board)


def valid_terrain(board):
    if not full_size(board[None])[0]:
        return False
    portals = np.flatnonzero(board == PORTAL)
    up, down = np.flatnonzero(board == UP), np.flatnonzero(board == DOWN)
    if len(portals):
        if len(up) or len(down):
            return False
        start = portals[:1]
    else:
        if not len(up) or not len(down):
            return False
        start = down[:1]
    eventual = _steps(board, start)
    if (eventual[board.ravel() != WALL] < 0).any():
        return False
    if len(portals) == 2:
        (y1, x1), (y2, x2) = np.argwhere(board == PORTAL)
        if max(abs(y1 - y2), abs(x1 - x2)) == len(board) - 1 and eventual[portals[1]] == len(board) - 1:
            return False
    return True


def guard_valid(board):
    """The proposed blocker is the only change to an otherwise connected board."""
    portals = np.flatnonzero(board == PORTAL)
    down, up = np.flatnonzero(board == DOWN), np.flatnonzero(board == UP)
    starts, exits = (portals[:1], portals) if len(portals) else (down, up)
    rewards = np.flatnonzero((board >= YKEY) & (board <= REWARD))
    current = _steps(board, starts, blocked=True)
    if len(up) > 1 or len(down) > 1:
        if not (current[exits] >= 0).any():
            return False
        reached = _steps(board, starts[:1], blocked=True)
        return bool((reached[np.flatnonzero(board >= YKEY)] < 0).any())
    return bool((current[exits] >= 0).all() and (current[rewards] < 0).any())


def _corridor_spacing_and_keys(board):
    walk = board != WALL
    pad = np.pad(walk, 1)
    deg = (
        pad[:-2, 1:-1].astype(np.int8)
        + pad[2:, 1:-1]
        + pad[1:-1, :-2]
        + pad[1:-1, 2:]
    )
    corr = walk & (board < UP) & (deg <= 2)
    enemies = (board == ENEMY) | (board == BLOCKER)
    ee_h = enemies[:, :-1] & enemies[:, 1:]
    ee_v = enemies[:-1, :] & enemies[1:, :]
    ee_both = int((ee_h & corr[:, :-1] & corr[:, 1:]).sum() + (ee_v & corr[:-1, :] & corr[1:, :]).sum())
    ee_either = int((ee_h & (corr[:, :-1] | corr[:, 1:])).sum() + (ee_v & (corr[:-1, :] | corr[1:, :])).sum())

    total_keys = orphan_keys = surplus_keys = 0
    for k_lbl, d_lbl in ((YKEY, YDOOR), (YKEY + 1, YDOOR + 1), (RKEY, RDOOR)):
        kc = int((board == k_lbl).sum())
        dc = int((board == d_lbl).sum())
        total_keys += kc
        if dc == 0:
            orphan_keys += kc
        surplus_keys += max(0, kc - dc)
    denom = max(1, total_keys)
    return ee_both, ee_either, orphan_keys / denom, surplus_keys / denom


def placement_score(board):
    """Rank useful branches, variety, corridor spacing, key balance and routes across the floor."""
    regions = list(gate_regions(board, _door_mask(board)))
    treasure = (board.ravel() >= ATK) & (board.ravel() <= REWARD)
    rooms = sum(lost.sum() >= 3 and (lost & treasure).any() for _, lost in regions)
    palette = np.unique(board)
    variety = np.mean([label in palette for label in (ENEMY, ATK, DEF, HP)])
    edge, sides = footprint(board[None])
    perimeter = min(1, edge[0] / (2.5 * len(board))) * sides[0] / 4
    base = (
        0.35 * min(1, rooms / 3) + 0.20 * min(1, len(regions) / 4) + 0.20 * variety + 0.25 * perimeter
    )
    ee_both, ee_either, orphan_ratio, surplus_ratio = _corridor_spacing_and_keys(board)
    spacing = exp(-0.45 * ee_both - 0.25 * ee_either)
    key_fit = exp(-1.5 * orphan_ratio - 0.7 * surplus_ratio)
    score = 0.70 * base + 0.20 * spacing + 0.10 * key_fit
    portals = np.flatnonzero(board == PORTAL)
    if len(portals) == 2:
        distance = _steps(board, portals[:1], blocked=True)[portals[1]]
        direct = np.abs(np.diff(np.argwhere(board == PORTAL), axis=0)).sum()
        score = 0.75 * score + 0.25 * min(1, (distance - direct) / 6)
    return score


def select(grids, anchors, reserved, blocker, profile):
    passed = []
    for grid in grids:
        board = grid[0]
        if (board[reserved] != EMPTY).any() or not valid(board, anchors, blocker):
            continue
        if not ((board >= YKEY) & (board <= REWARD)).any() or reasons(board):
            continue
        if reserved.any():
            closed = board.copy()
            closed[_door_mask(board)] = WALL
            starts = np.flatnonzero((board == DOWN) | (board == PORTAL))
            if (_steps(closed, starts, blocked=True)[reserved.ravel()] < 0).any():
                continue
        passed.append(grid)
    if not passed:
        raise ValueError("No valid layout found. Try another seed or change the entrances.")
    boards = np.stack([grid[0] for grid in passed])
    placement = np.array([placement_score(board) for board in boards])
    scores = 0.70 * style.match(boards, profile) + 0.30 * placement
    return passed[int(scores.argmax())], len(passed)
