"""Reject generated boards with crowding or excessive empty space."""

from functools import lru_cache

from . import labels as L


@lru_cache(maxsize=2)
def _windows(size):
    return [
        frozenset((x, y) for x in range(a, a + side) for y in range(b, b + side))
        for side in (3, 4, 5)
        for a in range(size - side + 1)
        for b in range(size - side + 1)
    ]


def _neighbors(cell, n):
    x, y = cell
    for a, b in ((x - 1, y), (x + 1, y), (x, y - 1), (x, y + 1)):
        if 0 <= a < n and 0 <= b < n:
            yield a, b


def _treasures(items, walls, gates, n):
    # A room packed with rewards behind a gate is a deliberate local pattern.
    barriers = walls | gates
    pending = items.copy()
    protected = set()
    while pending:
        room = {pending.pop()}
        stack = list(room)
        boundary = set()
        while stack:
            for p in _neighbors(stack.pop(), n):
                if p in pending:
                    stack.append(p)
                    room.add(p)
                    pending.remove(p)
                elif p not in room and p in barriers:
                    boundary.add(p)
        if not boundary & gates or len(room) < 4:
            continue
        approaches = {
            p for c in room for p in _neighbors(c, n) if p not in room and p not in boundary
        }
        if len(approaches) <= 1:
            protected.update(room)
    return protected


def _empty_run(ground, n):
    longest = 0
    for i in range(n):
        across = down = 0
        for j in range(n):
            across = across + 1 if (j, i) in ground else 0
            down = down + 1 if (i, j) in ground else 0
            longest = max(longest, across, down)
    return longest


def reasons(board):
    n = len(board)
    cells = {(x, y): value for y, row in enumerate(board.tolist()) for x, value in enumerate(row)}
    walls = {p for p, v in cells.items() if v == L.WALL}
    ground = {p for p, v in cells.items() if v == L.EMPTY}
    enemies = {p for p, v in cells.items() if v in (L.ENEMY, L.BLOCKER)}
    items = {p for p, v in cells.items() if L.YKEY <= v <= L.REWARD}
    gates = {p for p, v in cells.items() if L.YDOOR <= v <= L.OTHER_DOOR}
    occupied = {p for p, v in cells.items() if L.ENEMY <= v <= L.REWARD}
    walkable = {p for p, v in cells.items() if v != L.WALL}
    degree = {p: sum(q in walkable for q in _neighbors(p, n)) for p in walkable}
    corr_enemies = sum(
        1
        for x, y in enemies
        for a, b in ((x + 1, y), (x, y + 1))
        if (a, b) in enemies and (degree.get((x, y), 0) <= 2 or degree.get((a, b), 0) <= 2)
    )
    protected = _treasures(items, walls, gates, n)
    objects = occupied - protected
    broad = set()
    unused = set()
    peak = {9: 0, 16: 0, 25: 0}
    for window in _windows(n):
        area = len(window)
        if area == 9 and window <= ground:
            broad.update(window)
        if area == 16 and window <= walls:
            unused.update(window)
        hits = len(objects & window)
        if hits > peak[area] and not window & walls:
            peak[area] = hits
    neighbors = sum(sum(p in objects for p in _neighbors(c, n)) >= 2 for c in objects)
    run = _empty_run(ground, n)
    squares = sum(
        (x + 1, y) in ground and (x, y + 1) in ground and (x + 1, y + 1) in ground
        for x, y in ground
    )
    count = len(objects)
    tags = []
    area = n * n
    concentrated = (
        peak[9] == 9
        or (peak[9] >= 8 and (peak[9] >= count * 0.40 or count >= area * 0.33))
        or (peak[16] >= 13 and peak[16] >= count * 0.30)
        or peak[25] >= 18
    )
    clustered = (
        (count >= area * 0.25 and neighbors >= count * 0.55)
        or (count >= area * 0.36 and neighbors >= count * 0.45)
        or neighbors >= max(8, count * 0.80)
    )
    monster_wall = corr_enemies >= 6 or (len(enemies) >= 8 and corr_enemies >= len(enemies) * 0.45)
    if concentrated or clustered or monster_wall:
        tags.append("crowded")
    if (
        len(broad) + len(unused) >= area * 0.20
        or run >= 7
        or squares >= 4
        or (run >= 6 and squares >= 2)
    ):
        tags.append("empty")
    return tags
