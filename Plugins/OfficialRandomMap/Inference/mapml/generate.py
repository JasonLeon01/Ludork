"""Weight-only MapML generation for the editor's selected region."""

import random

import numpy as np
import torch

from . import labels as L
from . import style
from .model import MASK, OPEN, build_model
from .quality import select
from .sampling import sample

GROUPS = ("regular_11", "regular_13", "bigmap_11", "bigmap_13")
CANDIDATES = 128


@torch.inference_mode()
def load(runs, group):
    kind, size = group.split("_")
    size = int(size)
    path = runs / group / "best.pt"
    if not path.is_file():
        raise ValueError(f"Missing checkpoint for {group}.")
    state = torch.load(path, map_location="cpu", weights_only=True)
    config = state["network"]
    if state["kind"] != kind or config["size"] != size:
        raise ValueError(f"Checkpoint does not match {group}.")
    arch = config.get("arch", "cnn_v1")
    expected_conds = style.CONDITIONS if arch == "hybrid_v2" else style.LEGACY_CONDITIONS
    expected_fields = style.FIELDS if arch == "hybrid_v2" else style.LEGACY_FIELDS
    conditions = np.asarray(config["densities"], dtype=float)
    profile = state.get("style")
    if not isinstance(profile, dict):
        raise ValueError(f"Missing style profile for {group}. Use weights trained with --style-work.")
    if (
        conditions.shape != (3, expected_conds)
        or not np.isfinite(conditions).all()
        or tuple(profile.get("fields") or ()) != expected_fields
        or "target" not in profile
        or "scale" not in profile
        or any(np.shape(profile[k]) != (len(expected_fields),) for k in ("target", "scale"))
        or not np.isfinite(profile["target"]).all()
        or not np.isfinite(profile["scale"]).all()
        or not (np.asarray(profile["scale"]) > 0).all()
    ):
        raise ValueError(f"Invalid layout statistics for {group}.")
    device = "cuda" if torch.cuda.is_available() else "cpu"
    model = build_model(config)
    model = model.to(device) if arch == "hybrid_v2" else model.to(device, memory_format=torch.channels_last)
    model.load_state_dict(state["weights"], strict=True)
    model.eval()
    tokens = torch.full((1, size, size), MASK, dtype=torch.long, device=device)
    scores = model(tokens, torch.tensor([False], device=device), model.densities[:1])
    if not all(torch.isfinite(head).all() for head in scores):
        raise ValueError(f"Invalid model output for {group}.")
    return model, profile


def _mask(request, key, size):
    mask = np.zeros((size, size), dtype=bool)
    points = request.get(key, [])
    if not isinstance(points, list):
        raise ValueError(f"Expected a list of {key} coordinates.")
    for point in points:
        if not isinstance(point, list) or len(point) != 2 or any(
            type(v) is not int or not 0 <= v < size for v in point
        ):
            raise ValueError(f"Invalid {key} coordinate for a {size}x{size} region.")
        x, y = point
        if mask[y, x]:
            raise ValueError(f"Duplicate {key} coordinate at ({x},{y}).")
        mask[y, x] = True
    return mask


def anchors(request, size, rng):
    grid = np.zeros((size, size), dtype=np.int16)
    walls = _mask(request, "lockedWalls", size)
    ground = _mask(request, "lockedGround", size)
    reserved = _mask(request, "reserved", size)
    if (walls & (ground | reserved)).any():
        raise ValueError("A locked wall overlaps a required open cell.")
    unavailable = walls | reserved
    for key, label in (("up", L.UP), ("down", L.DOWN), ("portals", L.PORTAL)):
        mask = _mask(request, key, size)
        if (mask & (unavailable | (grid != L.EMPTY))).any():
            raise ValueError("Overlapping entrance, locked wall or reserved cell.")
        grid[mask] = label

    if request["group"].startswith("bigmap"):
        if ((grid == L.UP) | (grid == L.DOWN)).any():
            raise ValueError("Big maps use portals instead of stairs.")
        if not (grid == L.PORTAL).any():
            edge = range(1, size - 1)
            sides = [
                [(x, y) for y in edge if not unavailable[y, x]] for x in (0, size - 1)
            ] + [
                [(x, y) for x in edge if not unavailable[y, x]] for y in (0, size - 1)
            ]
            available = [side for side in sides if side]
            if len(available) < 2:
                raise ValueError("Not enough free edges for automatic portals.")
            for side in rng.sample(available, 2):
                x, y = rng.choice(side)
                grid[y, x] = L.PORTAL
    else:
        if (grid == L.PORTAL).any():
            raise ValueError("Regular maps use stairs instead of portals.")
        for label in (L.UP, L.DOWN):
            if (grid == label).any():
                continue
            choices = np.argwhere((grid == L.EMPTY) & ~unavailable)
            if not len(choices):
                raise ValueError("Not enough space for automatic stairs.")
            used = np.argwhere(grid)
            far = [p for p in choices if (np.abs(p - used).sum(axis=1) >= size // 2).all()]
            y, x = rng.choice(far or choices)
            grid[y, x] = label
    template = np.full_like(grid, MASK)
    template[walls] = L.WALL
    template[ground] = OPEN
    template[reserved] = L.EMPTY
    template[grid != L.EMPTY] = grid[grid != L.EMPTY]
    return grid, template


def generate(runs, request):
    group = request.get("group")
    if group not in GROUPS:
        raise ValueError("Unknown model group.")
    seed = request.get("seed")
    if type(seed) is not int or not 0 < seed < 2**64:
        raise ValueError("Expected a positive 64-bit seed.")
    blocker = request.get("blocker", False)
    if type(blocker) is not bool:
        raise ValueError("Expected a boolean blocker flag.")
    size = int(group.split("_")[1])
    if not torch.cuda.is_available():
        torch.set_num_threads(min(torch.get_num_threads(), 4 if size == 11 else 6))
    locks, template = anchors(request, size, random.Random(seed))
    model, profile = load(runs, group)
    grids = sample(model, template, blocker, seed, CANDIDATES)
    walls = grids[:, 0] == L.WALL
    compatible = ((template != L.WALL) | walls) & ((template != OPEN) | ~walls)
    grid, passed = select(
        grids[compatible.all((1, 2))], locks, template == L.EMPTY, blocker, profile
    )
    return dict(
        success=True,
        group=group,
        seed=seed,
        candidates=len(grids),
        passed=passed,
        grid=grid.tolist(),
        up=np.argwhere(locks == L.UP)[:, ::-1].tolist(),
        down=np.argwhere(locks == L.DOWN)[:, ::-1].tolist(),
        portals=np.argwhere(locks == L.PORTAL)[:, ::-1].tolist(),
    )
