"""Refit a pistol hold pose's hands and fingers against the realistic arms skin (what the game draws).
Env: GUN (1911), HOLD (Pistol_1911), OUTJ (output json), SKIN_FBX, SKIN_TEX. Uses the scene helpers next to this file (see README.md here).
Steps: open fingers, slide the shooting hand up under the frame (6-way search), close middle/ring/pinky
until they touch, put the index pad on the trigger (plus index_off along the frame), thumb high on the
safety side, then the support hand against gun + shooting hand, its fingers wrapped, thumb forward."""
import bpy, sys, os, json, math, itertools
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from mathutils import Vector, Matrix, Quaternion
from mathutils.bvhtree import BVHTree
from mathutils.kdtree import KDTree
import scene as SC
GUN = os.environ.get("GUN", "1911"); HOLD = os.environ.get("HOLD", "Pistol_1911")
PAR = json.loads(os.environ.get("PAR", "{}"))
bpy.ops.wm.read_factory_settings(use_empty=True)
arm = SC.load_skin(); arm.name = "root"
skin = [o for o in bpy.data.objects if o.type == 'MESH'][0]
gun = SC.load_gun(GUN)
d, CS0, G0, eye = SC.hold_pose(arm, HOLD)
SC.apply_pose(arm, CS0); SC.place_gun(gun, G0)
AW = arm.matrix_world.copy()
dg = bpy.context.evaluated_depsgraph_get()

def gun_bvh():
    V = []; F = []
    for o in bpy.data.objects:
        if o.type == 'MESH' and o is not skin and not o.hide_render:
            p = o
            while p.parent: p = p.parent
            if p.name != "Gun": continue
            e = o.evaluated_get(dg); m = e.to_mesh(); off = len(V)
            V += [tuple(e.matrix_world @ v.co) for v in m.vertices]
            F += [tuple(off + i for i in pl.vertices) for pl in m.polygons]
            e.to_mesh_clear()
    return BVHTree.FromPolygons(V, F)
GB = gun_bvh()
def obj_bvh(name):
    o = [x for x in bpy.data.objects if x.name.startswith(name) and x.type == 'MESH'][0]
    e = o.evaluated_get(dg); m = e.to_mesh()
    b = BVHTree.FromPolygons([tuple(e.matrix_world @ v.co) for v in m.vertices], [tuple(p.vertices) for p in m.polygons])
    e.to_mesh_clear(); return b
TB = obj_bvh("Trigger")
GROOT = bpy.data.objects["Gun"]; GINV = np.array(GROOT.matrix_world.inverted())
def gun_local(P):
    return (np.c_[P, np.ones(len(P))] @ GINV.T)[:, :3] * 100.0       # cm, X forward, Z up
def obj_local_verts(name):
    o = [x for x in bpy.data.objects if x.name.startswith(name) and x.type == 'MESH'][0]
    e = o.evaluated_get(dg); m = e.to_mesh(); P = np.array([tuple(e.matrix_world @ v.co) for v in m.vertices]); e.to_mesh_clear()
    return gun_local(P)
_tv = obj_local_verts("Trigger"); _fv = obj_local_verts("Frame")
_band = (_fv[:, 0] > _tv[:, 0].max() + 0.3) & (_fv[:, 0] < _tv[:, 0].max() + 2.5) & (np.abs(_fv[:, 1]) < 0.8)
GUARD_Z = float(_fv[_band, 2].min()) if _band.any() else float(_tv[:, 2].min()) - 1.0
print("GUN trigger x %.1f..%.1f z %.1f..%.1f  guard bottom z %.1f" % (_tv[:, 0].min(), _tv[:, 0].max(), _tv[:, 2].min(), _tv[:, 2].max(), GUARD_Z))

# rigid sample points per bone (skin surface, local to the bone)
names = [g.name for g in skin.vertex_groups]
e = skin.evaluated_get(dg); me = e.to_mesh()
WP = np.array([tuple(e.matrix_world @ v.co) for v in me.vertices])
e.to_mesh_clear()
HAND_BONES = lambda s: ["hand_" + s] + ["%s_metacarpal_%s" % (f, s) for f in ("index", "middle", "ring", "pinky")] + \
    ["%s_0%d_%s" % (f, j, s) for f in ("thumb", "index", "middle", "ring", "pinky") for j in (1, 2, 3)]
ALLB = set(HAND_BONES("l") + HAND_BONES("r"))
dom = {}
for v in skin.data.vertices:
    if not v.groups: continue
    g = max(v.groups, key=lambda g: g.weight)
    bn = names[g.group]
    if bn in ALLB and g.weight > 0.45: dom.setdefault(bn, []).append(v.index)
rng = np.random.default_rng(1)
def W(CS, b): return AW @ CS[b]
LOC = {}; LOCALL = {}
for b, idx in dom.items():
    Mi = np.array(W(CS0, b).inverted())
    pts = np.c_[WP[idx], np.ones(len(idx))] @ Mi.T
    LOCALL[b] = pts
    LOC[b] = pts[rng.choice(len(pts), min(len(pts), 40), replace=False)]
def world_pts(CS, b, full=False):
    M = np.array(W(CS, b)); P = (LOCALL if full else LOC)[b]
    return (P @ M.T)[:, :3]

def sd(bvhs, P, cap=0.05):
    out = np.full(len(P), cap)
    for i, p in enumerate(P):
        p = Vector(p); best = cap
        for bv in bvhs:
            loc, n, _, dd = bv.find_nearest(p, cap)
            if loc is None: continue
            s = dd if (p - loc).dot(n) >= 0 else -dd
            if abs(s) < abs(best): best = s
        out[i] = best
    return out

L0 = SC.locals_of(arm, CS0)
def with_changes(CS, L, changed):
    CS = dict(CS)
    for b in arm.data.bones:            # parents first
        if b.name in changed:
            CS[b.name] = CS[b.parent.name] @ L[b.name]
    return SC.rebuild(arm, CS, L, set(changed))

def report(CS, bvhs, side, label):
    rows = []
    for b in HAND_BONES(side):
        if b not in LOC: continue
        s = sd(bvhs, world_pts(CS, b, True)[::3])
        rows.append("%s %.2f/%d" % (b.replace("_" + side, ""), s.min() * 100, int((s < -0.002).sum())))
    print("REPORT", label, side, " ".join(rows))

def flex_axis_sign(CS, f, s, L=None):
    """+1 if turning a finger joint about its local Z bends it toward the palm (measured, per finger)."""
    L = L if L is not None else SC.locals_of(arm, CS)
    a0 = flex_angles(CS, f, s)[0]
    C2, _ = curl(CS, L, f, s, (10, 0, 0), 1)
    return 1 if flex_angles(C2, f, s)[0] > a0 else -1

_PN = {}
def palm_normal(CS, s):
    """Palm direction, fixed in the hand's frame (taken from the hold pose, where the fingers are curled)."""
    if s not in _PN:
        C = CS0
        h = C["hand_" + s].translation
        F = (C["middle_01_" + s].translation - h).normalized()
        A = C["index_01_" + s].translation - C["pinky_01_" + s].translation
        n = F.cross(A).normalized() * (1 if s == "l" else -1)    # anatomy: right palm = -(F x A), left = F x A
        tip = C["middle_03_" + s].translation - C["middle_01_" + s].translation
        print("PALM", s, "tip.n", round(n.dot(tip.normalized()), 2))
        _PN[s] = C["hand_" + s].to_3x3().inverted() @ n
    return (CS["hand_" + s].to_3x3() @ _PN[s]).normalized()

_AX = {}
def curl(CS, L, f, s, deltas, sign=1):
    """Bend the finger's three joints by deltas (deg, + = toward the palm), each about its own measured flex axis."""
    L = dict(L); ch = []
    for j, dlt in zip((1, 2, 3), deltas):
        b = "%s_0%d_%s" % (f, j, s)
        ax, sg = _AX.get(b, ('Z', 1))
        L[b] = L[b] @ Matrix.Rotation(math.radians(sg * dlt), 4, ax); ch.append(b)
    return with_changes(CS, L, ch), L

def find_axes(CS, L, f, s):
    """Per joint: the local axis (and sign) whose turn bends that joint toward the palm the most."""
    for j in (1, 2, 3):
        b = "%s_0%d_%s" % (f, j, s)
        if b in _AX: continue
        a0 = flex_angles(CS, f, s)[j - 1]; best = None
        for ax in "XYZ":
            L2 = dict(L); L2[b] = L2[b] @ Matrix.Rotation(math.radians(10), 4, ax)
            C2 = with_changes(CS, L2, [b])
            dd = flex_angles(C2, f, s)[j - 1] - a0
            if best is None or abs(dd) > abs(best[1]): best = (ax, dd)
        _AX[b] = (best[0], 1 if best[1] > 0 else -1)
        print("AXIS", b, best[0], round(best[1], 1))

_RL = {b.name: b.matrix_local.copy() for b in arm.data.bones}
_DL = {}
def bone_dir(CS, b, nxt_head_of):
    """World-ish (armature) direction of a finger segment: from its head toward the next joint, carried by the bone."""
    if b not in _DL:
        R = _RL[b]
        _DL[b] = (R.to_3x3().inverted() @ (_RL[nxt_head_of].translation - _RL[b].translation if nxt_head_of != b else
                  _RL[b].translation - _RL[arm.data.bones[b].parent.name].translation)).normalized()
    return (CS[b].to_3x3() @ _DL[b]).normalized()

_FN = {}
def flex_angles(CS, f, s):
    """Joint bends (deg) in the finger's own bending plane; + = toward the palm."""
    seq = ["%s_metacarpal_%s" % (f, s) if f != "thumb" else "hand_" + s] + ["%s_0%d_%s" % (f, j, s) for j in (1, 2, 3)]
    nxt = seq[1:] + [seq[-1]]
    key = (f, s)
    if key not in _FN:
        R = _RL
        rd = [bone_dir(R, b, n) for b, n in zip(seq, nxt)]
        pal = palm_normal(R, s) if s in _PN else None
        n = rd[0].cross(rd[1])
        if n.length < 1e-4 or True:
            # bending plane: palm normal x finger direction
            pn = (R["hand_" + s].to_3x3() @ _PN_rest(s))
            n = rd[1].cross(pn)
        _FN[key] = R[seq[0]].to_3x3().inverted() @ n.normalized()
    nw = (CS[seq[0]].to_3x3() @ _FN[key]).normalized()
    dirs = [bone_dir(CS, b, n) for b, n in zip(seq, nxt)]
    out = []
    for i in range(3):
        a, b = dirs[i], dirs[i + 1]
        ang = math.degrees(a.angle(b))
        out.append(ang if a.cross(b).dot(nw) >= 0 else -ang)
    return out

def _PN_rest(s):
    palm_normal(CS0, s)
    return _PN[s]

def open_fingers(CS, L, s, fingers):
    rest = {b.name: b.matrix_local.copy() for b in arm.data.bones}
    L = dict(L); ch = []
    for f in fingers:
        for j in (1, 2, 3):
            b = "%s_0%d_%s" % (f, j, s); pb = arm.data.bones[b].parent.name
            R = rest[pb].inverted() @ rest[b]
            M = L[b].copy(); M3 = R.to_3x3(); M = M3.to_4x4(); M.translation = L[b].translation
            L[b] = M; ch.append(b)
    return with_changes(CS, L, ch), L

def fit_finger(CS, L, f, s, bvhs, w=(1.0, 1.0, 1.0), rngs=((-20, 71, 7.5), (-15, 96, 7.5), (-10, 81, 7.5)), lim=(90, 105, 80), extra=None):
    CS, L = open_fingers(CS, L, s, (f,))           # start from Manny's relaxed fingers, search real bends
    find_axes(CS, L, f, s); sign = 1
    bones = ["%s_0%d_%s" % (f, j, s) for j in (1, 2, 3)]
    def cost(dl):
        C2, _ = curl(CS, L, f, s, dl, sign)
        c = 0.0
        fa = flex_angles(C2, f, s)
        for a, m, lo in zip(fa, lim, (-15, -5, -10)):
            c += (max(0, a - m) / 3) ** 2 + (max(0, lo - a) / 3) ** 2
        c += 0.02 * (fa[2] - 0.67 * fa[1]) ** 2 / 25
        for b, wb in zip(bones, w):
            sv = sd(bvhs, world_pts(C2, b)) * 100
            c += 30 * np.sum(np.clip(-sv - 0.08, 0, 1.5) ** 2)
            c += wb * max(sv.min(), 0) ** 2 * 4
        if extra:
            xb, xbone, xw = extra
            c += xw * max(float(sd([xb], world_pts(C2, xbone)).min()) * 100, 0) ** 2
        c += 1e-4 * sum(x * x for x in dl)
        return c
    best = (cost((0, 0, 0)), (0, 0, 0))
    grid = [np.arange(*r) for r in rngs]
    for dl in itertools.product(*grid):
        c = cost(dl)
        if c < best[0]: best = (c, dl)
    # refine
    step = 4.0
    for _ in range(3):
        for dl in itertools.product(*[(x - step, x, x + step) for x in best[1]]):
            c = cost(dl)
            if c < best[0]: best = (c, dl)
        step /= 2
    C2, L2 = curl(CS, L, f, s, best[1], sign)
    print("FIT %s_%s deltas %s cost %.2f flex %s" % (f, s, tuple(round(x, 1) for x in best[1]), best[0], [round(a) for a in flex_angles(C2, f, s)]))
    return C2, L2

def move_hand(CS, L, s, bvhs, pts_bones, rng_cm=2.0):
    """Slide the whole hand along its palm normal (and a little along the grip) until the palm just touches."""
    n = palm_normal(CS, s)
    hb = "hand_" + s
    def moved(t):
        L2 = dict(L); M = L2[hb].copy()
        # translate in armature space: convert to parent space
        par = arm.data.bones[hb].parent.name
        Pinv = CS[par].to_3x3().inverted()
        M.translation = M.translation + Pinv @ t
        L2[hb] = M
        return with_changes(CS, L2, [hb]), L2
    def cost(t):
        C2, _ = moved(t)
        sv = np.concatenate([sd(bvhs, world_pts(C2, b)) for b in pts_bones if b in LOC]) * 100
        q = np.percentile(sv, 8)
        return 30 * np.sum(np.clip(-sv - 0.08, 0, 1.5) ** 2) + 4 * max(q, 0) ** 2 + 0.05 * t.length ** 2
    best = (cost(Vector()), Vector())
    for k in np.arange(-0.5, rng_cm + 0.01, 0.1):
        t = n * k
        c = cost(t)
        if c < best[0]: best = (c, t)
    print("MOVE hand_%s by %.2f cm (palm normal), cost %.2f" % (s, best[1].length, best[0]))
    C2, L2 = moved(best[1])
    return C2, L2, best[1]


def move_hand_free(CS, L, s, bvhs, palm_bones, all_bones, tmax=4.0, amax=50.0, wrap_bones=(), thumb_bones=(), height=None):
    """Move and turn the whole hand (fingers opened) so the palm touches, the finger bases lie against what they will
    wrap (wrap_bones), the thumb keeps its contact, and nothing goes in."""
    hb = "hand_" + s
    par = arm.data.bones[hb].parent.name
    h0 = CS[hb]
    Fax = (CS["middle_01_" + s].translation - h0.translation).normalized()
    Lat = (CS["index_01_" + s].translation - CS["pinky_01_" + s].translation).normalized()
    Nrm = palm_normal(CS, s)
    piv = (h0.translation + CS["middle_metacarpal_" + s].translation + CS["middle_01_" + s].translation) / 3
    def moved(x):
        t = Vector(x[:3])
        R = Matrix.Rotation(math.radians(x[3]), 3, Fax) @ Matrix.Rotation(math.radians(x[4]), 3, Lat) @ Matrix.Rotation(math.radians(x[5]), 3, Nrm)
        Mw = (R @ h0.to_3x3()).to_4x4(); Mw.translation = piv + R @ (h0.translation - piv) + t
        L2 = dict(L); L2[hb] = CS[par].inverted() @ Mw
        return with_changes(CS, L2, [hb]), L2
    def cost(x):
        C2, _ = moved(x)
        pv = np.concatenate([sd(bvhs, world_pts(C2, b)) for b in palm_bones if b in LOC]) * 100
        av = np.concatenate([sd(bvhs, world_pts(C2, b)) for b in all_bones if b in LOC]) * 100
        c = 30 * np.sum(np.clip(-av - 0.08, 0, 1.5) ** 2) + 4 * max(np.percentile(pv, 8), 0) ** 2
        if wrap_bones:
            wv = np.concatenate([sd(bvhs, world_pts(C2, b)) for b in wrap_bones if b in LOC]) * 100
            c += 3 * max(np.percentile(wv, 15) - 0.3, 0) ** 2
        for b in thumb_bones:
            c += 2 * max(float(sd(bvhs, world_pts(C2, b)).min()) * 100, 0) ** 2
        if height:
            hb_, hz, hw = height        # the top of this bone's skin should sit at gun-local height hz
            c += hw * (float(gun_local(world_pts(C2, hb_, True))[:, 2].max()) - hz) ** 2
        return c + 0.05 * sum(v * v for v in x[:3]) + 0.001 * (x[3] ** 2 + x[4] ** 2 + x[5] ** 2)
    x = [0.0] * 6; best = cost(x)
    # coarse look over the in-palm swing first (fingers from forward to down)
    for sw in range(-int(amax), int(amax) + 1, 6):
        for tz in (-1.5, 0, 1.5):
            for tx in (-1.5, 0, 1.5):
                y = [tx, 0, tz, 0, 0, sw]; c = cost(y)
                if c < best: best, x = c, y
    for step in (1.0, 0.5, 0.25, 0.1):
        imp = True
        while imp:
            imp = False
            for i in range(6):
                for sg in (1, -1):
                    y = list(x); y[i] += sg * (step if i < 3 else step * 6)
                    if i < 3 and abs(y[i]) > tmax: continue
                    if i >= 3 and abs(y[i]) > amax: continue
                    c = cost(y)
                    if c < best - 1e-4: best, x, imp = c, y, True
    print("MOVEFREE hand_%s t=(%.2f %.2f %.2f) cm roll %.1f pitch %.1f swing %.1f cost %.2f" % (s, *x, best))
    C2, L2 = moved(x)
    return C2, L2, Vector(x[:3])


def grasp(CS, L, f, s, bvhs, ratios=(0.8, 1.0, 0.7), lim=(90, 105, 80), step=2.0, touch=0.06, label=""):
    """Close a relaxed finger like a real hand: all joints together; a joint stops once its segment (or one past it)
    touches something. Returns the new pose."""
    CS, L = open_fingers(CS, L, s, (f,))
    find_axes(CS, L, f, s)
    dl = [0.0, 0.0, 0.0]; active = [True, True, True]
    bones = ["%s_0%d_%s" % (f, j, s) for j in (1, 2, 3)]
    for _ in range(200):
        if not any(active): break
        trial = [d + (step * r if a else 0) for d, r, a in zip(dl, ratios, active)]
        C2, _ = curl(CS, L, f, s, trial, 1)
        fa = flex_angles(C2, f, s)
        hit = [float(sd(bvhs, world_pts(C2, b)).min()) * 100 < touch for b in bones]
        over = [a > m for a, m in zip(fa, lim)]
        # a segment that touches freezes its own joint and every joint before it
        frozen = False
        for k in range(3):
            if hit[k] or over[k]:
                for j in range(k + 1 if hit[k] else k + 1):
                    if over[k] and j != k and not hit[k]: continue
                    active[j] = False
                frozen = True
        if frozen:
            continue          # retry with the remaining joints from the last good pose
        dl = trial
    C2, L2 = curl(CS, L, f, s, dl, 1)
    fa = flex_angles(C2, f, s)
    gaps = [round(float(sd(bvhs, world_pts(C2, b)).min()) * 100, 2) for b in bones]
    print("GRASP %s_%s %s flex %s gaps %s" % (f, s, label, [round(a) for a in fa], gaps))
    return C2, L2

def index_search(CS, L, s, mode):
    """Trigger finger. mode 'trigger': pad of the last segment on the trigger; 'frame': lying straight along the frame.
    Params: spread at the base (local X), bends of the three joints (DIP coupled to PIP)."""
    CS, L = open_fingers(CS, L, s, ("index",))
    b1, b2, b3 = ("index_0%d_%s" % (j, s) for j in (1, 2, 3))
    def pose(x):
        L2 = dict(L)
        L2[b1] = L2[b1] @ Matrix.Rotation(math.radians(x[0]), 4, 'X') @ Matrix.Rotation(math.radians(x[1]), 4, 'Z')
        L2[b2] = L2[b2] @ Matrix.Rotation(math.radians(x[2]), 4, 'Z')
        L2[b3] = L2[b3] @ Matrix.Rotation(math.radians(0.6 * x[2] + x[3]), 4, 'Z')
        return with_changes(CS, L2, [b1, b2, b3]), L2
    def cost(x):
        C2, _ = pose(x)
        c = 0.0
        for b in (b1, b2, b3):
            v = sd([GB], world_pts(C2, b)) * 100
            c += 30 * np.sum(np.clip(-v - 0.08, 0, 1.5) ** 2)
        fa = flex_angles(C2, "index", s)
        for a, m, lo in zip(fa, (80, 100, 80), (-10, -5, -10)):
            c += (max(0, a - m) / 3) ** 2 + (max(0, lo - a) / 3) ** 2
        if mode == "trigger":
            t = np.abs(sd([TB], world_pts(C2, b3))) * 100
            c += 10 * max(float(t.min()) - 0.05, 0) ** 2
        else:
            v2 = sd([GB], world_pts(C2, b2)) * 100; v3 = sd([GB], world_pts(C2, b3)) * 100
            c += 2 * (max(float(v2.min()) - 0.1, 0) ** 2 + max(float(v3.min()) - 0.1, 0) ** 2) + 0.01 * (fa[1] ** 2 + fa[2] ** 2) / 25
        return c + 0.0005 * (x[0] ** 2 + x[3] ** 2)
    rng_ = {"trigger": (range(-30, 31, 6), range(-10, 71, 8), range(0, 91, 8), (0,)),
            "frame": (range(-30, 31, 5), range(-25, 31, 5), range(-10, 31, 5), (0,))}[mode]
    best = None
    for x in itertools.product(*rng_):
        c = cost(x)
        if best is None or c < best[0]: best = (c, list(x))
    x = best[1]; bc = best[0]
    for step in (3.0, 1.5, 0.75):
        imp = True
        while imp:
            imp = False
            for i in range(4):
                for sg in (1, -1):
                    y = list(x); y[i] += sg * step; c = cost(y)
                    if c < bc - 1e-5: bc, x, imp = c, y, True
    C2, L2 = pose(x)
    gaps = [round(float(sd([GB], world_pts(C2, b)).min()) * 100, 2) for b in (b1, b2, b3)]
    tg = round(float(np.abs(sd([TB], world_pts(C2, b3))).min()) * 100, 2)
    print("INDEX %s spread %.1f bends %s cost %.2f gaps %s trigger %.2f" % (mode, x[0], [round(a) for a in flex_angles(C2, "index", s)], bc, gaps, tg))
    return C2, L2

SLIDE_Z = float(obj_local_verts("Slide")[:, 2].min())
SB = obj_bvh("ThumbSafety")
print("GUN slide bottom z %.1f" % SLIDE_Z)
def thumb_search(CS, L, s, bvhs, zmax, target=None, zmin=None, span=15):
    """Thumb along the side of the gun: pad touching (target if given), below zmax, nothing going in."""
    b1, b2, b3 = ("thumb_0%d_%s" % (j, s) for j in (1, 2, 3))
    def pose(x):
        L2 = dict(L)
        L2[b1] = L2[b1] @ Matrix.Rotation(math.radians(x[0]), 4, 'X') @ Matrix.Rotation(math.radians(x[1]), 4, 'Z')
        L2[b2] = L2[b2] @ Matrix.Rotation(math.radians(x[2]), 4, 'Z')
        L2[b3] = L2[b3] @ Matrix.Rotation(math.radians(x[3]), 4, 'Z')
        return with_changes(CS, L2, [b1, b2, b3]), L2
    def cost(x):
        C2, _ = pose(x)
        c = 0.0
        for b in (b1, b2, b3):
            v = sd(bvhs, world_pts(C2, b)) * 100
            c += 30 * np.sum(np.clip(-v - 0.08, 0, 1.5) ** 2)
        g3 = sd(bvhs, world_pts(C2, b3)) * 100; g2 = sd(bvhs, world_pts(C2, b2)) * 100
        c += 3 * max(float(g3.min()) - 0.05, 0) ** 2 + 1 * max(float(g2.min()) - 0.1, 0) ** 2
        if target is not None:
            t = np.abs(sd([target], world_pts(C2, b3))) * 100
            c += 4 * max(float(t.min()) - 0.1, 0) ** 2
        z3 = gun_local(world_pts(C2, b3, True))[:, 2]
        c += 4 * max(float(z3.max()) - zmax, 0) ** 2
        if zmin is not None: c += 4 * max(zmin - float(z3.min()), 0) ** 2
        # stay a believable thumb: small joint bends
        c += 0.002 * (x[0] ** 2 + x[1] ** 2 + x[2] ** 2 + x[3] ** 2)
        return c
    x = [0.0] * 4; bc = cost(x)
    st = 5 if span <= 15 else 10
    for g in itertools.product(*[range(-span, span + 1, st)] * 4):
        c = cost(g)
        if c < bc: bc, x = c, list(g)
    for step in (5.0, 2.5, 1.0):
        imp = True
        while imp:
            imp = False
            for i in range(4):
                for sg in (1, -1):
                    y = list(x); y[i] += sg * step
                    if abs(y[i]) > span + 5: continue
                    c = cost(y)
                    if c < bc - 1e-5: bc, x, imp = c, y, True
    C2, L2 = pose(x)
    z3 = gun_local(world_pts(C2, b3, True))[:, 2]
    print("THUMB %s rot %s cost %.2f gaps %s top z %.1f" % (s, [round(v, 1) for v in x], bc,
          [round(float(sd(bvhs, world_pts(C2, b)).min()) * 100, 2) for b in (b1, b2, b3)], float(z3.max())))
    return C2, L2

def skin_bvh(CS, s):
    """BVH of one hand's skin surface in the given pose (rigid per-bone approximation)."""
    V = []; F = []
    # use evaluated mesh: apply pose
    SC.apply_pose(arm, CS)
    dgl = bpy.context.evaluated_depsgraph_get()
    e = skin.evaluated_get(dgl); m = e.to_mesh()
    keep = set(i for b in HAND_BONES(s) for i in dom.get(b, []))
    # also forearm near the wrist is irrelevant; keep only hand verts
    remap = {}
    for i in keep:
        remap[i] = len(V); V.append(tuple(e.matrix_world @ m.vertices[i].co))
    for pl in m.polygons:
        if all(i in remap for i in pl.vertices):
            F.append(tuple(remap[i] for i in pl.vertices))
    e.to_mesh_clear()
    return BVHTree.FromPolygons(V, F)

CS = dict(CS0); L = dict(L0)
report(CS, [GB], "r", "before")
report(CS, [GB], "l", "before")
# 1. shooting hand: fingers relaxed, palm onto the grip, as high as the grip allows (middle finger just under the guard)
RF = ("index", "middle", "ring", "pinky")
CS, L = open_fingers(CS, L, "r", RF)
palmR = ["hand_r", "index_metacarpal_r", "middle_metacarpal_r", "ring_metacarpal_r", "pinky_metacarpal_r"]
CS, L, tR = move_hand_free(CS, L, "r", [GB], palmR, palmR + ["thumb_0%d_r" % j for j in (1, 2, 3)] + ["%s_01_r" % f for f in RF],
                           tmax=4.0, amax=15.0, height=("middle_01_r", GUARD_Z - 0.3, 3.0))
# 2. its fingers close round the grip; the trigger finger closes onto the trigger
for f in ("middle", "ring", "pinky"):
    CS, L = grasp(CS, L, f, "r", [GB])
CS_off, _ = index_search(CS, L, "r", "frame")
CS, L = index_search(CS, L, "r", "trigger")
CS, L = thumb_search(CS, L, "r", [GB], zmax=SLIDE_Z + 1.0, target=SB)

report(CS, [GB], "r", "after")
RB = skin_bvh(CS, "r")
# 3. support hand: open its fingers, set the palm on the grip panel / shooting hand, then close the fingers
LF = ("index", "middle", "ring", "pinky")
palmL = ["hand_l", "index_metacarpal_l", "middle_metacarpal_l", "ring_metacarpal_l", "pinky_metacarpal_l"]
CS, L = open_fingers(CS, L, "l", LF)
allL = palmL + ["thumb_0%d_l" % j for j in (1, 2, 3)] + ["%s_01_l" % f for f in LF]
CS, L, tL = move_hand_free(CS, L, "l", [GB, RB], palmL, allL, amax=15.0, thumb_bones=["thumb_03_l"],
                           wrap_bones=["%s_01_l" % f for f in LF])
for f in LF:
    CS, L = grasp(CS, L, f, "l", [GB, RB])
CS, L = thumb_search(CS, L, "l", [GB, RB], zmax=SLIDE_Z - 0.3, span=40)
report(CS, [GB], "l", "after(gun)")
report(CS, [RB], "l", "after(right hand)")

# ---- write the JSON
S = SC.S
rest = {b.name: b.matrix_local.copy() for b in arm.data.bones}
def enc(M, b):
    Qb = M.to_3x3() @ rest[b].to_3x3().inverted()
    Qu = S @ Qb @ S
    t = M.translation
    return {"loc": [round(t.x, 3), round(-t.y, 3), round(t.z, 3)],
            "dx": [round(Qu[i][0], 6) for i in range(3)], "dy": [round(Qu[i][1], 6) for i in range(3)], "dz": [round(Qu[i][2], 6) for i in range(3)]}
# sanity: re-encode CS0 and compare with the file
jb = d["bones"]["hand_r"]; eb = enc(CS0["hand_r"], "hand_r")
print("ENC check", jb["loc"], eb["loc"], jb["dx"], eb["dx"])
out = json.loads(json.dumps(d))
for b in out["bones"]:
    out["bones"][b] = enc(CS[b], b)
# the alternative trigger-finger pose (index along the frame) moves with the hand
if "index_off" in out:
    for b in d["index_off"]:
        out["index_off"][b] = enc(CS_off[b], b)
out["grip_refit"] = {"date": "2026-12-09", "note": "hands and fingers refitted against the realistic arms skin (tools/hands/sim/grip_fit.py)",
                     "move_r_cm": round(tR.length, 2), "move_l_cm": round(tL.length, 2)}
json.dump(out, open(os.environ.get("OUTJ", "/tmp/work/grip/%s.json" % HOLD), "w"), indent=1)
print("WROTE")
