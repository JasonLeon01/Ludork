"""Conditional masked grid model. All positions are retained at full resolution."""

import torch
from torch import nn

from . import labels as L

MASK = 20
OPEN = 21
# Content class 0 is empty; nonempty classes are semantic label minus one.
HEADS = (2, L.REWARD, 5, 4)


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
    def __init__(self, size, width, blocks, densities):
        super().__init__()
        self.size = size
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

    def forward(self, tokens, strong, density):
        n = len(tokens)
        x = torch.cat(
            (
                self.codes[tokens],
                self.coords.expand(n, -1, -1, -1),
                strong.float()[:, None, None, None].expand(-1, self.size, self.size, 1),
                ((density - 0.5) * 3)[:, None, None, :].expand(-1, self.size, self.size, -1),
            ),
            dim=-1,
        )
        y = self.layers(x.permute(0, 3, 1, 2)).permute(0, 2, 3, 1)
        return y.float().split(HEADS, dim=-1)
