"""Conditional masked grid model. All positions are retained at full resolution."""

import torch
from torch import nn
from torch.nn import functional as F

from . import labels as L

MASK = 20
OPEN = 21
# Content class 0 is empty; nonempty classes are semantic label minus one.
HEADS = (2, L.REWARD, 5, 4)
WEIGHTS = (1.0, 1.0, 0.5, 0.5)


class Residual(nn.Module):
    def __init__(self, width, dilation):
        super().__init__()
        self.path = nn.Sequential(
            nn.GroupNorm(8, width),
            nn.SiLU(),
            nn.Conv2d(width, width, 3, padding=dilation, dilation=dilation, bias=False),
            nn.GroupNorm(8, width),
            nn.SiLU(),
            nn.Conv2d(width, width, 3, padding=dilation, dilation=dilation, bias=False),
        )

    def forward(self, x):
        return x + self.path(x)


class MapModel(nn.Module):
    def __init__(self, size, width, blocks, densities, rank_context=False):
        super().__init__()
        self.size = size
        self.rank_context = rank_context
        self.register_buffer(
            "densities", torch.tensor(densities, dtype=torch.float32), persistent=False
        )
        self.register_buffer("codes", torch.eye(OPEN + 1), persistent=False)
        pos = torch.linspace(-1, 1, size)
        self.register_buffer(
            "coords", torch.stack(torch.meshgrid(pos, pos, indexing="ij"), dim=-1), persistent=False
        )
        self.register_buffer(
            "rim", self.coords.abs().amax(-1).eq(1).float() / (4 * size - 4), persistent=False
        )
        self.layers = nn.Sequential(
            nn.Conv2d(OPEN + 4 + len(densities[0]), width, 3, padding=1),
            *(Residual(width, 2 if blocks == 4 and i == 1 else 1) for i in range(blocks)),
            nn.GroupNorm(8, width),
            nn.SiLU(),
            nn.Conv2d(width, sum(HEADS), 1),
        )

        if rank_context:
            # Extend the stem after initialising the shared weights so paired runs
            # start with the same parameters and consume the same random draws.
            stem = self.layers[0]
            extra = HEADS[2] + HEADS[3]
            stem.in_channels += extra
            stem.weight = nn.Parameter(F.pad(stem.weight, (0, 0, 0, 0, 0, extra)))
            self.register_buffer("rank_codes", torch.eye(extra + 1)[:, 1:], persistent=False)

    def forward(self, tokens, strong, density, enemy=None, items=None):
        n = len(tokens)
        inputs = [
            self.codes[tokens],
            self.coords.expand(n, -1, -1, -1),
            strong.float()[:, None, None, None].expand(-1, self.size, self.size, 1),
            ((density - 0.5) * 3)[:, None, None, :].expand(-1, self.size, self.size, -1),
        ]
        if self.rank_context:
            # Only the final visible token can reveal the corresponding rank.
            ranks = torch.zeros_like(tokens)
            if enemy is not None:
                ranks = torch.where((tokens == L.ENEMY) & (enemy >= 0), enemy + 1, ranks)
            if items is not None:
                visible = (tokens >= L.ATK) & (tokens <= L.HP) & (items >= 0)
                ranks = torch.where(visible, HEADS[2] + 1 + items, ranks)
            inputs.append(self.rank_codes[ranks])
        x = torch.cat(inputs, dim=-1)
        y = self.layers(x.permute(0, 3, 1, 2)).permute(0, 2, 3, 1)
        return y.float().split(HEADS, dim=-1)


def masked_batch(grids, rng):
    """Hide whole boards, random cells or content only; never hide the anchor channels."""
    cells = grids[:, 0]

    def rand(*shape):
        return torch.rand(shape, device=cells.device, generator=rng)

    mode = rand(len(grids), 1, 1)
    hidden = (
        (mode < 0.30) | (mode >= 0.90) | (rand(*cells.shape) < 0.20 + 0.8 * rand(len(grids), 1, 1))
    )
    hidden = hidden & (cells < L.UP)
    tokens = cells.masked_fill(hidden | (cells == L.UNKNOWN), MASK)
    terrain_only = (mode >= 0.30) & (mode < 0.55)
    tokens = tokens.masked_fill(
        terrain_only & (tokens >= 0) & (tokens < L.UP) & (tokens != L.WALL), OPEN
    )
    content_only = mode >= 0.65
    tokens = torch.where(
        content_only & hidden & (cells >= 0), torch.where(cells == L.WALL, L.WALL, OPEN), tokens
    )
    strong = (cells == L.BLOCKER).flatten(1).any(1)
    return tokens, strong


def losses(model, grids, tokens, strong, density=None):
    """Per-map cross-entropy, normalised only over the labelled hidden positions."""
    cells = grids[:, 0]
    hidden = tokens >= MASK
    valid = hidden & (cells >= 0)
    targets = [
        (cells == L.WALL).long().masked_fill(~(valid & (tokens == MASK)), -1),
        (cells - 1).clamp_min(0).masked_fill(~valid | (cells == L.WALL), -1),
        grids[:, 1].masked_fill(~valid | (cells != L.ENEMY), -1),
        grids[:, 2].masked_fill(~valid | (cells < L.ATK) | (cells > L.HP), -1),
    ]
    parts = []
    if density is None:
        # No ground-truth terrain statistics from validation maps.
        density = model.densities[1].expand(len(cells), -1)
    outputs = model(tokens, strong, density, grids[:, 1], grids[:, 2])
    for logits, y in zip(outputs, targets, strict=True):
        ce = F.cross_entropy(logits.flatten(0, 2), y.flatten(), ignore_index=-1, reduction="none")
        parts.append(ce.view(len(y), -1).sum(1) / (y >= 0).sum((1, 2)).clamp_min(1))
    return torch.stack(parts, dim=1)


def augment(grids, rng):
    # Construct a per-map dihedral transform, shared across all semantic planes.
    n, _, s, _ = grids.shape
    index = torch.arange(s * s, device=grids.device).view(s, s)
    permutations = torch.stack(
        [t for i in range(4) for t in (index.rot90(i), index.rot90(i).flip(0))]
    ).reshape(8, -1)
    choice = torch.randint(8, (n,), device=grids.device, generator=rng)
    return grids.flatten(2).gather(2, permutations[choice, None].expand(-1, 3, -1)).view_as(grids)
