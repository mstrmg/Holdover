"""Generates the bullet impact textures: decals (holes, lead splash, dents, craters), flying debris and dust.
Everything is procedural (numpy noise), no third-party images.

Run with any Python 3 that has numpy (Blender's bundled Python works):
  "C:\\Program Files\\Blender Foundation\\Blender 5.3\\5.3\\python\\bin\\python.exe" -I tools/fx/gen_impact_textures.py [out_dir]
Default output: <repo>/../art/fx/impacts/ (on Miles's PC: D:\\Claude area\\Holdover\\art\\fx\\impacts).
Imported to /Game/FX/Impacts by tools/unreal/import_impacts.py.

Every atlas is 2048 x 2048, 4 x 4 frames of 512 px, frame index = row * 4 + column (row 0 at the top).
Each decal atlas has three files:
  <Name>_BC.png  base colour (sRGB) + opacity in alpha
  <Name>_N.png   tangent-space normal (OpenGL style, green up)
  <Name>_M.png   R roughness, G metallic, B unused (linear)

T_ImpactPaper    0-3  pistol entry holes (bullet wipe ring)     4-7  rifle entry holes (thin wipe, crisp)
                 8-11 exit tears on the cardboard backer       12-15 cardboard-only hits (no paper)
                 The hole's radius is HOLE_R of the frame (frame width = 4.35 bullet diameters).
T_ImpactSteel    0-5  pistol lead splash on paint              6-7  glancing smears (streak runs to +U)
                 8-11 rifle hits (pit, jacket smear, paint ring) 12-15 dents only (bare steel, no splash)
T_ImpactWood     0-3  entry holes in sawn wood (grain along U)  4-7  exit blowouts (grain along U)
                 8-11 bark hits (bark blown off, pale wood)    12-15 grazes (gouge runs to +U)
T_ImpactGround   0-3  dirt craters                             4-7  leaf litter strikes
                 8-11 stone chips (rock, gravel)               12-15 torn turf (grass, moss)
T_ImpactBits     flying pieces, opacity mask in alpha (+ _N):
                 0 dry oak leaf piece 1 beech leaf 2 green leaf piece 3 dark wet leaf
                 4 long splinter 5 bark chip 6 wood chip 7 short splinter
                 8 dirt clod 9 dirt crumb 10 pebble 11 pale stone chip
                 12 grass blade bits 13 moss tuft 14 paper confetti 15 cardboard flake
T_ImpactDust     density in every channel (linear):
                 0-7 soft billowing puffs  8-11 upward jets of spray (from the bottom centre)  12-15 thin powder haze
"""
import math
import os
import struct
import sys
import zlib

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.normpath(os.path.join(REPO, "..", "art", "fx", "impacts"))
F = 512
N = 4
HOLE_R = 0.23  # in frame units (-1..1): the bullet's radius on the paper atlas

rng = np.random.default_rng(4570)


# =============================================================== basics
def frame_coords():
    v, u = np.mgrid[0:F, 0:F].astype(np.float64)
    u = (u + 0.5) / F * 2 - 1
    v = 1 - (v + 0.5) / F * 2
    return u, v


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def value_noise(x, y, seed):
    r = np.random.default_rng(seed)
    grid = r.random((257, 257))
    x0 = np.floor(x).astype(np.int64)
    y0 = np.floor(y).astype(np.int64)
    fx, fy = x - x0, y - y0
    sx = fx * fx * fx * (fx * (fx * 6 - 15) + 10)
    sy = fy * fy * fy * (fy * (fy * 6 - 15) + 10)
    def g(ix, iy):
        return grid[np.mod(ix, 256), np.mod(iy, 256)]
    a, b, c, d = g(x0, y0), g(x0 + 1, y0), g(x0, y0 + 1), g(x0 + 1, y0 + 1)
    return (a * (1 - sx) + b * sx) * (1 - sy) + (c * (1 - sx) + d * sx) * sy


def fbm(x, y, octaves=5, freq=4.0, gain=0.5, seed=None):
    seed = int(rng.integers(1 << 30)) if seed is None else seed
    total = np.zeros_like(x)
    amp, norm, f = 1.0, 0.0, freq
    for o in range(octaves):
        total += amp * value_noise(x * f + 31.7 * o, y * f - 17.3 * o, seed + o)
        norm += amp
        amp *= gain
        f *= 2.0
    return total / norm


def angle_noise(th, freq, octaves=4, seed=None):
    """Noise that wraps round the circle (by sampling a circle in 2D noise)."""
    return fbm(np.cos(th) * freq / 6.283, np.sin(th) * freq / 6.283, octaves=octaves, freq=6.283, seed=seed)


def polar(u, v):
    return np.sqrt(u * u + v * v), np.arctan2(v, u)


def height_to_normal(h, strength):
    """h in frame units; returns RGB 0..1 tangent normal (green up = +v)."""
    gy, gx = np.gradient(h)
    # rows go down the image while v goes up: flip the row gradient
    nx = -gx * strength
    ny = gy * strength
    nz = np.ones_like(h)
    l = np.sqrt(nx * nx + ny * ny + nz * nz)
    return np.stack([nx / l * 0.5 + 0.5, ny / l * 0.5 + 0.5, nz / l * 0.5 + 0.5], -1)


def mix(a, b, t):
    t = t[..., None] if np.ndim(t) == np.ndim(a) - 1 else t
    return a * (1 - t) + b * t


def col(c, shape):
    return np.broadcast_to(np.array(c, dtype=np.float64), shape + (3,)).copy()


def edge_fade(u, v, m=0.04):
    return np.clip((1 - np.abs(u)) / m, 0, 1) * np.clip((1 - np.abs(v)) / m, 0, 1)


def blobs(u, v, count, rmin, rmax, reach, seed, cluster_r=None, aspect=1.0, angle=None):
    """Mask of scattered round specks (droplets, crumbs, flecks)."""
    r = np.random.default_rng(seed)
    out = np.zeros_like(u)
    for _ in range(count):
        if cluster_r is not None:
            a = r.uniform(0, 2 * math.pi)
            d = cluster_r + r.exponential(reach)
            cx, cy = math.cos(a) * d, math.sin(a) * d
        else:
            cx, cy = r.uniform(-reach, reach), r.uniform(-reach, reach)
        rad = r.uniform(rmin, rmax)
        du, dv = u - cx, v - cy
        if angle is not None:
            ca, sa = math.cos(angle), math.sin(angle)
            du, dv = du * ca + dv * sa, -du * sa + dv * ca
            du = du / aspect
        d2 = (du * du + dv * dv) / (rad * rad)
        out = np.maximum(out, np.clip(1.5 - d2 * 1.5, 0, 1))
    return out


def rays(th, r, count, len_rng, width_rng, seed, start=0.0, taper=1.5, bend=0.0):
    """Radial streaks from the centre: value 0..1, 1 at the root fading to the tip."""
    g = np.random.default_rng(seed)
    out = np.zeros_like(r)
    for _ in range(count):
        a0 = g.uniform(-math.pi, math.pi)
        ln = g.uniform(*len_rng)
        w = g.uniform(*width_rng)
        d = np.angle(np.exp(1j * (th - a0 - bend * r)))
        along = np.clip((r - start) / max(ln - start, 1e-3), 0, 1)
        width = w * (1 - along) ** taper + 0.002
        across = np.abs(d) * r
        val = np.clip(1 - across / width, 0, 1) * (r > start * 0.5) * (r < ln)
        out = np.maximum(out, val * (1 - along * 0.6))
    return out


# =============================================================== PNG
def write_png(path, arr):
    """arr: H x W x C float 0..1 (C = 3 or 4), already in the stored colour space."""
    a = np.clip(arr * 255 + 0.5, 0, 255).astype(np.uint8)
    h, w, c = a.shape
    raw = b"".join(b"\x00" + a[y].tobytes() for y in range(h))
    ctype = 6 if c == 4 else 2
    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, ctype, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b"")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(png)
    print("wrote", path)


def srgb(lin):
    lin = np.clip(lin, 0, 1)
    return np.where(lin <= 0.0031308, lin * 12.92, 1.055 * np.power(lin, 1 / 2.4) - 0.055)


class Atlas:
    def __init__(self, channels):
        self.img = np.zeros((F * N, F * N, channels))

    def put(self, k, frame):
        r, c = divmod(k, N)
        self.img[r * F:(r + 1) * F, c * F:(c + 1) * F] = frame


class DecalAtlas:
    """Collects base colour + alpha, normal and roughness/metal frames."""
    def __init__(self):
        self.bc = Atlas(4)
        self.n = Atlas(3)
        self.m = Atlas(3)

    def put(self, k, rgb, alpha, height, rough, metal, nstrength=60.0):
        u, v = frame_coords()
        fade = edge_fade(u, v)
        alpha = np.clip(alpha, 0, 1) * fade
        self.bc.put(k, np.concatenate([srgb(rgb), alpha[..., None]], -1))
        nrm = height_to_normal(height * fade, nstrength)
        self.n.put(k, nrm)
        self.m.put(k, np.stack([np.clip(rough, 0, 1), np.clip(metal, 0, 1), alpha], -1))

    def write(self, name):
        write_png(os.path.join(OUT, name + "_BC.png"), self.bc.img)
        write_png(os.path.join(OUT, name + "_N.png"), self.n.img)
        write_png(os.path.join(OUT, name + "_M.png"), self.m.img)


# =============================================================== paper
def paper_entry(k, rifle):
    u, v = frame_coords()
    s = 1000 + k * 7
    r, th = polar(u, v)
    R = HOLE_R * (0.93 if rifle else 0.97)
    # Paper is elastic: the hole's edge is slightly torn, with tiny radial nicks.
    rag = (angle_noise(th, 18, 4, s) - 0.5) * 0.06 + (angle_noise(th, 60, 2, s + 1) - 0.5) * 0.03
    nicks = rays(th, r, int(rng.integers(3, 8)), (R * 1.15, R * 1.45), (0.006, 0.014), s + 2, start=R * 0.8)
    edge = R * (1 + rag)
    hole = smoothstep(edge + 0.008, edge - 0.008, r)
    hole = np.maximum(hole, smoothstep(0.25, 0.6, nicks))
    # Torn fibres at the edge: thin white hairs reaching into the hole.
    # Torn fibres at the edge: short pale hairs curling a little way into the hole (on black ink they show white).
    fib = rays(th, r, 70, (R * 1.03, R * 1.1), (0.0025, 0.005), s + 3, start=R * 0.75, taper=0.8)
    fib = fib * smoothstep(R * 0.8, R * 0.93, r) * (0.4 + 0.6 * fbm(u * 9, v * 9, 3, 6, seed=s + 9))
    # Bullet wipe: grey-black lubricant and powder rubbed off the bullet, a ring just outside the hole.
    wipe_w = (0.025 if rifle else 0.05) * (0.75 + 0.5 * angle_noise(th, 5, 3, s + 4))
    wipe = smoothstep(edge + wipe_w, edge + wipe_w * 0.35, r) * (0.7 + 0.3 * fbm(u * 3, v * 3, 4, 6, seed=s + 5))
    wipe *= (0.7 if rifle else 0.95)
    # Inside, from the edge in: the torn paper itself (the white stock under the ink, pushed inward as a grey ragged
    # lip), then the torn wall of the cardboard backer (light brown fibre), then the dark tunnel. This lip is what makes
    # a hole in the black bull readable: real holes in black show a grey-white ring of torn fibre, not a dark dot.
    lip_in = edge * (0.74 + 0.2 * angle_noise(th, 11, 4, s + 10))
    lip = smoothstep(lip_in - 0.006, lip_in + 0.006, r) * hole
    lip *= 0.45 + 0.55 * fbm(u * 14, v * 14, 3, 6, seed=s + 11)
    lip *= smoothstep(0.2, 0.55, angle_noise(th, 6, 3, s + 14))  # torn away in places, not a neat grommet
    wall_in = edge * (0.6 + 0.1 * angle_noise(th, 12, 3, s + 13))
    wall = smoothstep(wall_in - 0.01, wall_in + 0.02, r) * hole * (1 - lip)
    core = 0.015 + 0.025 * fbm(u * 6, v * 6, 4, 8, seed=s + 6)
    inside = np.stack([core * 1.2, core, core * 0.75], -1)
    card = col((0.36, 0.28, 0.18), u.shape) * (0.7 + 0.6 * fbm(u * 12, v * 12, 3, 6, seed=s + 12))[..., None]
    inside = mix(inside, card, wall * 0.75)
    inside = mix(inside, col((0.58, 0.56, 0.52), u.shape), lip * 0.85)
    rgb = mix(col((0.06, 0.06, 0.065), u.shape), inside, hole)
    rgb = mix(rgb, col((0.66, 0.64, 0.6), u.shape), fib)
    alpha = np.maximum(hole, wipe)
    alpha = np.maximum(alpha, fib * 0.85)
    height = -hole * 0.02 - smoothstep(edge + 0.05, edge, r) * 0.006
    rough = 0.85 - wipe * 0.25
    return rgb, alpha, height, rough, np.zeros_like(u)


def paper_exit(k):
    """Back of the cardboard: the bullet pushes out a ragged star of torn layers."""
    u, v = frame_coords()
    s = 2000 + k * 7
    r, th = polar(u, v)
    R = HOLE_R * 1.05
    petals = rays(th, r, int(rng.integers(4, 8)), (R * 1.6, R * 2.6), (0.05, 0.11), s, start=0.0, taper=1.1)
    tornr = R * (1 + 0.35 * angle_noise(th, 9, 4, s + 1)) + petals * 0.25
    hole = smoothstep(tornr * 0.75 + 0.01, tornr * 0.75 - 0.01, r)
    flap = smoothstep(tornr + 0.02, tornr - 0.03, r) * (1 - hole)
    fibres = fbm(u * 10, v * 10, 4, 10, seed=s + 2)
    fresh = col((0.62, 0.5, 0.36), u.shape)  # torn cardboard inside is lighter
    fresh = fresh * (0.75 + 0.5 * fibres[..., None])
    rgb = mix(fresh * 1.15, col((0.008, 0.006, 0.005), u.shape), hole)  # lighter torn flaps round a black opening
    lift = flap * (0.6 + 0.4 * fbm(u * 5, v * 5, 3, 6, seed=s + 3))
    crumbs = blobs(u, v, 26, 0.004, 0.014, R * 0.9, s + 4, cluster_r=R * 1.3)
    rgb = mix(rgb, fresh * 0.9, crumbs * (1 - hole))
    alpha = np.maximum(np.maximum(hole, flap), crumbs * 0.8)
    height = lift * 0.05 * smoothstep(tornr, tornr * 0.75, r) - hole * 0.04
    rough = np.full_like(u, 0.9)
    return rgb, alpha, height, rough, np.zeros_like(u)


def card_only(k):
    """A hit on bare cardboard (backer edge, cardboard silhouettes): punched hole, a lighter crushed rim."""
    u, v = frame_coords()
    s = 3000 + k * 7
    r, th = polar(u, v)
    R = HOLE_R * 0.95
    edge = R * (1 + (angle_noise(th, 14, 4, s) - 0.5) * 0.12)
    hole = smoothstep(edge + 0.008, edge - 0.008, r)
    rim = smoothstep(edge + 0.06, edge, r) * (1 - hole)
    wipe = smoothstep(edge + 0.05, edge, r) * 0.5 * fbm(u * 4, v * 4, 3, 6, seed=s + 1)
    rgb = mix(col((0.5, 0.4, 0.28), u.shape), col((0.02, 0.016, 0.012), u.shape), hole)
    rgb = mix(rgb, col((0.08, 0.07, 0.06), u.shape), wipe * (1 - hole))
    alpha = np.maximum(hole, rim * 0.55 + wipe)
    height = -hole * 0.02 - rim * 0.008
    return rgb, alpha, height, np.full_like(u, 0.9), np.zeros_like(u)


def build_paper():
    at = DecalAtlas()
    for k in range(4):
        at.put(k, *paper_entry(k, False))
        at.put(4 + k, *paper_entry(4 + k, True))
        at.put(8 + k, *paper_exit(8 + k))
        at.put(12 + k, *card_only(12 + k))
    at.write("T_ImpactPaper")


# =============================================================== steel
LEAD = (0.4, 0.41, 0.43)
BARE = (0.16, 0.165, 0.17)
COPPER = (0.55, 0.3, 0.16)


def steel_splash(k, rifle=False):
    u, v = frame_coords()
    s = 4000 + k * 11
    r, th = polar(u, v)
    # Paint blasted off around the strike, ragged and flaky.
    pr = (0.2 if not rifle else 0.26) * (0.8 + 0.5 * angle_noise(th, 7, 4, s))
    paint_off = smoothstep(pr + 0.02, pr - 0.02, r)
    flakes = blobs(u, v, 60, 0.006, 0.02, 0.07, s + 1, cluster_r=pr * 0.95)
    flakes *= (fbm(u * 8, v * 8, 3, 6, seed=s + 2) > 0.45)
    bare = np.maximum(paint_off, flakes)
    # Lead splash: a bright smeared centre and splatter thrown out flat along the plate.
    cr = (0.1 if not rifle else 0.06) * (0.85 + 0.4 * angle_noise(th, 6, 3, s + 3))
    centre = smoothstep(cr + 0.02, cr - 0.01, r)
    # Splatter: short, blotchy spikes of molten lead thrown flat along the plate, then droplets beyond them.
    nray = 30 if not rifle else 20
    spl = rays(th, r, nray, (0.16, 0.5) if not rifle else (0.12, 0.38), (0.015, 0.045), s + 4, start=0.02, taper=1.6)
    spl *= 0.55 + 0.45 * fbm(u * 10, v * 10, 3, 6, seed=s + 10)
    blot = smoothstep(cr * 2.1, cr * 1.0, r * (0.8 + 0.5 * angle_noise(th, 11, 3, s + 11)))
    spl = np.maximum(spl, blot * 0.85)
    drops = blobs(u, v, 110 if not rifle else 50, 0.003, 0.011, 0.12, s + 5, cluster_r=0.22)
    lead = np.maximum(np.maximum(centre, spl * 0.95), drops * 0.9)
    lead_t = fbm(u * 7, v * 7, 4, 8, seed=s + 6)
    rgb = col(BARE, u.shape) * (0.8 + 0.4 * fbm(u * 5, v * 5, 3, 7, seed=s + 7))[..., None]
    leadc = col(LEAD, u.shape) * (0.8 + 0.4 * lead_t)[..., None]
    if rifle:
        # Jacket copper smeared into the pit.
        cu = smoothstep(cr * 2.2, cr * 0.6, r) * (fbm(u * 5, v * 5, 3, 5, seed=s + 8) > 0.5)
        leadc = mix(leadc, col(COPPER, u.shape), cu * 0.6)
    rgb = mix(rgb, leadc, lead)
    alpha = np.maximum(bare, lead)
    # Burnt powder and lead dust: a faint grey halo on the paint.
    halo = smoothstep(0.75, 0.15, r) * 0.25 * fbm(u * 3, v * 3, 3, 4, seed=s + 9)
    rgb = mix(rgb, col((0.3, 0.3, 0.31), u.shape), halo * (1 - alpha))
    alpha = np.maximum(alpha, halo)
    pit = smoothstep(cr * 1.3, 0.0, r)
    height = -pit * (0.03 if rifle else 0.015) + lead * 0.004 + paint_off * 0.0
    height -= bare * 0.002
    rough = mix(np.full_like(u, 0.5), np.full_like(u, 0.32), lead)
    rough = np.where(bare > lead, 0.38, rough)
    metal = np.maximum(lead * 0.85, bare * 0.95)
    return rgb, alpha, height, rough, metal


def steel_smear(k):
    """Glancing hit: lead and paint wiped along the plate in the bullet's direction (+U)."""
    u, v = frame_coords()
    s = 5000 + k * 11
    x = u + 0.55  # starts left, runs right
    w = 0.045 * (1 + 0.8 * smoothstep(0, 0.35, x)) * (1 - 0.65 * smoothstep(0.45, 1.35, x))
    across = v + 0.04 * (fbm(u * 2, v * 0 + k, 3, 3, seed=s) - 0.5)
    env = np.sqrt(np.clip(1 - ((x - 0.68) / 0.74) ** 2, 0, 1))  # rounded at both ends, nothing cut square
    body = smoothstep(w, w * 0.3, np.abs(across)) * env
    streaks = fbm(u * 0.6, v * 18, 3, 6, seed=s + 1)
    lead = body * smoothstep(0.35, 0.7, streaks + 0.25 * (1 - smoothstep(0, 0.5, x)))
    env_p = np.sqrt(np.clip(1 - ((x - 0.68) / 0.82) ** 2, 0, 1))
    paint = smoothstep(w * 1.6, w * 0.8, np.abs(across)) * env_p
    rgb = mix(col(BARE, u.shape), col(LEAD, u.shape), lead)
    alpha = np.maximum(paint, lead)
    height = -body * 0.01 * smoothstep(0.6, 0.0, x)
    rough = np.where(lead > 0.4, 0.33, 0.4)
    metal = np.maximum(lead, paint) * 0.9
    return rgb, alpha, height, rough, metal


def steel_dent(k):
    u, v = frame_coords()
    s = 6000 + k * 11
    r, th = polar(u, v)
    R = 0.16 + 0.04 * k
    dent = np.exp(-(r / R) ** 2 * 2)
    rimr = R * 1.15
    rim = np.exp(-((r - rimr) / (R * 0.25)) ** 2) * 0.25
    bare = smoothstep(R * 0.9, R * 0.5, r * (1 + 0.3 * (angle_noise(th, 8, 3, s) - 0.5)))
    rgb = col(BARE, u.shape) * 1.15
    alpha = np.maximum(bare, dent * 0.15)
    height = -dent * 0.05 + rim * 0.05
    return rgb, alpha, height, np.full_like(u, 0.36), bare * 0.95


def build_steel():
    at = DecalAtlas()
    for k in range(6):
        at.put(k, *steel_splash(k))
    for k in range(6, 8):
        at.put(k, *steel_smear(k))
    for k in range(8, 12):
        at.put(k, *steel_splash(k, rifle=True))
    for k in range(12, 16):
        at.put(k, *steel_dent(k - 12))
    at.write("T_ImpactSteel")


# =============================================================== wood
FRESH = (0.46, 0.33, 0.19)
SAP = (0.56, 0.45, 0.29)


def wood_entry(k, exit_side=False):
    """Sawn timber, grain along U: fibres tear further along the grain than across."""
    u, v = frame_coords()
    s = 7000 + k * 13
    r, th = polar(u * 0.75, v * 1.35)  # stretched along the grain
    R = 0.13 if not exit_side else 0.22
    rag = angle_noise(th, 10, 4, s)
    edge = R * (0.85 + 0.45 * rag)
    hole = smoothstep(edge * 0.55 + 0.01, edge * 0.55 - 0.01, polar(u, v)[0] * (0.9 + 0.2 * rag))
    torn = smoothstep(edge + 0.03, edge - 0.02, r) * (1 - hole)
    splint = fbm(u * 1.2, v * 30, 3, 5, seed=s + 1)  # long fibres
    fibres_out = smoothstep(edge * (1.9 if exit_side else 1.4), edge, r) * smoothstep(0.55, 0.75, splint)
    torn = np.maximum(torn, fibres_out)
    fresh = col(FRESH, u.shape) * (0.75 + 0.45 * fbm(u * 2, v * 25, 3, 5, seed=s + 2))[..., None]
    rgb = mix(fresh, col((0.03, 0.022, 0.015), u.shape), hole)
    # Burnished, slightly scorched ring right at the hole on the entry side.
    if not exit_side:
        burn = smoothstep(edge * 0.75, edge * 0.5, polar(u, v)[0]) * (1 - hole)
        rgb = mix(rgb, col((0.2, 0.15, 0.1), u.shape), burn * 0.6)
    alpha = np.maximum(hole, torn)
    height = -hole * 0.04 + torn * (0.02 if exit_side else -0.006) * (0.5 + splint)
    rough = np.full_like(u, 0.8)
    return rgb, alpha, height, rough, np.zeros_like(u)


def bark_hit(k):
    u, v = frame_coords()
    s = 8000 + k * 13
    r, th = polar(u, v * 1.2)
    R = 0.32 * (0.6 + 0.9 * angle_noise(th, 7, 4, s))
    off = smoothstep(R + 0.03, R - 0.03, r)
    hole = smoothstep(0.075, 0.055, polar(u, v)[0] * (0.9 + 0.25 * angle_noise(th, 9, 3, s + 1)))
    sap = col(SAP, u.shape) * (0.75 + 0.4 * fbm(u * 2, v * 22, 3, 5, seed=s + 2))[..., None]
    # Inner bark (phloem) ring: orange-brown between the dark bark and the pale wood.
    inner = smoothstep(R - 0.09, R - 0.01, r) * off
    rgb = mix(sap, col((0.45, 0.25, 0.12), u.shape), inner * 0.8)
    rgb = mix(rgb, col((0.025, 0.02, 0.012), u.shape), hole)
    splinters = rays(np.arctan2(v, u), polar(u, v)[0], 14, (0.1, 0.3), (0.01, 0.025), s + 3, start=0.05)
    rgb = mix(rgb, sap * 1.1, splinters * (1 - hole) * 0.8)
    alpha = np.maximum(off, hole)
    height = -off * 0.05 - hole * 0.05 + splinters * 0.01
    return rgb, alpha, height, np.full_like(u, 0.75), np.zeros_like(u)


def wood_graze(k):
    u, v = frame_coords()
    s = 9000 + k * 13
    x = u + 0.7
    w = 0.03 + 0.06 * smoothstep(0, 0.6, x) * smoothstep(1.7, 1.0, x)
    across = np.abs(v + 0.03 * (fbm(u * 2, v * 0, 3, 3, seed=s) - 0.5))
    gouge = smoothstep(w, w * 0.4, across) * smoothstep(0.0, 0.1, x) * smoothstep(1.7, 1.3, x)
    lifted = smoothstep(w * 2.2, w, across) * (1 - gouge) * smoothstep(0.65, 0.8, fbm(u * 1.5, v * 20, 3, 5, seed=s + 1)) * smoothstep(0, 0.2, x)
    fresh = col(FRESH, u.shape) * (0.8 + 0.4 * fbm(u * 1.5, v * 25, 3, 5, seed=s + 2))[..., None]
    rgb = mix(fresh, fresh * 0.5, gouge * 0.6)
    alpha = np.maximum(gouge, lifted)
    height = -gouge * 0.03 + lifted * 0.01
    return rgb, alpha, height, np.full_like(u, 0.8), np.zeros_like(u)


def build_wood():
    at = DecalAtlas()
    for k in range(4):
        at.put(k, *wood_entry(k))
        at.put(4 + k, *wood_entry(4 + k, exit_side=True))
        at.put(8 + k, *bark_hit(8 + k))
        at.put(12 + k, *wood_graze(12 + k))
    at.write("T_ImpactWood")


# =============================================================== ground
SOIL = (0.07, 0.045, 0.027)  # fresh forest soil: dark and warm (round 3: the old grey-brown read purple-blue)


def dirt_crater(k):
    u, v = frame_coords()
    s = 10000 + k * 17
    r, th = polar(u, v)
    R = 0.2 * (0.8 + 0.5 * angle_noise(th, 6, 4, s))
    pit = smoothstep(R, R * 0.3, r)
    rimw = R * 0.6
    rim = np.exp(-((r - R * 1.15) / rimw) ** 2)
    throw = rays(th, r, 18, (0.28, 0.55), (0.02, 0.05), s + 1, start=0.12, taper=1.2)
    throw *= 0.5 + 0.5 * fbm(u * 8, v * 8, 3, 6, seed=s + 5)  # broken up, not painted strokes
    crumbs = blobs(u, v, 140, 0.004, 0.018, 0.2, s + 2, cluster_r=R)
    moist = fbm(u * 5, v * 5, 4, 6, seed=s + 3)
    soil = col(SOIL, u.shape) * (0.7 + 0.6 * moist)[..., None]
    # The hole itself is near black (a shadowed tunnel); the crater wall is churned, lighter, drier soil.
    hole = smoothstep(R * 0.45, R * 0.2, r)
    rgb = mix(soil * 1.25, soil * 0.5, pit)
    rgb = mix(rgb, col((0.012, 0.009, 0.006), u.shape), hole)
    rgb = mix(rgb, soil * 1.4, crumbs * 0.6 * (1 - pit))
    alpha = np.clip(smoothstep(R * 1.5, R * 0.7, r) * 0.95 + throw * 0.35 + crumbs * 0.8, 0, 1)
    alpha *= 0.6 + 0.4 * smoothstep(0.2, 0.6, fbm(u * 6, v * 6, 3, 6, seed=s + 4)) + 0.4 * pit
    alpha = np.clip(alpha, 0, 1)
    height = -pit * 0.08 - hole * 0.05 + rim * 0.03 + crumbs * 0.01
    rough = 0.92 - hole * 0.1  # matte: a glossy mark mirrors the sky and turns blue
    return rgb, alpha, height, rough, np.zeros_like(u)


def litter_strike(k):
    u, v = frame_coords()
    s = 11000 + k * 17
    r, th = polar(u, v)
    R = 0.16 * (0.8 + 0.6 * angle_noise(th, 5, 4, s))
    hole = smoothstep(R, R * 0.4, r)
    # Leaf pieces pushed aside, curled up edges show their lighter undersides.
    pieces = np.zeros_like(u)
    g = np.random.default_rng(s + 1)
    for _ in range(18):
        a = g.uniform(-math.pi, math.pi)
        d = R * g.uniform(0.9, 2.2)
        cx, cy = math.cos(a) * d, math.sin(a) * d
        ang = g.uniform(0, math.pi)
        du, dv = u - cx, v - cy
        x = du * math.cos(ang) + dv * math.sin(ang)
        y = -du * math.sin(ang) + dv * math.cos(ang)
        L = g.uniform(0.04, 0.1)
        leaf = np.clip(1 - (x / L) ** 2 - (y / (L * 0.45)) ** 2, 0, 1)
        pieces = np.maximum(pieces, (leaf > 0) * g.uniform(0.6, 1.0))
    soil = col(SOIL, u.shape) * (0.6 + 0.6 * fbm(u * 6, v * 6, 4, 6, seed=s + 2))[..., None]
    rgb = mix(soil, soil * 0.5, hole * 0.7)
    litter = col((0.2, 0.12, 0.055), u.shape) * (0.7 + 0.5 * fbm(u * 9, v * 9, 3, 6, seed=s + 3))[..., None]
    rgb = mix(rgb, litter, pieces * (1 - hole))
    crumbs = blobs(u, v, 60, 0.004, 0.012, 0.15, s + 4, cluster_r=R)
    alpha = np.clip(smoothstep(R * 1.5, R * 0.7, r) + pieces * 0.9 + crumbs * 0.7, 0, 1)
    height = -hole * 0.06 + pieces * 0.015
    return rgb, alpha, height, np.full_like(u, 0.92) - hole * 0.05, np.zeros_like(u)


def stone_chip(k):
    """A bullet strike on rock: a small crushed crater of fresh, lighter stone with a dark shadowed centre, a thin
    halo of rock powder and a few short crack and chip lines. Fresh stone is only a little lighter than weathered,
    so it reads as a pale scar, not a white glow."""
    u, v = frame_coords()
    s = 12000 + k * 17
    r, th = polar(u, v)
    R = 0.18 * (0.8 + 0.5 * angle_noise(th, 8, 4, s))
    pit = smoothstep(R, R * 0.3, r)
    centre = smoothstep(R * 0.45, 0.0, r)
    powder = smoothstep(0.42, 0.08, r) * (0.3 + 0.7 * fbm(u * 5, v * 5, 4, 6, seed=s + 1))
    streak = rays(th, r, 14, (0.22, 0.4), (0.006, 0.016), s + 2, start=0.13)
    flakes = blobs(u, v, 24, 0.01, 0.03, 0.12, s + 3, cluster_r=R)
    lead = smoothstep(R * 0.6, 0.0, r) * (k % 2 == 0)
    gravel = k >= 10
    if gravel:
        # Gravel: stones knocked out of place leave a dark pit of fines and damp soil, a few bright fresh breaks.
        fresh = col((0.06, 0.05, 0.04), u.shape) * (0.8 + 0.4 * fbm(u * 8, v * 8, 3, 6, seed=s + 4))[..., None]
        rgb = mix(fresh, fresh * 0.5, centre)
        rgb = mix(rgb, col((0.2, 0.19, 0.17), u.shape), flakes * 0.6)
        powder = powder * 0.4
    else:
        # Rock: a crushed crater of fresh, lighter stone, a dark shadowed centre, powder blown round it.
        fresh = col((0.25, 0.245, 0.23), u.shape) * (0.85 + 0.3 * fbm(u * 8, v * 8, 3, 6, seed=s + 4))[..., None]
        rgb = mix(fresh, fresh * 0.35, centre * 0.9)
        rgb = mix(rgb, col((0.12, 0.12, 0.125), u.shape), lead * 0.6)
        powder = powder * 1.1
    alpha = np.maximum(np.maximum(pit * 0.95, powder * 0.35), np.maximum(streak * 0.5, flakes * 0.75))
    alpha = np.clip(alpha, 0, 1)
    height = -pit * 0.05 - flakes * 0.01
    return rgb, alpha, height, np.full_like(u, 0.9), lead * 0.4


def turf_tear(k):
    u, v = frame_coords()
    s = 13000 + k * 17
    r, th = polar(u, v)
    R = 0.17 * (0.8 + 0.5 * angle_noise(th, 6, 4, s))
    hole = smoothstep(R, R * 0.35, r)
    soil = col(SOIL, u.shape) * (0.6 + 0.6 * fbm(u * 6, v * 6, 4, 6, seed=s + 1))[..., None]
    g = np.random.default_rng(s + 2)
    bits = np.zeros_like(u)
    for i in range(10):  # short cut blades (grass) or torn moss tufts, each its own way
        bits = np.maximum(bits, blobs(u, v, 3, 0.006, 0.012, R * 0.8, s + 20 + i, cluster_r=R * 1.1,
                                      aspect=(5.0 if k < 14 else 1.6), angle=g.uniform(0, math.pi)))
    bits *= smoothstep(0.3, 0.6, fbm(u * 7, v * 7, 3, 6, seed=s + 5))
    green = col((0.035, 0.05, 0.016) if k < 14 else (0.04, 0.055, 0.02), u.shape)  # torn, crushed, in shadow
    hole_dark = smoothstep(R * 0.5, R * 0.2, r)
    rgb = mix(soil * 1.2, soil * 0.5, hole * 0.7)
    rgb = mix(rgb, col((0.012, 0.009, 0.006), u.shape), hole_dark)
    rgb = mix(rgb, green * (0.6 + 0.6 * fbm(u * 9, v * 9, 3, 6, seed=s + 3))[..., None], bits * (1 - hole))
    crumbs = blobs(u, v, 50, 0.004, 0.012, 0.12, s + 4, cluster_r=R)
    edge = smoothstep(R * 1.35, R * 0.85, r) * (0.6 + 0.4 * angle_noise(th, 9, 3, s + 6))
    alpha = np.clip(np.maximum(edge, hole) + bits * 0.6 + crumbs * 0.6, 0, 1)
    height = -hole * 0.06 - hole_dark * 0.04 + bits * 0.008
    return rgb, alpha, height, np.full_like(u, 0.92), np.zeros_like(u)


def build_ground():
    at = DecalAtlas()
    for k in range(4):
        at.put(k, *dirt_crater(k))
        at.put(4 + k, *litter_strike(4 + k))
        at.put(8 + k, *stone_chip(8 + k))
        at.put(12 + k, *turf_tear(12 + k))
    at.write("T_ImpactGround")


# =============================================================== flying bits
def leaf_shape(u, v, s, lobed, length=0.8, width=0.42, torn=True):
    x, y = u / length, v / width
    t = (x + 1) / 2  # 0 at the stem, 1 at the tip
    half = np.sin(np.clip(t, 0, 1) * math.pi) ** 0.8
    if lobed:
        half *= 0.75 + 0.25 * np.cos(t * 2 * math.pi * 3.5) ** 2
    m = (np.abs(y) < half) & (np.abs(x) < 1)
    m = m.astype(np.float64)
    if torn:
        m *= fbm(u * 2.5, v * 2.5, 3, 3, seed=s) > 0.38
    vein = np.exp(-(y / 0.02) ** 2) * (np.abs(x) < 1) * 0.6
    side = np.exp(-((np.abs(y) - (t * 0.5 - (0.25 - x * 0.1)) * 0.0) / 0.01) ** 2) * 0
    return m, vein


def bits_frame(k):
    u, v = frame_coords()
    s = 14000 + k * 19
    r, th = polar(u, v)
    h = np.zeros_like(u)
    if k in (0, 1, 2, 3):
        lobed = k == 0
        m, vein = leaf_shape(u, v, s, lobed, torn=k != 1)
        base = {0: (0.38, 0.24, 0.12), 1: (0.5, 0.33, 0.16), 2: (0.12, 0.22, 0.05), 3: (0.12, 0.08, 0.05)}[k]
        tex = 0.7 + 0.5 * fbm(u * 6, v * 6, 4, 6, seed=s + 1)
        rgb = col(base, u.shape) * tex[..., None]
        rgb = mix(rgb, rgb * 0.6, vein)
        h = vein * 0.02 + fbm(u * 3, v * 3, 3, 4, seed=s + 2) * 0.03
        a = m
    elif k in (4, 7):
        L = 0.9 if k == 4 else 0.5
        w = 0.07 * np.clip(1 - np.abs(u / L), 0, None) ** 0.7
        jag = 0.02 * (fbm(u * 3, v * 0, 3, 4, seed=s) - 0.5)
        a = ((np.abs(v - jag) < w) & (np.abs(u) < L)).astype(np.float64)
        tex = 0.75 + 0.45 * fbm(u * 1.5, v * 30, 3, 5, seed=s + 1)
        rgb = col(FRESH, u.shape) * tex[..., None]
        h = (w - np.abs(v - jag)) * 0.5
    elif k in (5, 6):
        R = 0.6 * (0.75 + 0.5 * angle_noise(th, 6, 4, s))
        a = (r < R).astype(np.float64)
        if k == 5:
            tex = 0.6 + 0.6 * fbm(u * 3, v * 14, 4, 4, seed=s + 1)
            rgb = col((0.12, 0.1, 0.08), u.shape) * tex[..., None]
            h = fbm(u * 3, v * 14, 4, 4, seed=s + 2) * 0.08
        else:
            tex = 0.75 + 0.4 * fbm(u * 1.5, v * 25, 3, 5, seed=s + 1)
            rgb = col(SAP, u.shape) * tex[..., None]
            h = (R - r) * 0.05
    elif k in (8, 9, 10, 11):
        R = (0.7 if k != 9 else 0.45) * (0.75 + 0.5 * angle_noise(th, 7, 4, s))
        a = (r < R).astype(np.float64)
        dome = np.sqrt(np.clip(1 - (r / np.maximum(R, 1e-3)) ** 2, 0, 1))
        if k in (8, 9):
            rgb = col(SOIL, u.shape) * (0.8 + 0.7 * fbm(u * 6, v * 6, 4, 6, seed=s + 1))[..., None] * 1.3
            h = dome * 0.25 + fbm(u * 8, v * 8, 3, 6, seed=s + 2) * 0.06
        elif k == 10:
            rgb = col((0.34, 0.33, 0.3), u.shape) * (0.8 + 0.4 * fbm(u * 5, v * 5, 4, 6, seed=s + 1))[..., None]
            h = dome * 0.3
        else:
            facets = np.floor(fbm(u * 2, v * 2, 2, 3, seed=s + 1) * 5) / 5
            rgb = col((0.7, 0.69, 0.66), u.shape) * (0.8 + 0.3 * facets)[..., None]
            h = facets * 0.08
    elif k == 12:
        a = rays(th, r, 9, (0.5, 0.95), (0.03, 0.06), s, start=0.0, taper=0.6, bend=0.3)
        a = (a > 0.05).astype(np.float64)
        rgb = col((0.14, 0.24, 0.06), u.shape) * (0.7 + 0.5 * fbm(u * 4, v * 4, 3, 5, seed=s + 1))[..., None]
        h = a * 0.02
    elif k == 13:
        R = 0.55 * (0.7 + 0.6 * fbm(u * 8, v * 8, 3, 5, seed=s))
        a = (r < R).astype(np.float64)
        rgb = col((0.1, 0.17, 0.04), u.shape) * (0.6 + 0.7 * fbm(u * 14, v * 14, 3, 6, seed=s + 1))[..., None]
        h = fbm(u * 14, v * 14, 3, 6, seed=s + 2) * 0.1
    elif k == 14:
        R = 0.5 * (0.8 + 0.5 * angle_noise(th, 9, 3, s))
        a = (r < R).astype(np.float64)
        rgb = col((0.85, 0.84, 0.8), u.shape)
        ink = (u + v * 0.3) < -0.1
        rgb = mix(rgb, col((0.03, 0.03, 0.03), u.shape), ink.astype(np.float64))
        h = a * 0.01
    else:
        R = 0.55 * (0.8 + 0.5 * angle_noise(th, 6, 3, s))
        a = (r < R).astype(np.float64)
        rgb = col((0.5, 0.39, 0.26), u.shape) * (0.8 + 0.4 * fbm(u * 3, v * 12, 3, 5, seed=s + 1))[..., None]
        h = a * 0.02
    a = a * edge_fade(u, v, 0.03)
    return rgb, a, h


def build_bits():
    bc = Atlas(4)
    nm = Atlas(3)
    for k in range(16):
        rgb, a, h = bits_frame(k)
        bc.put(k, np.concatenate([srgb(rgb), a[..., None]], -1))
        nm.put(k, height_to_normal(h * a, 40.0))
    write_png(os.path.join(OUT, "T_ImpactBits_BC.png"), bc.img)
    write_png(os.path.join(OUT, "T_ImpactBits_N.png"), nm.img)


# =============================================================== dust
def dust_frame(k):
    u, v = frame_coords()
    s = 15000 + k * 23
    if k < 8:
        # Lumpy puff: several overlapping soft balls with a turbulent edge.
        d = np.zeros_like(u)
        g = np.random.default_rng(s)
        for _ in range(7):
            cx, cy = g.normal(0, 0.18), g.normal(0, 0.18)
            rad = g.uniform(0.25, 0.45)
            d = np.maximum(d, np.clip(1 - ((u - cx) ** 2 + (v - cy) ** 2) / rad ** 2, 0, 1))
        # Domain-warped so the edge frays into wisps instead of reading as overlapping discs.
        wu = u + 0.25 * (fbm(u * 3, v * 3, 4, 3, seed=s + 3) - 0.5)
        wv = v + 0.25 * (fbm(u * 3 + 7, v * 3, 4, 3, seed=s + 4) - 0.5)
        d = np.zeros_like(u)
        for _ in range(7):
            cx, cy = g.normal(0, 0.16), g.normal(0, 0.16)
            rad = g.uniform(0.3, 0.5)
            d = np.maximum(d, np.clip(1 - ((wu - cx) ** 2 + (wv - cy) ** 2) / rad ** 2, 0, 1))
        turb = fbm(u * 3, v * 3, 5, 3, seed=s + 1)
        dens = smoothstep(0.05, 0.9, d ** 1.5 * (0.4 + 1.0 * turb))
        dens *= 0.5 + 0.5 * fbm(u * 8, v * 8, 4, 6, seed=s + 2)
    elif k < 12:
        # Jet of soil thrown up from the bottom centre: a fan of streaks, dense near the ground.
        x, y = u, v + 0.95
        r, th = polar(x, y)
        fan = np.exp(-((th - math.pi / 2) / 0.35) ** 2)
        streak = fbm(th * 4.0, r * 0.6, 4, 4, seed=s)
        dens = fan * smoothstep(1.7, 0.1, r) * smoothstep(0.35, 0.75, streak + fan * 0.25)
        clumps = blobs(u, v, 60, 0.01, 0.04, 0.6, s + 1)
        dens = np.maximum(dens, clumps * fan * 0.8)
    else:
        r, _ = polar(u, v)
        dens = smoothstep(0.95, 0.0, r) * (0.3 + 0.7 * fbm(u * 3, v * 3, 5, 3, seed=s))
        dens = smoothstep(0.15, 0.9, dens)
    return np.clip(dens * edge_fade(u, v, 0.08), 0, 1)


def build_dust():
    at = Atlas(3)
    for k in range(16):
        d = dust_frame(k)
        at.put(k, np.stack([d, d, d], -1))
    write_png(os.path.join(OUT, "T_ImpactDust.png"), at.img)


def main():
    os.makedirs(OUT, exist_ok=True)
    only = set(sys.argv[2:])
    jobs = [("paper", build_paper), ("steel", build_steel), ("wood", build_wood), ("ground", build_ground),
            ("bits", build_bits), ("dust", build_dust)]
    for name, fn in jobs:
        if not only or name in only:
            fn()


if __name__ == "__main__":
    main()
