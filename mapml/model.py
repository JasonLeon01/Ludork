"""Conditional masked discrete diffusion models for Magic Tower grids."""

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
    """Legacy full-resolution CNN retained for loading baseline checkpoints."""

    def __init__(self, size, width, blocks, densities, rank_context=False):
        super().__init__()
        self.size = size
        self.rank_context = rank_context
        self.supports_cfg = False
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
            stem = self.layers[0]
            extra = HEADS[2] + HEADS[3]
            stem.in_channels += extra
            stem.weight = nn.Parameter(F.pad(stem.weight, (0, 0, 0, 0, 0, extra)))
            self.register_buffer("rank_codes", torch.eye(extra + 1)[:, 1:], persistent=False)

    def forward(self, tokens, strong, density, enemy=None, items=None, **_):
        n = len(tokens)
        inputs = [
            self.codes[tokens],
            self.coords.expand(n, -1, -1, -1),
            strong.float()[:, None, None, None].expand(-1, self.size, self.size, 1),
            ((density - 0.5) * 3)[:, None, None, :].expand(-1, self.size, self.size, -1),
        ]
        if self.rank_context:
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


def _drop_path(x, rate, training):
    if not training or rate <= 0.0:
        return x
    keep = 1.0 - rate
    mask = torch.empty((x.shape[0], 1, 1, 1), dtype=x.dtype, device=x.device).bernoulli_(keep)
    return x * (mask / keep)


def _rpb_indices(size, max_size):
    coords = torch.stack(
        torch.meshgrid(torch.arange(size), torch.arange(size), indexing="ij"), dim=-1
    ).reshape(-1, 2)
    rel = coords[:, None, :] - coords[None, :, :] + (max_size - 1)
    span = 2 * max_size - 1
    return rel[..., 0] * span + rel[..., 1]


class HybridBlock(nn.Module):
    """AdaLN-Zero block combining local 3x3 conv, 2D relative-bias MHSA and SwiGLU FFN."""

    def __init__(self, width, heads, cond_dim, max_size, drop_path=0.0, dropout=0.1):
        super().__init__()
        self.heads = heads
        self.head_dim = width // heads
        self.drop_path = drop_path
        self.dropout = dropout
        self.span = 2 * max_size - 1

        self.ada = nn.Sequential(nn.SiLU(), nn.Linear(cond_dim, 9 * width))
        nn.init.zeros_(self.ada[1].weight)
        nn.init.zeros_(self.ada[1].bias)

        self.norm1 = nn.LayerNorm(width, elementwise_affine=False)
        self.conv = nn.Sequential(
            nn.Conv2d(width, width, 3, padding=1, bias=False),
            nn.GroupNorm(8, width),
            nn.SiLU(),
            nn.Dropout2d(dropout),
            nn.Conv2d(width, width, 1),
        )

        self.norm2 = nn.LayerNorm(width, elementwise_affine=False)
        self.qkv = nn.Linear(width, 3 * width, bias=False)
        self.q_norm = nn.LayerNorm(self.head_dim)
        self.k_norm = nn.LayerNorm(self.head_dim)
        self.rpb = nn.Parameter(torch.zeros(heads, self.span * self.span))
        self.proj = nn.Linear(width, width)
        self.proj_drop = nn.Dropout(dropout)

        self.norm3 = nn.LayerNorm(width, elementwise_affine=False)
        hidden = width * 2
        self.w12 = nn.Linear(width, 2 * hidden)
        self.ffn_drop = nn.Dropout(dropout)
        self.w3 = nn.Linear(hidden, width)

    def forward(self, x, cond, rpb_index):
        # x: [B, S, S, C], cond: [B, cond_dim]
        b, s, _, c = x.shape
        mods = self.ada(cond).view(b, 1, 1, 9, c).unbind(dim=3)
        s1, b1, g1, s2, b2, g2, s3, b3, g3 = mods

        # 1. Local convolutional residual branch
        h = self.norm1(x) * (1.0 + s1) + b1
        h = self.conv(h.permute(0, 3, 1, 2)).permute(0, 2, 3, 1)
        x = x + _drop_path(g1 * h, self.drop_path, self.training)

        # 2. Global 2D self-attention with 2D relative position bias
        h = (self.norm2(x) * (1.0 + s2) + b2).reshape(b, s * s, c)
        q, k, v = self.qkv(h).view(b, s * s, 3, self.heads, self.head_dim).unbind(dim=2)
        q = self.q_norm(q).transpose(1, 2)
        k = self.k_norm(k).transpose(1, 2)
        v = v.transpose(1, 2)
        bias = self.rpb[:, rpb_index].unsqueeze(0).to(q.dtype)
        h = F.scaled_dot_product_attention(
            q, k, v, attn_mask=bias, dropout_p=self.dropout if self.training else 0.0
        )
        h = self.proj_drop(self.proj(h.transpose(1, 2).reshape(b, s, s, c)))
        x = x + _drop_path(g2 * h, self.drop_path, self.training)

        # 3. SwiGLU feed-forward network
        h = self.norm3(x) * (1.0 + s3) + b3
        u, gate = self.w12(h).chunk(2, dim=-1)
        h = self.w3(self.ffn_drop(F.silu(gate) * u))
        x = x + _drop_path(g3 * h, self.drop_path, self.training)
        return x


class HybridMapModel(nn.Module):
    """Full-resolution Hybrid Conv + 2D Attention masked diffusion network with AdaLN-Zero & CFG."""

    def __init__(
        self,
        size,
        width=160,
        blocks=6,
        densities=None,
        *,
        heads=5,
        max_size=13,
        kind="regular",
        rank_context=True,
        drop_path=0.15,
        dropout=0.10,
        arch="hybrid_v2",
    ):
        super().__init__()
        if width % heads != 0:
            raise ValueError(f"width ({width}) must be divisible by heads ({heads})")
        self.arch = arch
        self.size = size
        self.max_size = max_size
        self.width = width
        self.heads = heads
        self.kind = kind
        self.kind_id = 1 if kind == "bigmap" else 0
        self.rank_context = rank_context
        self.supports_cfg = True

        if densities is None:
            densities = [[0.5] * 8]
        cond_features = len(densities[0])
        self.cond_features = cond_features
        self.register_buffer(
            "densities", torch.tensor(densities, dtype=torch.float32), persistent=False
        )
        self.register_buffer("codes", torch.eye(OPEN + 1), persistent=False)

        extra = HEADS[2] + HEADS[3]
        self.register_buffer("rank_codes", torch.eye(extra + 1)[:, 1:], persistent=False)

        for side in sorted({11, 13, size, max_size}):
            if side <= max_size:
                pos = torch.linspace(-1, 1, side)
                coords = torch.stack(torch.meshgrid(pos, pos, indexing="ij"), dim=-1)
                self.register_buffer(f"coords_{side}", coords, persistent=False)
                self.register_buffer(f"rpb_idx_{side}", _rpb_indices(side, max_size), persistent=False)

        coords_default = getattr(self, f"coords_{size}")
        self.register_buffer(
            "rim", coords_default.abs().amax(-1).eq(1).float() / (4 * size - 4), persistent=False
        )

        # Spatial input: token_oh (22) + coords (2) + topo (8) + rank_oh (9 if enabled)
        in_channels = (OPEN + 1) + 2 + 8 + (extra if rank_context else 0)
        self.stem = nn.Sequential(
            nn.Conv2d(in_channels, width, 3, padding=1),
            nn.GroupNorm(8, width),
            nn.SiLU(),
        )

        cond_hidden = 128
        # Conditioning inputs: density (cond_features) + cond_present (1) + strong (1)
        #                      + mask_frac (1) + kind_oh (2) + size_norm (1)
        self.cond_mlp = nn.Sequential(
            nn.Linear(cond_features + 6, cond_hidden),
            nn.SiLU(),
            nn.Linear(cond_hidden, cond_hidden),
        )

        rates = [drop_path * i / max(1, blocks - 1) for i in range(blocks)]
        self.blocks = nn.ModuleList(
            [HybridBlock(width, heads, cond_hidden, max_size, dp, dropout=dropout) for dp in rates]
        )

        self.final_norm = nn.LayerNorm(width, elementwise_affine=False)
        self.final_ada = nn.Sequential(nn.SiLU(), nn.Linear(cond_hidden, 2 * width))
        nn.init.zeros_(self.final_ada[1].weight)
        nn.init.zeros_(self.final_ada[1].bias)
        self.head = nn.Linear(width, sum(HEADS))

    def _topology(self, tokens):
        known_wall = tokens == L.WALL
        known_walk = (tokens != L.WALL) & (tokens != MASK)
        pw = F.pad(known_walk.float().unsqueeze(1), (1, 1, 1, 1), value=0.0)
        deg = (
            pw[:, 0, :-2, 1:-1]
            + pw[:, 0, 2:, 1:-1]
            + pw[:, 0, 1:-1, :-2]
            + pw[:, 0, 1:-1, 2:]
        ).long().clamp(0, 4)
        deg_oh = F.one_hot(deg, 5).float() * known_walk.float().unsqueeze(-1)

        pwall = F.pad(known_wall.float().unsqueeze(1), (1, 1, 1, 1), value=1.0)
        horiz = (
            known_walk
            & (pw[:, 0, 1:-1, :-2] > 0.5)
            & (pw[:, 0, 1:-1, 2:] > 0.5)
            & (pwall[:, 0, :-2, 1:-1] > 0.5)
            & (pwall[:, 0, 2:, 1:-1] > 0.5)
        )
        vert = (
            known_walk
            & (pw[:, 0, :-2, 1:-1] > 0.5)
            & (pw[:, 0, 2:, 1:-1] > 0.5)
            & (pwall[:, 0, 1:-1, :-2] > 0.5)
            & (pwall[:, 0, 1:-1, 2:] > 0.5)
        )
        is_gate = (horiz | vert).float().unsqueeze(-1)

        is_enemy = ((tokens == L.ENEMY) | (tokens == L.BLOCKER)).float().unsqueeze(1)
        pe = F.pad(is_enemy, (1, 1, 1, 1), value=0.0)
        adj_enemy = (
            (pe[:, 0, :-2, 1:-1] + pe[:, 0, 2:, 1:-1] + pe[:, 0, 1:-1, :-2] + pe[:, 0, 1:-1, 2:])
            / 4.0
        ).unsqueeze(-1)

        is_item = ((tokens >= L.YKEY) & (tokens <= L.REWARD)).float().unsqueeze(1)
        pi = F.pad(is_item, (1, 1, 1, 1), value=0.0)
        adj_item = (
            (pi[:, 0, :-2, 1:-1] + pi[:, 0, 2:, 1:-1] + pi[:, 0, 1:-1, :-2] + pi[:, 0, 1:-1, 2:])
            / 4.0
        ).unsqueeze(-1)

        return torch.cat((deg_oh, is_gate, adj_enemy, adj_item), dim=-1)

    def forward(
        self,
        tokens,
        strong,
        density,
        enemy=None,
        items=None,
        *,
        drop_cond=None,
        kind_id=None,
    ):
        b, s, _ = tokens.shape
        coords = getattr(self, f"coords_{s}")
        rpb_index = getattr(self, f"rpb_idx_{s}")

        inputs = [
            self.codes[tokens],
            coords.expand(b, -1, -1, -1),
            self._topology(tokens),
        ]
        if self.rank_context:
            ranks = torch.zeros_like(tokens)
            if enemy is not None:
                ranks = torch.where((tokens == L.ENEMY) & (enemy >= 0), enemy + 1, ranks)
            if items is not None:
                visible = (tokens >= L.ATK) & (tokens <= L.HP) & (items >= 0)
                ranks = torch.where(visible, HEADS[2] + 1 + items, ranks)
            inputs.append(self.rank_codes[ranks])

        x = torch.cat(inputs, dim=-1)
        x = self.stem(x.permute(0, 3, 1, 2)).permute(0, 2, 3, 1)

        dens = (density - 0.5) * 3.0
        if drop_cond is not None:
            keep = (~drop_cond).float().unsqueeze(-1)
            dens = dens * keep
            present = keep
        else:
            present = torch.ones((b, 1), device=tokens.device, dtype=dens.dtype)

        mask_frac = (tokens >= MASK).float().mean((1, 2), keepdim=False).unsqueeze(-1)
        if kind_id is None:
            k_val = torch.full((b,), self.kind_id, device=tokens.device, dtype=torch.long)
        elif isinstance(kind_id, int):
            k_val = torch.full((b,), kind_id, device=tokens.device, dtype=torch.long)
        else:
            k_val = kind_id.to(device=tokens.device, dtype=torch.long)
        kind_oh = F.one_hot(k_val, 2).float()
        size_feat = torch.full((b, 1), (s - 12.0), device=tokens.device, dtype=dens.dtype)
        cond_in = torch.cat(
            (dens, present, strong.float().unsqueeze(-1), mask_frac, kind_oh, size_feat), dim=-1
        )
        cond = self.cond_mlp(cond_in)

        for block in self.blocks:
            x = block(x, cond, rpb_index)

        scale, shift = self.final_ada(cond).view(b, 1, 1, 2, self.width).unbind(dim=3)
        x = self.final_norm(x) * (1.0 + scale) + shift
        y = self.head(x)
        return y.float().split(HEADS, dim=-1)


def build_model(config):
    cfg = dict(config)
    arch = cfg.get("arch", "cnn_v1")
    if arch == "hybrid_v2":
        return HybridMapModel(**cfg)
    cfg.pop("arch", None)
    return MapModel(**cfg)


def masked_batch(grids, rng):
    """Full-spectrum masking with low-mask refinement and checkerboard parity views."""
    cells = grids[:, 0]
    n, s, _ = cells.shape
    device = cells.device

    def rand(*shape):
        return torch.rand(shape, device=device, generator=rng)

    mode = rand(n, 1, 1)
    # 1. Full board (0..0.22)
    # 2. Terrain-only partial (0.22..0.44)
    # 3. Joint terrain+content partial (0.44..0.58)
    # 4. Content-only full mask (0.58..0.70)
    # 5. Content-only full-spectrum low-biased mask (0.70..0.86) -> covers 2%..98%
    # 6. Content-only checkerboard parity mask (0.86..1.00) -> aligns with parity decoding
    full_board = mode < 0.22
    terrain_only = (mode >= 0.22) & (mode < 0.44)
    joint_partial = (mode >= 0.44) & (mode < 0.58)
    content_full = (mode >= 0.58) & (mode < 0.70)
    content_partial = (mode >= 0.70) & (mode < 0.86)
    content_parity = mode >= 0.86

    p_std = 0.05 + 0.90 * rand(n, 1, 1)
    p_low = 0.02 + 0.96 * (rand(n, 1, 1) ** 1.6)
    cell_u = rand(n, s, s)

    ys = torch.arange(s, device=device)[:, None]
    xs = torch.arange(s, device=device)[None, :]
    parity_grid = ((ys + xs) % 2)[None, :, :]
    target_parity = torch.randint(0, 2, (n, 1, 1), device=device, generator=rng)
    same_parity = parity_grid == target_parity
    extra_hide = rand(n, s, s) < (0.30 * rand(n, 1, 1))
    parity_hidden = same_parity | extra_hide

    hidden = (
        full_board
        | content_full
        | ((terrain_only | joint_partial) & (cell_u < p_std))
        | (content_partial & (cell_u < p_low))
        | (content_parity & parity_hidden)
    )
    hidden = hidden & (cells < L.UP)

    tokens = cells.masked_fill(hidden | (cells == L.UNKNOWN), MASK)
    tokens = tokens.masked_fill(
        terrain_only & (tokens >= 0) & (tokens < L.UP) & (tokens != L.WALL), OPEN
    )
    content_only = mode >= 0.58
    tokens = torch.where(
        content_only & hidden & (cells >= 0),
        torch.where(cells == L.WALL, L.WALL, OPEN),
        tokens,
    )
    strong = (cells == L.BLOCKER).flatten(1).any(1)
    return tokens, strong


def losses(model, grids, tokens, strong, density=None, *, cfg_drop=0.0, rng=None, kind_id=None):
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
        density = model.densities[1].expand(len(cells), -1)
    drop_cond = None
    if cfg_drop > 0.0 and getattr(model, "supports_cfg", False):
        drop_cond = torch.rand(len(cells), device=cells.device, generator=rng) < cfg_drop
    outputs = model(
        tokens,
        strong,
        density,
        grids[:, 1],
        grids[:, 2],
        drop_cond=drop_cond,
        kind_id=kind_id,
    )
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
