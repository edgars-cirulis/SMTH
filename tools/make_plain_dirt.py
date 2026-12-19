#!/usr/bin/env python3
"""Make the plain dirt tile from the grass-side tile, in the same palette.

The ARKVION source set came with a single "dirt.png" that is really a grass block side: a lime fringe over
brown earth. Used as the dirt block it put grass on every face (a dirt block under a broken grass block
showed grass hanging down its sides). The picture is now assets/textures/arkvion_blocks/grass_side.png and
this script builds a seamless plain dirt.png from its earth, so that the two match.

Requires Pillow and numpy. Run from the project root: python tools/make_plain_dirt.py
Then run tools/build_arkvion_atlas.py to put both tiles into the atlas. Both scripts are repeatable.
"""
from __future__ import annotations

from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
BLOCKS = ROOT / "assets" / "textures" / "arkvion_blocks"
TILE = 64
EARTH_FIRST_ROW = 31  # Below the longest blades of the fringe.

# Stones in grass_side.png as (x0, y0, x1, y1), end exclusive, with a margin of earth around each.
STONES = [(6, 23, 20, 33), (24, 30, 40, 42), (47, 32, 62, 44), (3, 41, 15, 50), (14, 44, 30, 59), (41, 45, 52, 54), (50, 47, 62, 57)]


def periodic_noise(rng: np.random.Generator, period: int) -> np.ndarray:
    """Smooth value noise on a 64 x 64 torus whose lattice spacing is `period` pixels."""
    cells = TILE // period
    lattice = rng.random((cells, cells))
    ys, xs = np.mgrid[0:TILE, 0:TILE]
    fy, fx = ys / period, xs / period
    y0, x0 = np.floor(fy).astype(int), np.floor(fx).astype(int)
    ty, tx = fy - y0, fx - x0
    ty, tx = ty * ty * (3 - 2 * ty), tx * tx * (3 - 2 * tx)

    def at(dy: int, dx: int) -> np.ndarray:
        return lattice[(y0 + dy) % cells, (x0 + dx) % cells]

    top = at(0, 0) * (1 - tx) + at(0, 1) * tx
    bottom = at(1, 0) * (1 - tx) + at(1, 1) * tx
    return top * (1 - ty) + bottom * ty


def main() -> None:
    source = np.asarray(Image.open(BLOCKS / "grass_side.png").convert("RGB"), dtype=np.float64)
    earth = source[EARTH_FIRST_ROW:].reshape(-1, 3)
    # Only the brown of the earth: the grey of the pebbles would turn into speckles in the noise.
    saturation = (earth.max(axis=1) - earth.min(axis=1)) / np.maximum(earth.max(axis=1), 1.0)
    earth = earth[saturation > 0.45]
    luma = earth @ np.array([0.299, 0.587, 0.114])
    order = np.argsort(luma)
    earth = earth[order]
    earth = earth[int(len(earth) * 0.02):int(len(earth) * 0.985)]

    rng = np.random.default_rng(1729)
    # Blocky noise: coarse patches, then fine grain, quantised like the pixel art it has to sit next to.
    field = periodic_noise(rng, 32) * 0.32 + periodic_noise(rng, 16) * 0.30 + periodic_noise(rng, 8) * 0.24
    # Grain in 2 x 2 pixel cells, like the pixel art it sits next to.
    grain = np.kron(rng.random((TILE // 2, TILE // 2)), np.ones((2, 2)))
    field = field + (grain - 0.5) * 0.20
    # Rank the field and take the colour at the same rank among the earth of the source: same palette, same
    # share of dark and light earth.
    ranks = np.argsort(np.argsort(field.ravel())) / (field.size - 1)
    picks = (ranks * (len(earth) - 1)).astype(int)
    tile = earth[picks].reshape(TILE, TILE, 3)
    # The source is slightly smoothed; so is this, a 2 x 2 average on the torus, to keep single pixels from
    # looking like noise.
    tile = 0.55 * tile + 0.45 * (np.roll(tile, 1, 0) + np.roll(tile, 1, 1)) / 2

    # Stones from the source, placed where they wrap around the edges nowhere: each one is feathered into the
    # noise so no rectangle shows.
    spots = [(9, 5), (41, 10), (22, 33), (48, 38), (3, 52), (33, 55)]
    for number, (x, y) in enumerate(spots):
        x0, y0, x1, y1 = STONES[(0, 1, 2, 4, 3, 5)[number]]
        patch = source[y0:y1, x0:x1]
        h, w = patch.shape[:2]
        ys, xs = np.mgrid[0:h, 0:w]
        edge = np.minimum(np.minimum(xs, w - 1 - xs), np.minimum(ys, h - 1 - ys)).astype(np.float64)
        alpha = np.clip((edge + 0.5) / 3.0, 0.0, 1.0)[..., None]
        for dy in range(h):
            for dx in range(w):
                px, py = (x + dx) % TILE, (y + dy) % TILE
                tile[py, px] = tile[py, px] * (1 - alpha[dy, dx]) + patch[dy, dx] * alpha[dy, dx]

    Image.fromarray(np.clip(tile + 0.5, 0, 255).astype(np.uint8), "RGB").save(BLOCKS / "dirt.png")
    print("Wrote", BLOCKS / "dirt.png")


if __name__ == "__main__":
    main()
