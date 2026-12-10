"""Realistic first-person body (2026-12-09, Miles: "the body doesn't have a skin, it is still the default").

Builds the body you see when you look down - T-shirt, trousers with a belt, ankle boots, the neck - from the MakeHuman /
MPFB2 base mesh (CC0, the same source as the arms skin) on Manny's skeleton, in two pieces:
  SKM_BodyUpper: chest, back, shoulders, the T-shirt's short sleeves and the neck. It follows the first-person arms
                 rig (the torso that the arms hang from), like SKM_ArmsSkin. Its hem hangs over the belt.
  SKM_BodyLower: belt, trousers and boots. It follows the walking body (the legs).
The arms keep SKM_ArmsSkin (tools/hands): the shirt's sleeves cover the top of its sleeve and its tucked shoulder edge.

Pipeline: MPFB base mesh + a little more muscle -> thin-plate warp of its joints onto Manny's joints -> Manny weights
(spine split by height, twist bones left out) -> clothes shaped from the body (smoothed and pushed out) -> UVs packed
per piece -> 2K maps baked in numpy (tools/hands/texel_raster.py) -> FBX with Manny's armature (taken from the arms export).

Run: SRC=<arms export folder> MPFB=/tmp/mpfb2/src/mpfb/data OUT=<folder> python3 tools/body/build_body.py
Look (Miles to choose, see docs/DECISIONS.md): COLORS below.
"""
import gzip
import json
import math
import os
import sys

import bpy
import bmesh
import numpy as np
from PIL import Image
from scipy.interpolate import RBFInterpolator

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "hands"))
import texel_raster as TR  # noqa: E402

SRC = os.environ.get("SRC", "/mnt/project-files/holdover_hands/export2")
D = os.environ.get("MPFB", "/tmp/mpfb2/src/mpfb/data")
OUT = os.environ.get("OUT", "/tmp/work/body/out")
SIZE = int(os.environ.get("SIZE", "2048"))
MUSCLE = float(os.environ.get("MUSCLE", "0.35"))   # share of the max-muscle target
os.makedirs(OUT, exist_ok=True)

# Outfit colours (sRGB 0-255). The shirt matches the arms skin's sleeve.
COLORS = {
    "shirt": (150, 150, 148),
    "trousers": (78, 72, 60),      # dark khaki-brown work trousers
    "belt": (58, 40, 28),
    "buckle": (150, 146, 138),
    "boot": (92, 62, 40),          # brown leather
    "sole": (34, 31, 29),
    "skin": (196, 143, 122),
}

# Heights on Manny's reference pose (cm, ground = 0) where the pieces start and end.
SHIRT_HEM = 91.0      # bottom of the untucked T-shirt (hangs over the belt)
BELT = (97.5, 102.0)  # belt band
TROUSER_TOP = 104.5   # top of the lower piece (hidden under the shirt)
COLLAR = 147.5        # neck opening of the shirt (above: skin)
NECK_TOP = 156.0      # the neck is cut here (the head is never drawn)
BOOT_TOP = 13.0       # top of the ankle boots
HEM = 15.0            # bottom of the trouser legs (over the boots)
SLEEVE = 0.10         # the torso ends this far down the upper arm: the arms skin brings its own T-shirt sleeve (to 0.52)
                      # and tucks its top edge inside this shoulder cap


def srgb2lin(c):
    c = np.asarray(c, np.float32) / 255.0
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def lin2srgb(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - 0.055)


# ---------------------------------------------------------------- MPFB base mesh + targets
V, VT, F, FT, GV = [], [], [], [], {}
grp = None
for line in open(D + "/3dobjs/base.obj"):
    if line.startswith("v "):
        V.append([float(x) for x in line.split()[1:4]])
    elif line.startswith("vt "):
        VT.append([float(x) for x in line.split()[1:3]])
    elif line.startswith("g "):
        grp = line.split()[1]
    elif line.startswith("f "):
        p = [t.split("/") for t in line.split()[1:]]
        if grp == "body":
            F.append([int(a[0]) - 1 for a in p]); FT.append([int(a[1]) - 1 for a in p])
        else:
            GV.setdefault(grp, set()).update(int(a[0]) - 1 for a in p)
V = np.array(V); VT = np.array(VT)


def load_target(name, w):
    global V
    for line in gzip.open(D + "/targets/" + name, "rt"):
        p = line.split()
        if len(p) == 4:
            V[int(p[0])] += w * np.array([float(x) for x in p[1:]])


if MUSCLE > 0:
    load_target("macrodetails/universal-male-young-maxmuscle-averageweight.target.gz", MUSCLE)
P = np.stack([V[:, 0], -V[:, 2], V[:, 1]], 1) * 10.0   # cm, Blender axes (front = -Y)
RIG = json.load(open(D + "/rigs/standard/rig.game_engine.json"))
WJ = json.load(open(D + "/rigs/standard/weights.game_engine.json"))["weights"]
NV = len(P)


def cube(name):
    return P[sorted(GV[name])].mean(0)


def mp(b, end="head"):
    return cube(RIG[b][end]["cube_name"])


WM = {b: np.zeros(NV) for b in WJ}
for b, lst in WJ.items():
    for vi, w in lst:
        WM[b][vi] = w

# ---------------------------------------------------------------- Manny (armature from the arms export)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=os.path.join(SRC, "SKM_ArmsSkin.fbx"))
arm = [o for o in bpy.data.objects if o.type == "ARMATURE"][0]
arms_mesh = [o for o in bpy.data.objects if o.type == "MESH"][0]
BN = arm.data.bones


def mn(b, end="head"):
    return np.array(BN[b].head_local if end == "head" else BN[b].tail_local)


# joint pairs (MPFB -> Manny)
pairs = []
for s in "lr":
    for b in ("clavicle", "upperarm", "lowerarm", "hand", "thigh", "calf", "foot", "ball"):
        pairs.append((mp(b + "_" + s), mn(b + "_" + s)))
    pairs.append((mp("middle_01_" + s), mn("middle_01_" + s)))
    pairs.append((mp("ball_" + s, "tail"), mn("ball_" + s, "tail")))   # toe tips
# spine: MPFB pelvis..neck mapped by fraction of the way up onto Manny's pelvis..neck chain
mp_chain = [mp("pelvis"), mp("spine_01"), mp("spine_02"), mp("spine_03"), mp("neck_01"), mp("head"), mp("head", "tail")]
mn_chain_pts = [mn("pelvis"), mn("spine_01"), mn("spine_02"), mn("spine_03"), mn("spine_04"), mn("spine_05"), mn("neck_01"), mn("neck_02"), mn("head")]


def chain_at(pts, frac):
    pts = np.array(pts); seg = np.linalg.norm(np.diff(pts, axis=0), axis=1); cum = np.concatenate([[0], np.cumsum(seg)])
    x = frac * cum[-1]; i = min(np.searchsorted(cum, x) - 1, len(seg) - 1); i = max(i, 0)
    return pts[i] + (pts[i + 1] - pts[i]) * (x - cum[i]) / seg[i]


mp_len = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(mp_chain[:6], axis=0), axis=1))])
for i in range(6):
    pairs.append((mp_chain[i], chain_at(mn_chain_pts, mp_len[i] / mp_len[-1])))
head_top_mn = mn("head") + (mn("head") - mn("neck_02")) * 1.9
pairs.append((mp_chain[6], head_top_mn))
src = np.array([p[0] for p in pairs]); dst = np.array([p[1] for p in pairs])
rbf = RBFInterpolator(src, dst - src, kernel="thin_plate_spline", smoothing=0.0)
P = P + rbf(P)
print("warp: %d joint pairs; height %.1f cm" % (len(pairs), P[:, 2].max() - P[:, 2].min()))

# ---------------------------------------------------------------- Manny weights
# limbs by name; the torso is shared along Manny's spine chain by height
Wt = {}
for s in "lr":
    for b in ("clavicle", "upperarm", "lowerarm", "hand", "thigh", "calf", "foot", "ball"):
        Wt[b + "_" + s] = WM.get(b + "_" + s, np.zeros(NV)).copy()
    for f in ("thumb", "index", "middle", "ring", "pinky"):
        for j in (1, 2, 3):
            n = "%s_0%d_%s" % (f, j, s)
            Wt["hand_" + s] += WM.get(n, np.zeros(NV))
torso = sum(WM.get(b, np.zeros(NV)) for b in ("Root", "pelvis", "spine_01", "spine_02", "spine_03", "neck_01", "head"))
chain = ["pelvis", "spine_01", "spine_02", "spine_03", "spine_04", "spine_05", "neck_01", "neck_02", "head"]
zc = np.array([mn(b)[2] for b in chain])
z = P[:, 2]
for b in chain:
    Wt[b] = np.zeros(NV)
idx = np.clip(np.searchsorted(zc, z) - 1, 0, len(zc) - 2)
fr = np.clip((z - zc[idx]) / (zc[idx + 1] - zc[idx]), 0, 1)
for i in range(len(chain) - 1):
    sel = idx == i
    Wt[chain[i]][sel] += torso[sel] * (1 - fr[sel])
    Wt[chain[i + 1]][sel] += torso[sel] * fr[sel]
# ---------------------------------------------------------------- which vertices go where
Fa = np.array([f for f in F]); FTa = FT
wsum = sum(Wt.values()) + 1e-9
for k in Wt:
    Wt[k] = Wt[k] / wsum


def up_frac(s):
    """How far down the upper arm (0 shoulder .. 1 elbow) each vertex is."""
    a = mn("upperarm_" + s); b = mn("lowerarm_" + s)
    return ((P - a) @ (b - a)) / np.sum((b - a) ** 2)


armw = {s: Wt["upperarm_" + s] + Wt["lowerarm_" + s] + Wt["hand_" + s] for s in "lr"}
in_sleeve = np.zeros(NV, bool); beyond = np.zeros(NV, bool)
for s in "lr":
    fr_ = up_frac(s)
    sidev = (P[:, 0] > 0) if s == "l" else (P[:, 0] < 0)
    beyond |= sidev & (armw[s] > 0.5) & (fr_ > SLEEVE)
headv = (Wt["head"] > 0.5) | (z > NECK_TOP)
keep_upper = (z > SHIRT_HEM) & ~beyond & ~headv
keep_lower = (z < TROUSER_TOP) & ~((armw["l"] + armw["r"]) > 0.3)


def faces_for(keep):
    return [i for i, f in enumerate(F) if all(keep[v] for v in f)]


# ---------------------------------------------------------------- clothes shape
def build_object(name, keep, part):
    fids = faces_for(keep)
    used = sorted({v for i in fids for v in F[i]})
    remap = {v: i for i, v in enumerate(used)}
    me = bpy.data.meshes.new(name)
    pts = P[used].copy()
    me.from_pydata(pts.tolist(), [], [[remap[v] for v in F[i]] for i in fids])
    uv = me.uv_layers.new(name="UVMap")
    li = 0
    for i in fids:
        for k in range(len(F[i])):
            uv.data[li].uv = VT[FT[i][k]]
            li += 1
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    ob.parent = arm
    ob.matrix_world = arms_mesh.matrix_world.copy()
    for bname, w in Wt.items():
        ww = w[used]
        if ww.max() < 1e-4:
            continue
        g = ob.vertex_groups.new(name=bname)
        for i in np.nonzero(ww > 1e-4)[0]:
            g.add([int(i)], float(ww[i]), "REPLACE")
    mod = ob.modifiers.new("Armature", "ARMATURE"); mod.object = arm
    return ob, np.array(used)


def smooth_offset(ob, used, offset_fn, smooth_fn, iters=12):
    """Smooth the body's detail away (cloth bridges over it), then push the surface out along its normals."""
    me = ob.data
    bm = bmesh.new(); bm.from_mesh(me)
    bm.verts.ensure_lookup_table()
    co = np.array([v.co for v in bm.verts])
    nbr = [[e.other_vert(v).index for e in v.link_edges] for v in bm.verts]
    lam = smooth_fn(co)
    for _ in range(iters):
        avg = np.array([co[n].mean(0) if n else co[i] for i, n in enumerate(nbr)])
        co = co + (avg - co) * lam[:, None]
    for i, v in enumerate(bm.verts):
        v.co = co[i]
    bm.normal_update()
    nrm = np.array([v.normal for v in bm.verts])
    off = offset_fn(co)
    for i, v in enumerate(bm.verts):
        v.co = co[i] + nrm[i] * off[i]
    bm.to_mesh(me); bm.free(); me.update()


up_ob, up_used = build_object("BodyUpper", keep_upper, "upper")
lo_ob, lo_used = build_object("BodyLower", keep_lower, "lower")


CAPS = []    # (centre, arm axis) of each capped sleeve: the shirt is smoothed round there


def cap_sleeves(ob):
    """Give the torso's sleeve openings a clean folded hem. Looking down, the arms turn with the view and leave
    the shoulders, so the saw-toothed cut would show at the edge of the picture."""
    bm = bmesh.new(); bm.from_mesh(ob.data)
    bm.verts.ensure_lookup_table()
    dl = bm.verts.layers.deform.verify(); uvl = bm.loops.layers.uv.verify()
    bedges = [e for e in bm.edges if e.is_boundary]
    seen = set(); loops = []
    for e0 in bedges:
        if e0 in seen:
            continue
        loop = []; e = e0; v = e0.verts[0]
        while e not in seen:
            seen.add(e); loop.append(v); v = e.other_vert(v)
            nxt = [x for x in v.link_edges if x.is_boundary and x not in seen]
            if not nxt:
                break
            e = nxt[0]
        loops.append(loop)
    for loop in loops:
        c = np.mean([np.array(v.co) for v in loop], 0)
        if abs(c[0]) < 12:          # neck and hem stay open
            continue
        s = "l" if c[0] > 0 else "r"
        a = mn("upperarm_" + s); b = mn("lowerarm_" + s); ax = (b - a) / np.linalg.norm(b - a)
        n = len(loop)
        # smooth the saw-toothed cut into an even curve (along the edge only, so it stays where it was)
        pts = np.array([v.co for v in loop])
        for _ in range(12):
            pts = pts + 0.5 * ((np.roll(pts, 1, 0) + np.roll(pts, -1, 0)) / 2 - pts)
        for v, p in zip(loop, pts):
            v.co = p
        c = pts.mean(0)
        # fold a hem inward: a second ring tucked in toward the arm and back toward the body
        ring = []
        for v, p in zip(loop, pts):
            r = bm.verts.new(c + (p - c) * 0.82 - ax * 0.5)
            for gi, w in v[dl].items():
                r[dl][gi] = w
            ring.append(r)
        u = np.cross(ax, [0, 0, 1.0]); u /= np.linalg.norm(u); w = np.cross(ax, u)   # the hem's own planar UV island
        for i in range(n):
            j = (i + 1) % n
            try:
                f = bm.faces.new((loop[i], loop[j], ring[j], ring[i]))
            except ValueError:
                continue
            for l in f.loops:
                q = np.array(l.vert.co) - c
                l[uvl].uv = (0.5 + q @ u * 0.01, 0.5 + q @ w * 0.01)
        CAPS.append((c, ax))
        print("hemmed sleeve", s, n, "edge verts")
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(ob.data); bm.free(); ob.data.update()


cap_sleeves(up_ob)


def subdivide(ob, levels):
    """Smooth the low-poly base mesh (weights and UVs are carried along)."""
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True); bpy.context.view_layer.objects.active = ob
    m = ob.modifiers.new("Sub", "SUBSURF"); m.levels = levels; m.render_levels = levels; m.uv_smooth = "PRESERVE_CORNERS"
    bpy.ops.object.modifier_move_to_index(modifier="Sub", index=0)
    bpy.ops.object.modifier_apply(modifier="Sub")


subdivide(up_ob, 2)
subdivide(lo_ob, 1)

# upper: T-shirt everywhere below the collar, looser toward the hem; the sleeves a little loose too
def upper_offset(co):
    z_ = co[:, 2]
    shirt = np.clip((COLLAR - z_) / 1.0, 0, 1)
    loose = np.clip((125 - z_) / 25, 0, 1)        # the shirt hangs off the chest: looser over the belly
    return shirt * (0.55 + 1.3 * loose)


def upper_smooth(co):
    z_ = co[:, 2]
    lam = np.clip((COLLAR - 1 - z_) / 2, 0, 1) * 0.5
    for c, ax in CAPS:          # leave the folded sleeve hems as they are
        lam = lam * np.clip(np.linalg.norm(co - c, axis=1) / 6.0 - 0.5, 0, 1)
    return lam


smooth_offset(up_ob, up_used, upper_offset, upper_smooth, 24)


def lower_offset(co):
    z_ = co[:, 2]
    boot = z_ < BOOT_TOP
    trousers = np.clip((z_ - HEM + 1.5) / 1.5, 0, 1)
    belt = ((z_ > BELT[0]) & (z_ < BELT[1])).astype(float)
    o = 0.9 + 0.7 * np.clip((80 - z_) / 50, 0, 1)        # looser legs toward the knee and below
    o = o * trousers + 0.25 * belt
    o = np.where(boot & (trousers < 0.5), 0.75, o)
    return o


def lower_smooth(co):
    z_ = co[:, 2]
    return np.where(z_ < BOOT_TOP + 2, 0.6, 0.45)


smooth_offset(lo_ob, lo_used, lower_offset, lower_smooth, 18)
# boots: flat soles a touch wider than the foot
me = lo_ob.data
co = np.array([v.co for v in me.vertices])
sole = co[:, 2] < 2.2
co[sole, 2] = np.where(co[sole, 2] < 1.2, 0.0, co[sole, 2])
for i, v in enumerate(me.vertices):
    v.co = co[i]
me.update()

# ---------------------------------------------------------------- weights: each piece only uses bones its driver moves
def restrict(ob, allowed_fn):
    """Move weight off bones the driver collapses (the arms rig hides the thighs; the walking body hides the spine)."""
    me = ob.data
    names = [g.name for g in ob.vertex_groups]
    for v in me.vertices:
        ws = {names[g.group]: g.weight for g in v.groups}
        moved = 0.0
        for n, w in list(ws.items()):
            tgt = allowed_fn(n)
            if tgt != n:
                ws[tgt] = ws.get(tgt, 0) + w; ws.pop(n); moved += w
        if moved:
            for g in list(v.groups):
                ob.vertex_groups[g.group].remove([v.index])
            for n, w in ws.items():
                if n not in ob.vertex_groups:
                    ob.vertex_groups.new(name=n)
                ob.vertex_groups[n].add([v.index], w, "REPLACE")


# the shoulder caps follow the collarbones, not the arms: looking down, the arms turn with the view (ArmsDownPitchFollow)
# and the torso stays put
restrict(up_ob, lambda n: "pelvis" if n.startswith(("thigh", "calf", "foot", "ball")) else (
    "clavicle" + n[-2:] if n.startswith(("upperarm", "lowerarm", "hand")) else n))
restrict(lo_ob, lambda n: "pelvis" if n.startswith(("spine", "neck", "head", "clavicle", "upperarm", "lowerarm", "hand")) else n)

# ---------------------------------------------------------------- UVs: pack each piece into its own square
def pack(ob):
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True); bpy.context.view_layer.objects.active = ob
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.select_all(action="SELECT")
    bpy.ops.uv.average_islands_scale()
    bpy.ops.uv.pack_islands(margin=0.004, rotate=True)
    bpy.ops.object.mode_set(mode="OBJECT")


for o in (up_ob, lo_ob):
    pack(o)

# ---------------------------------------------------------------- textures
def bake(ob, prefix, part):
    me = ob.data
    r = TR.rasterise(me, SIZE)
    M = r["mask"]; Pt = r["P"]; Nt = r["N"]
    zt = Pt[..., 2]
    col = np.zeros(M.shape + (3,), np.float32); height = np.zeros(M.shape, np.float32)
    rough = np.full(M.shape, 0.8, np.float32); skin = np.zeros(M.shape, np.float32); cloth = np.ones(M.shape, np.float32)
    nfine = TR.fbm(Pt, 0.8, 3, 31)
    if part == "upper":
        shirt = srgb2lin(COLORS["shirt"])
        heather = (TR.vnoise(Pt * np.array([1, 1, 0.25]), 9.0, 32) - 0.5) * 0.22 + (TR.vnoise(Pt, 30.0, 33) - 0.5) * 0.12
        col[:] = shirt * (1 + heather + 0.06 * (nfine - 0.5))[..., None]
        # jersey knit: fine vertical rows of loops
        ang = np.arctan2(Pt[..., 1], Pt[..., 0])
        knit = np.sin(Pt[..., 0] * 2 * math.pi / 0.11 + np.sin(zt * 2 * math.pi / 0.09) * 0.6) * 0.0018
        folds = (TR.fbm(Pt * np.array([1.0, 1.0, 0.35]), 0.55, 3, 34) - 0.5) * 0.45 * np.clip((128 - zt) / 20, 0.3, 1)
        hem = np.exp(-0.5 * ((zt - (SHIRT_HEM + 2.2)) / 0.15) ** 2) * -0.03
        # collar rib band and its seam; skin above
        neck = zt > COLLAR
        rib = (zt > COLLAR - 1.8) & ~neck
        knit = np.where(rib, np.sin(ang * 260) * 0.006, knit)
        height = knit + folds + hem
        rough[:] = 0.88
        skc = srgb2lin(COLORS["skin"])
        col[neck] = skc * (1 + 0.08 * (nfine[neck] - 0.5))[..., None]
        height[neck] = ((1 - np.clip(TR.cells(Pt[neck], 9.0, 35) / 0.35, 0, 1)) * -0.003)
        rough[neck] = 0.5; skin[neck] = 1; cloth[neck] = 0
    else:
        tr = srgb2lin(COLORS["trousers"]); bt = srgb2lin(COLORS["boot"]); so = srgb2lin(COLORS["sole"])
        belt = srgb2lin(COLORS["belt"]); bk = srgb2lin(COLORS["buckle"])
        # canvas twill: diagonal ribs
        twill = np.sin((Pt[..., 0] + Pt[..., 2]) * 2 * math.pi / 0.08) * 0.0015 + np.sin((Pt[..., 1] + Pt[..., 2]) * 2 * math.pi / 0.08) * 0.0015
        col[:] = tr * (1 + 0.10 * (nfine - 0.5) + 0.05 * (TR.vnoise(Pt, 25, 41) - 0.5))[..., None]
        # wear: lighter knees and seat, darker creases
        knee = np.zeros(M.shape, np.float32)
        for s in "lr":
            knee = np.maximum(knee, np.exp(-0.5 * (np.linalg.norm(Pt - mn("calf_" + s), axis=-1) / 7.0) ** 2))
        col *= (1 + 0.10 * knee)[..., None]
        folds = (TR.fbm(Pt * np.array([1.0, 1.0, 0.45]), 0.7, 3, 42) - 0.5) * 0.35
        # bunching above the boots and behind the knees
        bunch = np.exp(-0.5 * ((zt - (HEM + 4)) / 3.0) ** 2) * np.sin(zt * 2 * math.pi / 2.2) * 0.08
        height = twill + folds + bunch
        rough[:] = 0.9
        # outer leg seam
        seam = np.zeros(M.shape, np.float32)
        for s, sg in (("l", 1), ("r", -1)):
            c = mn("thigh_" + s)
            side_dist = np.abs(np.arctan2(Pt[..., 1] - c[1], (Pt[..., 0] - c[0]) * sg))
            seam = np.maximum(seam, np.exp(-0.5 * (side_dist / 0.05) ** 2) * ((Pt[..., 0] * sg) > 0))
        height += seam * -0.02
        # belt band, loops and buckle
        isbelt = (zt > BELT[0]) & (zt < BELT[1])
        col[isbelt] = belt * (1 + 0.15 * (TR.fbm(Pt[isbelt], 3.0, 2, 43) - 0.5))[..., None]
        rough[isbelt] = 0.55
        height = np.where(isbelt, (TR.fbm(Pt, 6.0, 2, 44) - 0.5) * 0.01 + np.exp(-0.5 * ((zt - BELT[0] - 0.35) / 0.08) ** 2) * -0.01
                          + np.exp(-0.5 * ((zt - BELT[1] + 0.35) / 0.08) ** 2) * -0.01, height)
        front = (Pt[..., 1] < -6) & (np.abs(Pt[..., 0]) < 3.2) & isbelt
        col[front] = bk; rough[front] = 0.35
        # boots: leather upper, stitched welt, rubber sole, laces up the front
        isboot = (zt < BOOT_TOP) & ~((zt > HEM - 0.3))
        leather = bt * (1 + 0.18 * (TR.fbm(Pt, 1.2, 3, 45) - 0.5) - 0.12 * np.clip(TR.fbm(Pt, 4.0, 2, 46) - 0.55, 0, 1) * 3)[..., None]
        col = np.where(isboot[..., None], leather, col)
        rough = np.where(isboot, 0.55 + 0.15 * TR.fbm(Pt, 3.0, 2, 47), rough)
        sole_m = zt < 2.4
        col[sole_m] = so; rough[sole_m] = 0.8
        height = np.where(isboot, (TR.fbm(Pt, 5.0, 2, 48) - 0.5) * 0.008 + np.exp(-0.5 * ((zt - 2.8) / 0.06) ** 2) * -0.015, height)
        lace = isboot & (Pt[..., 1] < -3) & (zt > 4) & (np.abs(np.mod(zt, 1.1) - 0.55) < 0.12)
        col[lace] = srgb2lin((40, 34, 30)); height = np.where(lace, height + 0.03, height)
        sole_edge = np.abs(zt - 2.4) < 0.25
        height = np.where(sole_edge, height - 0.02, height)
    col_s = lin2srgb(col)
    nrm = TR.height_to_normal(np.where(M, height, 0).astype(np.float32), r, 1.0) * 0.5 + 0.5
    mask = np.stack([rough, np.zeros_like(rough), cloth], -1)

    def save(img, name):
        a = TR.dilate(img.astype(np.float32), M, 10)
        Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8)).save(os.path.join(OUT, name))

    save(col_s, prefix + "_BaseColor.png"); save(nrm, prefix + "_Normal.png"); save(mask, prefix + "_Mask.png")
    print("baked", prefix, int(M.sum()), "texels")


bake(up_ob, "T_BodyUpper", "upper")
bake(lo_ob, "T_BodyLower", "lower")

# ---------------------------------------------------------------- save + FBX
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "body.blend"))
arm.name = "root"
for ob, name in ((up_ob, "SKM_BodyUpper"), (lo_ob, "SKM_BodyLower")):
    bpy.ops.object.select_all(action="DESELECT")
    arm.select_set(True); ob.select_set(True); bpy.context.view_layer.objects.active = arm
    bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, name + ".fbx"), use_selection=True, object_types={"ARMATURE", "MESH"},
                             add_leaf_bones=False, bake_anim=False, use_armature_deform_only=False, mesh_smooth_type="FACE",
                             armature_nodetype="NULL", primary_bone_axis="Y", secondary_bone_axis="X", path_mode="STRIP")
print("done ->", OUT, "upper verts", len(up_ob.data.vertices), "lower verts", len(lo_ob.data.vertices))
