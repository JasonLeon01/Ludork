"""Search for a survivable four-way route on a single generated floor."""

from heapq import heappop, heappush
from random import Random

from . import labels as L
from .h5 import read_object
from .items import ItemTable
from .presentation import _PICKUPS, _roster
from .quality import _neighbors


def pickup_values(project):
    table = ItemTable(read_object(project / "items.js"), read_object(project / "data.js"))
    values = {}
    for label, (_, _, ids) in _PICKUPS.items():
        amounts = []
        for ident in ids:
            kind, amount = table.pickup(ident, 1)
            if kind != label or amount is None or not amount.is_integer():
                raise ValueError(f"Expected a static integer increase for {ident} at floor ratio 1")
            amounts.append(int(amount))
        values[label] = amounts
    return values


def _positions(mask):
    while mask:
        bit = mask & -mask
        yield bit.bit_length() - 1
        mask ^= bit


def _regions(size, start, goal, free, obstacles):
    """Precompute the tiles and next obstacles exposed by clearing each obstacle."""
    left = sum(1 << (y * size) for y in range(size))
    right = left << (size - 1)
    exposed = {}
    frontier = {}
    for pos in _positions(obstacles | (1 << start)):
        area = 1 << pos
        while True:
            adjacent = (
                (area << size) | (area >> size) | ((area & ~left) >> 1) | ((area & ~right) << 1)
            )
            delta = adjacent & free & ~area
            if not delta:
                break
            area |= delta
        exposed[pos] = area
        frontier[pos] = adjacent & obstacles & ~area

    # Rank the frontier by remaining obstacles to the goal, ignoring combat costs.
    queue = [pos for pos, area in exposed.items() if area & (1 << goal)]
    distance = dict.fromkeys(queue, 0)
    for pos in queue:
        for nxt in _positions(frontier[pos]):
            if nxt not in distance:
                distance[nxt] = distance[pos] + 1
                queue.append(nxt)
    return exposed, frontier, distance


def _walk(route, area, targets, neighbors):
    """Append a shortest walk to the nearest target. Ties follow neighbour order."""
    queue = [route[-1]]
    previous = {route[-1]: None}
    for pos in queue:
        if targets & (1 << pos):
            steps = []
            while previous[pos] is not None:
                steps.append(pos)
                pos = previous[pos]
            route.extend(reversed(steps))
            return
        for nxt in neighbors[pos]:
            if nxt not in previous and area & (1 << nxt):
                previous[nxt] = pos
                queue.append(nxt)
    raise RuntimeError("Cannot reconstruct a reachable step")


def _route(size, start, goal, path, exposed, pickups):
    # Pickups never hurt and walking is free. Collect each accessible one before
    # taking the next fight or opening a door. Stop on first reaching the goal.
    route = [start]
    area = exposed[start]
    neighbors = _neighbors(size)
    for pos in path:
        while available := pickups & area:
            _walk(route, area, available, neighbors)
            pickups &= ~(1 << route[-1])
        _walk(route, area | (1 << pos), 1 << pos, neighbors)
        area |= exposed[pos]
    _walk(route, area, 1 << goal, neighbors)
    return route


def _endpoints(case, size, board):
    if case["portals"]:
        points, labels = case["portals"][:2], (L.PORTAL, L.PORTAL)
    else:
        points, labels = case["down"][:1] + case["up"][:1], (L.DOWN, L.UP)
    if len(points) != 2 or points[0] == points[1]:
        raise ValueError("Expected distinct start and goal coordinates")
    positions = []
    for (x, y), label in zip(points, labels, strict=True):
        if not (0 <= x < size and 0 <= y < size) or board[y * size + x] != label:
            raise ValueError("Start or goal does not match the generated map")
        positions.append(y * size + x)
    return positions


def simulate(grid, case, hero, enemies, values, budget):
    if grid is None:
        return dict(status="no_map", expanded=0)
    size = len(grid[0])
    if len(grid) != 3 or not size or any(
        len(plane) != size or any(len(row) != size for row in plane) for plane in grid
    ):
        raise ValueError("Expected three square planes of equal size")
    board = [label for row in grid[0] for label in row]
    start, goal = _endpoints(case, size, board)
    roster = _roster(enemies, hero, Random(case["seed"]), None, L.BLOCKER in board)
    free = obstacles = pickups = 0
    keys = [0, 0, 0]
    doors = [0, 0, 0]
    monsters = {}
    boosts = {}
    for pos, label in enumerate(board):
        bit = 1 << pos
        y, x = divmod(pos, size)
        if label == L.WALL:
            continue
        if label in (L.ENEMY, L.BLOCKER):
            rank = "!" if label == L.BLOCKER else grid[1][y][x]
            monsters[pos] = roster[rank]
            obstacles |= bit
        elif L.YDOOR <= label <= L.RDOOR:
            doors[label - L.YDOOR] |= bit
            obstacles |= bit
        else:
            free |= bit
            if label in values:
                rank = grid[2][y][x]
                if rank not in range(len(values[label])):
                    raise ValueError(f"Unknown pickup tier at ({x}, {y})")
                boosts[pos] = values[label][rank]
                pickups |= bit
            elif L.YKEY <= label <= L.RKEY:
                keys[label - L.YKEY] |= bit
                pickups |= bit
            elif label not in (L.EMPTY, L.DOWN, L.UP, L.PORTAL):
                raise ValueError(f"Unsupported tile at ({x}, {y})")

    exposed, frontier, distance = _regions(size, start, goal, free, obstacles)
    initial = exposed[start]
    # A reachable region determines all collected boosts, spent keys and cleared
    # fights. Among routes to the same region, only the least damage can help.
    best = {initial: 0}
    pending = [(0, 0, (), initial, frontier[start])]
    expanded = 0
    while pending:
        _, damage, path, area, options = heappop(pending)
        if damage != best[area]:
            continue
        if area & (1 << goal):
            route = _route(size, start, goal, path, exposed, pickups)
            healing = sum(boosts[pos] for pos in set(route) if board[pos] == L.HP)
            return dict(
                status="solved",
                expanded=expanded,
                damage=damage,
                remaining_hp=hero["hp"] + healing - damage,
                route=[[pos % size, pos // size] for pos in route],
                fights=[monsters[pos]["id"] for pos in path if pos in monsters],
            )
        if expanded == budget:
            return dict(status="exhausted", expanded=expanded)
        expanded += 1
        hp, atk, defense = hero["hp"] - damage, hero["atk"], hero["pdef"]
        for pos in _positions(area & pickups):
            if board[pos] == L.ATK:
                atk += boosts[pos]
            elif board[pos] == L.DEF:
                defense += boosts[pos]
            elif board[pos] == L.HP:
                hp += boosts[pos]
        for pos in _positions(options):
            if pos not in distance:
                continue
            cost = 0
            if pos in monsters:
                enemy = monsters[pos]
                hit = atk - enemy["pdef"]
                if hit <= 0:
                    continue
                cost = ((enemy["maxhp"] - 1) // hit) * max(0, enemy["atk"] - defense)
                if cost >= hp:
                    continue
            else:
                color = board[pos] - L.YDOOR
                if (area & keys[color]).bit_count() <= (area & doors[color]).bit_count():
                    continue
            reached = area | exposed[pos]
            total = damage + cost
            if reached in best and total >= best[reached]:
                continue
            best[reached] = total
            following = (options | frontier[pos]) & ~reached
            heappush(pending, (distance[pos], total, path + (pos,), reached, following))
    return dict(status="unsolved", expanded=expanded)
