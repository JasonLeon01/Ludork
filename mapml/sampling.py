"""Build condition grids and sample masked maps in batches."""

import random

import numpy as np
import torch

from . import labels as L
from .model import MASK, OPEN
from .quality import gate_regions, guard_valid, keys_available, valid_terrain


def anchors(kind, size, rng, up=(), down=(), portals=()):
    grid = np.zeros((size, size), dtype=np.int16)

    def lock(point, label):
        x, y = point
        if not 0 <= x < size or not 0 <= y < size or grid[y, x]:
            raise ValueError(f"Invalid or overlapping entrance {point} on {size}x{size}")
        grid[y, x] = label

    if kind == "bigmap":
        if up or down:
            raise ValueError("Use --portals for bigmap")
        if not portals:
            ports = []
            for side in rng.sample(range(4), 2):
                k = rng.randrange(1, size - 1)
                ports.append(((0, k), (size - 1, k), (k, 0), (k, size - 1))[side])
            portals = ports
        for point in portals:
            lock(point, L.PORTAL)
    else:
        if portals:
            raise ValueError("Use --up and --down for regular")
        for points, label in ((up, L.UP), (down, L.DOWN)):
            for point in points:
                lock(point, label)
        for label in (L.UP, L.DOWN):
            if (grid == label).any():
                continue
            choices = [(x, y) for y in range(size) for x in range(size) if not grid[y, x]]
            if not choices:
                raise ValueError("No space for the other staircase")
            used = np.argwhere(grid)
            far = [
                (x, y) for x, y in choices if all(abs(x - i) + abs(y - j) >= size // 2 for j, i in used)
            ]
            lock(rng.choice(far or choices), label)
    return grid


def evaluation_conditions(kind, size, seed, count=64):
    rng = random.Random(seed)
    groups = []
    for i in range(count):
        if kind == "regular" and i % 4 in (2, 3):
            coords = rng.sample([(x, y) for y in range(size) for x in range(size)], 2)
            groups.append(
                anchors(
                    kind, size, rng, up=coords if i % 4 == 2 else (), down=coords if i % 4 == 3 else ()
                )
            )
        else:
            groups.append(anchors(kind, size, rng))
    return np.stack(groups), np.arange(count) % 2 == 1


def _choose(logits, rng, temperature):
    # Gumbel max, with a separate random stream so validation never changes the training sequence.
    noise = torch.empty_like(logits).exponential_(generator=rng).log_()
    return (logits - temperature * noise).argmax(-1)


def _fill(tokens, mask, labels, confidence, initial, rng, step, steps):
    # Commit the most confident predictions with noise to vary the filling order.
    if step == steps:
        return torch.where(mask, labels, tokens)
    priority = 0.12 * confidence + torch.rand(mask.shape, device=mask.device, generator=rng)
    order = priority.masked_fill(~mask, -1e6).flatten(1).argsort().argsort().view_as(tokens)
    left = (initial * (steps - step)) // steps
    keep = order < tokens.shape[1] ** 2 - mask.sum((1, 2), keepdim=True) + left
    return torch.where(mask & ~keep, labels, tokens)


def _doors(grid, logits, budget, reserved):
    """Use the model's proposed door count and colour logits only on real gates."""
    board = grid[0]
    if not budget:
        return
    options = ((board == L.EMPTY) | (board == L.ENEMY)) & ~reserved
    slots = []
    for pos, region in gate_regions(board, options):
        if region[board.ravel() == L.BLOCKER].any():
            continue
        for color, score in enumerate(logits[pos]):
            slots.append((float(score) + float(board.flat[pos] == L.EMPTY), pos, color, region))
    # Keep gates independent and leave matching keys accessible on the open side.
    taken = np.zeros(board.size, dtype=bool)
    for _, pos, color, region in sorted(slots, key=lambda s: s[0], reverse=True):
        if taken[pos] or (taken & region).any():
            continue
        original = board.flat[pos]
        board.flat[pos] = L.YDOOR + color
        if not keys_available(board):
            board.flat[pos] = original
            continue
        grid[1].flat[pos] = -1
        taken |= region
        taken[pos] = True
        budget -= 1
        if not budget:
            break


@torch.inference_mode()
def sample(model, anchors_np, blockers, seed, temperature=1.0, *, template=None, contextual=False):
    device = next(model.parameters()).device
    rng = torch.Generator(device=device).manual_seed(seed)
    strong = torch.as_tensor(blockers, dtype=torch.bool, device=device)
    density = model.densities[
        torch.randint(len(model.densities), (len(strong),), device=device, generator=rng)
    ]
    if template is None:
        locks = torch.as_tensor(anchors_np, dtype=torch.long, device=device)
        tokens = locks.masked_fill(locks == L.EMPTY, MASK)
        reserved = np.zeros((model.size, model.size), dtype=bool)
    else:
        if template.shape != (model.size, model.size):
            raise ValueError("Expected a single template matching the model size")
        tokens = torch.as_tensor(template, dtype=torch.long, device=device).expand(len(strong), -1, -1)
        reserved = template == L.EMPTY
    initial = (tokens == MASK).sum((1, 2), keepdim=True)
    rim = model.rim > 0
    for step in range(1, 17):
        terrain = model(tokens, strong, density)[0]
        # Gently correct drift during sampling, without drawing a fixed border pattern.
        seen = ((tokens != MASK) & rim).sum((1, 2))
        occupied = ((tokens == L.WALL) & rim).sum((1, 2))
        bias = 4 * (density[:, 1] * seen - occupied) / (seen + 4)
        terrain[..., 1].add_(bias[:, None, None] * rim)
        classes = _choose(terrain, rng, temperature)
        confidence = terrain.log_softmax(-1).gather(-1, classes[..., None]).squeeze(-1)
        labels = torch.where(classes == 1, L.WALL, OPEN)
        tokens = _fill(tokens, tokens == MASK, labels, confidence, initial, rng, step, 16)
    # Map the content head to the categories supported by the reference roster.
    palette = torch.tensor(
        [L.EMPTY, L.ENEMY, L.YDOOR, L.BDOOR, L.RDOOR, L.YKEY, L.BKEY, L.RKEY, L.ATK, L.DEF, L.HP],
        device=device,
    )
    indices = (palette - 1).clamp_min(0)
    initial = (tokens == OPEN).sum((1, 2), keepdim=True)
    walk = (tokens != L.WALL).float().unsqueeze(1)
    pad = torch.nn.functional.pad(walk, (1, 1, 1, 1))
    degree = pad[:, 0, 1:-1, :-2] + pad[:, 0, 1:-1, 2:] + pad[:, 0, :-2, 1:-1] + pad[:, 0, 2:, 1:-1]
    rooms = (tokens == OPEN) & (degree >= 3)
    halls = (tokens == OPEN) & (degree < 3)
    enemy = torch.full_like(tokens, -1)
    items = enemy.clone()
    guards = np.any(blockers)
    for step in range(1, 13):
        _, content, enemy_logits, item_logits = model(tokens, strong, density, enemy, items)
        if step == 1:
            scores = content.log_softmax(-1)[..., L.BLOCKER - 1 : L.RDOOR]
            door_noise = torch.empty_like(scores[..., 1:]).exponential_(generator=rng).log_()
            if guards:
                guard_noise = torch.empty_like(scores[..., 0]).exponential_(generator=rng).log_()
        elif contextual:
            # The network is supervised only where content is still hidden.
            current = content.log_softmax(-1)[..., L.BLOCKER - 1 : L.RDOOR]
            scores = torch.where((tokens == OPEN)[..., None], current, scores)
        logits = content.index_select(-1, indices)
        # Adjust vacancy on committed positions, separately for rooms and corridors.
        for region, goal in ((rooms, density[:, 3]), (halls, density[:, 4])):
            committed = region & (tokens != OPEN)
            count = committed.sum((1, 2))
            blank = (committed & (tokens == L.EMPTY)).sum((1, 2))
            correction = 5 * (goal * count - blank) / (count + 3)
            logits[..., 0].add_(region * correction[:, None, None])
        choice = _choose(logits, rng, temperature)
        # A frequent empty class should not win the order in which cells are frozen.
        confidence = torch.zeros_like(tokens, dtype=logits.dtype)
        new = _fill(tokens, tokens == OPEN, palette[choice], confidence, initial, rng, step, 12)
        commit = (tokens == OPEN) & (new != OPEN)
        enemy = torch.where(
            commit & (new == L.ENEMY), _choose(enemy_logits, rng, temperature), enemy
        )
        item_logits[..., 3].masked_fill_(new != L.HP, -1e6)
        items = torch.where(
            commit & (new >= L.ATK) & (new <= L.HP), _choose(item_logits, rng, temperature), items
        )
        tokens = new
    # The door head proposes a budget. Reconsider those cells in their completed
    # surroundings before placing legal gates, so unused proposals do not become holes.
    proposed = (tokens >= L.YDOOR) & (tokens <= L.RDOOR)
    budgets = proposed.sum((1, 2)).cpu().tolist()
    _, content, enemy_logits, item_logits = model(
        tokens.masked_fill(proposed, OPEN), strong, density, enemy, items
    )
    if contextual:
        current = content.log_softmax(-1)[..., L.BLOCKER - 1 : L.RDOOR]
        scores = torch.where(proposed[..., None], current, scores)
    door_logits = scores[..., 1:] - 0.35 * door_noise
    if guards:
        priority = scores[..., 0] - 0.45 * guard_noise
        positions = priority.flatten(1).argsort(descending=True)
    logits = content.index_select(-1, indices)
    logits[..., 2:5] = -torch.inf
    replacements = palette[_choose(logits, rng, temperature)]
    tokens = torch.where(proposed, replacements, tokens)
    enemy = torch.where(
        proposed & (tokens == L.ENEMY), _choose(enemy_logits, rng, temperature), enemy
    )
    item_logits[..., 3].masked_fill_(tokens != L.HP, -1e6)
    items = torch.where(
        proposed & (tokens >= L.ATK) & (tokens <= L.HP),
        _choose(item_logits, rng, temperature),
        items,
    )
    grids = torch.stack((tokens, enemy, items), 1).short().cpu().numpy()
    order = positions.cpu().numpy() if guards else None
    door_scores = door_logits.flatten(1, 2).cpu().numpy()
    for i, grid in enumerate(grids):
        board = grid[0]
        if not valid_terrain(board):
            continue
        if blockers[i]:
            for pos in order[i]:
                cell = board.flat[pos]
                if reserved.flat[pos] or cell not in (L.ENEMY, L.EMPTY):
                    continue
                board.flat[pos] = L.BLOCKER
                if guard_valid(board):
                    grid[1].flat[pos] = -1
                    break
                board.flat[pos] = cell
        _doors(grid, door_scores[i], budgets[i], reserved)
    return grids
