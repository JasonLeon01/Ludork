"""Build condition grids and sample masked maps in batches."""

import math
import random

import numpy as np
import torch

from . import labels as L
from .model import MASK, OPEN
from .quality import _door_mask, _doors_valid, gate_regions, guard_valid, keys_available, valid_terrain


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


def _fill_cosine(tokens, mask, labels, confidence, initial, rng, step, steps, conf_weight=0.35):
    if step == steps:
        return torch.where(mask, labels, tokens)
    priority = conf_weight * confidence + torch.rand(mask.shape, device=mask.device, generator=rng)
    order = priority.masked_fill(~mask, -1e6).flatten(1).argsort().argsort().view_as(tokens)
    frac = math.cos(0.5 * math.pi * step / steps)
    left = torch.floor(initial.float() * frac).long()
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


def _forward_cfg(model, tokens, strong, density, enemy, items, cfg_scale):
    if cfg_scale <= 1.0 or not getattr(model, "supports_cfg", False):
        return model(tokens, strong, density, enemy, items)
    b = len(tokens)
    drop = torch.cat(
        (
            torch.zeros(b, dtype=torch.bool, device=tokens.device),
            torch.ones(b, dtype=torch.bool, device=tokens.device),
        )
    )
    out = model(
        torch.cat((tokens, tokens), dim=0),
        torch.cat((strong, strong), dim=0),
        torch.cat((density, density), dim=0),
        torch.cat((enemy, enemy), dim=0) if enemy is not None else None,
        torch.cat((items, items), dim=0) if items is not None else None,
        drop_cond=drop,
    )
    t_c, t_u = out[0].chunk(2, dim=0)
    c_c, c_u = out[1].chunk(2, dim=0)
    e_c = out[2][:b]
    i_c = out[3][:b]
    return t_u + cfg_scale * (t_c - t_u), c_u + cfg_scale * (c_c - c_u), e_c, i_c


def _fold_palette_logits(content, indices, fold_empty_idx):
    """Fold unsupported special classes into EMPTY so softmax does not inflate basic pickups."""
    logits = content.index_select(-1, indices).clone()
    logits[..., 0] = torch.logsumexp(content.index_select(-1, fold_empty_idx), dim=-1)
    return logits


def _neighbor_counts(mask):
    p = torch.nn.functional.pad(mask.float().unsqueeze(1), (1, 1, 1, 1), value=0.0)
    return p[:, 0, :-2, 1:-1] + p[:, 0, 2:, 1:-1] + p[:, 0, 1:-1, :-2] + p[:, 0, 1:-1, 2:]


def _reconcile_keys(
    model, grids, strong, density, reserved, rng, temperature, palette, indices, fold_empty_idx, cfg_scale
):
    """Eliminate orphan keys (0 doors of that color) and trim excessive surplus keys via the model."""
    device = next(model.parameters()).device
    work_items = []
    for idx, grid in enumerate(grids):
        board = grid[0]
        if not valid_terrain(board) or not _door_mask(board).any():
            continue
        door_counts = [int((board == L.YDOOR + c).sum()) for c in range(3)]
        orphans = []
        excess = {}
        for c in range(3):
            k_pos = [int(p) for p in np.flatnonzero(board == L.YKEY + c) if not reserved.flat[p]]
            if not k_pos:
                continue
            if door_counts[c] == 0:
                orphans.extend(k_pos)
            elif len(k_pos) > door_counts[c] + 1:
                excess[c] = (door_counts[c] + 1, k_pos)
        if orphans or excess:
            work_items.append((idx, door_counts, orphans, excess))
    if not work_items:
        return

    b_idx = [w[0] for w in work_items]
    masked_tokens = torch.as_tensor(grids[b_idx, 0], dtype=torch.long, device=device)
    masked_enemy = torch.as_tensor(grids[b_idx, 1], dtype=torch.long, device=device)
    masked_items = torch.as_tensor(grids[b_idx, 2], dtype=torch.long, device=device)
    for local_i, (_, _, orphans, excess) in enumerate(work_items):
        positions = list(orphans)
        for _, k_pos in excess.values():
            positions.extend(k_pos)
        for pos in positions:
            y, x = divmod(pos, model.size)
            masked_tokens[local_i, y, x] = OPEN
            masked_items[local_i, y, x] = -1

    _, content, enemy_logits, item_logits = _forward_cfg(
        model,
        masked_tokens,
        strong[b_idx],
        density[b_idx],
        masked_enemy,
        masked_items,
        cfg_scale=min(cfg_scale, 1.25),
    )
    logits = _fold_palette_logits(content, indices, fold_empty_idx)
    # Never place doors in key reconciliation; suppress adjacent enemies in corridors.
    logits[..., 2:5] = -torch.inf
    walk = (masked_tokens != L.WALL).float()
    deg = _neighbor_counts(walk > 0.5)
    halls = deg < 3
    adj_en = _neighbor_counts((masked_tokens == L.ENEMY) | (masked_tokens == L.BLOCKER)) > 0.5
    logits[..., 1].sub_(2.5 * (halls & adj_en).float())

    # Prepare one sample with all keys forbidden (for trimming excess keys cleanly)
    # and one per-board sample with only orphan colors forbidden.
    no_key_logits = logits.clone()
    no_key_logits[..., 5:8] = -torch.inf
    empty_probs = no_key_logits.softmax(-1)[..., 0].cpu().numpy()
    no_key_choice = palette[_choose(no_key_logits, rng, temperature)].cpu().numpy()
    enemy_draw = _choose(enemy_logits, rng, temperature).cpu().numpy()
    hp_draw = _choose(item_logits, rng, temperature).cpu().numpy()
    gem_draw = _choose(item_logits[..., :3], rng, temperature).cpu().numpy()

    def _has_corridor_enemy_neighbor(board, y, x):
        s = board.shape[0]
        deg = sum(
            0 <= ny < s and 0 <= nx < s and board[ny, nx] != L.WALL
            for ny, nx in ((y - 1, x), (y + 1, x), (y, x - 1), (y, x + 1))
        )
        if deg > 2:
            return False
        return any(
            0 <= ny < s and 0 <= nx < s and board[ny, nx] in (L.ENEMY, L.BLOCKER)
            for ny, nx in ((y - 1, x), (y + 1, x), (y, x - 1), (y, x + 1))
        )

    for local_i, (idx, door_counts, orphans, excess) in enumerate(work_items):
        grid = grids[idx]
        board = grid[0]
        has_blocker = bool((board == L.BLOCKER).any())
        # 1. Replace every orphan key using model predictions (forbidding zero-door colors & doors).
        if orphans:
            orphan_logits = logits[local_i].clone()
            for c in range(3):
                if door_counts[c] == 0:
                    orphan_logits[..., 5 + c] = -torch.inf
            for c in range(3):
                if door_counts[c] > 0 and int((board == L.YKEY + c).sum()) >= door_counts[c] + 1:
                    orphan_logits[..., 5 + c] = -torch.inf
            rep_board = palette[_choose(orphan_logits, rng, temperature)].cpu().numpy()
            for pos in orphans:
                y, x = divmod(pos, model.size)
                lbl = int(rep_board[y, x])
                if lbl == L.ENEMY and _has_corridor_enemy_neighbor(board, y, x):
                    lbl = L.EMPTY
                board[y, x] = lbl
                grid[1, y, x] = int(enemy_draw[local_i, y, x]) if lbl == L.ENEMY else -1
                if lbl == L.HP:
                    grid[2, y, x] = int(hp_draw[local_i, y, x])
                elif lbl in (L.ATK, L.DEF):
                    grid[2, y, x] = int(gem_draw[local_i, y, x])
                else:
                    grid[2, y, x] = -1

        # 2. Trim excess keys for active door colors while preserving keys_available & guard_valid.
        for c, (cap, k_pos) in excess.items():
            ordered = sorted(
                k_pos, key=lambda p: float(empty_probs[local_i, p // model.size, p % model.size]), reverse=True
            )
            current = int((board == L.YKEY + c).sum())
            for pos in ordered:
                if current <= cap:
                    break
                y, x = divmod(pos, model.size)
                if board[y, x] != L.YKEY + c:
                    continue
                lbl = int(no_key_choice[local_i, y, x])
                if lbl == L.ENEMY and _has_corridor_enemy_neighbor(board, y, x):
                    lbl = L.EMPTY
                board[y, x] = lbl
                if keys_available(board) and _doors_valid(board) and (not has_blocker or guard_valid(board)):
                    grid[1, y, x] = int(enemy_draw[local_i, y, x]) if lbl == L.ENEMY else -1
                    if lbl == L.HP:
                        grid[2, y, x] = int(hp_draw[local_i, y, x])
                    elif lbl in (L.ATK, L.DEF):
                        grid[2, y, x] = int(gem_draw[local_i, y, x])
                    else:
                        grid[2, y, x] = -1
                    current -= 1
                else:
                    board[y, x] = L.YKEY + c


def _sample_legacy(model, anchors_np, blockers, seed, temperature=1.0, *, template=None, contextual=False):
    """Exact original sampling path for legacy CNN baseline checkpoints."""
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
        seen = ((tokens != MASK) & rim).sum((1, 2))
        occupied = ((tokens == L.WALL) & rim).sum((1, 2))
        bias = 4 * (density[:, 1] * seen - occupied) / (seen + 4)
        terrain[..., 1].add_(bias[:, None, None] * rim)
        classes = _choose(terrain, rng, temperature)
        confidence = terrain.log_softmax(-1).gather(-1, classes[..., None]).squeeze(-1)
        labels = torch.where(classes == 1, L.WALL, OPEN)
        tokens = _fill(tokens, tokens == MASK, labels, confidence, initial, rng, step, 16)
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
            current = content.log_softmax(-1)[..., L.BLOCKER - 1 : L.RDOOR]
            scores = torch.where((tokens == OPEN)[..., None], current, scores)
        logits = content.index_select(-1, indices)
        for region, goal in ((rooms, density[:, 3]), (halls, density[:, 4])):
            committed = region & (tokens != OPEN)
            count = committed.sum((1, 2))
            blank = (committed & (tokens == L.EMPTY)).sum((1, 2))
            correction = 5 * (goal * count - blank) / (count + 3)
            logits[..., 0].add_(region * correction[:, None, None])
        choice = _choose(logits, rng, temperature)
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


@torch.inference_mode()
def sample(model, anchors_np, blockers, seed, temperature=1.0, *, template=None, contextual=False):
    if not getattr(model, "supports_cfg", False):
        return _sample_legacy(
            model, anchors_np, blockers, seed, temperature, template=template, contextual=contextual
        )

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

    # Phase 1: 16-step terrain diffusion without artificial global wall bias; slightly lower
    # temperature sharpens 4-way corridor connectivity while preserving full layout diversity.
    initial = (tokens == MASK).sum((1, 2), keepdim=True)
    rim = model.rim > 0
    terrain_steps = 16
    terrain_temp = 0.80 * temperature
    for step in range(1, terrain_steps + 1):
        terrain = _forward_cfg(model, tokens, strong, density, None, None, cfg_scale=1.0)[0]
        seen_rim = ((tokens != MASK) & rim).sum((1, 2))
        occ_rim = ((tokens == L.WALL) & rim).sum((1, 2))
        rim_bias = 3.5 * (density[:, 1] * seen_rim - occ_rim) / (seen_rim + 4)
        terrain[..., 1].add_(rim_bias[:, None, None] * rim)

        classes = _choose(terrain, rng, terrain_temp)
        confidence = terrain.log_softmax(-1).gather(-1, classes[..., None]).squeeze(-1)
        labels = torch.where(classes == 1, L.WALL, OPEN)
        tokens = _fill(tokens, tokens == MASK, labels, confidence, initial, rng, step, terrain_steps)

    # Phase 2: 24-step checkerboard parity-alternating content diffusion.
    # No two 4-adjacent cells are ever committed in the same forward pass.
    palette = torch.tensor(
        [L.EMPTY, L.ENEMY, L.YDOOR, L.BDOOR, L.RDOOR, L.YKEY, L.BKEY, L.RKEY, L.ATK, L.DEF, L.HP],
        device=device,
    )
    indices = (palette - 1).clamp_min(0)
    # Fold EMPTY (0), OTHER_DOOR (6), WEAPON (13), ARMOR (14), REWARD (15) into EMPTY.
    fold_empty_idx = torch.tensor(
        [0, L.OTHER_DOOR - 1, L.WEAPON - 1, L.ARMOR - 1, L.REWARD - 1], device=device
    )

    s = model.size
    ys = torch.arange(s, device=device)[:, None]
    xs = torch.arange(s, device=device)[None, :]
    parity_grid = ((ys + xs) % 2)[None, :, :]
    init_parity = [
        ((tokens == OPEN) & (parity_grid == p)).sum((1, 2), keepdim=True) for p in (0, 1)
    ]

    degree = _neighbor_counts(tokens != L.WALL)
    rooms = (tokens == OPEN) & (degree >= 3)
    halls = (tokens == OPEN) & (degree < 3)
    narrow = (tokens == OPEN) & (degree == 2)
    area_open = (tokens == OPEN)

    enemy = torch.full_like(tokens, -1)
    items = enemy.clone()
    guards = np.any(blockers)
    content_steps = 24
    half_steps = content_steps // 2
    cfg_scale = 1.0

    for step in range(1, content_steps + 1):
        _, content, enemy_logits, item_logits = _forward_cfg(
            model, tokens, strong, density, enemy, items, cfg_scale=cfg_scale
        )
        current_scores = content.log_softmax(-1)[..., L.BLOCKER - 1 : L.RDOOR]
        if step == 1:
            scores = current_scores
            door_noise = torch.empty_like(scores[..., 1:]).exponential_(generator=rng).log_()
            if guards:
                guard_noise = torch.empty_like(scores[..., 0]).exponential_(generator=rng).log_()
        else:
            scores = torch.where((tokens == OPEN)[..., None], current_scores, scores)

        logits = _fold_palette_logits(content, indices, fold_empty_idx)

        # Online closed-loop guidance for room/corridor vacancy, non-key pickups, HP share, and enemies.
        for region, goal in ((rooms, density[:, 3]), (halls, density[:, 4])):
            committed = region & (tokens != OPEN)
            count = committed.sum((1, 2))
            blank = (committed & (tokens == L.EMPTY)).sum((1, 2))
            correction = 4.0 * (goal * count - blank) / (count + 4)
            logits[..., 0].add_(region * correction[:, None, None])

        committed_all = area_open & (tokens != OPEN)
        cnt_all = committed_all.sum((1, 2))
        # Apply pickup budget control to gems+HP only (never starve keys; Phase 4 reconciles keys).
        nonkey_goal = (density[:, 5] * 0.78).clamp_min(0.06)
        comm_nonkey = (committed_all & (tokens >= L.ATK) & (tokens <= L.HP)).sum((1, 2))
        nonkey_corr = 4.0 * (nonkey_goal * cnt_all - comm_nonkey) / (cnt_all + 5)
        logits[..., 8:11].add_(area_open[..., None] * nonkey_corr[:, None, None, None])

        # Keep HP potions balanced against ATK/DEF gems (~55% of non-key pickups at most).
        hp_goal = nonkey_goal * 0.52
        comm_hp = (committed_all & (tokens == L.HP)).sum((1, 2))
        hp_corr = 3.0 * (hp_goal * cnt_all - comm_hp) / (cnt_all + 5)
        logits[..., 10].add_(area_open * hp_corr.clamp_max(0.5)[:, None, None])

        comm_enemies = (committed_all & (tokens == L.ENEMY)).sum((1, 2))
        enemy_corr = 3.0 * (density[:, 6] * cnt_all - comm_enemies) / (cnt_all + 5)
        logits[..., 1].add_(area_open * enemy_corr[:, None, None])

        # Soft local corridor spacing reinforcement aligned with parity decoding.
        adj_enemy = _neighbor_counts((tokens == L.ENEMY) | (tokens == L.BLOCKER))
        logits[..., 1].sub_(2.6 * (halls & (adj_enemy >= 1)).float())
        adj_actor = _neighbor_counts(
            (tokens == L.ENEMY) | (tokens == L.BLOCKER) | ((tokens >= L.YKEY) & (tokens <= L.HP))
        )
        logits[..., 5:11].sub_(0.8 * (narrow & (adj_actor >= 2)).float()[..., None])

        choice = _choose(logits, rng, temperature)
        probs = logits.log_softmax(-1)
        chosen_conf = probs.gather(-1, choice[..., None]).squeeze(-1)
        non_empty_bonus = (choice != 0).float() * 0.15
        confidence = 0.25 * chosen_conf + non_empty_bonus

        p = (step - 1) % 2
        p_step = (step + 1) // 2
        eligible = (tokens == OPEN) & (parity_grid == p)
        new = _fill_cosine(
            tokens, eligible, palette[choice], confidence, init_parity[p], rng, p_step, half_steps, conf_weight=0.20
        )
        commit = eligible & (new != OPEN)
        enemy = torch.where(
            commit & (new == L.ENEMY), _choose(enemy_logits, rng, temperature), enemy
        )
        item_logits[..., 3].masked_fill_(new != L.HP, -1e6)
        items = torch.where(
            commit & (new >= L.ATK) & (new <= L.HP), _choose(item_logits, rng, temperature), items
        )
        tokens = new

    # Phase 3: Parity-safe resampling of proposed door cells (so rejected doors don't collide).
    proposed = (tokens >= L.YDOOR) & (tokens <= L.RDOOR)
    budgets = proposed.sum((1, 2)).cpu().tolist()
    tokens = tokens.masked_fill(proposed, OPEN)
    for p in (0, 1):
        slot_mask = proposed & (parity_grid == p)
        if not slot_mask.any():
            continue
        _, content, enemy_logits, item_logits = _forward_cfg(
            model, tokens, strong, density, enemy, items, cfg_scale=1.0
        )
        current_scores = content.log_softmax(-1)[..., L.BLOCKER - 1 : L.RDOOR]
        scores = torch.where(slot_mask[..., None], current_scores, scores)
        logits = _fold_palette_logits(content, indices, fold_empty_idx)
        logits[..., 2:5] = -torch.inf
        adj_enemy = _neighbor_counts((tokens == L.ENEMY) | (tokens == L.BLOCKER))
        logits[..., 1].sub_(2.6 * (halls & (adj_enemy >= 1)).float())
        replacements = palette[_choose(logits, rng, temperature)]
        tokens = torch.where(slot_mask, replacements, tokens)
        enemy = torch.where(
            slot_mask & (tokens == L.ENEMY), _choose(enemy_logits, rng, temperature), enemy
        )
        item_logits[..., 3].masked_fill_(tokens != L.HP, -1e6)
        items = torch.where(
            slot_mask & (tokens >= L.ATK) & (tokens <= L.HP),
            _choose(item_logits, rng, temperature),
            items,
        )

    door_logits = scores[..., 1:] - 0.35 * door_noise
    if guards:
        priority = scores[..., 0] - 0.45 * guard_noise
        positions = priority.flatten(1).argsort(descending=True)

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

    # Phase 4: Reconcile orphan and severely excess keys conditioned on final placed doors.
    _reconcile_keys(
        model,
        grids,
        strong,
        density,
        reserved,
        rng,
        temperature,
        palette,
        indices,
        fold_empty_idx,
        cfg_scale,
    )
    return grids
