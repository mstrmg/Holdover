"""Per-gun hold poses for the rebuilt guns.
Run: GUN=Rifle_M16 python3 remake.py   (writes /tmp/bt/hp/out/<GUN>.json, .blend and a report)
Starts from the hand-made poses in hands_pose.blend (Hold_AK for rifles, Hold_M9 for pistols), puts the new
gun mesh in, moves the gun so the eye is on its sight line (rifles: butt in the same shoulder pocket; pistols:
backstrap in the same palm), carries the hands over to the new grip and handguard, refits the fingers to the new
surfaces, re-solves both arms and measures wrists, contact and penetration.

Settings used for the files in Data/HoldPoses (PAR is JSON):
  Pistol_M9, Pistol_1911: defaults
  Rifle_AK:  PAR={"open_w":0.012,"r_dx":[0,0.5,1.0],"r_dz":[-0.5,0,0.5]}
  Rifle_FAL: PAR={"open_w":0.012,"r_dx":[1.0,1.5,2.0],"r_dz":[0.5,1.0,1.5],"sup_dx":-0.05}
  Rifle_M16: PAR={"open_w":0.012}
Alternate holds (NAME=<GUN>_Alt<Name>, picked by the game about 1 time in 10 after a gun action):
  *_AltMag: PAR adds "mag":1 (support hand on the magazine; AK r_dx [1.0] r_dz [-0.5], FAL r_dx [2.0] r_dz [1.0])
  *_AltForward / *_AltBack: PAR "sup_dx" +/-0.05 (support hand further forward/back); AltBack kept for none
  (fingers went into the gun), FAL AltForward dropped (fingers splayed off the short handguard).
Rifles (2026-11-30): the support thumb is aimed forward along the handguard's left side ("rifle_thumb", default on;
"th_fx", "th_h", "th_range" tune the spot and search range), so the palm no longer faces up.
Since 2026-11-30 the rifle holds are fitted against the realistic arms skin, which is what the game draws:
SKIN=/tmp/hands/out/skin_ak.blend (build_skin.py on out/Rifle_AK.blend) swaps the mannequin mesh for SkinArms and
scales the finger radii by 0.8 (PAR "rad_scale"); FAL also uses "th_fx":0.03,"th_h":0.45,"th_range":80 and r_dx [2.0] r_dz [1.0].
Then hold_extras.py adds "index_off" (trigger finger along the frame) to each file."""
import bpy, json, math, os, sys, numpy as np
from mathutils import Vector, Matrix, Quaternion
from mathutils.bvhtree import BVHTree
from mathutils.kdtree import KDTree

GUN = os.environ.get("GUN", "Rifle_M16")
RIFLE = GUN.startswith("Rifle")
OUT = "/tmp/bt/hp/out"; os.makedirs(OUT, exist_ok=True)
BLEND = "/mnt/user-data/uploads/Holdover/art/hands/hands_pose.blend"
OLDJ = "/home/claude/Holdover/Holdover/Data/HoldPoses/%s.json" % ("Rifle" if RIFLE else "Pistol")
S3 = Matrix.Diagonal((1, -1, 1))
PAR = json.loads(os.environ.get("PAR", "{}"))          # per-run tweaks
RS = PAR.get("rad_scale", 0.8 if os.environ.get("SKIN") else 1.0)   # finger radius: the skin's fingers are 0.8x the mannequin's
NAME = os.environ.get("NAME", GUN)                    # output name (alternate holds: <GUN>_Alt<Name>)

bpy.ops.wm.open_mainfile(filepath=BLEND)
sc = bpy.data.scenes["HandsAK" if RIFLE else "HandsPose"]
bpy.context.window.scene = sc
sc.frame_set(1)
ob = sc.objects["MannyAK" if RIFLE else "Manny"]
mm = sc.objects["MannyAKMesh" if RIFLE else "MannyMesh"]
if os.environ.get("SKIN"):
    # fit against the realistic arms skin (what the game draws) instead of the mannequin's fatter hands
    with bpy.data.libraries.load(os.environ["SKIN"]) as (src, dst): dst.objects = ["SkinArms"]
    skn = dst.objects[0]; sc.collection.objects.link(skn); skn.parent = ob; skn.matrix_parent_inverse.identity(); skn.matrix_world = ob.matrix_world.copy()
    for md in list(skn.modifiers):
        if md.type == "ARMATURE": md.object = ob
        else: skn.modifiers.remove(md)
    mm.hide_render = True; mm = skn
g = sc.objects["GunAK" if RIFLE else "GunRig"]
oldmesh = sc.objects["SK_Rifle_AK" if RIFLE else "SK_Pistol_M9"]
D = bpy.app.driver_namespace
_NA = bpy.data.texts["natural_arm.py"].as_string()
_C = "cost=((e-e0)/25.0)**2+((d-d0)/12.0)**2+3.0*(1-droop)"
assert _C in _NA
# keep every wrist inside a real hand's range (about 30 deg up/down, 25 deg sideways): steep cost past 28 / 22
_NA = _NA.replace(_C, _C + "+(max(0,e-28)/3.0)**2+(max(0,-e-28)/3.0)**2+(max(0,abs(d)-22)/3.0)**2")
exec(_NA, D)
solve_natural, arm_report, hand_axes_local = D["solve_natural"], D["arm_report"], D["hand_axes_local"]
upd = lambda: bpy.context.view_layer.update()
pb = ob.pose.bones; B = ob.data.bones
for b in pb: b.rotation_mode = 'QUATERNION' if b.rotation_mode != 'QUATERNION' else b.rotation_mode
upd()

OLD = json.load(open(OLDJ))
E = Vector((OLD["eye"][0], -OLD["eye"][1], OLD["eye"][2]))          # eye, armature space (cm)

def load_gun(name):
    d = np.load("/tmp/bt/gm/%s.npz" % name)
    b = json.load(open("/tmp/bt/gm/%s.json" % name))["bones"]
    return d["v"], d["f"], d["obj"], {k: Vector(v) for k, v in b.items()}
vO, fO, oO, bO = load_gun("Old_AK" if RIFLE else "Old_M9")
vN, fN, oN, bN = load_gun(GUN)

# ---------- grip geometry (gun local, metres) ----------
def slice_pts(v, f, z):
    t = v[f]; zs = t[:, :, 2]; t = t[(zs.min(1) < z) & (zs.max(1) > z)]; out = []
    for a, c in ((0, 1), (1, 2), (2, 0)):
        p, q = t[:, a], t[:, c]; dz = q[:, 2] - p[:, 2]
        ok = (np.minimum(p[:, 2], q[:, 2]) < z) & (np.maximum(p[:, 2], q[:, 2]) > z) & (np.abs(dz) > 1e-12)
        s = (z - p[ok, 2]) / dz[ok]; out.append(p[ok] + (q[ok] - p[ok]) * s[:, None])
    return np.concatenate(out) if out else np.zeros((0, 3))
def robust_fit(z, x):
    m = np.ones(len(z), bool)
    for _ in range(3):
        a, b = np.polyfit(z[m], x[m], 1); r = np.abs(x - (a * z + b)); m = r < max(0.0025, np.median(r) * 3)
    return a, b
def backstrap(v, f, gx, gz):
    """back and front strap lines x = a*z + b (metres), from slices 20 mm above to 35 mm below GripHand.
    Returns the mid-line slope (the grip's rake, which the whole hand follows) and the backstrap line."""
    rows = []
    for z in np.arange(gz + 0.020, gz - 0.036, -0.004):
        s = slice_pts(v, f, z); s = s[(np.abs(s[:, 1]) < 0.008) & (np.abs(s[:, 0] - gx) < 0.06)]
        if len(s) > 3: rows.append((s[:, 0].min(), s[:, 0].max(), z))
    r = np.array(rows); ab, bb = robust_fit(r[:, 2], r[:, 0]); af, bf = robust_fit(r[:, 2], r[:, 1])
    return (ab + af) / 2, ab, bb
gripO = bO["GripHand"]; gripN = bN["GripHand"]
fmO = fO if not RIFLE else fO
gripparts = ["GripPanels", "Frame"] if not RIFLE else ["Grip"]
aO, abO, cO = backstrap(vO, fO, gripO.x, gripO.z)
aN, abN, cN = backstrap(vN, fN[np.isin(oN, gripparts)], gripN.x, gripN.z)
zA = gripN.z
AO = Vector((abO * gripO.z + cO, 0, gripO.z)); AN = Vector((abN * zA + cN, 0, zA))
dO = Vector((aO, 0, 1)).normalized(); dN = Vector((aN, 0, 1)).normalized()
Rg = dO.rotation_difference(dN).to_matrix()                       # old grip line -> new grip line (about gun Y)
rake = math.degrees(math.atan2(-(aN - aO), 1 + aN * aO))
print("BACKSTRAP old", [round(c * 1000, 1) for c in AO], "new", [round(c * 1000, 1) for c in AN], "turn", round(rake, 1))

# ---------- move the gun ----------
G0 = ob.matrix_world.inverted() @ g.matrix_world              # gun local (m) -> armature (cm)
e0 = G0.inverted() @ E                                       # eye in the old gun frame (m)
srN = bN["SightRear"]
if RIFLE:
    dx = vO[:, 0].min() - vN[:, 0].min()                     # butt in the same shoulder pocket
else:
    dx = AO.x - AN.x                                         # backstrap in the same palm
dx += PAR.get("dx", 0.0)
shift = Vector((dx, e0.y, e0.z - srN.z))
shift.z += PAR.get("dz", 0.0)
g.matrix_world = g.matrix_world @ Matrix.Translation(shift)
upd()
G1 = ob.matrix_world.inverted() @ g.matrix_world
print("GUN SHIFT mm", [round(c * 1000, 1) for c in shift])

# new gun mesh as a child of the gun object; old one hidden
me = bpy.data.meshes.new("NewGun"); me.from_pydata([tuple(p) for p in vN], [], [tuple(t) for t in fN]); me.update()
ng = bpy.data.objects.new("NewGun", me); sc.collection.objects.link(ng); ng.parent = g; ng.matrix_parent_inverse = Matrix()
ng.matrix_world = g.matrix_world.copy()
oldmesh.hide_render = True; oldmesh.hide_viewport = True
mat = bpy.data.materials.new("GunGrey"); mat.diffuse_color = (0.08, 0.08, 0.085, 1); me.materials.append(mat)
upd()

VA = np.array([(G1 @ Vector(p))[:] for p in vN])                # gun verts in armature space (cm)
def orient_parts(v, f, o):
    """flip the winding of any part whose faces point inward (mirrored copies), judged by its signed volume"""
    f = f.copy(); flips = []
    for name in np.unique(o):
        m = o == name; t = v[f[m]]
        vol = np.einsum("ij,ij->i", t[:, 0], np.cross(t[:, 1], t[:, 2])).sum()
        if vol < 0: f[m] = f[m][:, ::-1]; flips.append(str(name))
    return f, flips
fNo, FLIPS = orient_parts(vN, fN, oN)
print("FLIPPED", FLIPS)
BVH = BVHTree.FromPolygons([Vector(p) for p in VA], [tuple(t) for t in fNo])
RAYS = [Vector((0.267, 0.535, 0.802)), Vector((-0.577, -0.577, 0.577)), Vector((0.408, -0.408, -0.816))]
def signed(pts):
    """distance to the gun surface (cm), negative inside a part. Inside = most of three rays leave through the back
    of a face (the nearest face's normal is not reliable next to thin parts and sharp edges)."""
    out = np.empty(len(pts))
    for i, q in enumerate(pts):
        q = Vector(q); loc, nor, _, d = BVH.find_nearest(q, 50.0)
        if loc is None: out[i] = 50.0; continue
        ins = 0
        for r in RAYS:
            h = BVH.ray_cast(q, r, 60.0)
            if h[0] is not None and h[1].dot(r) > 0: ins += 1
        out[i] = -d if ins >= 2 else d
    return out
gl = lambda p: G1 @ Vector(p)                                   # gun local (m) -> armature
GR = G1.to_3x3().normalized()

# ---------- hand mesh helpers ----------
names = {vg.index: vg.name for vg in mm.vertex_groups}
VS = {}
for v in mm.data.vertices:
    if v.groups:
        bst = max(v.groups, key=lambda x: x.weight); VS.setdefault(names[bst.group], []).append(v.index)
VS = {k: np.array(v) for k, v in VS.items()}
def mesh_co():
    dg = bpy.context.evaluated_depsgraph_get(); e = mm.evaluated_get(dg); m = e.to_mesh()
    co = np.empty(len(m.vertices) * 3, dtype=np.float64); m.vertices.foreach_get("co", co); e.to_mesh_clear()
    return co.reshape(-1, 3)
def grp(s, kinds):
    return [n for n in VS if n.endswith("_" + s) and n.startswith(kinds)]
HANDK = ("hand", "index", "middle", "ring", "pinky", "thumb")
def pen_report(s, extra=None):
    co = mesh_co(); out = {}
    for k in HANDK:
        P = co[np.concatenate([VS[n] for n in grp(s, (k,))])]
        d = signed(P)
        if extra is not None: d = np.minimum(d, extra(P))
        out[k] = (int((d < -0.25).sum()), round(float(d.min()), 2))
    return out

def hand_M(s): return pb["hand_" + s].matrix.copy()
def solve(s, M, **kw):
    r = solve_natural(ob, s, M, **kw); upd(); return r
def move_hand(s, dv):
    M = hand_M(s); M.translation += dv; return solve(s, M)

# ---------- fingers ----------
FING = ("index", "middle", "ring", "pinky")
def hand_basis(s):
    R = pb["hand_" + s].matrix.to_3x3().normalized(); pl, ll, nl = hand_axes_local(ob, s)
    return R @ pl, R @ ll, R @ nl
def limb_dir(name):
    b = B[name]; s = name[-1]; fn = name.split("_")[0]; idx = int(name.split("_")[1])
    if idx < 3:
        c = B["%s_%02d_%s" % (fn, idx + 1, s)]; d = (c.head_local - b.head_local).normalized()
        loc = b.matrix_local.to_3x3().normalized().inverted() @ d
    else:
        p = B["%s_02_%s" % (fn, s)]; d = (b.head_local - p.head_local).normalized()
        loc = p.matrix_local.to_3x3().normalized().inverted() @ d
    return (pb[name].matrix.to_3x3().normalized() @ loc).normalized()
def tip_pt(s, fn):
    L = (B["%s_03_%s" % (fn, s)].head_local - B["%s_02_%s" % (fn, s)].head_local).length * 0.85
    return pb["%s_03_%s" % (fn, s)].head + limb_dir("%s_03_%s" % (fn, s)) * L
def finger_pts(s, fn):
    bs = [pb["%s_%02d_%s" % (fn, i, s)] for i in (1, 2, 3)]
    return [bs[0].head.copy(), bs[1].head.copy(), bs[2].head.copy(), tip_pt(s, fn)]
def reset_finger(s, fn):
    for i in (1, 2, 3):
        b = pb["%s_%02d_%s" % (fn, i, s)]; b.rotation_mode = 'QUATERNION'; b.rotation_quaternion = Quaternion()
def curl(s, fn, angles, spread=0.0):
    reset_finger(s, fn); upd()
    p, lat, nb = hand_basis(s)
    for j, a in enumerate(angles):
        name = "%s_%02d_%s" % (fn, j + 1, s); b = pb[name]
        k = limb_dir(name).cross(-nb).normalized(); R = b.matrix.to_3x3().normalized().inverted()
        q = Quaternion((R @ k).normalized(), math.radians(a))
        if j == 0 and spread: q = Quaternion((R @ (-nb)).normalized(), math.radians(spread)) @ q
        b.rotation_quaternion = q; upd()
def finger_samples(s, fn):
    pts = finger_pts(s, fn)
    return [pts[l].lerp(pts[l + 1], i / 4) for l in range(3) for i in (1, 2, 3, 4)]
def fit_finger(s, fn, rad=None, mcp=range(0, 96, 3), pip=range(0, 106, 3), dip_k=0.7, spreads=(0,), extra=None, other=None):
    if rad is None: rad = 0.9 * RS
    best = None
    for sp in spreads:
        for a in mcp:
            for b in pip:
                c = min(b * dip_k, 75); curl(s, fn, (a, b, c), sp)
                q = finger_samples(s, fn); d = signed(q)
                if other is not None: d = np.minimum(d, other(np.array([x[:] for x in q])))
                cost = float(np.sum(np.where(d < rad * 0.7, 5000 * (rad - d), ((d - rad) * 10) ** 2)))
                if extra: cost += extra(finger_pts(s, fn))
                if best is None or cost < best[0]: best = (cost, a, b, c, sp)
    curl(s, fn, best[1:4], best[4])
    return [round(best[0], 1)] + [round(x, 1) for x in best[1:]]
def finger_angles(s, fn):
    """current flexion of each joint (deg), for keeping close to the hand-made pose"""
    out = []
    for i in (1, 2, 3):
        q = pb["%s_%02d_%s" % (fn, i, s)].rotation_quaternion; out.append(round(math.degrees(q.angle), 1))
    return out

# =====================================================================================
PALM = lambda s: ["hand_" + s] + ["%s_metacarpal_%s" % (f, s) for f in FING]
def grp_pts(groups):
    co = mesh_co(); return co[np.concatenate([VS[n] for n in groups if n in VS])]
def grp_min(groups, other=None):
    P = grp_pts(groups); d = signed(P)
    if other is not None: d = np.minimum(d, other(P))
    return float(d.min())
def settle(s, groups, d_gun, gap=0.12, step=0.1, maxn=60, other=None):
    """clear the group out of the gun (against d_gun), then bring it in along d_gun until the gap closes"""
    dv = GR @ Vector(d_gun); dv.normalize(); n = 0
    while grp_min(groups, other) < gap and -n < maxn:
        move_hand(s, -dv * step); n -= 1
    if n == 0:
        while n < maxn:
            move_hand(s, dv * step)
            if grp_min(groups, other) < gap: move_hand(s, -dv * step); break
            n += 1
    return n

def trigger_pad():
    tf = fN[oN == "Trigger"]; p = vN[np.unique(tf.ravel())]; p = p[np.abs(p[:, 1]) < 0.004]
    zt = p[:, 2].min() + PAR.get("trig_up", 0.008)
    q = p[np.abs(p[:, 2] - zt) < 0.0015]; xf = q[:, 0].max()
    return Vector((xf + 0.0065, 0.0, zt))

def fit_index_on(s, T, other=None):
    best = None
    for sp in (-6, 0, 6):
        for a in range(-10, 66, 5):
            for b in range(0, 96, 5):
                for c in (0, 10, 20, 30):
                    curl(s, "index", (a, b, c), sp); pts = finger_pts(s, "index")
                    pad = pts[2].lerp(pts[3], 0.5); q = finger_samples(s, "index"); d = signed(q)
                    pen = float(np.sum(np.clip(0.55 - d, 0, None)))
                    cost = 400 * (pad - T).length ** 2 + 50 * pen
                    if best is None or cost < best[0]: best = (cost, a, b, c, sp, round((pad - T).length, 2), round(pen, 2))
    curl(s, "index", best[1:4], best[4]); return [round(x, 2) if isinstance(x, float) else x for x in best]


def flex_from(s, fn, q0, deltas, spread=0.0):
    """the hand-made finger pose q0 (3 joint quaternions) with extra flexion deltas (deg) toward the palm,
    and an optional sideways turn of the base knuckle (deg)"""
    p, lat, nb = hand_basis(s)
    for j in range(3):
        name = "%s_%02d_%s" % (fn, j + 1, s); pb[name].rotation_quaternion = q0[j]
    upd()
    for j, a in enumerate(deltas):
        name = "%s_%02d_%s" % (fn, j + 1, s); b = pb[name]
        k = limb_dir(name).cross(-nb).normalized(); R = b.matrix.to_3x3().normalized().inverted()
        q = Quaternion((R @ k).normalized(), math.radians(a))
        if j == 0 and spread: q = Quaternion((R @ nb).normalized(), math.radians(spread)) @ q
        b.rotation_quaternion = q0[j] @ q; upd()
def close_finger(s, fn, rad=None, other=None, rng=range(-30, 46, 3)):
    """close (or open) the hand-made finger evenly until it rests on the surface without going in"""
    if rad is None: rad = 0.85 * RS
    q0 = [pb["%s_%02d_%s" % (fn, j, s)].rotation_quaternion.copy() for j in (1, 2, 3)]
    best = None
    for dd in rng:
        for split in (0.0, 0.5, 1.0):          # how much of the change goes to the base knuckle vs the outer joints
            de = (dd * (0.5 + split), dd * (1.5 - split), dd * (1.5 - split) * 0.7)
            flex_from(s, fn, q0, de)
            q = finger_samples(s, fn); d = signed(q)
            if other is not None: d = np.minimum(d, other(np.array([x[:] for x in q])))
            pen = float(np.sum(np.clip(rad * 0.6 - d, 0, None)))
            near = float(np.sort(d)[:4].mean())              # the pad and middle phalanx touch
            tipd = float(d[-4:].min())                        # and the fingertip rests on something, not in the air
            cost = 400 * pen + 30 * (near - rad) ** 2 + PAR.get("open_w", 0.002) * dd * dd + 30 * max(0.0, tipd - 1.5 * rad) ** 2
            if best is None or cost < best[0]: best = (cost, de, round(pen, 2), round(near, 2))
    flex_from(s, fn, q0, best[1])
    return [round(best[0], 1), [round(x, 1) for x in best[1]], best[2], best[3]]
def index_to(s, T, other=None):
    q0 = [pb["index_%02d_%s" % (j, s)].rotation_quaternion.copy() for j in (1, 2, 3)]
    best = None
    pt = PAR.get("pad_t", 0.5)          # where on the last phalanx the trigger sits (0 = the last crease, 0.5 = the pad)
    for sp in (-12, -6, 0, 6, 12):
      for a in range(-20, 47 if RIFLE else 31, 4):
        for b in range(-40, 41, 5):
            for c in ((-10, 0, 10, 20, 30, 40) if RIFLE else (-10, 0, 10, 20)):
                flex_from(s, "index", q0, (a, b, c), sp); pts = finger_pts(s, "index")
                pad = pts[2].lerp(pts[3], pt); d = signed(finger_samples(s, "index"))
                pen = float(np.sum(np.clip(0.5 - d, 0, None)))
                cost = 400 * (pad - T).length ** 2 + 60 * pen + 0.003 * (a * a + b * b + c * c + 2 * sp * sp)
                if best is None or cost < best[0]: best = (cost, (a, b, c), round((pad - T).length, 2), round(pen, 2), sp)
    flex_from(s, "index", q0, best[1], best[4]); return best
def thumb_names(s): return ["thumb_%02d_%s" % (i, s) for i in (1, 2, 3)]
def thumb_target():
    """support thumb (pistols): lying forward along the frame's left side, just under the slide, ahead of the trigger"""
    tb = bN["Trigger"]; x = tb.x + PAR.get("th_dx", 0.02); z = tb.z - PAR.get("th_dz", 0.006)
    o = gl(Vector((x, 0.08, z))); d = (gl(Vector((x, -0.08, z))) - o).normalized()
    h = BVH.ray_cast(o, d, 100.0)
    return h[0] - d * 0.85 * RS if h[0] is not None else gl(Vector((x, 0.02, z)))
def rifle_thumb_target():
    """support thumb (rifles): lying forward along the handguard's left side, in its upper half, ahead of the palm"""
    sup = bN["SupportHand"]; x = sup.x + PAR.get("th_fx", 0.045)
    near = np.abs(vN[:, 0] - x) < 0.006
    zs = vN[near, 2]
    z = float(zs.min() + PAR.get("th_h", 0.62) * (zs.max() - zs.min())) if near.sum() > 3 else sup.z + 0.02
    o = gl(Vector((x, 0.08, z))); d = (gl(Vector((x, -0.08, z))) - o).normalized()
    h = BVH.ray_cast(o, d, 100.0)
    return h[0] - d * 0.85 * RS if h[0] is not None else gl(Vector((x, 0.02, z)))
def fix_thumb(s, other=None, rad=None, keep=1.0, target=None, rng=None):
    """small turns of the thumb's base and bends of its joints, to clear the gun and rest on it"""
    if rad is None: rad = 0.8 * RS
    n1, n2, n3 = thumb_names(s); q0 = [pb[n].rotation_quaternion.copy() for n in (n1, n2, n3)]
    p, lat, nb = hand_basis(s); best = None
    R1 = pb[n1].matrix.to_3x3().normalized().inverted()
    R_ = rng or (36 if target is not None else 24)
    for ab in range(-R_, R_ + 1, 6):
        for fl in range(-R_, R_ + 1, 6):
            for k2 in (-15, 0, 15, 30):
                pb[n1].rotation_quaternion = q0[0]; pb[n2].rotation_quaternion = q0[1]; pb[n3].rotation_quaternion = q0[2]; upd()
                R1 = pb[n1].matrix.to_3x3().normalized().inverted()
                d1 = limb_dir(n1); kf = d1.cross(-nb).normalized()
                qa = Quaternion((R1 @ nb).normalized(), math.radians(ab)) @ Quaternion((R1 @ kf).normalized(), math.radians(fl))
                pb[n1].rotation_quaternion = q0[0] @ qa; upd()
                for nn in (n2, n3):
                    Rn = pb[nn].matrix.to_3x3().normalized().inverted(); dn = limb_dir(nn); kn = dn.cross(-nb).normalized()
                    pb[nn].rotation_quaternion = pb[nn].rotation_quaternion @ Quaternion((Rn @ kn).normalized(), math.radians(k2)); upd()
                q = finger_samples(s, "thumb"); d = signed(q)
                if other is not None: d = np.minimum(d, other(np.array([x[:] for x in q])))
                pen = float(np.sum(np.clip(rad * 0.7 - d, 0, None))); gapc = float(np.sum(np.clip(d - rad * 1.6, 0, None)))
                tipd = float(d[-4:].min()); tp = finger_pts(s, 'thumb'); tp = tp[2].lerp(tp[3], 0.5)
                cost = (150 * (tp - target).length ** 2 if target is not None else 0.0) + 300 * pen + 2 * gapc + keep * 0.01 * (ab * ab + fl * fl + k2 * k2) + 30 * max(0.0, tipd - 1.5 * rad) ** 2
                if best is None or cost < best[0]: best = (cost, ab, fl, k2, round(pen, 2), round(float(d.min()), 2))
    _, ab, fl, k2 = best[:4]
    pb[n1].rotation_quaternion = q0[0]; pb[n2].rotation_quaternion = q0[1]; pb[n3].rotation_quaternion = q0[2]; upd()
    R1 = pb[n1].matrix.to_3x3().normalized().inverted(); d1 = limb_dir(n1); kf = d1.cross(-nb).normalized()
    pb[n1].rotation_quaternion = q0[0] @ Quaternion((R1 @ nb).normalized(), math.radians(ab)) @ Quaternion((R1 @ kf).normalized(), math.radians(fl)); upd()
    for nn in (n2, n3):
        Rn = pb[nn].matrix.to_3x3().normalized().inverted(); dn = limb_dir(nn); kn = dn.cross(-nb).normalized()
        pb[nn].rotation_quaternion = pb[nn].rotation_quaternion @ Quaternion((Rn @ kn).normalized(), math.radians(k2)); upd()
    return best

def kd_of(groups):
    P = grp_pts(groups); kd = KDTree(len(P))
    for i, p in enumerate(P): kd.insert(Vector(p), i)
    kd.balance()
    return lambda Q: np.array([kd.find(Vector(tuple(q)))[2] for q in Q]) - 0.35

def view_checks():
    """eye clearance: arms, hands and fingers against the eye and the sight line"""
    co = mesh_co(); arm = np.concatenate([VS[n] for n in VS if n.endswith(("_l", "_r")) and n.startswith(("upperarm", "lowerarm", "hand", "index", "middle", "ring", "pinky", "thumb"))])
    P = co[arm]; e = np.array(E[:])
    sf = bN.get("SightFront", bN["SightRear"] + Vector((0.3, 0, 0))); F = np.array(gl(sf)[:])
    dmin_eye = float(np.linalg.norm(P - e, axis=1).min())
    u = F - e; L = np.linalg.norm(u); u = u / L; t = np.clip((P - e) @ u, 0, L); seg = np.linalg.norm(P - (e + np.outer(t, u)), axis=1)
    return {"eye_to_arm_cm": round(dmin_eye, 1), "sightline_clear_cm": round(float(seg.min()), 2)}

def export_json(path, note):
    out = {"note": note, "bones": {}}
    for name in OLD["bones"]:
        if name not in pb: continue
        P = pb[name].matrix.to_3x3().normalized(); R = B[name].matrix_local.to_3x3().normalized()
        Du = S3 @ (P @ R.inverted()) @ S3; loc = S3 @ pb[name].head
        out["bones"][name] = {"loc": [round(c, 3) for c in loc], "dx": [round(c, 6) for c in Du.col[0]],
                              "dy": [round(c, 6) for c in Du.col[1]], "dz": [round(c, 6) for c in Du.col[2]]}
    Gr = S3 @ GR @ S3; gloc = S3 @ G1.translation
    out["gun"] = {"loc": [round(c, 2) for c in gloc], "x": [round(c, 4) for c in Gr.col[0]], "y": [round(c, 4) for c in Gr.col[1]], "z": [round(c, 4) for c in Gr.col[2]]}
    out["eye"] = [round(c, 2) for c in S3 @ E]
    out["eye_relief_cm"] = round((gl(srN) - E).length, 2)
    json.dump(out, open(path, "w"), indent=1)
    return out

# =====================================================================================
def P(*a):
    print(*a, flush=True)
def mag_hold():
    """support hand on the magazine: palm on its left side, fingers forward round its front, wrist low and behind,
    so the forearm runs down and back (fingers pointing down would lift the elbow beside the face)"""
    import itertools
    log = {}
    idx = np.unique(fN[oN == "Magazine"].ravel()); MP = vN[idx]
    z0, z1 = MP[:, 2].min(), MP[:, 2].max()
    p_, l_, n_ = hand_basis("l"); GRi = GR.inverted()
    sgn = 1.0 if (GRi @ n_).z > 0 else -1.0                      # the rest pose's palm faces up into the handguard
    pl, ll, nl = hand_axes_local(ob, "l"); nl = nl * sgn
    hand_ = 1.0 if nl.cross(pl).dot(ll) > 0 else -1.0
    Ml = Matrix((pl, ll, nl)).transposed()
    LB = [n for n in pb.keys() if n.endswith("_l") and n.startswith(("index", "middle", "ring", "pinky", "thumb"))]
    Q0 = {n: pb[n].rotation_quaternion.copy() for n in LB}; trials = []
    for frac, tilt, dx in itertools.product(PAR.get("mag_h", (0.35, 0.5)), PAR.get("mag_tilt", (20, 35, 50)), PAR.get("mag_dx", (0.0, 0.01))):
        for n in LB: pb[n].rotation_quaternion = Q0[n]
        zc = z1 - frac * (z1 - z0); band = MP[np.abs(MP[:, 2] - zc) < 0.012]
        Pm = Vector((float(band[:, 0].mean()) + dx, float(band[:, 1].max()) + 0.012, zc))
        a = math.radians(tilt); F = GR @ Vector((math.cos(a), 0, math.sin(a))); N = GR @ Vector((0, -1, 0))
        F = (F - N * F.dot(N)).normalized(); L = N.cross(F) * hand_
        Rn = Matrix((F, L, N)).transposed() @ Ml.inverted()
        M = Rn.to_4x4(); M.translation = gl(Pm) - F * 4.5 - N * 1.5
        if not solve("l", M).get("ok"):
            P("STEP mag trial", (frac, tilt, dx), "out of reach"); continue
        rec = {"off": (frac, tilt, dx), "settle": settle("l", PALM("l"), (0, -1, 0))}
        rep = arm_report(ob, "l")
        cost = 0.02 * max(0, abs(rep["ext"]) - 25) ** 2 + 0.02 * max(0, abs(rep["ulnar"]) - 20) ** 2
        for fn in FING:
            r = close_finger("l", fn); rec[fn] = r; cost += r[0]
        r = fix_thumb("l"); rec["thumb"] = [round(x, 2) if isinstance(x, float) else x for x in r]; cost += r[0]
        rec["cost"] = round(cost, 2); rec["arm"] = (rep["ext"], rep["ulnar"]); P("STEP mag trial", rec["off"], rec["cost"], rec["arm"])
        rec["pose"] = (hand_M("l"), {n: pb[n].rotation_quaternion.copy() for n in LB}); trials.append(rec)
    best = min(trials, key=lambda r: r["cost"])
    for n in LB: pb[n].rotation_quaternion = best["pose"][1][n]
    solve("l", best["pose"][0])
    for r in trials: r.pop("pose")
    log["mag_trials"] = [(r["off"], r["cost"], r["arm"]) for r in trials]; log["mag_best"] = best["off"]
    return log

def run():
    log = {"gun": GUN}
    Mr0 = hand_M("r"); Ml0 = hand_M("l")
    X = Matrix.Translation(AN) @ Rg.to_4x4() @ Matrix.Translation(-AO)
    def carry(M0, Xg):
        M = G1 @ Xg @ G0.inverted() @ M0
        R = M.to_3x3().normalized().to_4x4(); R.translation = M.translation; return R
    log["solve_r0"] = solve("r", carry(Mr0, X))
    if RIFLE:
        supO = bO["SupportHand"]; supN = bN["SupportHand"] + Vector((PAR.get("sup_dx", 0.0), 0, 0))
        Xl = Matrix.Translation(Vector((supN.x - supO.x, 0, 0)))
        log["solve_l0"] = solve("l", carry(Ml0, Xl))
    else:
        log["solve_l0"] = solve("l", carry(Ml0, X))
    # right palm onto the grip's right side, web clear of the backstrap
    P("STEP carry", log["solve_r0"].get("ok"), log["solve_l0"].get("ok"))
    T = gl(trigger_pad()); log["trigger_pad_mm"] = [round(c * 1000, 1) for c in trigger_pad()]
    RB = [n for n in pb.keys() if n.endswith("_r") and n.startswith(("index", "middle", "ring", "pinky", "thumb"))]
    RQ0 = {n: pb[n].rotation_quaternion.copy() for n in RB}; MR = hand_M("r"); rtrials = []
    import itertools
    # rifles: try the firing hand a little further forward/back and up/down the grip, keep the one whose trigger
    # finger lands on the trigger face without pushing into the gun
    for ox, oz in itertools.product(PAR.get("r_dx", (0.0,)), PAR.get("r_dz", (0.0,))):
        for n in RB: pb[n].rotation_quaternion = RQ0[n]
        M = MR.copy(); M.translation += GR @ Vector((ox, 0, oz))
        if not solve("r", M).get("ok"): continue
        rec = {"off": (ox, oz)}
        rec["settle_r_y"] = settle("r", ["%s_metacarpal_r" % f for f in ("middle", "ring", "pinky")], (0, 1, 0))
        WEB = ["index_metacarpal_r", "thumb_01_r"]; rec["settle_r_x"] = 0
        # the web between thumb and index sits on top of the tang: let it press in up to 3 mm (soft skin), else
        # lower the hand on the grip a little (not back, which takes the trigger finger away from the trigger)
        while grp_min(WEB) < -0.3 and rec["settle_r_x"] < 6:
            move_hand("r", GR @ Vector((0, 0, -1)) * 0.1); rec["settle_r_x"] += 1
        cost = 2.0 * (ox * ox + oz * oz)
        for fn in ("middle", "ring", "pinky"):
            rec["fit_" + fn + "_r"] = close_finger("r", fn); cost += rec["fit_" + fn + "_r"][0]
        rec["index_r"] = index_to("r", T); cost += rec["index_r"][0]
        rec["cost"] = round(cost, 1); P("STEP right trial", rec["off"], rec["cost"], rec["index_r"][2:])
        rec["pose"] = (hand_M("r"), {n: pb[n].rotation_quaternion.copy() for n in RB}); rtrials.append(rec)
    best = min(rtrials, key=lambda r: r["cost"])
    for n in RB: pb[n].rotation_quaternion = best["pose"][1][n]
    solve("r", best["pose"][0])
    for r in rtrials: r.pop("pose")
    log.update({k: v for k, v in best.items() if k != "cost"}); log["right_trials"] = [(r["off"], r["cost"]) for r in rtrials]
    log["thumb_r"] = fix_thumb("r")
    # support hand
    if RIFLE and PAR.get("mag"):
        log.update(mag_hold())
    elif RIFLE:
        log["settle_l_z"] = settle("l", PALM("l"), (0, 0, 1))        # handguard down into the palm
        for fn in FING:
            log["fit_" + fn + "_l"] = close_finger("l", fn)
        if PAR.get("rifle_thumb", 1):
            THT = rifle_thumb_target(); log["thumb_target_mm"] = [round(c * 1000) for c in G1.inverted() @ THT]
            log["thumb_l"] = fix_thumb("l", target=THT, rng=PAR.get("th_range", 60))
        else:
            log["thumb_l"] = fix_thumb("l")
    else:
        other = kd_of(grp("r", HANDK))
        # try the support hand a little higher/lower and further forward/back on the gun: keep the place where its
        # fingers wrap the trigger guard and the right hand most naturally (least opened or forced fingers)
        LB = [n for n in pb.keys() if n.endswith("_l") and n.startswith(("index", "middle", "ring", "pinky", "thumb"))]
        Q0 = {n: pb[n].rotation_quaternion.copy() for n in LB}; ML = hand_M("l"); trials = []; THT = thumb_target()
        log["thumb_target_mm"] = [round(c * 1000) for c in G1.inverted() @ THT]
        import itertools
        for ox, oz, rt in itertools.product(PAR.get("l_dx", (-1.0, 0.0)), PAR.get("l_dz", (0.0, 0.75, 1.5)), PAR.get("l_rot", (-12, 0, 12))):
                for n in LB: pb[n].rotation_quaternion = Q0[n]
                M = ML.copy(); piv = M.translation.copy()
                Rr = Matrix.Rotation(math.radians(rt), 4, GR @ Vector((0, 1, 0)))     # pitch the hand about the wrist
                M = Matrix.Translation(piv) @ Rr @ Matrix.Translation(-piv) @ M
                M.translation += GR @ Vector((ox, 0, oz))
                if not solve("l", M).get("ok"):
                    P("STEP left trial", (ox, oz, rt), "out of reach"); continue
                rec = {"off": (ox, oz, rt), "settle": settle("l", PALM("l"), (0, -1, 0), other=other)}
                cost = 0.5 * (ox * ox + oz * oz) + 0.01 * rt * rt
                for fn in FING:
                    r = close_finger("l", fn, other=other); rec[fn] = r; cost += r[0] + 0.01 * sum(abs(x) for x in r[1])
                r = fix_thumb("l", other=other, target=THT); rec["thumb"] = [round(x, 2) if isinstance(x, float) else x for x in r]; cost += r[0]
                rec["cost"] = round(cost, 2); trials.append(rec); P("STEP left trial", rec["off"], rec["cost"])
                rec["pose"] = (hand_M("l"), {n: pb[n].rotation_quaternion.copy() for n in LB})
        best = min(trials, key=lambda r: r["cost"])
        for n in LB: pb[n].rotation_quaternion = best["pose"][1][n]
        solve("l", best["pose"][0])
        for r in trials: r.pop("pose")
        log["left_trials"] = trials; log["left_best"] = best["off"]
    P("STEP left done")
    log["arm_r"] = arm_report(ob, "r"); log["arm_l"] = arm_report(ob, "l")
    log["pen_r"] = pen_report("r")
    log["pen_l"] = pen_report("l", None if RIFLE else kd_of(grp("r", HANDK)))
    log["view"] = view_checks()
    return log

if __name__ == "__main__" and os.environ.get("RUN", "1") == "1":
    import time; t0 = time.time()
    LOG = run(); LOG["secs"] = round(time.time() - t0)
    print("LOG", json.dumps(LOG, default=str))
    NOTE = {"Pistol_M9": "Two-hand thumbs-forward hold of the M9", "Pistol_1911": "Two-hand thumbs-forward hold of the 1911",
            "Rifle_AK": "Shouldered hold of the AKM", "Rifle_M16": "Shouldered hold of the M16A2", "Rifle_FAL": "Shouldered hold of the FAL"}[GUN]
    W = LOG["arm_r"], LOG["arm_l"]
    export_json("%s/%s.json" % (OUT, NAME), os.environ.get("NOTE", NOTE) + ", fitted in Blender to the rebuilt gun from the hand-made pose in art/hands/hands_pose.blend "
        "(tools/anim/hold_remake.py): hands carried onto the new grip, fingers closed onto its surfaces, trigger finger on the trigger face, "
        "arms re-solved with wrists inside a real hand's range (right %.0f deg up / %.0f deg sideways, left %.0f / %.0f). "
        "Component space of the Manny mesh, cm. Bone rotations are deltas from the reference pose (dx/dy/dz = rotated X/Y/Z axes)."
        % (W[0]["ext"], W[0]["ulnar"], W[1]["ext"], W[1]["ulnar"]))
    # the hand-made poses are keyed: drop the keys so the saved file keeps the fitted pose and gun place
    for o in (ob, g):
        if o.animation_data: o.animation_data_clear()
    bpy.ops.wm.save_as_mainfile(filepath="%s/%s.blend" % (OUT, NAME))
