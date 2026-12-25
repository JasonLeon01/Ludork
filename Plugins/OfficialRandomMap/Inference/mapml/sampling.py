"""Build condition grids and sample masked maps in batches."""

import math

import numpy as np
import torch

from . import labels as L
from .model import MASK, OPEN
from .quality import _door_mask, _doors_valid, gate_regions, guard_valid, keys_available, valid_terrain


def _choose(logits, rng, temperature=1.0):
    noise = torch.empty_like(logits).exponential_(generator=rng).log_()
    return (logits - temperature * noise).argmax(-1)


def _fill(tokens, mask, labels, confidence, initial, rng, step, steps):
    if step == steps:
        return torch.where(mask, labels, tokens)
    priority = 0.12 * confidence + torch.rand(mask.shape, device=mask.device, generator=rng)
    order = priority.masked_fill(~mask, -1e6).flatten(1).argsort().argsort().view_as(tokens)
    left = (initial * (steps - step)) // steps
    keep = order < tokens.shape[1] ** 2 - mask.sum((1, 2), keepdim=True) + left
    return torch.where(mask & ~keep, labels, tokens)


def _fill_cosine(tokens, mask, labels, confidence, initial, rng, step, steps, conf_weight=0.20):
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


def _fold_palette_logits(content, indices, fold_empty_idx):
    logits = content.index_select(-1, indices).clone()
    logits[..., 0] = torch.logsumexp(content.index_select(-1, fold_empty_idx), dim=-1)
    return logits


def _neighbor_counts(mask):
    p = torch.nn.functional.pad(mask.float().unsqueeze(1), (1, 1, 1, 1), value=0.0)
    return p[:, 0, :-2, 1:-1] + p[:, 0, 2:, 1:-1] + p[:, 0, 1:-1, :-2] + p[:, 0, 1:-1, 2:]


def _reconcile_keys(
    model, grids, strong, density, reserved, rng, palette, indices, fold_empty_idx
):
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

    _, content, enemy_logits, item_logits = model(
        masked_tokens, strong[b_idx], density[b_idx], masked_enemy, masked_items
    )
    logits = _fold_palette_logits(content, indices, fold_empty_idx)
    logits[..., 2:5] = -torch.inf
    walk = (masked_tokens != L.WALL).float()
    deg = _neighbor_counts(walk > 0.5)
    halls = deg < 3
    adj_en = _neighbor_counts((masked_tokens == L.ENEMY) | (masked_tokens == L.BLOCKER)) > 0.5
    logits[..., 1].sub_(2.5 * (halls & adj_en).float())

    no_key_logits = logits.clone()
    no_key_logits[..., 5:8] = -torch.inf
    empty_probs = no_key_logits.softmax(-1)[..., 0].cpu().numpy()
    no_key_choice = palette[_choose(no_key_logits, rng)].cpu().numpy()
    enemy_draw = _choose(enemy_logits, rng).cpu().numpy()
    hp_draw = _choose(item_logits, rng).cpu().numpy()
    gem_draw = _choose(item_logits[..., :3], rng).cpu().numpy()

    def _has_corridor_enemy_neighbor(board, y, x):
        s = board.shape[0]
        d = sum(
            0 <= ny < s and 0 <= nx < s and board[ny, nx] != L.WALL
            for ny, nx in ((y - 1, x), (y + 1, x), (y, x - 1), (y, x + 1))
        )
        if d > 2:
            return False
        return any(
            0 <= ny < s and 0 <= nx < s and board[ny, nx] in (L.ENEMY, L.BLOCKER)
            for ny, nx in ((y - 1, x), (y + 1, x), (y, x - 1), (y, x + 1))
        )

    for local_i, (idx, door_counts, orphans, excess) in enumerate(work_items):
        grid = grids[idx]
        board = grid[0]
        has_blocker = bool((board == L.BLOCKER).any())
        if orphans:
            orphan_logits = logits[local_i].clone()
            for c in range(3):
                if door_counts[c] == 0:
                    orphan_logits[..., 5 + c] = -torch.inf
            for c in range(3):
                if door_counts[c] > 0 and int((board == L.YKEY + c).sum()) >= door_counts[c] + 1:
                    orphan_logits[..., 5 + c] = -torch.inf
            rep_board = palette[_choose(orphan_logits, rng)].cpu().numpy()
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


def _sample_legacy(model, template, blocker, seed, count):
    device = next(model.parameters()).device
    rng = torch.Generator(device=device).manual_seed(seed)
    tokens = torch.as_tensor(template, dtype=torch.long, device=device).expand(count, -1, -1)
    strong = torch.full((count,), blocker, dtype=torch.bool, device=device)
    density = model.densities[
        torch.randint(len(model.densities), (count,), device=device, generator=rng)
    ]
    reserved = template == L.EMPTY
    initial = (tokens == MASK).sum((1, 2), keepdim=True)
    rim = model.rim > 0
    for step in range(1, 17):
        terrain = model(tokens, strong, density)[0]
        seen = ((tokens != MASK) & rim).sum((1, 2))
        occupied = ((tokens == L.WALL) & rim).sum((1, 2))
        bias = 4 * (density[:, 1] * seen - occupied) / (seen + 4)
        terrain[..., 1].add_(bias[:, None, None] * rim)
        classes = _choose(terrain, rng)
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
    for step in range(1, 13):
        _, content, enemy_logits, item_logits = model(tokens, strong, density, enemy, items)
        if step == 1:
            door_logits = content.log_softmax(-1)[..., L.YDOOR - 1 : L.RDOOR]
            door_logits = (
                door_logits
                - 0.35 * torch.empty_like(door_logits).exponential_(generator=rng).log_()
            )
        if step == 1 and blocker:
            weights = content.log_softmax(-1)[..., L.BLOCKER - 1]
            priority = weights - 0.45 * torch.empty_like(weights).exponential_(generator=rng).log_()
            positions = priority.flatten(1).argsort(descending=True)
        logits = content.index_select(-1, indices)
        for region, goal in ((rooms, density[:, 3]), (halls, density[:, 4])):
            committed = region & (tokens != OPEN)
            filled = committed.sum((1, 2))
            blank = (committed & (tokens == L.EMPTY)).sum((1, 2))
            correction = 5 * (goal * filled - blank) / (filled + 3)
            logits[..., 0].add_(region * correction[:, None, None])
        choice = _choose(logits, rng)
        confidence = torch.zeros_like(tokens, dtype=logits.dtype)
        new = _fill(tokens, tokens == OPEN, palette[choice], confidence, initial, rng, step, 12)
        commit = (tokens == OPEN) & (new != OPEN)
        enemy = torch.where(commit & (new == L.ENEMY), _choose(enemy_logits, rng), enemy)
        item_logits[..., 3].masked_fill_(new != L.HP, -1e6)
        items = torch.where(
            commit & (new >= L.ATK) & (new <= L.HP), _choose(item_logits, rng), items
        )
        tokens = new
    proposed = (tokens >= L.YDOOR) & (tokens <= L.RDOOR)
    budgets = proposed.sum((1, 2)).cpu().tolist()
    _, content, enemy_logits, item_logits = model(
        tokens.masked_fill(proposed, OPEN), strong, density, enemy, items
    )
    logits = content.index_select(-1, indices)
    logits[..., 2:5] = -torch.inf
    replacements = palette[_choose(logits, rng)]
    tokens = torch.where(proposed, replacements, tokens)
    enemy = torch.where(proposed & (tokens == L.ENEMY), _choose(enemy_logits, rng), enemy)
    item_logits[..., 3].masked_fill_(tokens != L.HP, -1e6)
    items = torch.where(
        proposed & (tokens >= L.ATK) & (tokens <= L.HP), _choose(item_logits, rng), items
    )
    grids = torch.stack((tokens, enemy, items), 1).short().cpu().numpy()
    order = positions.cpu().numpy() if blocker else None
    door_scores = door_logits.flatten(1, 2).cpu().numpy()
    for i, grid in enumerate(grids):
        board = grid[0]
        if not valid_terrain(board):
            continue
        if blocker:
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
def sample(model, template, blocker, seed, count):
    if not getattr(model, "supports_cfg", False):
        return _sample_legacy(model, template, blocker, seed, count)

    device = next(model.parameters()).device
    rng = torch.Generator(device=device).manual_seed(seed)
    tokens = torch.as_tensor(template, dtype=torch.long, device=device).expand(count, -1, -1)
    strong = torch.full((count,), blocker, dtype=torch.bool, device=device)
    density = model.densities[
        torch.randint(len(model.densities), (count,), device=device, generator=rng)
    ]
    reserved = template == L.EMPTY

    # Phase 1: 16-step terrain diffusion at temperature 0.80.
    initial = (tokens == MASK).sum((1, 2), keepdim=True)
    rim = model.rim > 0
    terrain_steps = 16
    for step in range(1, terrain_steps + 1):
        terrain = model(tokens, strong, density)[0]
        seen_rim = ((tokens != MASK) & rim).sum((1, 2))
        occ_rim = ((tokens == L.WALL) & rim).sum((1, 2))
        rim_bias = 3.5 * (density[:, 1] * seen_rim - occ_rim) / (seen_rim + 4)
        terrain[..., 1].add_(rim_bias[:, None, None] * rim)
        classes = _choose(terrain, rng, 0.80)
        confidence = terrain.log_softmax(-1).gather(-1, classes[..., None]).squeeze(-1)
        labels = torch.where(classes == 1, L.WALL, OPEN)
        tokens = _fill(tokens, tokens == MASK, labels, confidence, initial, rng, step, terrain_steps)

    # Phase 2: 24-step checkerboard parity-alternating content diffusion.
    palette = torch.tensor(
        [L.EMPTY, L.ENEMY, L.YDOOR, L.BDOOR, L.RDOOR, L.YKEY, L.BKEY, L.RKEY, L.ATK, L.DEF, L.HP],
        device=device,
    )
    indices = (palette - 1).clamp_min(0)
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
    area_open = tokens == OPEN

    enemy = torch.full_like(tokens, -1)
    items = enemy.clone()
    content_steps = 24
    half_steps = content_steps // 2

    for step in range(1, content_steps + 1):
        _, content, enemy_logits, item_logits = model(tokens, strong, density, enemy, items)
        current_scores = content.log_softmax(-1)[..., L.BLOCKER - 1 : L.RDOOR]
        if step == 1:
            scores = current_scores
            door_noise = torch.empty_like(scores[..., 1:]).exponential_(generator=rng).log_()
            if blocker:
                guard_noise = torch.empty_like(scores[..., 0]).exponential_(generator=rng).log_()
        else:
            scores = torch.where((tokens == OPEN)[..., None], current_scores, scores)

        logits = _fold_palette_logits(content, indices, fold_empty_idx)

        for region, goal in ((rooms, density[:, 3]), (halls, density[:, 4])):
            committed = region & (tokens != OPEN)
            filled = committed.sum((1, 2))
            blank = (committed & (tokens == L.EMPTY)).sum((1, 2))
            correction = 4.0 * (goal * filled - blank) / (filled + 4)
            logits[..., 0].add_(region * correction[:, None, None])

        committed_all = area_open & (tokens != OPEN)
        cnt_all = committed_all.sum((1, 2))
        nonkey_goal = (density[:, 5] * 0.78).clamp_min(0.06)
        comm_nonkey = (committed_all & (tokens >= L.ATK) & (tokens <= L.HP)).sum((1, 2))
        nonkey_corr = 4.0 * (nonkey_goal * cnt_all - comm_nonkey) / (cnt_all + 5)
        logits[..., 8:11].add_(area_open[..., None] * nonkey_corr[:, None, None, None])

        hp_goal = nonkey_goal * 0.52
        comm_hp = (committed_all & (tokens == L.HP)).sum((1, 2))
        hp_corr = 3.0 * (hp_goal * cnt_all - comm_hp) / (cnt_all + 5)
        logits[..., 10].add_(area_open * hp_corr.clamp_max(0.5)[:, None, None])

        comm_enemies = (committed_all & (tokens == L.ENEMY)).sum((1, 2))
        enemy_corr = 3.0 * (density[:, 6] * cnt_all - comm_enemies) / (cnt_all + 5)
        logits[..., 1].add_(area_open * enemy_corr[:, None, None])

        adj_enemy = _neighbor_counts((tokens == L.ENEMY) | (tokens == L.BLOCKER))
        logits[..., 1].sub_(2.6 * (halls & (adj_enemy >= 1)).float())
        adj_actor = _neighbor_counts(
            (tokens == L.ENEMY) | (tokens == L.BLOCKER) | ((tokens >= L.YKEY) & (tokens <= L.HP))
        )
        logits[..., 5:11].sub_(0.8 * (narrow & (adj_actor >= 2)).float()[..., None])

        choice = _choose(logits, rng)
        probs = logits.log_softmax(-1)
        chosen_conf = probs.gather(-1, choice[..., None]).squeeze(-1)
        confidence = 0.25 * chosen_conf + (choice != 0).float() * 0.15

        p = (step - 1) % 2
        p_step = (step + 1) // 2
        eligible = (tokens == OPEN) & (parity_grid == p)
        new = _fill_cosine(
            tokens, eligible, palette[choice], confidence, init_parity[p], rng, p_step, half_steps, conf_weight=0.20
        )
        commit = eligible & (new != OPEN)
        enemy = torch.where(commit & (new == L.ENEMY), _choose(enemy_logits, rng), enemy)
        item_logits[..., 3].masked_fill_(new != L.HP, -1e6)
        items = torch.where(
            commit & (new >= L.ATK) & (new <= L.HP), _choose(item_logits, rng), items
        )
        tokens = new

    # Phase 3: Parity-safe door proposal resampling.
    proposed = (tokens >= L.YDOOR) & (tokens <= L.RDOOR)
    budgets = proposed.sum((1, 2)).cpu().tolist()
    tokens = tokens.masked_fill(proposed, OPEN)
    for p in (0, 1):
        slot_mask = proposed & (parity_grid == p)
        if not slot_mask.any():
            continue
        _, content, enemy_logits, item_logits = model(tokens, strong, density, enemy, items)
        current_scores = content.log_softmax(-1)[..., L.BLOCKER - 1 : L.RDOOR]
        scores = torch.where(slot_mask[..., None], current_scores, scores)
        logits = _fold_palette_logits(content, indices, fold_empty_idx)
        logits[..., 2:5] = -torch.inf
        adj_enemy = _neighbor_counts((tokens == L.ENEMY) | (tokens == L.BLOCKER))
        logits[..., 1].sub_(2.6 * (halls & (adj_enemy >= 1)).float())
        replacements = palette[_choose(logits, rng)]
        tokens = torch.where(slot_mask, replacements, tokens)
        enemy = torch.where(slot_mask & (tokens == L.ENEMY), _choose(enemy_logits, rng), enemy)
        item_logits[..., 3].masked_fill_(tokens != L.HP, -1e6)
        items = torch.where(
            slot_mask & (tokens >= L.ATK) & (tokens <= L.HP), _choose(item_logits, rng), items
        )

    door_logits = scores[..., 1:] - 0.35 * door_noise
    if blocker:
        priority = scores[..., 0] - 0.45 * guard_noise
        positions = priority.flatten(1).argsort(descending=True)

    grids = torch.stack((tokens, enemy, items), 1).short().cpu().numpy()
    order = positions.cpu().numpy() if blocker else None
    door_scores = door_logits.flatten(1, 2).cpu().numpy()
    for i, grid in enumerate(grids):
        board = grid[0]
        if not valid_terrain(board):
            continue
        if blocker:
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

    # Phase 4: Reconcile orphan and severely excess keys conditioned on placed doors.
    _reconcile_keys(model, grids, strong, density, reserved, rng, palette, indices, fold_empty_idx)
    return grids
