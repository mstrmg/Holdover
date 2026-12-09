"""More realistic first-person arms (2026-12-09, Miles: "the arms are not nearly realistic enough").

Takes the current SKM_ArmsSkin export (same skeleton, UVs and hand shape, so every hold pose and finger grip stays as
fitted) and:
  1. reshapes each forearm like an adult man's: muscle mass near the elbow on the thumb side and underneath, a slimmer,
     flatter wrist (the hand itself is not moved, so contact with the guns is unchanged);
  2. bakes new 2K maps with numpy in UV space from the rest-pose surface: sun-tanned backs of the forearms and paler
     undersides, uneven tone, freckles and moles, redder knuckles, visible veins on the backs of the hands and the
     forearms, tendons fanning to the knuckles, knuckle and palm creases, pores, and arm hair (fine dark hairs drawn
     strand by strand on the forearms, the backs of the hands and the first finger segments);
  3. writes SKM_ArmsSkin.fbx + T_ArmsSkin_{BaseColor,Normal,Mask}.png (Mask: R roughness, G nails, B sleeve), the same
     names and formats tools/unreal/import_hands.py already imports.

Run (Blender as a Python module):  SRC=<old export folder> OUT=<new export folder> python3 tools/hands/arms_realism.py
"""
import math
import os
import sys

import bpy
import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import texel_raster as TR  # noqa: E402

SRC = os.environ.get("SRC", "/mnt/project-files/holdover_hands/export2")
OUT = os.environ.get("OUT", "/tmp/work/arms/out")
SIZE = int(os.environ.get("SIZE", "2048"))
SEED = 7
os.makedirs(OUT, exist_ok=True)
rng = np.random.default_rng(SEED)

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=os.path.join(SRC, "SKM_ArmsSkin.fbx"))
arm = [o for o in bpy.data.objects if o.type == 'ARMATURE'][0]
ob = [o for o in bpy.data.objects if o.type == 'MESH'][0]
me = ob.data
B = arm.data.bones
nv = len(me.vertices)
P = np.zeros(nv * 3); me.vertices.foreach_get("co", P); P = P.reshape(-1, 3)
W = {g.name: np.zeros(nv) for g in ob.vertex_groups}
gi = {g.index: g.name for g in ob.vertex_groups}
for v in me.vertices:
    for g in v.groups:
        W[gi[g.group]][v.index] = g.weight


def wsum(names):
    return sum((W[n] for n in names if n in W), np.zeros(nv))


def head(n):
    return np.array(B[n].head_local)


def unit(v):
    return v / np.linalg.norm(v)


FING = ["thumb", "index", "middle", "ring", "pinky"]
side_info = {}
for s in "lr":
    E = head("lowerarm_" + s); Wr = head("hand_" + s)
    a = unit(Wr - E); L = np.linalg.norm(Wr - E)
    fingers = unit(head("middle_01_" + s) - Wr)
    across = head("index_01_" + s) - head("pinky_01_" + s)
    palm = unit(np.cross(fingers, across))
    if palm[2] > 0:
        palm = -palm
    dors = -palm - a * np.dot(-palm, a); dors = unit(dors)
    rad = head("thumb_01_" + s) - Wr; rad = rad - a * np.dot(rad, a) - dors * np.dot(rad, dors); rad = unit(rad)
    # hand frame for the back of the hand: along the fingers, across toward the thumb, out of the back
    h_al = fingers; h_out = -palm; h_ac = unit(np.cross(h_out, h_al))
    if np.dot(h_ac, head("thumb_01_" + s) - Wr) < 0:
        h_ac = -h_ac
    side_info[s] = dict(E=E, W=Wr, a=a, L=L, dors=dors, rad=rad, h_al=h_al, h_ac=h_ac, h_out=h_out,
                        knuckles={f: head(f + "_01_" + s) for f in FING},
                        upper=head("upperarm_" + s) if "upperarm_" + s in B else head("upperarm_twist_01_" + s))
side = np.where(P[:, 0] > 0, 1, 0)  # 1 = left (+X)
wF = np.zeros(nv); wHand = np.zeros(nv); wFing = np.zeros(nv); wUp = np.zeros(nv)
t = np.zeros(nv); th = np.zeros(nv); rr = np.zeros(nv)
for k, s in ((1, "l"), (0, "r")):
    S = side_info[s]; sel = side == k
    wF[sel] = wsum(["lowerarm_" + s, "lowerarm_twist_01_" + s, "lowerarm_twist_02_" + s])[sel]
    wHand[sel] = wsum(["hand_" + s] + [f + "_metacarpal_" + s for f in FING])[sel]
    wFing[sel] = wsum([f + "_0%d_" % j + s for f in FING for j in (1, 2, 3)])[sel]
    wUp[sel] = wsum(["upperarm_" + s, "upperarm_twist_01_" + s, "upperarm_twist_02_" + s, "clavicle_" + s])[sel]
    q = P[sel] - S["E"]
    tt = q @ S["a"] / S["L"]
    v = q - np.outer(q @ S["a"], S["a"])
    t[sel] = tt; rr[sel] = np.linalg.norm(v, axis=1)
    th[sel] = np.arctan2(v @ S["rad"], v @ S["dors"])  # 0 = back of the forearm, +90 deg = thumb side

# ---------------------------------------------------------------- 1. forearm shape
def bell(x, c, w):
    return np.exp(-0.5 * ((x - c) / w) ** 2)


dorsal = np.cos(th); radial = np.sin(th)
g1 = bell(t, 0.24, 0.15)
f = 1.0 + 0.16 * g1 * np.clip(0.55 * dorsal + 0.85 * radial, 0, 1)  # brachioradialis and wrist extensors
f += 0.09 * g1 * np.clip(-0.75 * dorsal - 0.45 * radial, 0, 1)      # flexor mass underneath
f *= 1.0 - 0.07 * bell(t, 0.78, 0.14)                                  # slimmer lower forearm
depth = 1.0 - 0.14 * bell(t, 0.92, 0.07)                               # flatter wrist (less deep than wide)
ramp = np.clip((t - 0.03) / 0.10, 0, 1) * np.clip((1.0 - t) / 0.08, 0, 1)
k = np.clip(wF, 0, 1) * ramp * (1.0 - np.clip(wHand + wFing, 0, 1))
moved = np.zeros_like(P)
for kk, s in ((1, "l"), (0, "r")):
    S = side_info[s]; sel = (side == kk) & (k > 0)
    q = P[sel] - S["E"]
    along = q @ S["a"]
    v = q - np.outer(along, S["a"])
    vd = v @ S["dors"]; vr = v @ S["rad"]
    vd2 = vd * f[sel] * depth[sel]; vr2 = vr * f[sel]
    rest = v - np.outer(vd, S["dors"]) - np.outer(vr, S["rad"])
    newp = S["E"] + np.outer(along, S["a"]) + np.outer(vd2, S["dors"]) + np.outer(vr2, S["rad"]) + rest
    moved[sel] = (newp - P[sel]) * k[sel][:, None]
P2 = P + moved
# knuckles (heads of the hand bones) and finger joints stand out on the back of the hand; outward only, away from the
# gun, so the fitted grips keep their contact
Nv = np.zeros(nv * 3); me.vertices.foreach_get("normal", Nv); Nv = Nv.reshape(-1, 3)
bump = np.zeros(nv)
for s in "lr":
    S = side_info[s]
    for f in ("index", "middle", "ring", "pinky"):
        for j, amp, wid in ((1, 0.22, 0.65), (2, 0.12, 0.45)):
            nm = "%s_0%d_%s" % (f, j, s)
            if nm not in B:
                continue
            c = np.array(B[nm].head_local) + S["h_out"] * 0.6
            d = np.linalg.norm(P - c, axis=1)
            facing = np.clip(Nv @ S["h_out"], 0, 1)
            bump = np.maximum(bump, amp * np.exp(-0.5 * (d / wid) ** 2) * facing * (side == (1 if s == "l" else 0)))
P2 = P2 + Nv * bump[:, None]
print("knuckle bumps: max %.2f cm" % bump.max())
me.vertices.foreach_set("co", P2.ravel())
me.update()
print("forearm reshape: max move %.2f cm, mean %.2f cm over %d verts" % (np.linalg.norm(moved, axis=1).max(),
      np.linalg.norm(moved, axis=1)[k > 0].mean(), int((k > 0).sum())))
P = P2

# ---------------------------------------------------------------- 2. texel data
r = TR.rasterise(me, SIZE)
M = r["mask"]
Pt = r["P"]; Nt = r["N"]
attr = TR.interp(r, np.stack([wF, wHand, wFing, wUp, t, np.cos(th), np.sin(th), rr, side], 1))
tF, tH, tFi, tU, tt, cth, sth, trr, tside = [attr[..., i] for i in range(attr.shape[-1])]
tth = np.arctan2(sth, cth)
left = tside > 0.5
old_b = np.array(Image.open(os.path.join(SRC, "T_ArmsSkin_BaseColor.png")).convert("RGB").resize((SIZE, SIZE))).astype(np.float32) / 255
old_m = np.array(Image.open(os.path.join(SRC, "T_ArmsSkin_Mask.png")).convert("RGB").resize((SIZE, SIZE))).astype(np.float32) / 255
old_n = np.array(Image.open(os.path.join(SRC, "T_ArmsSkin_Normal.png")).convert("RGB").resize((SIZE, SIZE))).astype(np.float32) / 255
nail = old_m[..., 1]; sleeve = old_m[..., 2]
print("texels", int(M.sum()))

# per-texel frames per side
def per_side(key):
    out = np.zeros(Pt.shape, np.float32)
    for kk, s in ((True, "l"), (False, "r")):
        sel = (left == kk)
        out[sel] = side_info[s][key]
    return out


h_al = per_side("h_al"); h_ac = per_side("h_ac"); h_out = per_side("h_out"); Wr = per_side("W")
qh = Pt - Wr
hand_al = np.sum(qh * h_al, -1); hand_ac = np.sum(qh * h_ac, -1)    # cm on the back of the hand from the wrist
back = np.sum(Nt * h_out, -1)                                        # >0 back of hand, <0 palm
forearm = np.clip(tF, 0, 1) * (1 - np.clip(tH + tFi, 0, 1))
handz = np.clip(tH, 0, 1)
fingz = np.clip(tFi, 0, 1)
L_mean = np.mean([side_info[s]["L"] for s in "lr"])
fa_al = tt * L_mean                     # cm from the elbow along the forearm
fa_ar = tth * np.maximum(trr, 3.0)      # cm around the forearm from its back (+ = thumb side)

# ---------------------------------------------------------------- 3. hair, veins, tendons (drawn in flat maps)
def draw_map(w_cm, h_cm, res, strokes, width=1):
    """strokes: list of (x0, y0, x1, y1, value) in cm -> image in [0, 1], (0, 0) cm at pixel (0, 0)."""
    im = Image.new("F", (int(w_cm / res), int(h_cm / res)), 0.0)
    d = ImageDraw.Draw(im)
    for x0, y0, x1, y1, val in strokes:
        d.line([(x0 / res, y0 / res), (x1 / res, y1 / res)], fill=float(val), width=width)
    return np.array(im)


def sample_map(img, x_cm, y_cm, res, wrap_x=None):
    h, w = img.shape
    x = x_cm / res; y = y_cm / res
    if wrap_x is not None:
        x = np.mod(x, w)
    x0 = np.clip(np.floor(x).astype(int), 0, w - 2); y0 = np.clip(np.floor(y).astype(int), 0, h - 2)
    fx = np.clip(x - x0, 0, 1); fy = np.clip(y - y0, 0, 1)
    v = (img[y0, x0] * (1 - fx) * (1 - fy) + img[y0, x0 + 1] * fx * (1 - fy) + img[y0 + 1, x0] * (1 - fx) * fy
         + img[y0 + 1, x0 + 1] * fx * fy)
    inside = (x_cm / res >= 0) & (y_cm / res >= 0) & (x_cm / res < w - 1) & (y_cm / res < h - 1)
    return np.where(inside | (wrap_x is not None), v, 0)


def hair_strokes(n, area, dens_fn, dir_fn, len_rng, seg=3):
    """Curved hairs as short polylines."""
    out = []
    xs = rng.uniform(area[0], area[1], n); ys = rng.uniform(area[2], area[3], n)
    keep = rng.uniform(0, 1, n) < dens_fn(xs, ys)
    for x, y in zip(xs[keep], ys[keep]):
        ang = dir_fn(x, y) + rng.normal(0, 0.28)
        ln = rng.uniform(*len_rng); bend = rng.normal(0, 0.35)
        val = rng.uniform(0.35, 0.85)
        px, py = x, y
        for j in range(seg):
            a = ang + bend * (j / seg)
            nx = px + math.cos(a) * ln / seg; ny = py + math.sin(a) * ln / seg
            out.append((px, py, nx, ny, val * (1 - 0.25 * j / seg)))
            px, py = nx, ny
    return out


RES = 0.012  # cm per pixel in the flat maps (0.12 mm: about one hair wide)
CIRC = 2 * math.pi * 4.6
# forearm: x = around (cm, 0 = back, wraps), y = along from the elbow (cm). Hair points toward the wrist, leaning to
# the little-finger side; dense on the back and the thumb side, sparse underneath.
fa_dens = lambda x, y: (0.18 + 0.82 * np.clip(np.cos(x / CIRC * 2 * math.pi) * 0.8 + 0.35, 0, 1)) * np.clip(y / 4.0, 0, 1) * np.clip((L_mean + 1 - y) / 3.0, 0.25, 1)
fa_dir = lambda x, y: math.pi / 2 + 0.25
fa_maps = {}
for s in "lr":
    strokes = hair_strokes(30000, (0, CIRC, 0, L_mean + 1), fa_dens, fa_dir, (0.55, 1.2), seg=4)
    strokes += [(x0 + CIRC, y0, x1 + CIRC, y1, v) for x0, y0, x1, y1, v in strokes if x0 < 1.5]
    strokes += [(x0 - CIRC, y0, x1 - CIRC, y1, v) for x0, y0, x1, y1, v in strokes if x0 > CIRC - 1.5]
    fa_maps[s] = draw_map(CIRC, L_mean + 1, RES, strokes)
# back of the hand: x = across (cm, -6..6 => +6 offset), y = along from the wrist (cm, -3..11 => +3)
hd_dens = lambda x, y: np.clip(1.0 - (y - 3) / 7.0, 0.05, 1) * 0.55
hd_dir = lambda x, y: math.pi / 2 - 0.15 * (x - 6) / 6
hd_maps = {}
for s in "lr":
    strokes = hair_strokes(5000, (0, 12, 0, 14), hd_dens, hd_dir, (0.3, 0.6))
    # small tufts on the first finger segments (just past the knuckles), not on the thumb
    for f in ("index", "middle", "ring", "pinky"):
        S = side_info[s]
        kn = S["knuckles"][f] - S["W"]
        kx = float(np.dot(kn, S["h_ac"])) + 6; ky = float(np.dot(kn, S["h_al"])) + 3
        strokes += hair_strokes(160, (kx - 0.5, kx + 0.5, ky + 1.0, ky + 2.6), lambda x, y: np.full_like(x, 0.6),
                                lambda x, y: math.pi / 2, (0.2, 0.42))
    hd_maps[s] = draw_map(12, 14, RES, strokes)

hair = np.zeros(M.shape, np.float32)
for kk, s in ((True, "l"), (False, "r")):
    sel = M & (left == kk)
    xa = np.mod(fa_ar[sel], CIRC)
    hf = sample_map(fa_maps[s], xa, np.clip(fa_al[sel], 0, None), RES, wrap_x=True)
    hh = sample_map(hd_maps[s], hand_ac[sel] + 6, hand_al[sel] + 3, RES)
    on_back = np.clip(back[sel] * 3, 0, 1)
    hair[sel] = np.maximum(hf * forearm[sel], hh * (handz[sel] + fingz[sel]).clip(0, 1) * on_back)
hair *= (1 - sleeve)

# veins: forearm (thumb side and underneath) and the back of the hand; tendons on the back of the hand
def polyline_dist(px, py, pts):
    d = np.full(px.shape, 1e9, np.float32)
    for (x0, y0), (x1, y1) in zip(pts[:-1], pts[1:]):
        vx, vy = x1 - x0, y1 - y0
        tq = np.clip(((px - x0) * vx + (py - y0) * vy) / max(vx * vx + vy * vy, 1e-9), 0, 1)
        d = np.minimum(d, np.hypot(px - (x0 + tq * vx), py - (y0 + tq * vy)))
    return d


def wiggle(pts, amp, seed):
    g = np.random.default_rng(seed)
    out = []
    for i, (x, y) in enumerate(pts):
        out.append((x + (g.normal(0, amp) if 0 < i < len(pts) - 1 else 0), y))
    return out


vein = np.zeros(M.shape, np.float32); vein_h = np.zeros(M.shape, np.float32); tendon_h = np.zeros(M.shape, np.float32)
for kk, s in ((True, "l"), (False, "r")):
    sel = M & (left == kk)
    sd = 11 if s == "l" else 23
    # forearm (x = around from the back, + thumb side; y = from the elbow)
    ax = fa_ar[sel]; ay = fa_al[sel]
    fv = [wiggle([(c, y) for y in np.linspace(L_mean * 0.15, L_mean * 0.98, 9)], 0.45, sd + i) for i, c in enumerate((6.5, 10.5, -8.0))]
    fv.append(wiggle([(6.5, L_mean * 0.55), (8.5, L_mean * 0.7), (10.5, L_mean * 0.9)], 0.3, sd + 9))
    dmin = np.full(ax.shape, 1e9, np.float32)
    for pl in fv:
        dmin = np.minimum(dmin, polyline_dist(ax, ay, pl))
    v_fa = np.exp(-0.5 * (dmin / 0.22) ** 2) * forearm[sel] * np.clip((ay - 3) / 6, 0, 1)
    # back of the hand (x = across toward the thumb, y = from the wrist)
    hx = hand_ac[sel]; hy = hand_al[sel]
    S = side_info[s]
    kn = {f: (float(np.dot(S["knuckles"][f] - S["W"], S["h_ac"])), float(np.dot(S["knuckles"][f] - S["W"], S["h_al"]))) for f in FING}
    arch_y = 0.55 * np.mean([kn[f][1] for f in ("index", "middle", "ring", "pinky")])
    hv = [wiggle([(kn["pinky"][0] - 0.3, arch_y - 0.4), ((kn["ring"][0] + kn["middle"][0]) / 2, arch_y + 0.5), (kn["index"][0] + 0.8, arch_y - 0.2), (kn["thumb"][0] + 0.5, arch_y - 2.2), (kn["thumb"][0] + 0.2, -1.5)], 0.25, sd + 20),
          wiggle([(kn["pinky"][0] - 0.3, arch_y - 0.4), (kn["pinky"][0] - 0.6, 1.2), (kn["pinky"][0] - 0.2, -1.5)], 0.25, sd + 21)]
    for f in ("index", "middle", "ring"):
        hv.append(wiggle([((kn[f][0] + kn["pinky" if f == "ring" else ("ring" if f == "middle" else "middle")][0]) / 2, kn[f][1] - 0.6), (kn[f][0] * 0.8 - 0.2, arch_y + 0.3)], 0.2, sd + 30 + len(hv)))
    dmin = np.full(hx.shape, 1e9, np.float32)
    for pl in hv:
        dmin = np.minimum(dmin, polyline_dist(hx, hy, pl))
    on_back = np.clip(back[sel] * 2.5, 0, 1)
    v_h = np.exp(-0.5 * (dmin / 0.21) ** 2) * (handz[sel] + 0.4 * forearm[sel]).clip(0, 1) * on_back
    vein[sel] = np.maximum(v_fa * 0.8, v_h)
    vein_h[sel] = vein[sel] * 0.05
    # tendons: wrist centre to each knuckle (not the thumb)
    dt = np.full(hx.shape, 1e9, np.float32)
    for f in ("index", "middle", "ring", "pinky"):
        dt = np.minimum(dt, polyline_dist(hx, hy, [(kn[f][0] * 0.35, 0.3), (kn[f][0], kn[f][1] - 0.4)]))
    tendon_h[sel] = np.exp(-0.5 * (dt / 0.22) ** 2) * 0.06 * handz[sel] * on_back * np.clip(hy / 1.5, 0, 1)

# ---------------------------------------------------------------- 4. colour
def srgb2lin(c):
    c = np.asarray(c, np.float32)
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def lin2srgb(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - 0.055)


base = srgb2lin(np.array([196, 143, 122]) / 255.0)
tan = srgb2lin(np.array([182, 124, 96]) / 255.0)       # sun-browned backs of the forearms and hands
pale = srgb2lin(np.array([206, 160, 142]) / 255.0)     # undersides
pinkp = srgb2lin(np.array([204, 146, 130]) / 255.0)    # palms
red = srgb2lin(np.array([186, 112, 98]) / 255.0)       # knuckles, elbows
col = np.tile(base, M.shape + (1,)).astype(np.float32)
sunlit = np.clip(np.cos(tth) * 0.7 + 0.35, 0, 1) * forearm + np.clip(back, 0, 1) * (handz + fingz).clip(0, 1)
under = np.clip(-np.cos(tth), 0, 1) * forearm
palmz = np.clip(-back, 0, 1) * (handz + fingz).clip(0, 1)
col = col * (1 - 0.65 * sunlit[..., None]) + tan * 0.65 * sunlit[..., None]
col = col * (1 - 0.6 * under[..., None]) + pale * 0.6 * under[..., None]
col = col * (1 - 0.7 * palmz[..., None]) + pinkp * 0.7 * palmz[..., None]
# knuckles and finger joints: redder
dk = np.full(M.shape, 1e9, np.float32)
for s in "lr":
    for f in FING:
        for j in (1, 2, 3):
            nm = "%s_0%d_%s" % (f, j, s)
            if nm in B:
                dk = np.minimum(dk, np.linalg.norm(Pt - np.array(B[nm].head_local), axis=-1))
knuck = np.exp(-0.5 * (dk / 0.75) ** 2) * np.clip(back * 2, 0, 1)
col = col * (1 - 0.45 * knuck[..., None]) + red * 0.45 * knuck[..., None]
# uneven tone: large blotches, mottling, fine
n1 = TR.fbm(Pt, 0.25, 3, 1); n2 = TR.fbm(Pt, 1.2, 3, 2); n3 = TR.fbm(Pt, 6.0, 2, 3)
col *= (1 + 0.10 * (n1 - 0.5) + 0.08 * (n2 - 0.5) + 0.05 * (n3 - 0.5))[..., None]
redness = np.clip(TR.fbm(Pt, 0.6, 3, 4) - 0.45, 0, 1) * 1.4
col = col * (1 - 0.25 * redness[..., None]) + red * 0.25 * redness[..., None]
# freckles and a few moles (more on the sunny side)
fr = TR.cells(Pt, 2.2, 5)
frk = np.clip(1 - fr / 0.16, 0, 1) * (TR.vnoise(Pt, 2.2, 6) > 0.55) * (0.3 + 0.7 * sunlit)
col *= (1 - 0.22 * frk)[..., None] * np.array([1.0, 0.96, 0.93])
mo = TR.cells(Pt, 0.35, 8)
mole = np.clip(1 - mo / 0.035, 0, 1) * (TR.vnoise(Pt, 0.35, 9) > 0.7)
col = col * (1 - 0.6 * mole[..., None]) + srgb2lin(np.array([95, 60, 45]) / 255) * 0.6 * mole[..., None]
# veins: a little blue-green and darker
col = col * (1 - 0.30 * vein[..., None]) + col * np.array([0.78, 0.86, 0.98]) * 0.30 * vein[..., None]
# hair: dark brown strands
hair_col = srgb2lin(np.array([52, 36, 28]) / 255.0)
# hair seen from arm's length: a soft shadow of the hair plus the strands themselves
soft = np.zeros(M.shape, np.float32)
for kk, s in ((True, "l"), (False, "r")):
    sel = M & (left == kk)
    dens_fa = fa_dens(np.mod(fa_ar[sel], CIRC), np.clip(fa_al[sel], 0, None)) * forearm[sel]
    dens_hd = np.clip(1.0 - (hand_al[sel] - 0) / 7.0, 0, 1) * 0.5 * handz[sel] * np.clip(back[sel] * 3, 0, 1)
    soft[sel] = np.maximum(dens_fa, dens_hd)
soft *= (1 - sleeve)
ha = np.clip(hair * 0.55 + soft * 0.10, 0, 0.6)
col = col * (1 - ha[..., None]) + hair_col * ha[..., None]
skin_col = lin2srgb(col)
skinmask = (1 - sleeve) * (1 - nail)
out_col = old_b * (1 - skinmask[..., None]) + skin_col * skinmask[..., None]   # nails and the sleeve keep the old bake

# ---------------------------------------------------------------- 5. height -> normal
pores = (1 - np.clip(TR.cells(Pt, 9.0, 11) / 0.35, 0, 1)) * -0.0035
micro = (TR.fbm(Pt, 14.0, 2, 12) - 0.5) * 0.004
# fine criss-cross skin lines
lines = np.abs(np.sin(np.sum(Pt * np.array([3.1, 22.0, 9.0]), -1) * 1.0 + 6 * TR.vnoise(Pt, 0.9, 13))) ** 8 * -0.003
# creases across the finger joints (back) and palm lines
crease = np.zeros(M.shape, np.float32)
for s in "lr":
    for f in FING:
        for j in (2, 3):
            nm = "%s_0%d_%s" % (f, j, s); pn = "%s_0%d_%s" % (f, j - 1, s)
            if nm in B and pn in B:
                c0 = np.array(B[nm].head_local); ax = unit(c0 - np.array(B[pn].head_local))
                dd = np.sum((Pt - c0) * ax, -1); rad_ = np.linalg.norm((Pt - c0) - dd[..., None] * ax, axis=-1)
                near = (rad_ < 1.6).astype(np.float32) * np.exp(-0.5 * (dd / 0.35) ** 2)
                crease += near * (np.abs(np.sin(dd * 2 * math.pi / 0.13)) ** 6) * -0.012
palm_lines = np.zeros(M.shape, np.float32)
for kk, s in ((True, "l"), (False, "r")):
    sel = M & (left == kk)
    hx = hand_ac[sel]; hy = hand_al[sel]
    S = side_info[s]
    kn = {f: (float(np.dot(S["knuckles"][f] - S["W"], S["h_ac"])), float(np.dot(S["knuckles"][f] - S["W"], S["h_al"]))) for f in FING}
    pl = [[(kn["pinky"][0] - 0.4, kn["pinky"][1] * 0.72), (kn["middle"][0], kn["middle"][1] * 0.8), (kn["index"][0] + 0.2, kn["index"][1] * 0.85)],
          [(kn["pinky"][0] - 0.4, kn["pinky"][1] * 0.55), (kn["ring"][0], kn["ring"][1] * 0.6), (kn["index"][0] + 0.4, kn["index"][1] * 0.75)],
          [(kn["index"][0] + 0.5, kn["index"][1] * 0.72), (kn["thumb"][0] * 0.55, kn["index"][1] * 0.35), (kn["thumb"][0] * 0.2, 0.4)]]
    dmin = np.full(hx.shape, 1e9, np.float32)
    for p_ in pl:
        dmin = np.minimum(dmin, polyline_dist(hx, hy, wiggle(p_, 0.15, 40)))
    palm_lines[sel] = np.exp(-0.5 * (dmin / 0.05) ** 2) * -0.03 * np.clip(-back[sel] * 3, 0, 1) * handz[sel]
height = (pores + micro + lines) * skinmask + crease * fingz + palm_lines + vein_h + tendon_h + hair * 0.002
height = np.where(M, height, 0)
nrm = TR.height_to_normal(height.astype(np.float32), r, 1.0)
old_nt = old_n * 2 - 1
nrm = np.where((sleeve > 0.5)[..., None] | (nail > 0.5)[..., None], old_nt, nrm)
nrm_img = (nrm * 0.5 + 0.5)

# ---------------------------------------------------------------- 6. roughness and the mask
rough = 0.52 + 0.08 * (TR.fbm(Pt, 1.5, 2, 21) - 0.5) - 0.06 * palmz + 0.06 * knuck + 0.08 * ha
rough = np.where(sleeve > 0.5, old_m[..., 0], np.where(nail > 0.5, old_m[..., 0], rough))
mask_img = np.stack([np.clip(rough, 0, 1), nail, sleeve], -1)


def save(img, name, srgb_dilate=True):
    a = TR.dilate(img.astype(np.float32), M, 10)
    a = np.where(M[..., None] | (a.sum(-1, keepdims=True) > 0), a, img)
    Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8)).save(os.path.join(OUT, name))


save(out_col, "T_ArmsSkin_BaseColor.png")
save(nrm_img, "T_ArmsSkin_Normal.png")
save(mask_img, "T_ArmsSkin_Mask.png")
np.save(os.path.join(OUT, "_hair_debug.npy"), hair[::4, ::4])

# ---------------------------------------------------------------- 7. the shoulder edge follows the upper arm
# Looking down, the arms turn with the view about the eyes (UHoldoverBodyRig::ArmsDownPitchFollow) while the collarbones
# stay: the few skin vertices weighted to the collarbone would stretch into spikes, so they follow the upper arm.
for s in "lr":
    cg = ob.vertex_groups.get("clavicle_" + s)
    if not cg:
        continue
    ug = ob.vertex_groups.get("upperarm_" + s) or ob.vertex_groups.new(name="upperarm_" + s)
    n_moved = 0
    for v in me.vertices:
        for g in v.groups:
            if g.group == cg.index and g.weight > 0:
                w = g.weight
                cur = next((h.weight for h in v.groups if h.group == ug.index), 0.0)
                ug.add([v.index], cur + w, "REPLACE"); n_moved += 1
                break
    ob.vertex_groups.remove(cg)
    print("clavicle_%s weight moved to the upper arm on %d vertices" % (s, n_moved))

# ---------------------------------------------------------------- 8. FBX (same settings as export_skin.py)
bpy.ops.object.select_all(action='DESELECT')
arm.select_set(True); ob.select_set(True)
bpy.context.view_layer.objects.active = arm
arm.name = "root"
bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, "SKM_ArmsSkin.fbx"), use_selection=True, object_types={'ARMATURE', 'MESH'},
                         add_leaf_bones=False, bake_anim=False, use_armature_deform_only=False, mesh_smooth_type='FACE',
                         armature_nodetype='NULL', primary_bone_axis='Y', secondary_bone_axis='X', path_mode='STRIP')
print("done ->", OUT)
