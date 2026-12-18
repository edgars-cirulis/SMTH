"""Paints the whole voxel atlas as 64 x 64 pixel art in the style of Minecraft's block textures.

usage: python tools/make_vanilla_atlas.py assets/textures [src/engine/render/Hud.cpp]

Every tile is painted pixel by pixel at its real size of 64 x 64, so a block shows 64 hard pixels across
when the texture filter is "pixelated". All sizes in the painters are written for a 32 pixel tile and
multiplied by K, so the same designs come out at any tile size that is a multiple of 32; per pixel grain,
the one pixel bevels and the normal maps are what gain from the extra pixels. All 64 tiles are original artwork made by this script from fixed
seeds (running it twice gives the same files); none is copied from the game it imitates.

Each tile is built from a height map and a few palettes. The height map gives the hand painted bevels (a
lighter edge on the upper left, a darker one on the lower right) and, at a low strength, the normal and
occlusion maps, so stones, bricks, bark and ores have a little relief in the sun while the colours stay flat
pixel art. The script writes the four maps (basecolor, normal, metalrough, occlusion) and
voxel_atlas_preview.png. With a second argument it also rewrites kTileColors, the average colour of every
tile, in that file (src/engine/render/Hud.cpp). Needs Python 3 and NumPy.

The normal map follows the glTF convention (green is up in the image), which matches the tangent frame in
shaders/mesh.vert and the texture coordinates in shaders/voxel_vertex.glsl: u runs along the tangent and
v against the bitangent on every face. Roughness is high for everything except ice, water, glowstone and
the gems in the ores.
Tile order: see BlockTile in src/engine/voxel/Blocks.hpp and atlas_layout.txt."""
import struct
import sys
import zlib
from pathlib import Path

import numpy as np

S = 64  # painted pixels per tile edge, which is the tile size of the atlas
K = S // 32  # Every size below is written for a 32 pixel tile and multiplied by this.
GUTTER = 16
CELL = S + 2 * GUTTER
COLS, ROWS = 8, 8
MAPS = ('basecolor', 'normal', 'metalrough', 'occlusion')
YY, XX = np.mgrid[0:S, 0:S]


def px(n):
    """A length written for a 32 pixel tile, in pixels of this tile."""
    return int(round(n * K))


def area(n):
    """A count of small things written for a 32 pixel tile, kept at the same density."""
    return int(round(n * K * K))

# ---------------------------------------------------------------------------------------
# Files.


def write_tga(path, rgba):
    height, width = rgba.shape[:2]
    header = bytes([0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0]) + struct.pack('<HH', width, height) + bytes([32, 0x28])
    Path(path).write_bytes(header + rgba[..., [2, 1, 0, 3]].astype(np.uint8).tobytes())


def write_png(path, rgb):
    height, width = rgb.shape[:2]
    raw = b''.join(b'\x00' + rgb[y].astype(np.uint8).tobytes() for y in range(height))

    def chunk(tag, body):
        return struct.pack('>I', len(body)) + tag + body + struct.pack('>I', zlib.crc32(tag + body) & 0xFFFFFFFF)

    png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 2, 0, 0, 0))
    png += chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b'')
    Path(path).write_bytes(png)


# ---------------------------------------------------------------------------------------
# Painting tools. Everything wraps around the tile edges, so tiles join up with themselves.


def P(*hexcodes):
    """A palette, darkest first, as an array of RGB rows."""
    return np.array([[int(h.lstrip('#')[i:i + 2], 16) for i in (0, 2, 4)] for h in hexcodes], np.float64)


def rng(seed):
    return np.random.default_rng(seed)


def pow2(value):
    value = max(1, int(round(value)))
    p = 1
    while p * 2 <= value:
        p *= 2
    return min(p, S)


def lattice(r, period_y, period_x):
    """Value noise with one lattice point every period_y x period_x pixels."""
    period_y, period_x = min(S, period_y * K), min(S, period_x * K)
    ny, nx = S // period_y, S // period_x
    points = r.random((ny, nx))
    gy, gx = YY / period_y, XX / period_x
    iy, ix = np.floor(gy).astype(int), np.floor(gx).astype(int)
    ty, tx = gy - iy, gx - ix
    ty, tx = ty * ty * (3 - 2 * ty), tx * tx * (3 - 2 * tx)
    a, b = points[iy % ny, ix % nx], points[iy % ny, (ix + 1) % nx]
    c, d = points[(iy + 1) % ny, ix % nx], points[(iy + 1) % ny, (ix + 1) % nx]
    return (a * (1 - tx) + b * tx) * (1 - ty) + (c * (1 - tx) + d * tx) * ty


def fbm(r, period=8, octaves=3, gain=0.55, stretch=(1, 1)):
    """Smooth noise in 0..1 made of `octaves` layers, each with half the period of the one before."""
    total, weight, amount = np.zeros((S, S)), 0.0, 1.0
    for i in range(octaves):
        total += lattice(r, pow2(period * stretch[0] / 2 ** i), pow2(period * stretch[1] / 2 ** i)) * amount
        weight += amount
        amount *= gain
    return total / weight


def rank01(f):
    """The rank of every pixel, 0..1: flattens the field so that palettes are used evenly."""
    return (np.argsort(np.argsort(f.ravel())).reshape(f.shape) + 0.5) / f.size


def shades(f, colours, weights=None):
    """Colours the field with the palette; each colour covers the share `weights` says of the tile."""
    count = len(colours)
    weights = np.ones(count) if weights is None else np.asarray(weights, np.float64)
    cumulative = np.cumsum(weights / weights.sum())
    index = np.minimum(np.searchsorted(cumulative, rank01(f), side='right'), count - 1)
    return colours[index].copy(), index


def mixed(r, white, period=8, octaves=3, stretch=(1, 1)):
    """Smooth noise with `white` parts of per-pixel noise: the blotchy grain of pixel art."""
    return white * r.random((S, S)) + (1 - white) * fbm(r, period, octaves, stretch=stretch)


def tdelta(cy, cx):
    """Signed offsets from (cy, cx), the short way round the tile."""
    return (YY - cy + S / 2) % S - S / 2, (XX - cx + S / 2) % S - S / 2


def shift(a, dy, dx):
    """a moved down by dy and right by dx, wrapping."""
    return np.roll(np.roll(a, dy, 0), dx, 1)


def bevel(image, height, strength=0.10, scale=0.12):
    """A lighter edge where the surface is higher than its upper left neighbour, a darker one where it is lower."""
    level = np.clip(np.round((height - shift(height, 1, 1)) / (scale / K)), -2, 2)
    return image * (1 + strength * level)[..., None]


def speckle(image, r, amount, share=1.0):
    delta = (r.random((S, S)) - 0.5) * 2 * amount * (r.random((S, S)) < share)
    return image * (1 + delta)[..., None]


def tile(image, height=None, bump=0.0, ao=0.0, rough=0.9, alpha=None):
    return dict(rgb=np.clip(image, 0, 255), height=height, bump=bump, ao=ao, rough=rough,
                alpha=np.full((S, S), 255.0) if alpha is None else alpha)


def dot(image, y, x, colour):
    image[y % S, x % S] = colour


def walk(r, y, x, length, heading=None, wobble=0.5):
    """A wandering line across the tile as a list of (y, x)."""
    points = []
    angle = r.random() * 2 * np.pi if heading is None else heading
    fy, fx = float(y), float(x)
    for _ in range(length):
        points.append((int(round(fy)) % S, int(round(fx)) % S))
        angle += (r.random() - 0.5) * 2 * wobble
        fy += np.sin(angle)
        fx += np.cos(angle)
    return points


def voronoi(r, n, jitter=0.85):
    """Cells around n x n jittered points: the index, the distance to the nearest point and about the distance to the nearest edge."""
    cell = S / n
    points = []
    for gy in range(n):
        for gx in range(n):
            points.append(((gy + 0.5 + (r.random() - 0.5) * jitter) * cell, (gx + 0.5 + (r.random() - 0.5) * jitter) * cell))
    best = np.full((S, S), 1e9)
    second = np.full((S, S), 1e9)
    index = np.zeros((S, S), int)
    for i, (py, px) in enumerate(points):
        dy, dx = tdelta(py - 0.5, px - 0.5)
        d = np.hypot(dy, dx)
        closer = d < best
        second = np.where(closer, best, np.minimum(second, d))
        index = np.where(closer, i, index)
        best = np.where(closer, d, best)
    return index, best, (second - best) / 2.0


# ---------------------------------------------------------------------------------------
# Dirt, grass and stone.

GRASS = ('#3f7f27', '#49902d', '#549f33', '#60ad3a', '#6dba42', '#7cc650')
GRASS_DRY = ('#857a2c', '#938832', '#a29639', '#b1a443', '#bfb24e', '#cdc15b')
DIRT = ('#4b3320', '#5a3f27', '#6a4b2f', '#785637', '#86623f', '#946e48')


def grass_top(seed=0, colours=GRASS):
    r = rng(seed)
    pal = P(*colours)
    image, index = shades(mixed(r, 0.5, 8, 3), pal, [1, 2, 3, 3, 2, 1])
    height = fbm(r, 4, 2) * 0.35
    for _ in range(area(70)):  # Short blades, lighter at the tip.
        y, x = r.integers(0, S, 2)
        length = int(r.integers(px(2), px(5)))
        lean = int(r.integers(-1, 2))
        for k in range(length):
            yy, xx = (y - k) % S, (x + (lean * k) // 2) % S
            image[yy, xx] = pal[min(5, max(index[yy, xx], 2) + (1 if k == length - 1 else 0))]
            height[yy, xx] += 0.25
        image[(y + 1) % S, x] *= 0.86
    return tile(speckle(image, r, 0.04, 0.4), height, 0.9, 0.5, 0.92)


def dirt(seed=2):
    r = rng(seed)
    pal = P(*DIRT)
    image, _ = shades(mixed(r, 0.5, 8, 3), pal, [1, 2, 3, 3, 2, 1])
    height = fbm(r, 4, 2) * 0.3
    for _ in range(area(26)):  # Dark crumbs and light clumps.
        y, x = r.integers(0, S, 2)
        dark = r.random() < 0.6
        for k in range(int(r.integers(1, 4))):
            yy, xx = (y + (k > 1)) % S, (x + k % 2) % S
            image[yy, xx] = pal[0] * 0.85 if dark else pal[5] * 1.06
            height[yy, xx] += -0.2 if dark else 0.2
    pebbles = P('#6f6659', '#827868', '#958a78', '#a89d8a')
    for _ in range(8):  # Small stones, shaded like domes.
        cy, cx = r.integers(0, S, 2)
        radius = (1.3 + r.random() * 1.3) * K
        dy, dx = tdelta(cy, cx)
        dist = np.hypot(dy, dx * 1.2)
        inside = dist <= radius
        dome = np.sqrt(np.clip(1 - (dist / radius) ** 2, 0, 1))
        light = np.clip(0.5 - (dy + dx) / (2.4 * radius), 0, 1)
        level = np.clip(np.floor((0.5 * dome + 0.7 * light) * 3.2), 0, 3).astype(int)
        image[inside] = pebbles[level[inside]]
        height[inside] += 0.45 * dome[inside]
        ring = (dist > radius) & (dist <= radius + 0.9 * K) & ((dy + dx) > 0)
        image[ring] *= 0.8
    return tile(speckle(image, r, 0.03, 0.4), height, 1.2, 0.8, 0.95)


def fringe(image, top_image, r, deep=5):
    """Lays the top of `top_image` over the first rows of `image`, with a ragged lower edge."""
    depth = np.convolve(np.tile(r.random(S), 3), np.array([0.25, 0.5, 0.25]), 'same')[S:2 * S]
    depth = px(deep) + np.round(depth * px(4) + (r.random(S) < 0.3) * px(2) + (r.random(S) < 0.12) * px(2)).astype(int) - 1
    mask = np.zeros((S, S), bool)
    for x in range(S):
        mask[:depth[x], x] = True
    out = image.copy()
    out[mask] = top_image[mask]
    below = shift(mask, K, 0) & ~mask  # A soft shadow falls on the dirt under the grass, and the strand tips are darker.
    for step in range(1, K):
        below |= shift(mask, step, 0) & ~mask
    below2 = shift(mask, 2 * K, 0) & ~mask & ~below
    for step in range(K + 1, 2 * K):
        below2 |= shift(mask, step, 0) & ~mask & ~below
    tips = mask & ~shift(mask, -1, 0)
    out[tips] *= 0.8
    out[below] *= 0.72
    out[below2] *= 0.88
    return out, mask


def grass_side(colours=GRASS, seed=1, dirt_tile=None):
    r = rng(seed)
    base = dirt_tile or dirt()
    top = grass_top(seed + 100, colours)
    image, mask = fringe(base['rgb'], top['rgb'], r)
    height = base['height'].copy()
    height[mask] = top['height'][mask] + 0.2
    return tile(image, height, 1.0, 0.8, 0.93)


def stone(seed=3, colours=('#555555', '#626262', '#6f6f6f', '#7d7d7d', '#8a8a8a', '#989898'), weights=(1, 2, 3, 3, 2, 1)):
    r = rng(seed)
    pal = P(*colours)
    image, index = shades(mixed(r, 0.5, 8, 3), pal, weights)
    height = fbm(r, 8, 3) * 0.6
    for _ in range(3 * K):  # Hairline cracks with a lighter lip on the lower side.
        for y, x in walk(r, r.integers(0, S), r.integers(0, S), int(r.integers(px(10), px(20))), None, 0.30):
            image[y, x] = pal[0] * 0.8
            height[y, x] -= 0.3
            dot(image, y + 1, x, pal[min(5, index[(y + 1) % S, x % S] + 1)])
    for _ in range(area(9)):  # Pits.
        y, x = r.integers(0, S, 2)
        dot(image, y, x, pal[0] * 0.9)
        dot(image, y, x + 1, pal[1])
        height[y, x] -= 0.25
    image = bevel(image, height, 0.07, 0.14)
    return tile(speckle(image, r, 0.03, 0.4), height, 0.9, 0.7, 0.9)


def sand(seed=4, colours=('#cabd82', '#d3c68b', '#dbcf95', '#e3d89f', '#eadfa9', '#f0e7b6')):
    r = rng(seed)
    pal = P(*colours)
    f = mixed(r, 0.55, 8, 3) + 0.12 * np.sin(YY * 2 * np.pi / (8 * K) + 4 * lattice(r, 8, 8))  # Faint ripples.
    image, _ = shades(f, pal, [1, 2, 4, 4, 2, 1])
    height = fbm(r, 8, 2) * 0.4
    for _ in range(area(40)):
        y, x = r.integers(0, S, 2)
        dot(image, y, x, pal[0] * 0.9 if r.random() < 0.6 else pal[5] * 1.04)
    return tile(speckle(image, r, 0.025, 0.3), height, 0.5, 0.3, 0.95)


def red_sand(seed=24):
    return sand(seed, ('#9f4318', '#ab4c1c', '#b85621', '#c4612a', '#cf6d33', '#d9793e'))


# ---------------------------------------------------------------------------------------
# Wood.


def bark(seed, colours, groove, plate=(2, 4), knots=1):
    """Vertical bark: plates of a few pixels, a groove between them, a knot or two."""
    r = rng(seed)
    pal = P(*colours)
    groove = P(groove)[0]
    image = np.zeros((S, S, 3))
    height = np.zeros((S, S))
    x = 0
    while x < S:
        width = min(int(r.integers(px(plate[0]), px(plate[1]) + 1)), S - x)
        base = int(r.integers(0, len(pal)))
        wave = fbm(r, 8, 2)[:, 0]
        for dx in range(width):
            for y in range(S):
                shade = int(np.clip(base + round((wave[(y + dx * 5) % S] - 0.5) * 3 + (r.random() - 0.5) * 1.2), 0, len(pal) - 1))
                image[y, x + dx] = pal[shade]
                height[y, x + dx] = 0.6 + 0.12 * shade / len(pal)
        for y in range(S):  # The groove on the right of the plate.
            if r.random() < 0.93:
                image[y, (x + width - 1) % S] = groove
                height[y, (x + width - 1) % S] = 0.0
        image[:, x] = np.clip(image[:, x] * 1.1, 0, 255)  # The light catches the left edge.
        x += width
    for _ in range(knots):
        cy, cx = r.integers(px(4), S - px(4), 2)
        dy, dx = tdelta(cy, cx)
        dist = np.hypot(dy * 0.7, dx * 1.2) / K
        image[dist < 2.3] = pal[0] * 0.8
        image[(dist >= 2.3) & (dist < 3.1)] = pal[-1] * 0.95
        height[dist < 2.3] = 0.05
        height[(dist >= 2.3) & (dist < 3.1)] = 0.9
    for _ in range(area(14)):  # Cross cracks.
        y, x = r.integers(0, S, 2)
        for k in range(int(r.integers(1, 3))):
            dot(image, y, x + k, groove * 1.1)
    return tile(speckle(image, r, 0.03, 0.4), height, 1.3, 0.9, 0.93)


def wood_side(seed=5):
    return bark(seed, ('#3f2c18', '#4d381f', '#5b4426', '#6a5030', '#7a5d37'), '#2b1d0f')


def wood_end(seed=6, bark_colours=('#3f2c18', '#4d381f', '#5b4426', '#6a5030'), wood=('#9c7a48', '#ab8752', '#b99359', '#c6a063'),
             ring='#85633a', core='#6e4f2b', outline='#2b1d0f'):
    r = rng(seed)
    bark_pal, wood_pal = P(*bark_colours), P(*wood)
    ring, core, outline = P(ring)[0], P(core)[0], P(outline)[0]
    middle = (S - 1) / 2
    dy, dx = YY - middle, XX - middle
    cheb = np.maximum(np.abs(dy), np.abs(dx))
    dist = ((np.abs(dy) ** 4 + np.abs(dx) ** 4) ** 0.25 + fbm(r, 8, 2) * 2.2 * K - 1.1 * K) / K  # Rounded square rings, in 32 pixel units.
    image = np.zeros((S, S, 3))
    height = np.zeros((S, S))
    noise = r.random((S, S))
    for y in range(S):
        for x in range(S):
            c, d = cheb[y, x], dist[y, x]
            if c >= 13 * K:
                image[y, x] = bark_pal[int(noise[y, x] * len(bark_pal))]
                height[y, x] = 0.9
            elif c >= 12 * K:
                image[y, x] = outline
                height[y, x] = 0.1
            elif d < 2.2:
                image[y, x] = core
                height[y, x] = 0.2
            elif (d - 2.2) % 4.2 < 0.95:
                image[y, x] = ring
                height[y, x] = 0.3
            else:
                image[y, x] = wood_pal[min(3, int(noise[y, x] * 3.4))]
                height[y, x] = 0.6
    for _ in range(5 * K):  # A few radial checks.
        angle = r.random() * 2 * np.pi
        for k in range(int(r.integers(px(4), px(9)))):
            yy, xx = int(middle + np.sin(angle) * (px(3) + k)), int(middle + np.cos(angle) * (px(3) + k))
            if 0 <= yy < S and 0 <= xx < S:
                image[yy, xx] = ring * 0.85
    return tile(speckle(image, r, 0.025, 0.4), height, 1.0, 0.8, 0.9)


def birch_bark(seed=16):
    r = rng(seed)
    pal = P('#b9b6a8', '#c8c5b8', '#d6d3c7', '#e3e0d5', '#eeebe2')
    image, _ = shades(mixed(r, 0.45, 8, 3, (4, 1)), pal, [1, 2, 3, 3, 2])
    height = np.full((S, S), 0.6)
    for _ in range(18 * K):  # The dark horizontal scars, with a lighter lip under them.
        y, x = r.integers(0, S, 2)
        length = int(r.integers(px(3), px(9)))
        dark = P('#1f1f1d' if r.random() < 0.6 else '#45443e')[0]
        for k in range(length):
            dot(image, y, x + k, dark)
            height[y, (x + k) % S] = 0.1
            if r.random() < 0.7:
                dot(image, y + 1, x + k, dark * 1.6 if r.random() < 0.5 else pal[2])
        if length > px(5):
            dot(image, y - 1, x + length // 2, dark * 1.8)
    for _ in range(6 * K):  # Thin vertical cracks.
        for y, x in walk(r, r.integers(0, S), r.integers(0, S), int(r.integers(px(5), px(11))), np.pi / 2, 0.14):
            dot(image, y, x, pal[0] * 0.85)
    return tile(speckle(image, r, 0.025, 0.4), height, 0.8, 0.6, 0.9)


def pine_bark(seed=17):
    return bark(seed, ('#2a1d11', '#352617', '#423020', '#503b27', '#5f4630'), '#1a110a', (3, 5), 1)


# ---------------------------------------------------------------------------------------
# Leaves: many small leaf shapes, each with its own light and dark side.


def leaves(seed, colours, hole_share=0.09, count=95, size=(2.6, 3.6), width=(1.4, 2.1)):
    r = rng(seed)
    pal = P(*colours)
    top = len(pal) - 1
    fine = 0.8 * K  # Leaves are a little smaller next to the block than at 32 pixels, so there are more of them.
    size = (size[0] * fine, size[1] * fine)
    width = (width[0] * fine, width[1] * fine)
    count = int(round(count * K * K / 0.64))
    layer = np.zeros((S, S))
    index = np.zeros((S, S), int)
    covered = np.zeros((S, S), bool)
    height = np.zeros((S, S))

    def stamp(cy, cx, order):
        a = size[0] + r.random() * (size[1] - size[0])
        b = width[0] + r.random() * (width[1] - width[0])
        angle = r.integers(0, 8) * np.pi / 8
        dy, dx = tdelta(cy, cx)
        u = dx * np.cos(angle) + dy * np.sin(angle)
        v = -dx * np.sin(angle) + dy * np.cos(angle)
        e = (u / a) ** 2 + (v / b) ** 2
        inside = e <= 1.0
        base = int(r.integers(1, top))
        light = -(dx + dy) / (a + b) * 1.5  # The upper left half catches the light.
        level = np.clip(np.round(base + light + (np.abs(v) < 0.55 * fine) * 0.8 - (e > 0.7) * (light < 0) * 1.0), 0, top).astype(int)
        layer[inside] = order
        index[inside] = level[inside]
        height[inside] = order * 0.004 + 0.4 + 0.5 * (1 - e[inside])
        covered[inside] = True

    for order in range(1, count + 1):
        stamp(int(r.integers(0, S)), int(r.integers(0, S)), order)
    order = count
    while (~covered).sum() > hole_share * S * S:  # Fill the gaps down to the share that stays open.
        order += 1
        ys, xs = np.nonzero(~covered)
        pick = int(r.integers(0, len(ys)))
        stamp(int(ys[pick]), int(xs[pick]), order)
    image = pal[index]
    image = bevel(image, np.where(covered, layer / max(1, order), 0), 0.12, 0.05)
    alpha = np.where(covered, 255.0, 0.0)
    image[~covered] = image[covered].mean(0)  # A hole keeps the average leaf colour, so filtering leaves no dark fringe.
    image = speckle(image, r, 0.03, 0.4)
    return tile(image, height, 0.9, 0.9, 0.9, alpha)


def needles(seed, colours, hole_share=0.07):
    return leaves(seed, colours, hole_share, 150, (3.4, 4.6), (0.8, 1.1))


# ---------------------------------------------------------------------------------------
# Blocks made of pieces: brick, cobblestone, gravel, bedrock.


def brick(seed=8):
    r = rng(seed)
    mortar = P('#8e877d', '#9d968b', '#aca599')
    reds = P('#7d3126', '#8a392b', '#97412f', '#a44a35', '#b15439')
    image = mortar[r.integers(0, 3, (S, S))]
    height = np.zeros((S, S))
    for course in range(4):
        y0, offset = course * px(8), 0 if course % 2 == 0 else px(8)
        for k in range(2):
            x0 = (offset + k * px(16)) % S
            base = int(r.integers(1, 4))
            for dy in range(px(7)):
                for dx in range(px(15)):
                    shade = base + (1 if r.random() < 0.18 else 0) - (1 if r.random() < 0.18 else 0)
                    if dy == 0 or dx == 0:
                        shade += 1  # The light catches the upper and left edges.
                    if dy == px(7) - 1 or dx == px(15) - 1:
                        shade -= 1
                    yy, xx = y0 + dy, (x0 + dx) % S
                    image[yy, xx] = reds[int(np.clip(shade, 0, 4))]
                    height[yy, xx] = 1.0
            for _ in range(2 * K):  # A chip out of the edge.
                dy, dx = int(r.choice([0, px(7) - 1])), int(r.integers(1, px(15) - 1))
                image[y0 + dy, (x0 + dx) % S] = mortar[1]
                height[y0 + dy, (x0 + dx) % S] = 0.5
    return tile(speckle(image, r, 0.03, 0.4), height, 1.4, 1.0, 0.85)


def cobblestone(seed=18, colours=('#5b5b5b', '#686868', '#767676', '#848484', '#939393'), mortar='#3d3d3d'):
    r = rng(seed)
    pal = P(*colours)
    index, _, edge = voronoi(r, 3, 0.9)
    stone_level = r.integers(1, 4, 9)
    height = np.clip(edge / (4.5 * K), 0, 1) ** 0.6
    noise = mixed(r, 0.6, 4, 2)
    shade = np.clip(stone_level[index] + np.round((noise - 0.5) * 2.2), 0, 4).astype(int)
    image = pal[shade]
    image = bevel(image, height, 0.1, 0.16)
    gap = edge < 0.9 * K
    image[gap] = P(mortar)[0] * (0.85 + 0.3 * r.random(gap.sum()))[:, None]
    height[gap] = 0.0
    return tile(speckle(image, r, 0.03, 0.4), height, 1.8, 1.0, 0.92)


def gravel(seed=22):
    r = rng(seed)
    pal = P('#5b5754', '#6e6966', '#827c78', '#97918b', '#aaa49d', '#7a624f', '#93785f', '#bcb6af')
    index, _, edge = voronoi(r, 8, 0.9)
    pick = r.choice(len(pal), 64, p=[0.1, 0.14, 0.16, 0.14, 0.1, 0.1, 0.1, 0.16])
    height = np.clip(edge / (2.6 * K * 0.75), 0, 1) ** 0.6
    image = pal[pick[index]]
    image = bevel(image, height, 0.12, 0.16)
    image[edge < 0.7 * K * 0.75] *= 0.55
    height[edge < 0.7 * K * 0.75] = 0.0
    return tile(speckle(image, r, 0.05, 0.5), height, 1.8, 1.0, 0.95)


def bedrock(seed=21):
    r = rng(seed)
    pal = P('#171717', '#222222', '#2e2e2e', '#3b3b3b', '#494949', '#585858')
    index, _, edge = voronoi(r, 5, 1.0)
    height = np.clip(edge / (3.5 * K * 0.8), 0, 1) ** 0.7 * (0.6 + 0.4 * r.random(25)[index])
    level = np.clip(np.floor(height * 3.5 + (r.random((S, S)) - 0.5) * 1.5 + r.integers(0, 3, 25)[index] * 0.6), 0, 5).astype(int)
    image = bevel(pal[level], height, 0.18, 0.1)
    return tile(speckle(image, r, 0.06, 0.6), height, 2.0, 1.0, 0.95)


# ---------------------------------------------------------------------------------------
# More terrain.


def moss(seed=9):
    r = rng(seed)
    image, _ = shades(mixed(r, 0.7, 4, 2), P('#44631f', '#4f7226', '#5b822d', '#689335', '#77a43f', '#88b64b'), [1, 2, 3, 3, 2, 1])
    height = fbm(r, 2, 2)
    return tile(bevel(image, height, 0.08, 0.2), height, 0.8, 0.5, 1.0)


def water(seed=10):
    r = rng(seed)
    f = mixed(r, 0.3, 8, 3, (2, 1)) + 0.1 * np.sin(XX * 2 * np.pi / (16 * K) + 3 * lattice(r, 8, 8))
    image, _ = shades(f, P('#2a55c7', '#315fd2', '#3a6adc', '#4576e6', '#5587ee', '#6f9df5'), [2, 3, 3, 2, 2, 1])
    return tile(image, None, 0.0, 0.0, 0.08)


def snow(seed=11):
    r = rng(seed)
    image, _ = shades(mixed(r, 0.5, 8, 3), P('#d3e0ea', '#e0ebf2', '#ecf4f8', '#f6fbfd', '#ffffff'), [1, 2, 3, 4, 3])
    height = fbm(r, 8, 3)
    for _ in range(area(14)):
        y, x = r.integers(0, S, 2)
        dot(image, y, x, P('#ffffff')[0])
    return tile(bevel(image, height, 0.03, 0.15), height, 0.6, 0.4, 0.8)


def clay(seed=12):
    r = rng(seed)
    image, _ = shades(mixed(r, 0.4, 8, 3), P('#8d93a6', '#979db0', '#a1a7b9', '#abb0c1', '#b4b9c8'), [1, 2, 3, 2, 1])
    for _ in range(5 * K):
        for y, x in walk(r, r.integers(0, S), r.integers(0, S), int(r.integers(px(6), px(12))), 0.0, 0.18):
            dot(image, y, x, P('#7f8598')[0])
    return tile(speckle(image, r, 0.02, 0.4), fbm(r, 8, 2) * 0.3, 0.4, 0.3, 0.7)


def granite(seed=19):
    r = rng(seed)
    image, _ = shades(mixed(r, 0.45, 8, 3), P('#7d4f41', '#8b5a4c', '#99665a', '#a67268', '#b38176', '#c09287'), [1, 2, 3, 3, 2, 1])
    height = fbm(r, 8, 3) * 0.6
    for _ in range(area(18)):  # Light and dark mineral grains.
        y, x = r.integers(0, S, 2)
        light = r.random() < 0.55
        for k in range(int(r.integers(1, 4))):
            dot(image, y + (k // 2), x + (k % 2), P('#d9b5a8' if light else '#5d392f')[0])
    return tile(bevel(speckle(image, r, 0.03, 0.4), height, 0.06, 0.15), height, 0.8, 0.6, 0.7)


def glowstone(seed=20):
    r = rng(seed)
    pal = P('#8f5416', '#aa6a1c', '#c4811f', '#dd9a29', '#efb53b', '#fbd35f', '#fff0a8')
    index, near, edge = voronoi(r, 5, 0.9)
    cell_level = r.integers(2, 5, 25)
    level = cell_level[index] + (near < 2.2 * K * 0.8) * 1 + (near < 0.9 * K * 0.8) * 1 - (edge < 1.6 * K * 0.8) * 1 - (edge < 0.8 * K * 0.8) * 2
    level = np.clip(level + np.round((r.random((S, S)) - 0.5) * 1.2), 0, 6).astype(int)
    image = pal[level]
    for _ in range(area(22)):
        y, x = r.integers(0, S, 2)
        dot(image, y, x, pal[6])
    return tile(image, np.clip(edge / (4 * K * 0.8), 0, 1), 1.0, 0.5, 0.5)


def sandstone(seed=23):
    r = rng(seed)
    image, _ = shades(mixed(r, 0.5, 8, 3, (1, 4)), P('#c3b377', '#cdbe80', '#d6c88a', '#dfd295', '#e8dca1'), [1, 2, 3, 3, 2])
    height = fbm(r, 8, 2, stretch=(1, 4)) * 0.5
    for y in (5, 13, 22, 28):  # Strata.
        rows = slice(y * K, y * K + K)
        image[rows] *= 0.9
        image[(y + 1) * K % S:(y + 1) * K % S + K] *= 1.04
        height[rows] -= 0.2
    return tile(speckle(image, r, 0.03, 0.4), height, 0.7, 0.5, 0.92)


def terracotta(base, seed, spread=0.07):
    r = rng(seed)
    f = mixed(r, 0.3, 8, 3, (1, 2))
    image = P(base)[0] * (1 + (rank01(f)[..., None] - 0.5) * spread * 2)
    return tile(speckle(image, r, 0.02, 0.3), None, 0.0, 0.0, 0.85)


def ice(seed=31):
    r = rng(seed)
    image, _ = shades(mixed(r, 0.3, 8, 3), P('#82a8e4', '#8db3e9', '#99bdee', '#a6c8f2', '#b4d2f6'), [1, 2, 3, 2, 1])
    for _ in range(4 * K):  # Cracks inside the ice.
        for y, x in walk(r, r.integers(0, S), r.integers(0, S), int(r.integers(px(8), px(16))), None, 0.35):
            dot(image, y, x, P('#d8e8fb')[0])
            dot(image, y + 1, x + 1, P('#6f95d2')[0])
    return tile(image, None, 0.0, 0.0, 0.1)


def packed_ice(seed=32):
    r = rng(seed)
    image, _ = shades(mixed(r, 0.5, 8, 3), P('#628ad3', '#6d95da', '#789fe1', '#85aae7', '#93b6ec', '#a3c3f1'), [1, 2, 3, 3, 2, 1])
    for _ in range(3 * K):
        for y, x in walk(r, r.integers(0, S), r.integers(0, S), int(r.integers(px(6), px(12))), None, 0.4):
            dot(image, y, x, P('#c9ddfa')[0])
    return tile(speckle(image, r, 0.03, 0.4), fbm(r, 8, 2) * 0.4, 0.4, 0.3, 0.2)


def podzol_top(seed=33):
    r = rng(seed)
    image, _ = shades(mixed(r, 0.5, 8, 3), P('#442d12', '#523718', '#61421d', '#725023', '#855e2a', '#986d33'), [1, 2, 3, 3, 2, 1])
    height = fbm(r, 4, 2) * 0.4
    for _ in range(area(18)):  # Needles and bits of leaf on the ground.
        y, x = r.integers(0, S, 2)
        colour = P('#2f1d0a', '#8d7a45', '#a8843e')[int(r.integers(0, 3))]
        for k in range(int(r.integers(2, 4))):
            dot(image, y, x + k, colour)
            height[y % S, (x + k) % S] += 0.2
    return tile(speckle(image, r, 0.03, 0.4), height, 1.0, 0.7, 0.95)


def podzol_side(seed=34):
    r = rng(seed)
    base = dirt()
    top = podzol_top()
    image, mask = fringe(base['rgb'], top['rgb'], r)
    height = base['height'].copy()
    height[mask] = top['height'][mask] + 0.2
    return tile(image, height, 1.0, 0.8, 0.95)


def mud(seed=35):
    r = rng(seed)
    image, _ = shades(mixed(r, 0.4, 8, 3), P('#2f2827', '#383130', '#423a39', '#4d4442', '#5a504d'), [1, 2, 3, 2, 1])
    height = fbm(r, 8, 3)
    for _ in range(7 * K):  # Wet shine.
        y, x = r.integers(0, S, 2)
        for k in range(int(r.integers(px(2), px(5)))):
            dot(image, y, x + k, P('#6e6560')[0])
    return tile(bevel(image, height, 0.08, 0.13), height, 0.9, 0.6, 0.5)


def cactus(seed, top):
    r = rng(seed)
    pal = P('#0a5a1a', '#0f6a21', '#157a29', '#1c8933', '#25983c', '#31a947')
    image, _ = shades(mixed(r, 0.3, 8, 2, (4, 1)), pal, [1, 2, 3, 3, 2, 1])
    height = np.full((S, S), 0.6)
    spine, base = P('#e1efb4')[0], P('#0a4a16')[0]
    if top:
        dist = np.maximum(np.abs(YY - (S - 1) / 2), np.abs(XX - (S - 1) / 2))
        image[dist >= 15 * K] = base
        image[(dist >= 14 * K) & (dist < 15 * K)] = pal[1]
        image[(dist >= 7 * K) & (dist < 8 * K)] = pal[0] * 0.9
        image[dist < 3 * K] = pal[0]
        for y, x in ((6, 6), (6, 25), (25, 6), (25, 25), (15, 7), (15, 24), (7, 15), (24, 15)):
            dot(image, px(y), px(x), spine)
            dot(image, px(y) + 1, px(x) + 1, base)
    else:
        def column(x, colour, level=None):
            image[:, x * K:(x + 1) * K] = colour
            if level is not None:
                height[:, x * K:(x + 1) * K] = level

        for x in (0, 1, 15, 16, 30, 31):  # Dark grooves between three ribs.
            column(x, base if x in (0, 31, 15, 16) else pal[0], 0.1)
        for x in (2, 14, 17, 29):
            column(x, pal[5])
        for row in range(2, 32, 5):  # Spines in small tufts.
            for x in (8, 23):
                sx = px(x + (row // 5) % 2)
                dot(image, px(row), sx, spine)
                dot(image, px(row) + 1, sx + 1, spine * 0.8)
                dot(image, px(row) + 1, sx - 1, spine * 0.8)
                dot(image, px(row) + 2, sx, base)
    return tile(speckle(image, r, 0.03, 0.4), height, 1.0, 0.8, 0.8)


def lava(seed=38):
    r = rng(seed)
    pal = P('#47130a', '#661b0b', '#8e2509', '#c13a0c', '#ea5a10', '#fb8317', '#ffb02c', '#ffe27a')
    index, _, edge = voronoi(r, 4, 1.0)
    glow = np.clip(1 - edge / (5.0 * K), 0, 1)  # Bright along the seams between the plates.
    f = glow * 4.6 + mixed(r, 0.4, 4, 2) * 2.4 + (r.random(16)[index] - 0.5) * 1.2
    return tile(pal[np.clip(np.floor(f), 0, 7).astype(int)], None, 0.0, 0.0, 0.55)


def cherry_leaves(seed=39):
    return leaves(seed, ('#b95d8a', '#cc789f', '#dd91b3', '#ebaac6', '#f6c4d8', '#fde0ea'), 0.13, 85, (2.6, 3.4), (1.5, 2.1))


# ---------------------------------------------------------------------------------------
# Stones: diorite, andesite, tuff, calcite, deepslate and the ores.


def diorite(seed=41):
    r = rng(seed)
    image, _ = shades(mixed(r, 0.4, 8, 3), P('#a9a9a5', '#b8b8b4', '#c7c7c3', '#d5d5d1', '#e2e2de'), [1, 2, 3, 3, 2])
    spots = rank01(fbm(r, 8, 3)) < 0.17
    inner = shades(r.random((S, S)), P('#5f5f5e', '#707070', '#828282', '#949494'), [1, 2, 2, 1])[0]
    image[spots] = inner[spots]
    height = fbm(r, 8, 3) * 0.5
    return tile(bevel(speckle(image, r, 0.03, 0.4), height, 0.06, 0.15), height, 0.7, 0.5, 0.88)


def andesite(seed=42):
    r = rng(seed)
    image, _ = shades(mixed(r, 0.5, 8, 3), P('#6b6b6e', '#777779', '#838385', '#909092', '#9d9d9f', '#aaaaac'), [1, 2, 3, 3, 2, 1])
    height = fbm(r, 8, 3) * 0.5
    return tile(bevel(speckle(image, r, 0.03, 0.4), height, 0.06, 0.15), height, 0.7, 0.5, 0.9)


def tuff(seed=43):
    r = rng(seed)
    image, _ = shades(mixed(r, 0.4, 8, 3, (1, 2)), P('#51534a', '#5d5f55', '#6a6c61', '#777a6d', '#858879', '#939685'), [1, 2, 3, 3, 2, 1])
    height = fbm(r, 8, 3, stretch=(1, 2)) * 0.6
    for _ in range(3 * K):
        for y, x in walk(r, r.integers(0, S), r.integers(0, S), int(r.integers(px(9), px(16))), 0.0, 0.28):
            dot(image, y, x, P('#44463e')[0])
            height[y, x] -= 0.3
    return tile(bevel(speckle(image, r, 0.03, 0.4), height, 0.07, 0.14), height, 0.8, 0.6, 0.9)


def calcite(seed=62):
    r = rng(seed)
    image, _ = shades(mixed(r, 0.45, 8, 3), P('#c9cac6', '#d5d6d2', '#e0e1dd', '#eaebe7', '#f3f4f0'), [1, 2, 3, 3, 2])
    height = fbm(r, 8, 3) * 0.4
    for _ in range(3 * K):
        for y, x in walk(r, r.integers(0, S), r.integers(0, S), int(r.integers(px(8), px(14))), None, 0.35):
            dot(image, y, x, P('#a9aaa6')[0])
    return tile(bevel(speckle(image, r, 0.025, 0.4), height, 0.04, 0.12), height, 0.4, 0.3, 0.55)


def deepslate(seed=63):
    r = rng(seed)
    image, _ = shades(mixed(r, 0.45, 8, 3, (1, 4)), P('#303035', '#3a3a40', '#45454b', '#515157', '#5d5d64', '#6a6a72'), [1, 2, 3, 3, 2, 1])
    height = fbm(r, 8, 3, stretch=(1, 4)) * 0.6
    for y in (4, 11, 19, 26):  # Layers.
        image[y * K:(y + 1) * K] *= 0.86
        image[(y + 1) * K:(y + 2) * K] *= 1.05
        height[y * K:(y + 1) * K] -= 0.3
    for _ in range(2 * K):
        for y, x in walk(r, r.integers(0, S), r.integers(0, S), int(r.integers(px(8), px(14))), 0.0, 0.25):
            dot(image, y, x, P('#25252a')[0])
            height[y, x] -= 0.3
    return tile(bevel(speckle(image, r, 0.03, 0.4), height, 0.08, 0.14), height, 0.9, 0.7, 0.85)


def dark_stone(seed=15):
    r = rng(seed)
    image, _ = shades(mixed(r, 0.5, 8, 3), P('#45454a', '#4e4e54', '#58585e', '#626268', '#6c6c72'), [1, 2, 3, 2, 1])
    return tile(speckle(image, r, 0.03, 0.4), None, 0.0, 0.0, 0.9)


ORES = {  # colours dark to light, roughness of the gems, whether some blobs turn green
    'coal': (('#08080a', '#141416', '#202022', '#343436', '#575759'), 0.9, False),
    'iron': (('#8c5f48', '#aa7a5f', '#c79a7f', '#dcb9a0', '#efd5c0'), 0.85, False),
    'copper': (('#8f3f22', '#b05430', '#cf6e3f', '#e8894f', '#f5a870'), 0.8, True),
    'gold': (('#a8780c', '#cc9a14', '#ecbb22', '#f8d641', '#fff39f'), 0.5, False),
    'diamond': (('#128a9c', '#22b3c4', '#43d4de', '#85eef2', '#d2fdff'), 0.35, False),
    'lapis': (('#102a78', '#17409f', '#2058c8', '#3877ea', '#6a9bf7'), 0.45, False),
    'redstone': (('#6f0808', '#a30f0f', '#d41b1b', '#f23a32', '#ff7d68'), 0.55, False),
}


def ore(kind, base, seed):
    colours, rough, oxidised = ORES[kind]
    r = rng(seed)
    ramp = P(*colours)
    teal = P('#1d6f58', '#2a8f72', '#3db08c', '#6ad2a9', '#a6efce')
    image = base['rgb'].copy()
    height = base['height'].copy()
    shine = np.full((S, S), base['rough'], np.float64)
    centres = []
    for _ in range(400):  # Up to eight blobs that keep their distance from each other.
        cy, cx = r.integers(0, S, 2)
        radius = (2.4 + r.random() * 1.5) * K * 0.85
        if all(np.hypot((cy - y + S / 2) % S - S / 2, (cx - x + S / 2) % S - S / 2) >= radius + rr + 2.2 * K * 0.85 for y, x, rr in centres):
            centres.append((cy, cx, radius))
        if len(centres) == 8:
            break
    harmonics = r.random((len(centres), 3, 2)) * np.array([0.26, 0.18, 0.12])[None, :, None]
    for n, (cy, cx, radius) in enumerate(centres):
        dy, dx = tdelta(cy, cx)
        theta = np.arctan2(dy, dx)
        wobble = sum(harmonics[n, k, 0] * np.cos((k + 2) * theta + harmonics[n, k, 1] * 40) for k in range(3))
        rad = radius * (1 + wobble)
        dist = np.hypot(dy, dx)
        inside = dist <= rad
        dome = np.sqrt(np.clip(1 - (dist / rad) ** 2, 0, 1))
        light = np.clip(0.5 - (dy + dx) / (2.2 * rad), 0, 1)
        value = 0.5 * dome + 0.7 * light + (r.random((S, S)) - 0.5) * 0.45
        level = np.clip(np.floor(value * 4.3), 0, 4).astype(int)
        palette = teal if (oxidised and r.random() < 0.28) else ramp
        image[inside] = palette[level[inside]]
        height[inside] = 0.7 + 0.5 * dome[inside]
        shine[inside] = rough
        ring = (dist > rad) & (dist <= rad + 1.15 * K * 0.7)
        image[ring] *= np.where((dy + dx)[ring] > 0, 0.7, 0.88)[:, None]  # The stone shadows the ore.
        peak = np.unravel_index(np.argmax(np.where(inside, value, -9)), value.shape)
        image[peak] = palette[4] * (0.8 if kind == 'coal' else 1.0)
    result = tile(image, height, 1.3, 1.0, rough)
    result['rough'] = shine
    return result


# ---------------------------------------------------------------------------------------
# All 64 tiles in atlas order.


def build():
    dirt_tile = dirt()
    stone_tile = stone()
    deep = deepslate()
    tiles = [
        grass_top(0),  # 0
        grass_side(GRASS, 1, dirt_tile),  # 1
        dirt_tile,  # 2
        stone_tile,  # 3
        sand(),  # 4
        wood_side(),  # 5
        wood_end(),  # 6
        leaves(7, ('#1f5016', '#29621c', '#357623', '#42892c', '#519c36', '#63b043')),  # 7
        brick(),  # 8
        moss(),  # 9
        water(),  # 10
        snow(),  # 11
        clay(),  # 12
        leaves(13, ('#7c2f0f', '#964015', '#ae5219', '#c4651f', '#d97b28', '#e8923a'), 0.1),  # 13 autumn leaves
        needles(14, ('#12362a', '#1a4533', '#23553d', '#2d6648', '#397856', '#478c64')),  # 14 pine needles
        dark_stone(),  # 15
        birch_bark(),  # 16
        pine_bark(),  # 17
        cobblestone(),  # 18
        granite(),  # 19
        glowstone(),  # 20
        bedrock(),  # 21
        gravel(),  # 22
        sandstone(),  # 23
        red_sand(),  # 24
        terracotta('#955c43', 25),  # 25
        terracotta('#a2531f', 26),  # 26 orange
        terracotta('#b98421', 27),  # 27 yellow
        terracotta('#cfae9d', 28),  # 28 white
        terracotta('#8d3c2d', 29),  # 29 red
        terracotta('#4a3223', 30),  # 30 brown
        ice(),  # 31
        packed_ice(),  # 32
        podzol_top(),  # 33
        podzol_side(),  # 34
        mud(),  # 35
        cactus(36, False),  # 36
        cactus(37, True),  # 37
        lava(),  # 38
        cherry_leaves(),  # 39
        bark(40, ('#352029', '#442b36', '#543645', '#654255', '#775064'), '#241119'),  # 40 cherry bark
        diorite(),  # 41
        andesite(),  # 42
        tuff(),  # 43
        grass_top(44, GRASS_DRY),  # 44 dry grass top
        grass_side(GRASS_DRY, 45, dirt_tile),  # 45 dry grass side
    ]
    for number, kind in enumerate(['coal', 'iron', 'copper', 'gold', 'diamond', 'lapis', 'redstone']):
        tiles.append(ore(kind, stone_tile, 100 + number))  # 46 .. 52
    for number, kind in enumerate(['coal', 'iron', 'copper', 'gold', 'diamond', 'lapis', 'redstone']):
        tiles.append(ore(kind, deep, 200 + number))  # 53 .. 59
    tiles.append(leaves(60, ('#173a0f', '#204c15', '#2a5f1b', '#367323', '#43872c', '#539a37')))  # 60 dark oak leaves
    tiles.append(bark(61, ('#24170c', '#2f1f11', '#3b2917', '#483320', '#573e28'), '#160e07'))  # 61 dark oak bark
    tiles.append(calcite())  # 62
    tiles.append(deep)  # 63
    assert len(tiles) == COLS * ROWS, len(tiles)
    return tiles


def normal_map(height, bump):
    """Tangent space normals, green up in the image. Rows run downwards, so the slope "up" is minus the slope along the rows."""
    if height is None or bump <= 0:
        return np.broadcast_to(np.array([128, 128, 255, 255], np.float64), (S, S, 4)).copy()
    dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * 0.5
    drow = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * 0.5
    n = np.stack([-dx * bump * K, drow * bump * K, np.ones((S, S))], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return np.concatenate([(n * 0.5 + 0.5) * 255, np.full((S, S, 1), 255.0)], -1)


def occlusion_map(height, strength):
    """Darkens the pixels that sit lower than their surroundings: cracks, mortar, pits."""
    ao = np.ones((S, S))
    if height is not None and strength > 0:
        around = sum(shift(height, dy, dx) for dy in (-1, 0, 1) for dx in (-1, 0, 1) if dy or dx) / 8.0
        ao = 1 - np.clip((around - height) * 1.6 * K, 0, 0.55) * strength
    out = np.full((S, S, 4), 255.0)
    out[..., 0] = ao * 255
    return out


def pack(tile_data):
    """The four maps of a tile."""
    colour = np.concatenate([tile_data['rgb'], tile_data['alpha'][..., None]], -1)
    rough = np.broadcast_to(np.asarray(tile_data['rough'], np.float64), (S, S)) * 255.0
    metalrough = np.stack([np.zeros((S, S)), rough, np.zeros((S, S)), np.full((S, S), 255.0)], -1)
    maps = [colour, normal_map(tile_data['height'], tile_data['bump']), metalrough, occlusion_map(tile_data['height'], tile_data['ao'])]
    return [np.clip(np.round(a), 0, 255).astype(np.uint8) for a in maps]


def main(root):
    root = Path(root)
    tiles = build()
    out = {name: np.zeros((ROWS * CELL, COLS * CELL, 4), np.uint8) for name in MAPS}
    averages = []
    for index, tile_data in enumerate(tiles):
        maps = pack(tile_data)
        col, row = index % COLS, index // COLS
        for name, image in zip(MAPS, maps):
            padded = np.pad(image, ((GUTTER, GUTTER), (GUTTER, GUTTER), (0, 0)), mode='edge')
            out[name][row * CELL:(row + 1) * CELL, col * CELL:(col + 1) * CELL] = padded
        rgba = maps[0].astype(np.float64)
        weight = np.maximum(rgba[..., 3:4] / 255.0, 1e-3)
        averages.append((rgba[..., :3] / 255.0 * weight).sum((0, 1)) / weight.sum())
    for name in MAPS:
        write_tga(root / f'voxel_atlas_{name}.tga', out[name])

    scale = 2
    preview = np.full((ROWS * S * scale, COLS * S * scale, 3), 60, np.uint8)
    for index in range(COLS * ROWS):
        col, row = index % COLS, index // COLS
        cell = out['basecolor'][row * CELL + GUTTER:row * CELL + GUTTER + S, col * CELL + GUTTER:col * CELL + GUTTER + S]
        big = np.repeat(np.repeat(cell, scale, 0), scale, 1)
        alpha = big[..., 3:4] / 255.0
        preview[row * S * scale:(row + 1) * S * scale, col * S * scale:(col + 1) * S * scale] = (big[..., :3] * alpha + 60 * (1 - alpha)).astype(np.uint8)
    write_png(root / 'voxel_atlas_preview.png', preview)

    rows = []
    for start in range(0, len(averages), 5):
        rows.append('    ' + ' '.join('{ %.2ff, %.2ff, %.2ff },' % tuple(c) for c in averages[start:start + 5]))
    table = 'constexpr Color kTileColors[]{\n' + '\n'.join(rows) + '\n};'
    if len(sys.argv) > 2:
        hud = Path(sys.argv[2])
        text = hud.read_text()
        begin = text.index('constexpr Color kTileColors[]{')
        end = text.index('};', begin) + 2
        hud.write_text(text[:begin] + table + text[end:])
        print('rewrote kTileColors in', hud)
    else:
        print(table)


if __name__ == '__main__':
    main(sys.argv[1])
