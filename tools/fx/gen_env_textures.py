"""Generates the textures of the sky and the weather (no third-party images: everything is procedural).

Run with any Python 3 that has numpy (Blender's bundled Python works):
  "C:\\Program Files\\Blender Foundation\\Blender 5.3\\5.3\\python\\bin\\python.exe" -I tools/fx/gen_env_textures.py [out_dir]
Default output: <repo>/../art/environment/textures/ (on Miles's PC: D:\\Claude area\\Holdover\\art\\environment\\textures).
Then tools/unreal/make_environment_assets.py imports them into /Game/Environment/Textures.

T_CloudNoise.png   1024 x 1024, tiles. R: heaped cumulus shapes, G: fine detail that erodes their edges, B: streaky
                   high cloud. Linear values (not sRGB). Used by the sky dome and by the cloud shadows on the ground.
T_RainStreaks.png  256 x 1024, tiles. Thin falling streaks of different lengths and strengths (R). Linear.
T_RainDrips.png    256 x 1024, tiles. R: separate drops falling from fixed spots along a roof edge, G: the thin
                   unbroken streams those spots become in heavy rain. Linear.
T_Leaves.png       1024 x 1024, a 2 x 2 atlas of fallen summer leaves (oak, maple, tulip poplar, beech), each
                   yellowed or browned a different way, colour in sRGB, cut-out in alpha.
T_Stars.png        2048 x 2048, the night sky in a stereographic projection of the upper half of the sky
                   (zenith in the middle, horizon on the circle that touches the edges): about 6,000 stars down to
                   about magnitude 6, coloured by temperature, and the faint band of the Milky Way. sRGB.
"""
import math
import os
import struct
import sys
import zlib

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.normpath(os.path.join(REPO, "..", "art", "environment", "textures"))
SEED = 1776


# ---------------------------------------------------------------- helpers
def write_png(path, rgba):
    h, w, _ = rgba.shape
    raw = b"".join(b"\x00" + rgba[y].tobytes() for y in range(h))

    def chunk(tag, data):
        c = struct.pack(">I", len(data)) + tag + data
        return c + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)
    print("wrote", path)


def to8(lin):
    return np.round(np.clip(lin, 0, 1) * 255).astype(np.uint8)


def to_srgb8(lin):
    lin = np.clip(lin, 0, 1)
    s = np.where(lin <= 0.0031308, lin * 12.92, 1.055 * np.power(lin, 1 / 2.4) - 0.055)
    return np.round(s * 255).astype(np.uint8)


def norm01(a):
    a = a - a.min()
    return a / max(a.max(), 1e-9)


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def spectral(h, w, beta, rng, low=1.0, stretch=(1.0, 1.0)):
    """Tiling noise with a 1/f^beta spectrum (FFT noise is periodic by nature)."""
    white = rng.standard_normal((h, w))
    fy = np.fft.fftfreq(h)[:, None] * h * stretch[0]
    fx = np.fft.fftfreq(w)[None, :] * w * stretch[1]
    f = np.sqrt(fx * fx + fy * fy)
    amp = np.where(f < low, 0.0, 1.0 / np.maximum(f, 1e-6) ** beta)
    return norm01(np.real(np.fft.ifft2(np.fft.fft2(white) * amp)))


def worley(h, w, count, rng):
    """Distance to the nearest of `count` random points, wrapping at the edges (tiles); 0 at a point."""
    pts = rng.random((count, 2)) * [h, w]
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    best = np.full((h, w), 1e9, np.float32)
    for py, px in pts:
        dy = np.abs(yy - py)
        dy = np.minimum(dy, h - dy)
        dx = np.abs(xx - px)
        dx = np.minimum(dx, w - dx)
        best = np.minimum(best, dx * dx + dy * dy)
    d = np.sqrt(best)
    return d / d.max()


def blur(img, sigma_y, sigma_x):
    """Gaussian blur that wraps (FFT)."""
    h, w = img.shape
    fy = np.fft.fftfreq(h)[:, None]
    fx = np.fft.fftfreq(w)[None, :]
    g = np.exp(-2 * (math.pi ** 2) * ((fy * sigma_y) ** 2 + (fx * sigma_x) ** 2))
    return np.real(np.fft.ifft2(np.fft.fft2(img) * g))


# ---------------------------------------------------------------- clouds
def cloud_noise():
    rng = np.random.default_rng(SEED)
    n = 1024
    big = spectral(n, n, 1.9, rng, low=1.5)
    cells = 1.0 - worley(n, n, 28, rng)               # rounded heaps
    small_cells = 1.0 - worley(n, n, 140, rng)
    heaps = norm01(0.55 * big + 0.3 * cells ** 1.5 + 0.15 * small_cells ** 2)
    detail = norm01(0.6 * spectral(n, n, 1.1, rng, low=6) + 0.4 * (1.0 - worley(n, n, 420, rng)))
    streaks = spectral(n, n, 1.6, rng, low=1.0, stretch=(4.0, 0.6))  # stretched along x: wisps of high cloud
    rgba = np.zeros((n, n, 4), np.uint8)
    rgba[..., 0] = to8(heaps)
    rgba[..., 1] = to8(detail)
    rgba[..., 2] = to8(streaks)
    rgba[..., 3] = 255
    write_png(os.path.join(OUT, "T_CloudNoise.png"), rgba)


# ---------------------------------------------------------------- rain
def rain_streaks():
    rng = np.random.default_rng(SEED + 1)
    h, w = 1024, 256
    img = np.zeros((h, w), np.float32)
    yy = np.arange(h, dtype=np.float32)
    xx = np.arange(w, dtype=np.float32)
    for _ in range(260):
        x = rng.random() * w
        y0 = rng.random() * h
        length = rng.uniform(30, 190)
        strength = rng.uniform(0.25, 1.0) ** 1.5
        width = rng.uniform(0.45, 0.9)
        dx = np.abs(xx - x)
        dx = np.minimum(dx, w - dx)
        col = np.exp(-0.5 * (dx / width) ** 2)
        dy = (yy - y0) % h                                 # 0 at the head, growing up the tail
        along = np.clip(1.0 - dy / length, 0, 1) ** 0.7 * smoothstep(0, 6, dy + 3)
        img += strength * along[:, None] * col[None, :]
    img = np.clip(img, 0, 1)
    rgba = np.zeros((h, w, 4), np.uint8)
    for c in range(3):
        rgba[..., c] = to8(img)
    rgba[..., 3] = 255
    write_png(os.path.join(OUT, "T_RainStreaks.png"), rgba)


def rain_drips():
    rng = np.random.default_rng(SEED + 2)
    h, w = 1024, 256
    drops = np.zeros((h, w), np.float32)
    streams = np.zeros((h, w), np.float32)
    yy = np.arange(h, dtype=np.float32)[:, None]
    xx = np.arange(w, dtype=np.float32)[None, :]
    spots = np.sort(rng.random(22) * w)
    for x in spots:
        x += rng.uniform(-1, 1)
        dx = np.abs(xx - x)
        dx = np.minimum(dx, w - dx)
        flow = rng.uniform(0.4, 1.0)
        # Thin stream (heavy rain): a wobbling thread.
        wob = x + 0.6 * np.sin(yy / rng.uniform(20, 60) + rng.random() * 6)
        dxs = np.abs(xx - wob)
        dxs = np.minimum(dxs, w - dxs)
        streams += flow * np.exp(-0.5 * (dxs / 0.55) ** 2) * (0.6 + 0.4 * np.sin(yy / rng.uniform(5, 15)) ** 2)
        # Separate drops, each stretched by its speed.
        y = rng.random() * h
        while y < h + 200:
            length = rng.uniform(7, 16)
            dy = (yy - y) % h
            dy = np.where(dy > h / 2, dy - h, dy)
            shape = np.exp(-0.5 * (dy / (length * 0.35)) ** 2) * np.exp(-0.5 * (dx / 1.1) ** 2)
            drops += rng.uniform(0.6, 1.0) * shape
            y += rng.uniform(40, 160) / flow
    rgba = np.zeros((h, w, 4), np.uint8)
    rgba[..., 0] = to8(np.clip(drops, 0, 1))
    rgba[..., 1] = to8(np.clip(streams, 0, 1))
    rgba[..., 3] = 255
    write_png(os.path.join(OUT, "T_RainDrips.png"), rgba)


# ---------------------------------------------------------------- leaves
def leaf_width(kind, y):
    """Half-width of the blade (in frame half-sizes) at y, 0 at the stem end .. 1 at the tip."""
    yc = np.clip(y, 1e-4, 1 - 1e-4)
    if kind == 0:   # white oak: long, with rounded lobes and deep sinuses, widest past the middle
        body = 0.36 * np.sin(np.pi * yc ** 0.8) ** 0.8
        lobes = 0.45 + 0.55 * np.abs(np.sin(np.pi * (yc * 3.6 + 0.15))) ** 0.6
        return body * lobes
    if kind == 1:   # red maple: drawn in leaf_frame (palmate, polar)
        return np.zeros_like(yc)
    if kind == 2:   # tulip poplar: square-ish, wide lobes at the shoulders, a broad shallow notch at the tip
        body = 0.44 * np.clip(yc / 0.25, 0, 1) ** 0.6
        shoulder = 1 - 0.28 * np.exp(-((yc - 0.55) / 0.1) ** 2)
        top = np.sqrt(np.clip((0.97 - yc) / 0.14, 0, 1))
        return body * shoulder * top
    # American beech: an ellipse with a drawn-out tip and small even teeth
    return 0.3 * np.sin(np.pi * yc ** 0.85) ** 0.9 * (1 + 0.05 * np.abs(np.sin(yc * 60)))


def leaf_frame(kind, rng):
    s = 512
    yy, xx = np.mgrid[0:s, 0:s].astype(np.float32)
    u = (xx + 0.5) / s * 2 - 1
    v = 1 - (yy + 0.5) / s * 2
    y = (v + 0.72) / 1.62                       # blade from v = -0.72 (stem end) to v = 0.9 (tip)
    half = leaf_width(kind, y)
    if kind == 2:                               # the notch in the tulip poplar's tip
        half = half * (1 - np.clip((y - 0.8) / 0.17, 0, 1) * np.exp(-(u / 0.16) ** 2))
    edge = half - np.abs(u)
    inside = (y > 0) & (y < 1)
    if kind == 1:
        # Red maple: palmate, three main pointed lobes and two small ones by the stem, toothed.
        cy = v + 0.25
        r = np.sqrt(u * u + cy * cy)
        a = np.arctan2(u, cy)                   # 0 straight up (the middle lobe)
        lobes = np.abs(np.cos(a * 2.5)) ** 1.2
        rad_m = 0.72 * (0.42 + 0.58 * lobes) * (1 - 0.55 * smoothstep(1.9, 2.9, np.abs(a))) * (1 + 0.04 * np.abs(np.sin(a * 40)))
        edge = rad_m - r
        inside = np.ones_like(u, bool)
        half = rad_m
    alpha = smoothstep(-0.006, 0.006, edge) * inside
    stem = (np.abs(u) < 0.012) & (v < (-0.25 if kind == 1 else -0.68)) & (v > -0.97)
    alpha = np.maximum(alpha, stem.astype(np.float32))
    rad = np.maximum(half, 1e-3)
    # Colour: how far the leaf has turned (green -> yellow -> brown), with blotches.
    palettes = [
        ((0.20, 0.26, 0.05), (0.42, 0.30, 0.06), (0.17, 0.09, 0.04)),   # oak: olive, ochre, brown
        ((0.45, 0.33, 0.04), (0.55, 0.14, 0.04), (0.22, 0.08, 0.04)),   # maple: yellow, red, brown
        ((0.52, 0.42, 0.05), (0.40, 0.30, 0.05), (0.18, 0.10, 0.04)),   # tulip poplar: bright yellow
        ((0.30, 0.24, 0.07), (0.36, 0.22, 0.07), (0.16, 0.10, 0.05)),   # beech: tan
    ]
    c0, c1, c2 = (np.array(c, np.float32) for c in palettes[kind])
    blot = spectral(s, s, 1.6, rng, low=2.0)
    fine = spectral(s, s, 0.9, rng, low=20.0)
    t = np.clip(blot * 1.2 - 0.1, 0, 1)
    col = c0[None, None] * (1 - t)[..., None] + c1[None, None] * t[..., None]
    brown = smoothstep(0.03, 0.0, edge) * 0.8 + smoothstep(0.7, 0.95, blot) * 0.6
    col = col * (1 - brown[..., None]) + c2[None, None] * brown[..., None]
    # Veins: a midrib and side veins running out toward the tip.
    mid = np.exp(-0.5 * (u / 0.008) ** 2)
    side_a = np.abs(np.sin((y - np.abs(u) * 1.1) * 30))
    side = np.exp(-((1 - side_a) / 0.03) ** 2) * (np.abs(u) < rad * 0.85) * 0.25
    vein = np.clip(mid + side, 0, 1)
    col = col * (1 + 0.3 * vein[..., None])
    col = col * (0.85 + 0.3 * fine[..., None])
    stem_col = np.array((0.16, 0.10, 0.05), np.float32)
    col = np.where(stem[..., None], stem_col[None, None], col)
    return col, alpha


def leaves():
    rng = np.random.default_rng(SEED + 3)
    s = 512
    rgba = np.zeros((2 * s, 2 * s, 4), np.uint8)
    for k in range(4):
        col, alpha = leaf_frame(k, rng)
        r0, c0 = (k // 2) * s, (k % 2) * s
        rgba[r0:r0 + s, c0:c0 + s, :3] = to_srgb8(col)
        rgba[r0:r0 + s, c0:c0 + s, 3] = to8(alpha)
    write_png(os.path.join(OUT, "T_Leaves.png"), rgba)


# ---------------------------------------------------------------- stars
def star_rgb(temp_k):
    """Rough blackbody tint, normalised."""
    t = temp_k / 100.0
    r = 1.0 if t <= 66 else np.clip(1.292936 * (t - 60) ** -0.1332047, 0, 1)
    g = np.clip(0.390081 * math.log(t) - 0.631841, 0, 1) if t <= 66 else np.clip(1.129891 * (t - 60) ** -0.0755148, 0, 1)
    b = 1.0 if t >= 66 else (0.0 if t <= 19 else np.clip(0.543207 * math.log(t - 10) - 1.196254, 0, 1))
    c = np.array((r, g, b), np.float32) ** 2.2
    return c / max(c.max(), 1e-6)


def stars():
    rng = np.random.default_rng(SEED + 4)
    n = 2048
    img = np.zeros((n, n, 3), np.float32)
    # The Milky Way: a band along a great circle, tilted, with dark lanes.
    yy, xx = np.mgrid[0:n, 0:n].astype(np.float32)
    su = (xx + 0.5) / n * 2 - 1
    sv = (yy + 0.5) / n * 2 - 1
    rr = su * su + sv * sv
    dz = (1 - rr) / (1 + rr)                       # inverse stereographic
    dx = 2 * su / (1 + rr)
    dy = 2 * sv / (1 + rr)
    pole = np.array((0.55, -0.35, 0.76))
    pole /= np.linalg.norm(pole)
    lat = dx * pole[0] + dy * pole[1] + dz * pole[2]
    band = np.exp(-(lat / 0.16) ** 2)
    clouds = spectral(n, n, 1.4, rng, low=3.0)
    lanes = smoothstep(0.35, 0.65, spectral(n, n, 1.7, rng, low=4.0))
    mw = band * (0.4 + 0.6 * clouds) * (1 - 0.6 * lanes * np.exp(-(lat / 0.06) ** 2))
    img += (0.012 * mw)[..., None] * np.array((0.9, 0.92, 1.0), np.float32)[None, None]
    # Stars: uniform over the sky, more of them near the band, brightness from magnitude.
    count = 6500
    placed = 0
    sigma = 0.75
    while placed < count:
        d = rng.standard_normal(3)
        d /= np.linalg.norm(d)
        if d[2] < -0.06:
            continue
        near = math.exp(-((d @ pole) / 0.25) ** 2)
        if rng.random() > 0.55 + 0.45 * near:
            continue
        placed += 1
        u = d[0] / (1 + d[2])
        v = d[1] / (1 + d[2])
        px = (u * 0.5 + 0.5) * n
        py = (v * 0.5 + 0.5) * n
        if not (2 <= px < n - 2 and 2 <= py < n - 2):
            continue
        mag = 6.5 - 6.5 * rng.random() ** 0.28     # most stars faint, a few bright ones
        flux = 10 ** (-0.4 * (mag - 0.5))
        temp = float(np.clip(rng.normal(5800, 2200), 2800, 16000))
        col = star_rgb(temp) * flux
        ix, iy = int(px), int(py)
        for oy in (-2, -1, 0, 1, 2):
            for ox in (-2, -1, 0, 1, 2):
                wgt = math.exp(-0.5 * ((ix + ox + 0.5 - px) ** 2 + (iy + oy + 0.5 - py) ** 2) / sigma ** 2)
                img[iy + oy, ix + ox] += col * wgt
    rgba = np.zeros((n, n, 4), np.uint8)
    rgba[..., :3] = to_srgb8(img)
    rgba[..., 3] = 255
    write_png(os.path.join(OUT, "T_Stars.png"), rgba)


def main():
    os.makedirs(OUT, exist_ok=True)
    only = set(sys.argv[2:])
    for name, make in (("clouds", cloud_noise), ("rain", rain_streaks), ("drips", rain_drips), ("leaves", leaves), ("stars", stars)):
        if not only or name in only:
            make()


if __name__ == "__main__":
    main()
