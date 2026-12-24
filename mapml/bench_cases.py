"""Frozen request strata. All coordinates use the editor's local (x, y) convention."""

from hashlib import sha256
from random import Random

import numpy as np

from . import labels as L

GROUPS = ("regular_11", "regular_13", "bigmap_11", "bigmap_13")
SCENARIOS = (
    "automatic", "fixed", "multiple", "edge", "locked_walls", "locked_ground", "reserved", "mixed"
)


def cases(group, seeds, suite):
    from .sampling import anchors

    kind, side = group.split("_")
    n = int(side)
    mid, end = n // 2, n - 1
    for scenario in SCENARIOS:
        for blocker in (False, True):
            for index in range(seeds):
                name = f"{suite}/{group}/{scenario}/{int(blocker)}/{index}"
                seed = int.from_bytes(sha256(name.encode()).digest()[:4], "little") % 2147483646 + 1
                if scenario == "automatic":
                    board = anchors(kind, n, Random(seed))
                    up, down, portals = (
                        np.argwhere(board == label)[:, ::-1].tolist() for label in (L.UP, L.DOWN, L.PORTAL)
                    )
                else:
                    start, goal = [1, end - 1], [end - 1, 1]
                    if kind == "bigmap":
                        start, goal = [0, mid], [end, mid]
                    if scenario == "edge":
                        start, goal = [0, 1], [mid, end]
                    if kind == "regular":
                        up, down, portals = [goal], [start], []
                        if scenario == "multiple":
                            (up if index % 2 == 0 else down).append([end - 1, end - 1])
                    else:
                        up, down, portals = [], [], [start, goal]
                        if scenario == "multiple":
                            portals.append([mid, 0])
                yield dict(
                    id=name,
                    scenario=scenario,
                    seed=seed,
                    blocker=blocker,
                    up=up,
                    down=down,
                    portals=portals,
                    lockedWalls=[[2, 3], [2, 4]] if scenario in ("locked_walls", "mixed") else [],
                    lockedGround=[[mid, 1], [mid, 2]] if scenario in ("locked_ground", "mixed") else [],
                    reserved=[[mid, mid]] if scenario in ("reserved", "mixed") else [],
                )


def inputs(group, case):
    from .model import MASK, OPEN

    kind, side = group.split("_")
    size = int(side)
    grid = np.zeros((size, size), dtype=np.int16)
    template = np.full_like(grid, MASK)
    if type(case["blocker"]) is not bool or type(case["seed"]) is not int or not 0 < case["seed"] < 2**31:
        raise ValueError("Expected boolean blocker and positive 31-bit seed")
    if kind == "regular":
        if not case["up"] or not case["down"] or case["portals"]:
            raise ValueError("Regular cases require resolved stairs only")
    elif len(case["portals"]) < 2 or case["up"] or case["down"]:
        raise ValueError("Bigmap cases require at least two resolved portals only")
    for key, value in (
        ("lockedWalls", L.WALL), ("lockedGround", OPEN), ("reserved", L.EMPTY),
        ("up", L.UP), ("down", L.DOWN), ("portals", L.PORTAL),
    ):
        for x, y in case[key]:
            if not all(type(v) is int and 0 <= v < size for v in (x, y)):
                raise ValueError(f"Invalid {key} coordinate in {case['id']}")
            if template[y, x] != MASK and not (template[y, x] == OPEN and value != OPEN):
                raise ValueError(f"Overlapping locks in {case['id']}")
            template[y, x] = value
            if value in (L.UP, L.DOWN, L.PORTAL):
                grid[y, x] = value
    return grid, template
