"""Plays every gun action of one gun the way the game does (hold pose + timeline), frame by frame, and measures:
eye clearance of arms and hands, wrist bend and forearm twist, palm inside the gun. Writes out/anim_<GUN>.json.
Run: GUN=Pistol_M9 [ACTS=RackSlide,MagIn] [FPS=20] [SHOTS=Action@t,...] python3 anim_check.py"""
import bpy, json, math, os, numpy as np
from mathutils import Vector, Matrix, Quaternion
from mathutils.bvhtree import BVHTree

GUN = os.environ["GUN"]; RIFLE = GUN.startswith("Rifle"); FPS = float(os.environ.get("FPS", "20"))
REPO = "/home/claude/Holdover"
TL = json.load(open("%s/%s.json" % (os.environ.get("TL_DIR") or REPO + "/Holdover/Data/GunAnims", GUN)))
HJ = json.load(open("%s/Holdover/Data/HoldPoses/%s.json" % (REPO, GUN)))
SOCK = {k: Vector(v) for k, v in json.load(open("/tmp/bt/gm/%s.json" % GUN))["bones"].items()}
npz = np.load("/tmp/bt/gm/%s.npz" % GUN); VN, FN, ON = npz["v"], npz["f"], npz["obj"]

bpy.ops.wm.open_mainfile(filepath="/tmp/bt/hp/out/%s.blend" % GUN)
sc = bpy.context.window.scene
ob = sc.objects["MannyAK" if RIFLE else "Manny"]; mm = sc.objects["MannyAKMesh" if RIFLE else "MannyMesh"]
g = sc.objects["GunAK" if RIFLE else "GunRig"]
for o in (ob, g):
    if o.animation_data: o.animation_data_clear()
D = bpy.app.driver_namespace; exec(bpy.data.texts["natural_arm.py"].as_string(), D)
pb = ob.pose.bones; B = ob.data.bones; upd = lambda: bpy.context.view_layer.update()
for b in pb: b.rotation_mode = 'QUATERNION'
upd()

G1 = ob.matrix_world.inverted() @ g.matrix_world            # gun local (m) -> armature (cm), includes the 100x
GS = G1.to_scale()[0]
E = Vector((HJ["eye"][0], -HJ["eye"][1], HJ["eye"][2]))
C3 = Matrix(((0, 1, 0), (-1, 0, 0), (0, 0, 1)))              # camera (X fwd, Y left, Z up) -> armature
Mirror = None

# ---------------- hold pose ----------------
REST = {n: pb[n].matrix.copy() for n in pb.keys()}
HOLD_Q = {n: pb[n].rotation_quaternion.copy() for n in pb.keys()}
HRg = G1.inverted() @ pb["hand_r"].matrix; HLg = G1.inverted() @ pb["hand_l"].matrix
ARM = {}
for s in "rl":
    S0 = pb["upperarm_" + s].head.copy(); E0 = pb["lowerarm_" + s].head.copy(); W0 = pb["hand_" + s].head.copy()
    R0 = pb["hand_" + s].matrix.to_3x3().normalized()
    L1 = (B["lowerarm_" + s].head_local - B["upperarm_" + s].head_local).length
    L2 = (B["hand_" + s].head_local - B["lowerarm_" + s].head_local).length
    rh = B["hand_" + s].matrix_local.to_3x3().normalized()
    f = (B["middle_01_" + s].head_local - B["hand_" + s].head_local).normalized()
    ac = B["index_01_" + s].head_local - B["pinky_01_" + s].head_local
    pn = f.cross(ac).normalized()
    if pn.z > 0: pn = -pn
    ARM[s] = dict(S=S0, L1=L1, L2=L2, fore=R0.inverted() @ (E0 - W0).normalized(), posed=(W0 - S0).length + 0.5,
                  lf=rh.inverted() @ f, lp=rh.inverted() @ pn)

# ---------------- timeline sampling ----------------
def ease(a, e):
    a = min(max(a, 0.0), 1.0)
    if e == "in": return a * a
    if e == "out": return 1 - (1 - a) * (1 - a)
    return a * a * (3 - 2 * a) if e == "smooth" else (0.0 if e == "step" else a)
def aa_quat(v):
    ax = Vector(v["axis"]); return Quaternion(ax.normalized(), math.radians(v["deg"])) if ax.length > 0 else Quaternion()
def sample(keys, t, kind):
    if not keys: return None
    def val(k):
        return Vector(k["v"]) if kind == "vec" else aa_quat(k["v"])
    if t <= keys[0]["t"]: return val(keys[0])
    for i in range(len(keys) - 1):
        if t < keys[i + 1]["t"]:
            a = ease((t - keys[i]["t"]) / max(keys[i + 1]["t"] - keys[i]["t"], 1e-6), keys[i].get("ease", "linear"))
            v0, v1 = val(keys[i]), val(keys[i + 1])
            return v0.lerp(v1, a) if kind == "vec" else v0.slerp(v1, a)
    return val(keys[-1])

def gun_tm(act, t):
    """gun local (m) -> armature (cm) at time t"""
    gk = act.get("gun")
    if not gk: return G1.copy()
    loc = sample(gk.get("loc", []), t, "vec") or Vector()
    rot = sample(gk.get("rot", []), t, "rot") or Quaternion()
    piv = SOCK.get(gk.get("pivot") or "", Vector())
    P = G1 @ piv
    Rc = (C3 @ rot.to_matrix() @ C3.transposed())
    M = Matrix.Translation(P + C3 @ (loc / 10.0)) @ Rc.to_4x4() @ Matrix.Translation(-P)
    return M @ G1

def frame_from(F, N):
    F = F.normalized(); N = (N - F * N.dot(F)).normalized(); return Matrix((F, N, F.cross(N))).transposed()
def key_target(k, Gt):
    """palm centre (cm) and hand-frame axes (fingers, palm normal) in armature space"""
    sp = k.get("space", "gun"); p = Vector(k["pos"]); F = Vector(k["fingersDir"]); N = Vector(k["palmNormal"])
    if sp == "gun":
        R = Gt.to_3x3().normalized(); return Gt @ (p / 1000.0), R @ F, R @ N
    if sp == "camera":
        return E + C3 @ (p / 10.0), C3 @ F, C3 @ N
    return C3 @ (p / 10.0), C3 @ F, C3 @ N           # body: feet origin = armature origin
def hand_from_target(s, pos, F, N):
    a = ARM[s]; Rt = frame_from(F, N); Rl = frame_from(a["lf"], a["lp"])
    R = Rt @ Rl.transposed()
    W = pos - F.normalized() * 4.5 - (N - F.normalized() * N.dot(F.normalized())).normalized() * 1.5
    return W, R.to_quaternion()
def sample_left(act, t, Gt):
    keys = act.get("handL") or []
    HLt = Gt @ HLg; holdW = HLt.translation.copy(); holdQ = HLt.to_3x3().normalized().to_quaternion()
    if not keys: return holdW, holdQ, 0.0
    def tgt(k):
        if k.get("hold"): return holdW, holdQ, 0.0
        W, Q = hand_from_target("l", *key_target(k, Gt)); return W, Q, 1.0
    if t <= keys[0]["t"]:
        if keys[0]["t"] <= 1e-6: k0 = tgt(keys[0]); return k0
        a = ease(t / keys[0]["t"], "smooth"); k1 = tgt(keys[0])
        return holdW.lerp(k1[0], a), holdQ.slerp(k1[1], a), k1[2] * a
    for i in range(len(keys) - 1):
        if t < keys[i + 1]["t"]:
            a = ease((t - keys[i]["t"]) / max(keys[i + 1]["t"] - keys[i]["t"], 1e-6), keys[i].get("ease", "linear"))
            k0, k1 = tgt(keys[i]), tgt(keys[i + 1])
            return k0[0].lerp(k1[0], a), k0[1].slerp(k1[1], a), k0[2] + (k1[2] - k0[2]) * a
    return tgt(keys[-1])

# ---------------- arms (as SolveArmTo with the elbow from the hand) ----------------
_frame, _limb_local = D["_frame"], D["_limb_local"]
def set_arm(s, A, Eb, W, Rh):
    a_u, a_l, h_u = _limb_local(ob, s)
    du = (Eb - A).normalized(); df = (W - Eb).normalized()
    hinge = -(du.cross(df)); hinge = hinge.normalized() if hinge.length > 1e-6 else du.cross(Vector((0, 0, -1))).normalized()
    def setm(name, R, loc):
        M = R.to_4x4(); M.translation = loc; pb[name].matrix = M; upd()
    for tb in ("lowerarm_twist_02_" + s, "lowerarm_twist_01_" + s):
        pb[tb].rotation_quaternion = Quaternion()
    setm("upperarm_" + s, _frame(du, hinge) @ _frame(a_u, h_u).transposed(), A)
    setm("lowerarm_" + s, _frame(df, hinge) @ _frame(a_l, Vector((0, 0, 1))).transposed(), Eb)
    setm("hand_" + s, Rh, W)
    tw = math.radians(D["hand_twist"](ob, s))
    for tb, fr in (("lowerarm_twist_02_" + s, 1 / 3), ("lowerarm_twist_01_" + s, 2 / 3)):
        Rt = B["lowerarm_" + s].matrix_local.to_3x3().normalized().inverted() @ B[tb].matrix_local.to_3x3().normalized()
        pb[tb].rotation_quaternion = Quaternion((Rt.inverted() @ a_l).normalized(), fr * tw)
    upd()
def solve_arm(s, W, Q, off):
    a = ARM[s]; A = a["S"] + off; L1, L2 = a["L1"], a["L2"]; Rh = Q.to_matrix()
    U = W - A; R = U.length; U = U / max(R, 1e-6); Dd = min(max(R, abs(L1 - L2) + 0.1), L1 + L2 - 0.01)
    want = W + Rh @ a["fore"] * L2; Hn = want - A
    Nv = Hn - U * Hn.dot(U); Nv = Nv.normalized() if Nv.length > 1e-6 else Vector((0, 0, -1))
    ca = min(max((L1 * L1 + Dd * Dd - L2 * L2) / (2 * L1 * Dd), -1), 1); sa = math.sqrt(max(0, 1 - ca * ca))
    Hp = A + U * Dd
    if SOLVER == "circle":
        Nv = circle_pick(s, A, U, Nv, ca, sa, L1, Hp, Rh)
    Eb = A + U * (L1 * ca) + Nv * (L1 * sa)
    # pose in the unshifted armature (the whole body is shifted by off afterwards)
    set_arm(s, A - off, Eb - off, Hp - off, Rh)
    return Hp, (Hp - W).length
SOLVER = os.environ.get("SOLVER", "game")
LIM = dict(ext=35.0, flex=35.0, uln=25.0, rad=15.0)
def wrist_cost(s, Rh, f):
    ext, dev = D["wrist_from"](ob, s, Rh, f)
    return (max(0, ext - LIM["ext"]) ** 2 + max(0, -ext - LIM["flex"]) ** 2 + max(0, dev - LIM["uln"]) ** 2 + max(0, -dev - LIM["rad"]) ** 2), ext, dev
EYE_CLEAR = float(os.environ.get("EYE_CLEAR", "9"))      # skin of upper arm / forearm to the eye (cm), as the game
def seg_dist(P, A, B):
    AB = B - A; t = max(0.0, min(1.0, (P - A).dot(AB) / max(AB.dot(AB), 1e-9))); return (A + AB * t - P).length
def circle_pick(s, A, U, N0, ca, sa, L1, Hp, Rh):
    """elbow on its circle: closest to the pose's elbow direction that keeps the wrist inside a real hand's range,
    and never above the shoulder line toward the face"""
    side = U.cross(N0).normalized(); best = None
    for k in range(-12, 13):
        ang = math.radians(k * 7.5); Nv = (N0 * math.cos(ang) + side * math.sin(ang)).normalized()
        Eb = A + U * (L1 * ca) + Nv * (L1 * sa); f = (Hp - Eb).normalized()
        ext, dev = D["wrist_from"](ob, s, Rh, f)             # same as the game: symmetric limits
        wc = max(0, abs(ext) - 35) ** 2 + max(0, abs(dev) - 22) ** 2
        c = wc + 40 * max(0.0, Nv.z) + 0.002 * (k * 7.5) ** 2
        if EYE_CLEAR > 0:                                     # keep the upper arm and forearm out of the eye
            dmin = min(seg_dist(E, A, Eb) - 5.5, seg_dist(E, Eb, Hp) - 4.0)
            c += 20 * max(0.0, EYE_CLEAR - dmin) ** 2
        if best is None or c < best[0]: best = (c, Nv)
    return best[1]
def slide_off(off, s, W):
    a = ARM[s]; L = a["L1"] + a["L2"]; lim = min(max(L * 0.97, a["posed"]), L - 0.05)
    d = W - (a["S"] + off)
    return off + d.normalized() * (d.length - lim) if d.length > lim else off

# ---------------- measuring ----------------
names = {vg.index: vg.name for vg in mm.vertex_groups}; VS = {}
for v in mm.data.vertices:
    if v.groups:
        bst = max(v.groups, key=lambda x: x.weight); VS.setdefault(names[bst.group], []).append(v.index)
VS = {k: np.array(v) for k, v in VS.items()}
ARMV = np.concatenate([VS[n] for n in VS if n.endswith(("_l", "_r")) and n.startswith(("lowerarm", "hand", "index", "middle", "ring", "pinky", "thumb"))])
FORE = {s: np.concatenate([VS[n] for n in VS if n.endswith("_" + s) and n.startswith("lowerarm")]) for s in "lr"}
PALM = {s: np.concatenate([VS[n] for n in VS if n.endswith("_" + s) and (n == "hand_" + s or "metacarpal" in n)])[::3] for s in "lr"}
def mesh_co():
    dg = bpy.context.evaluated_depsgraph_get(); e = mm.evaluated_get(dg); m = e.to_mesh()
    co = np.empty(len(m.vertices) * 3); m.vertices.foreach_get("co", co); e.to_mesh_clear(); return co.reshape(-1, 3)

def orient(v, f, o):
    f = f.copy()
    for name in np.unique(o):
        m = o == name; t = v[f[m]]
        if np.einsum("ij,ij->i", t[:, 0], np.cross(t[:, 1], t[:, 2])).sum() < 0: f[m] = f[m][:, ::-1]
    return f
FNo = orient(VN, FN, ON)
BVHS = {}
def bvh_for(skip):
    key = tuple(sorted(skip))
    if key not in BVHS:
        keep = ~np.isin(ON, list(skip)) if skip else np.ones(len(FNo), bool)
        BVHS[key] = BVHTree.FromPolygons([Vector(p) for p in VN], [tuple(t) for t in FNo[keep]])
    return BVHS[key]
RAYS = [Vector((0.267, 0.535, 0.802)), Vector((-0.577, -0.577, 0.577)), Vector((0.408, -0.408, -0.816))]
def depth_inside(bvh, pts):
    """deepest point inside the gun (cm, >0 = inside), points in gun local metres"""
    worst = 0.0
    for q in pts:
        q = Vector(q); loc, nor, _, d = bvh.find_nearest(q, 0.05)
        if loc is None or d * 100 < 0.3: continue
        ins = sum(1 for r in RAYS if (h := bvh.ray_cast(q, r, 0.6))[0] is not None and h[1].dot(r) > 0)
        if ins >= 2: worst = max(worst, d * 100)
    return worst

def moving_parts(act):
    parts = set(act.get("bones", {}).keys())
    if any(a.get("bone") for a in act.get("attach", [])): parts |= {"Magazine", "MagFollower", "MagRounds", "Rounds"}
    return {p for p in np.unique(ON) if any(str(p).startswith(m) for m in parts)}

# ---------------- fingers (as UHoldoverBodyRig::CurlFingers, left hand blended from the hold by "away") ----------------
POSES = {"Relaxed": ([(10, 10, 5), (15, 15, 10), (18, 18, 10), (20, 20, 12), (22, 22, 12)], 0x1F),
         "Grip": ([(20, 30, 20), (10, 5, 5), (75, 85, 50), (78, 85, 50), (80, 85, 50)], 0x1F),
         "IndexTrigger": ([(0, 0, 0), (35, 50, 25), (0, 0, 0), (0, 0, 0), (0, 0, 0)], 0x02),
         "SupportWrap": ([(15, 20, 10), (60, 70, 40), (65, 75, 45), (68, 75, 45), (70, 75, 45)], 0x1F),
         "PinchRack": ([(10, 25, 20), (45, 60, 40), (70, 80, 50), (72, 80, 50), (75, 80, 50)], 0x1F),
         "OverhandRack": ([(25, 30, 20), (50, 55, 30), (55, 60, 35), (58, 60, 35), (60, 60, 35)], 0x1F),
         "OverhandRake": ([(-60, 0, 0), (45, 40, 20), (45, 40, 20), (30, 40, 20), (25, 40, 20)], 0x1F),
         "PalmMag": ([(30, 30, 15), (20, 25, 15), (55, 60, 35), (58, 60, 35), (60, 60, 35)], 0x1F),
         "PalmMagIndex": ([(30, 30, 15), (0, 0, 0), (55, 60, 35), (58, 60, 35), (60, 60, 35)], 0x1F),
         "ThumbPress": ([(0, 0, 0)] * 5, 0x01),
         "Open": ([(0, 0, 0), (-10, -20, -10), (-10, -20, -10), (-10, -20, -10), (-10, -20, -10)], 0x1F)}
_extra = os.environ.get("POSES_JSON")
if _extra: POSES.update({k: (v[0], v[1]) for k, v in json.load(open(_extra)).items()})
FNAMES = ["thumb", "index", "middle", "ring", "pinky"]
def finger_weights(keys, t):
    out = {}
    for pose in {k["pose"] for k in keys}:
        ks = [k for k in keys if k["pose"] == pose]
        if t <= ks[0]["t"]: out[pose] = ks[0]["weight"]; continue
        v = ks[-1]["weight"]
        for i in range(len(ks) - 1):
            if t < ks[i + 1]["t"]:
                a = ease((t - ks[i]["t"]) / max(ks[i + 1]["t"] - ks[i]["t"], 1e-6), ks[i].get("ease", "linear"))
                v = ks[i]["weight"] + (ks[i + 1]["weight"] - ks[i]["weight"]) * a; break
        out[pose] = v
    return out
def curls(w):
    c = [0.0] * 15; tot = 0.0
    for p, x in w.items():
        if p in POSES and POSES[p][1] == 0x1F and x > 0:
            tot += x
            for f in range(5):
                for j in range(3): c[f * 3 + j] += POSES[p][0][f][j] * x
    if tot < 1:
        for f in range(5):
            for j in range(3): c[f * 3 + j] += POSES["Relaxed"][0][f][j] * (1 - tot)
        tot = 1
    c = [x / tot for x in c]
    for p, x in w.items():
        if p in POSES and POSES[p][1] != 0x1F and x > 0:
            a = min(x, 1.0)
            for f in range(5):
                if POSES[p][1] & (1 << f):
                    for j in range(3): c[f * 3 + j] += (POSES[p][0][f][j] - c[f * 3 + j]) * a
    return c
def set_left_fingers(act, t, away):
    keys = act.get("fingersL") or []
    c = curls(finger_weights(keys, t)) if keys else None
    for f in range(5):
        for j in range(3):
            n = "%s_%02d_l" % (FNAMES[f], j + 1)
            if n not in pb: continue
            q = HOLD_Q[n]
            if c is not None and away > 0:
                q = q.slerp(Quaternion((0, 0, 1), math.radians(c[f * 3 + j])), min(away, 1.0))
            pb[n].rotation_quaternion = q
LIFT = float(os.environ.get("LIFT", "3.0")); LOPEN = float(os.environ.get("LOPEN", "0.6"))
def lift_off(W, Q, away):
    """as the game: while the support hand leaves or comes back to its place on the gun, it lifts off along its palm
    and opens its fingers (both peak half-way)"""
    k = math.sin(math.pi * min(max(away, 0.0), 1.0))
    if k <= 0: return
    W -= (Q.to_matrix() @ ARM["l"]["lp"]).normalized() * LIFT * k
    o = LOPEN * k
    for f in range(5):
        for j in range(3):
            n = "%s_%02d_l" % (FNAMES[f], j + 1)
            if n in pb: pb[n].rotation_quaternion = pb[n].rotation_quaternion.slerp(Quaternion(), o * (0.5 if f == 0 else 1.0))
FING = {s: np.concatenate([VS[n] for n in VS if n.endswith("_" + s) and n.startswith(("index", "middle", "ring", "pinky", "thumb"))])[::2] for s in "lr"}

def run_action(name, act, shots=()):
    skip = moving_parts(act) | set(x for x in os.environ.get("SKIP", "").split(",") if x); bvh = bvh_for(skip)
    dur = act["duration"]; n = max(2, int(dur * FPS) + 1); res = []
    for i in range(n + 1):
        t = dur * i / n
        Gt = gun_tm(act, t); Gi = Gt.inverted()
        HR = Gt @ HRg; WR = HR.translation.copy(); QR = HR.to_3x3().normalized().to_quaternion()
        WL, QL, away = sample_left(act, t, Gt)
        set_left_fingers(act, t, away)
        lift_off(WL, QL, away)
        off = Vector()
        off = slide_off(off, "r", WR); off = slide_off(off, "l", WL); off = slide_off(off, "r", WR)
        _, missR = solve_arm("r", WR, QR, off); _, missL = solve_arm("l", WL, QL, off)
        co = mesh_co() + np.array(off[:])
        e = np.array(E[:])
        d_eye = float(np.linalg.norm(co[ARMV] - e, axis=1).min())
        d_fore = float(min(np.linalg.norm(co[FORE[s]] - e, axis=1).min() for s in "lr"))
        # how much of the view the arms cover: share of arm points inside the 90 deg view cone, nearer than 25 cm
        rep = {s: D["arm_report"](ob, s) for s in "lr"}
        pen = {}
        for s in "lr":
            P = co[PALM[s]]; Pl = [Gi @ Vector(p) for p in P]
            pen[s] = round(depth_inside(bvh, Pl), 2)
            Fl = [Gi @ Vector(p) for p in co[FING[s]]]
            pen["f" + s] = round(depth_inside(bvh, Fl), 2)
        r = dict(t=round(t, 3), eye=round(d_eye, 1), fore=round(d_fore, 1), away=round(away, 2), off=round(off.length, 1),
                 missL=round(missL, 1), extR=rep["r"]["ext"], ulnR=rep["r"]["ulnar"], extL=rep["l"]["ext"], ulnL=rep["l"]["ulnar"],
                 twL=rep["l"]["hand_twist"], penR=pen["r"], penL=pen["l"], fpenL=pen["fl"], fpenR=pen["fr"])
        res.append(r)
        for st in shots:
            if abs(st - t) <= dur / n / 2 + 1e-6: shoot(name, t, Gt, off)
    return res

CAM = None
def shoot(name, t, Gt, off):
    global CAM
    if CAM is None:
        cd = bpy.data.cameras.new("C"); CAM = bpy.data.objects.new("C", cd); sc.collection.objects.link(CAM); sc.camera = CAM
        cd.lens = 18; cd.sensor_width = 36; cd.clip_start = 0.01 * 100 / 100
        sc.render.engine = "CYCLES"; sc.cycles.device = "CPU"; sc.cycles.samples = 10; sc.cycles.use_denoising = False
        sc.render.resolution_x, sc.render.resolution_y = 640, 360; sc.render.image_settings.file_format = "PNG"
        w = bpy.data.worlds.new("W"); sc.world = w; w.use_nodes = True
        w.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.57, 0.6, 1)
        sun = bpy.data.lights.new("S", "SUN"); sun.energy = 3.0; so = bpy.data.objects.new("S", sun); sc.collection.objects.link(so)
        so.rotation_euler = (0.7, 0.2, 0.6)
        skin = bpy.data.materials.new("Skin"); skin.use_nodes = True
        skin.node_tree.nodes["Principled BSDF"].inputs[0].default_value = (0.75, 0.55, 0.45, 1)
        mm.data.materials.clear(); mm.data.materials.append(skin)
        gm = sc.objects["NewGun"]; gmat = gm.data.materials[0]; gmat.use_nodes = True
        gmat.node_tree.nodes["Principled BSDF"].inputs[0].default_value = (0.05, 0.05, 0.055, 1)
        w.node_tree.nodes["Background"].inputs[1].default_value = 1.0
        for o in sc.objects:
            if o.type == "CAMERA" and o is not CAM: o.hide_render = True
    OW = ob.matrix_world.copy(); GW = g.matrix_world.copy()
    ob.matrix_world = OW @ Matrix.Translation(off); g.matrix_world = OW @ Gt; upd()
    ew = OW @ E; fw = (OW.to_3x3() @ (C3 @ Vector((1, 0, 0)))).normalized()
    CAM.location = ew; CAM.rotation_euler = fw.to_track_quat('-Z', 'Y').to_euler()
    CAM.data.clip_start = 0.10
    sc.render.filepath = "/tmp/bt/hp/rend/anim/%s_%s_%03d.png" % (GUN, name, int(round(t * 100))); bpy.ops.render.render(write_still=True)
    if os.environ.get("OUTSIDE"):     # also from outside, front-left, to see where the elbows really are
        p0 = OW @ (E + C3 @ Vector((110, 70, 10))); p1 = OW @ (E + C3 @ Vector((30, 0, -25)))
        CAM.location = p0; CAM.rotation_euler = (p1 - p0).to_track_quat('-Z', 'Y').to_euler(); CAM.data.clip_start = 0.01
        sc.render.filepath = "/tmp/bt/hp/rend/anim/%s_%s_%03d_out.png" % (GUN, name, int(round(t * 100))); bpy.ops.render.render(write_still=True)
    ob.matrix_world = OW; g.matrix_world = GW; upd()

if __name__ == "__main__":
    acts = os.environ.get("ACTS"); acts = acts.split(",") if acts else list(TL["actions"].keys())
    out = {}
    import time; t0 = time.time()
    for a in acts:
        rs = run_action(a, TL["actions"][a], [float(x.split("@")[1]) for x in os.environ.get("SHOTS", "").split(",") if x.startswith(a + "@")]); out[a] = rs
        w = dict(eye=min(r["eye"] for r in rs), fore=min(r["fore"] for r in rs),
                 ext=max(max(abs(r["extR"]), abs(r["extL"])) for r in rs), uln=max(max(abs(r["ulnR"]), abs(r["ulnL"])) for r in rs),
                 pen=max(max(r["penR"], r["penL"]) for r in rs), fpen=max(r["fpenL"] for r in rs), fpen_t=max(rs, key=lambda r: r["fpenL"])["t"], off=max(r["off"] for r in rs), miss=max(r["missL"] for r in rs))
        print("ACT", a, json.dumps(w), round(time.time() - t0), flush=True)
    json.dump(out, open("/tmp/bt/hp/out/anim_%s.json" % GUN, "w"))
