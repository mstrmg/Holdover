"""Fit a rifle hold pose for a gun with no pistol grip (Mosin, SKS, lever-action) on the realistic arms skin.
Needs the sim tools of tools/hands/sim (scene.py, grip_fit.py) and the gun built as GUN_DIR/<GUN>.blend.
Env: GUN (blend name), NEW (JSON: grip, rake, sup, shoulder, sight_rear, sight_front, all mm in gun space, rake in deg),
OUTJ (output json), START (where the start pose is written), SKIN_FBX/SKIN_TEX.
1. Start from Rifle_AK.json. Move the gun so the butt sits in the same shoulder pocket (same eye-to-butt distance
   along the bore) and the eye is on the new sight line; the gun stays level. Carry the right hand from the AK's
   pistol grip to the new grip (turned by the rake difference) and the left hand from the AK's support point to
   the new one, rigidly. 2. A stock wrist is held very differently from a pistol grip, so the right forearm and hand
   are turned as one about the grip point (orient_hand: a search over all three axes) until the palm lies on the
   right of the wrist, the finger bases under and round its left side, the index knuckle about 5 cm from the trigger,
   the elbow a little below the shoulder and out to the side, clear of the eye. 3. Refit with grip_fit.py's steps:
   small palm move, fingers closed round the wrist, index pad on the trigger (and the off-trigger alternative), thumb
   along the wrist; support palm under the fore-end, fingers wrapped, thumb along its left side.
NEW option lsearch (cm): support hand placed (lower/sideways/rolled) so its closed fingers stay below it; ltip_zmax (cm): support fingers opened until below it (thin fore-end). knuckle_mid=1: knuckle row along the bottom of a deep wrist, metacarpals pointing down (lever-action).
Env GUARD / FORE name the trigger-guard and fore-end parts (defaults TriggerGuard, Stock; lever-action: Lever, ForeEnd).
Used 2026-12-15 for Data/HoldPoses/Rifle_Mosin.json, Rifle_SKS.json and Rifle_Lever.json with NEW = the gun's sockets from
docs/weapons/rifle_mosin.md / rifle_sks.md plus {"hand_turn": 0, "amax_r": 15}.
The game re-solves both arms from the hands, so only the hands and the gun placement matter here."""
import bpy, os, sys, json, math
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
from mathutils import Matrix, Vector
import scene as SC
NEW = json.loads(os.environ["NEW"])
OLD = dict(grip=(-183.6, 0, -84), rake=17.0, sup=(130, 0, -12), shoulder=(-450.5, 0, -50.5))   # docs/weapons/rifle_ak.md
START = os.environ.get("START", "/tmp/work/grip/%s_start.json" % os.environ["GUN"])

# ---- 1. start pose
bpy.ops.wm.read_factory_settings(use_empty=True)
arm = SC.load_skin(); arm.name = "root"
d, CS, G, eye = SC.hold_pose(arm, "Rifle_AK")
R = G.to_3x3(); t0 = G.translation.copy()
cm = lambda p: Vector(p) / 10.0
e_old = R.transposed() @ (eye - t0)
ex = e_old.x + (cm(NEW["shoulder"]).x - cm(OLD["shoulder"]).x)
sr, sf = cm(NEW["sight_rear"]), cm(NEW["sight_front"])
ez = sr.z + (sf.z - sr.z) * (ex - sr.x) / (sf.x - sr.x)
e_new = Vector((ex, e_old.y, ez))
t1 = eye - R @ e_new
G1 = R.to_4x4(); G1.translation = t1
def T(v): return Matrix.Translation(v)
# turning the hand by the full rake difference raised the right elbow up beside the eye (Mosin: 151 cm, shoulder 149);
# "hand_turn" (deg) sets the turn instead, and the palm search below swings it onto the stock wrist
Ry = Matrix.Rotation(math.radians(NEW.get("hand_turn", NEW["rake"] - OLD["rake"])), 4, 'Y')
A_r = G1 @ T(cm(NEW["grip"])) @ Ry @ T(-cm(OLD["grip"])) @ G.inverted()
A_l = G1 @ T(cm(NEW["sup"]) - cm(OLD["sup"])) @ G.inverted()
for side, A in (("r", A_r), ("l", A_l)):
    # the forearm goes with the hand, so the wrist keeps the AK pose's natural angle (the game re-solves the elbow
    # from the forearm's direction in the hand; carrying only the hand bent the wrist and put the right elbow up by the eye)
    hb = arm.data.bones["lowerarm_" + side]
    for b in [hb] + list(hb.children_recursive):
        CS[b.name] = A @ CS[b.name]
if NEW.get("wrist_turn"):
    # extra turn of the hand alone (the wrist bends sideways), about the new grip point
    W = G1 @ T(cm(NEW["grip"])) @ Matrix.Rotation(math.radians(NEW["wrist_turn"]), 4, 'Y') @ T(-cm(NEW["grip"])) @ G1.inverted()
    hb = arm.data.bones["hand_r"]
    for b in [hb] + list(hb.children_recursive):
        CS[b.name] = W @ CS[b.name]
S = SC.S
rest = {b.name: b.matrix_local.copy() for b in arm.data.bones}
def enc(M, b):
    Qu = S @ (M.to_3x3() @ rest[b].to_3x3().inverted()) @ S; tt = M.translation
    return {"loc": [round(tt.x, 3), round(-tt.y, 3), round(tt.z, 3)],
            "dx": [round(Qu[i][0], 6) for i in range(3)], "dy": [round(Qu[i][1], 6) for i in range(3)], "dz": [round(Qu[i][2], 6) for i in range(3)]}
st = json.loads(json.dumps(d))
for b in st["bones"]: st["bones"][b] = enc(CS[b], b)
if "index_off" in st:
    for b in st["index_off"]: st["index_off"][b] = enc(CS[b], b)
st.pop("index_off_fit", None)
g = S @ R @ S
st["gun"] = {"loc": [round(t1.x, 2), round(-t1.y, 2), round(t1.z, 2)], "x": [round(g[i][0], 6) for i in range(3)],
             "y": [round(g[i][1], 6) for i in range(3)], "z": [round(g[i][2], 6) for i in range(3)]}
st["eye_relief_cm"] = round((sr - e_new).length, 2)
os.makedirs(os.path.dirname(START), exist_ok=True); json.dump(st, open(START, "w"), indent=1)
print("START gun loc", st["gun"]["loc"], "eye in gun space (cm)", [round(v, 2) for v in e_new], "eye relief", st["eye_relief_cm"])

if os.environ.get("START_ONLY"):
    sys.exit(0)

# ---- 2. refit: grip_fit.py's helpers with the rifle's parts, then the rifle steps below
os.environ["HOLD_JSON"] = START
src = open(os.path.join(HERE, "grip_fit.py")).read()
helpers = src.split("CS = dict(CS0); L = dict(L0)")[0]
# GUARD: the part holding the trigger guard (lever-action: the lever loop); FORE: the part under the support hand
GUARD = os.environ.get("GUARD", "TriggerGuard"); FORE = os.environ.get("FORE", "Stock")
helpers = helpers.replace('_fv = obj_local_verts("Frame")', '_fv = obj_local_verts("%s")' % GUARD)
helpers = helpers.replace('SLIDE_Z = float(obj_local_verts("Slide")[:, 2].min())', 'SLIDE_Z = float(obj_local_verts("Receiver")[:, 2].min())')
helpers = helpers.replace('SB = obj_bvh(os.environ.get("THUMB_TARGET", "ThumbSafety"))', 'SB = obj_bvh("Stock")')
# grasp(): a segment that already touches the wood with the finger open (a finger base lying along the stock wrist)
# froze the whole finger every step, so it never closed; only a new touch stops a joint here
helpers = helpers.replace("hit = [float(sd(bvhs, world_pts(C2, b)).min()) * 100 < touch for b in bones]",
                          "hit = [float(sd(bvhs, world_pts(C2, b)).min()) * 100 < touch <= float(sd(bvhs, world_pts(CS, b)).min()) * 100 for b in bones]")
G_ = {"__name__": "rifle_fit", "__file__": os.path.join(HERE, "grip_fit.py")}
exec(compile(helpers, "grip_fit.py", "exec"), G_)
globals().update({k: v for k, v in G_.items() if not k.startswith("__")})
import numpy as np
gx = cm(NEW["grip"]).x
_sv = obj_local_verts("Stock")
WRIST_TOP = float(_sv[np.abs(_sv[:, 0] - gx) < 2.0, 2].max())
WRIST_BOT = float(_sv[np.abs(_sv[:, 0] - gx) < 2.0, 2].min())
KNUCKLE_MID = bool(NEW.get("knuckle_mid", 0))
_fe = obj_local_verts(FORE)
_sv2 = _fe[np.abs(_fe[:, 0] - cm(NEW["sup"]).x) < 3.0]
FORE_BOT = float(_sv2[:, 2].min())
print("RIFLE wrist top z %.1f cm, fore-end bottom z %.1f cm, guard bottom %.1f" % (WRIST_TOP, FORE_BOT, GUARD_Z))

_tv_arm = None
def trigger_reach(C2):
    """distance (cm) from the index knuckle to the nearest point of the trigger"""
    global _tv_arm
    if _tv_arm is None:
        _tv_arm = [Vector(p) for p in (np.c_[_tv / 100.0, np.ones(len(_tv))] @ np.array(GROOT.matrix_world).T)[:, :3]]
        _tv_arm = [AW.inverted() @ p for p in _tv_arm]
    h = C2["index_01_r"].translation
    return min((p - h).length for p in _tv_arm[::max(1, len(_tv_arm) // 200)])

def move_hand_rifle(CS, L, s, bvhs, palm_bones, all_bones, tmax=6.0, amax=25.0, wrap_bones=(), reach=None):
    """grip_fit.move_hand_free for a stock wrist: no height rule (a pistol's middle finger sits under the guard);
    instead, with reach=(cm, weight), the index knuckle stays that far from the trigger so the finger can reach it."""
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
        if reach:
            c += reach[1] * (trigger_reach(C2) - reach[0]) ** 2
        return c + 0.05 * sum(v * v for v in x[:3]) + 0.001 * (x[3] ** 2 + x[4] ** 2 + x[5] ** 2)
    x = [0.0] * 6; best = cost(x)
    for sw in range(-int(amax), int(amax) + 1, 5):
        for tz in (-2, -1, 0, 1, 2):
            for tx in (-2, -1, 0, 1, 2):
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
    C2, L2 = moved(x)
    print("MOVERIFLE hand_%s t=(%.2f %.2f %.2f) cm roll %.1f pitch %.1f swing %.1f cost %.2f reach %.2f" % (s, *x, best, trigger_reach(C2)))
    return C2, L2, Vector(x[:3])

print("REACH start %.2f" % trigger_reach(CS0))
def orient_hand(CS, s, pivot_mm, reach=None):
    """Turn the whole forearm + hand (fingers open) about a point of the gun, searching all three axes, so the palm lies
    on the wood, the finger bases sit along what they will wrap, the index knuckle can reach the trigger, and the elbow
    (the pose's elbow, which the game keeps in the hand's frame) stays below the shoulder and clear of the eye. A stock
    wrist is held very differently from a pistol grip, so small turns from the AK's hand don't find it."""
    lb = arm.data.bones["lowerarm_" + s]; moving = [lb.name] + [b.name for b in lb.children_recursive]
    Gm = G0.copy(); pv = Gm @ (Vector(pivot_mm) / 10.0)
    sh = CS["upperarm_" + s].translation
    palm = ["hand_" + s] + ["%s_metacarpal_%s" % (f, s) for f in ("index", "middle", "ring", "pinky")]
    allb = palm + ["thumb_0%d_%s" % (j, s) for j in (1, 2, 3)] + ["%s_01_%s" % (f, s) for f in ("index", "middle", "ring", "pinky")]
    wrapb = ["%s_01_%s" % (f, s) for f in ("middle", "ring", "pinky")]
    R3 = Gm.to_3x3()
    def turned(x):
        Rg = Matrix.Rotation(math.radians(x[0]), 3, 'Z') @ Matrix.Rotation(math.radians(x[1]), 3, 'Y') @ Matrix.Rotation(math.radians(x[2]), 3, 'X')
        Ra = R3 @ Rg @ R3.inverted()
        W = Matrix.Translation(pv + Vector(x[3:6])) @ Ra.to_4x4() @ Matrix.Translation(-pv)
        C2 = dict(CS)
        for b in moving: C2[b] = W @ CS[b]
        return C2
    def cost(x, verbose=False):
        C2 = turned(x)
        # lever-action: the open fingers poke through the lever loop until they are curled, so only the palm,
        # thumb and index count for going into the gun here
        av = np.concatenate([sd([GB], world_pts(C2, b)) for b in allb if b in LOC and not (KNUCKLE_MID and b in wrapb)]) * 100
        pvv = np.concatenate([sd([GB], world_pts(C2, b)) for b in palm if b in LOC]) * 100
        wv = np.concatenate([sd([GB], world_pts(C2, b)) for b in wrapb if b in LOC]) * 100
        E = C2["lowerarm_" + s].translation; H = C2["hand_" + s].translation
        near = min((eye - (E + (H - E) * k / 10.0)).length for k in range(11))
        c = 30 * np.sum(np.clip(-av - 0.08, 0, 1.5) ** 2) + 4 * max(np.percentile(pvv, 10), 0) ** 2 + 2 * max(np.percentile(wv, 20) - 0.3, 0) ** 2
        # elbow a little below the shoulder (not hanging straight down, which turns the hand up under the wrist)
        c += 2.0 * max(0, E.z - (sh.z - 3.0)) ** 2 + 2.0 * max(0, (sh.z - 18.0) - E.z) ** 2 + 3.0 * max(0, 12.0 - near) ** 2
        if reach: c += reach[1] * (trigger_reach(C2) - reach[0]) ** 2
        # the shape of a stock-wrist hold, in gun space (cm, +Y = the gun's left): palm on the right side, the finger
        # bases under the wrist and round its left side, the thumb over the top, the forearm out to the right
        Gi = Gm.inverted()
        hp = Gi @ H; mk = Gi @ C2["middle_01_" + s].translation; th = Gi @ C2["thumb_03_" + s].translation; el = Gi @ E
        if KNUCKLE_MID:
            # a deep wrist with the lever loop under it (lever-action, 4.3 cm): the knuckle row runs along the bottom of
            # the wrist (fingers curl under it inside the loop and up the left side), metacarpals forward and down;
            # with the Mosin's terms the fingers went up over the top and the index pointed up
            c += 2.0 * max(0, hp.y + 2.0) ** 2 + 2.0 * max(0, -2.5 - mk.y) ** 2 + 2.0 * max(0, mk.z - (WRIST_BOT + 1.0)) ** 2
        else:
            c += 2.0 * max(0, hp.y + 2.0) ** 2 + 2.0 * max(0, 0.5 - mk.y) ** 2 + 2.0 * max(0, mk.z - (WRIST_TOP - 2.0)) ** 2
        c += 1.0 * max(0, (WRIST_TOP - 0.5) - th.z) ** 2 + 0.5 * max(0, el.y + 12.0) ** 2
        Fg = (Gi.to_3x3() @ (C2["middle_01_" + s].translation - H)).normalized()    # metacarpals: forward, not up
        c += 20.0 * max(0, 0.45 - Fg.x) ** 2 + 1.0 * max(0, el.x - (hp.x - 12.0)) ** 2
        if KNUCKLE_MID: c += 20.0 * max(0, Fg.z + 0.4) ** 2
        if verbose:
            print("ORIENT shape (gun cm): hand y %.1f, middle knuckle y %.1f z %.1f, thumb tip z %.1f (wrist top %.1f), elbow x %.1f y %.1f (hand x %.1f), metacarpals %s" % (
                hp.y, mk.y, mk.z, th.z, WRIST_TOP, el.x, el.y, hp.x, [round(v, 2) for v in Fg]))
            print("ORIENT x %s palm %.2f wrap %.2f pen %d elbow z %.1f (shoulder %.1f) eye gap %.1f reach %.2f cost %.2f" % (
                [round(v, 1) for v in x], np.percentile(pvv, 10), np.percentile(wv, 20), int((av < -0.2).sum()), E.z, sh.z, near,
                trigger_reach(C2) if reach else 0, c))
        return c
    best = (cost([0] * 6), [0.0] * 6)
    for a in range(-60, 61, 15):
        for b_ in range(-90, 91, 15):
            for c_ in range(-60, 61, 15):
                for dz in (-2.0, 0.0, 2.0):
                    x = [a, b_, c_, 0, 0, dz]; cc = cost(x)
                    if cc < best[0]: best = (cc, x)
    x = list(best[1]); bc = best[0]
    for step in (6.0, 3.0, 1.5, 0.75):
        imp = True
        while imp:
            imp = False
            for i in range(6):
                for sg in (1, -1):
                    y = list(x); y[i] += sg * (step if i < 3 else step / 3.0)
                    cc = cost(y)
                    if cc < bc - 1e-4: bc, x, imp = cc, y, True
    cost(x, True)
    return turned(x)

CS = dict(CS0); L = dict(L0)
report(CS, [GB], "r", "before")
if NEW.get("orient", 1):
    CS, _ = open_fingers(CS, L, "r", ("index", "middle", "ring", "pinky"))
    CS = orient_hand(CS, "r", NEW["grip"], reach=(float(NEW.get("reach", 5.0)), 3.0))
    L = SC.locals_of(arm, CS); report(CS, [GB], "l", "before")
RF = ("index", "middle", "ring", "pinky")
CS, L = open_fingers(CS, L, "r", RF)
palmR = ["hand_r", "index_metacarpal_r", "middle_metacarpal_r", "ring_metacarpal_r", "pinky_metacarpal_r"]
CS, L, tR = move_hand_rifle(CS, L, "r", [GB], palmR, palmR + ["thumb_0%d_r" % j for j in (1, 2, 3)] + ["%s_01_r" % f for f in RF],
                            tmax=float(NEW.get("tmax_r", 6.0)), amax=float(NEW.get("amax_r", 25.0)), wrap_bones=["%s_01_r" % f for f in ("middle", "ring", "pinky")],
                            reach=(float(NEW.get("reach", 5.0)), 3.0))
for f in ("middle", "ring", "pinky"):
    CS, L = grasp(CS, L, f, "r", [GB])
CS_off, _ = index_search(CS, L, "r", "frame")
CS, L = index_search(CS, L, "r", "trigger")
CS, L = thumb_search(CS, L, "r", [GB], zmax=WRIST_TOP + 1.5, target=SB, span=40)
report(CS, [GB], "r", "after")
LF = ("index", "middle", "ring", "pinky")
palmL = ["hand_l", "index_metacarpal_l", "middle_metacarpal_l", "ring_metacarpal_l", "pinky_metacarpal_l"]
CS, L = open_fingers(CS, L, "l", LF)
allL = palmL + ["thumb_0%d_l" % j for j in (1, 2, 3)] + ["%s_01_l" % f for f in LF]
CS, L, tL = move_hand_free(CS, L, "l", [GB], palmL, allL, tmax=float(NEW.get("tmax_l", 4.0)), amax=20.0,
                           wrap_bones=["%s_01_l" % f for f in LF])
def lhand_search(CS, L, cap):
    """Thin fore-end: try the support hand lower, further left/right and rolled about the bore, close its fingers at
    each, and keep the one whose fingers stay below cap (gun-space cm) while palm and fingers still touch."""
    R3 = G0.to_3x3(); hb = "hand_l"; par = arm.data.bones[hb].parent.name
    pv = G0 @ (cm(NEW["sup"]))
    def placed(dy, dz, roll):
        Rw = (R3 @ Matrix.Rotation(math.radians(roll), 3, 'X') @ R3.inverted()).to_4x4()
        Mw = Matrix.Translation(pv + R3 @ Vector((0, dy, dz))) @ Rw @ Matrix.Translation(-pv) @ CS[hb]
        L2 = dict(L); L2[hb] = CS[par].inverted() @ Mw
        return with_changes(CS, L2, [hb]), L2
    best = None
    for dz in (-0.6, -1.2, -1.8, -2.4, -3.0):
        for dy in (-2.0, -1.0, 0.0, 1.0):
            # rolled further than 20 deg the game's arm solve lifts the left elbow until the forearm crosses the view
            for roll in (-10, 0, 10, 20):
                C2, L2 = placed(dy, dz, roll)
                C2, L2 = open_fingers(C2, L2, "l", LF)
                av = np.concatenate([sd([GB], world_pts(C2, b)) for b in palmL + ["%s_01_l" % f for f in LF] if b in LOC]) * 100
                if np.sum(av < -0.3) > 3: continue          # palm or finger bases inside the wood
                for f in LF: C2, L2 = grasp(C2, L2, f, "l", [GB])
                top = max(float(gun_local(world_pts(C2, "%s_0%d_l" % (f, j), True))[:, 2].max()) for f in LF for j in (2, 3))
                pg = float(np.percentile(np.concatenate([sd([GB], world_pts(C2, b)) for b in palmL if b in LOC]) * 100, 10))
                fg = np.mean([min(float(sd([GB], world_pts(C2, "%s_0%d_l" % (f, j))).min()) * 100 for j in (2, 3)) for f in LF])
                c = 10 * max(0, top - cap) ** 2 + 3 * max(pg, 0) ** 2 + 4 * max(fg - 0.2, 0) ** 2 + 0.2 * (dy * dy + dz * dz) + 0.002 * roll * roll
                if best is None or c < best[0]: best = (c, dy, dz, roll, top, pg, fg, C2, L2)
    print("LSEARCH dy %.1f dz %.1f roll %d: finger top z %.1f, palm gap %.2f, finger gap %.2f, cost %.2f" % (best[1], best[2], best[3], best[4], best[5], best[6], best[0]))
    return best[7], best[8]

if NEW.get("lsearch") is not None:
    CS, L = lhand_search(CS, L, float(NEW["lsearch"]))
else:
    for f in LF:
        CS, L = grasp(CS, L, f, "l", [GB])
if NEW.get("ltip_zmax") is not None:
    # a thin fore-end (lever-action, 3 cm) lets the wrapped fingers rise above it, beside the sights in the eye view:
    # open each finger again until its skin is below this gun-space height (cm)
    for f in LF:
        bones = ["%s_0%d_l" % (f, j) for j in (1, 2, 3)]
        top = lambda C: max(float(gun_local(world_pts(C, b, True))[:, 2].max()) for b in bones)
        n = 0
        while top(CS) > NEW["ltip_zmax"] and n < 45:
            CS, L = curl(CS, L, f, "l", [-1.6, -2.0, -1.4]); n += 1
        print("LTIP %s_l opened %d deg, top z %.1f, flex %s" % (f, 2 * n, top(CS), [round(a) for a in flex_angles(CS, f, "l")]))
CS, L = thumb_search(CS, L, "l", [GB], zmax=float(NEW.get("lthumb_zmax", 0.5)), span=40)
report(CS, [GB], "l", "after")

out = json.loads(json.dumps(d))
for b in out["bones"]: out["bones"][b] = enc(CS[b], b)
if "index_off" in out:
    for b in out["index_off"]: out["index_off"][b] = enc(CS_off[b], b)
out["note"] = ("Shouldered hold of the %s, fitted in the cloud on the realistic arms skin (tools/hands/sim/rifle_fit.py): started from "
               "Rifle_AK.json with the gun moved so the butt is in the same shoulder pocket and the eye on this gun's sight line, hands "
               "carried to its stock wrist and fore-end, then palms, fingers, trigger finger and thumbs refitted to its surfaces. "
               "Component space of the Manny mesh, cm; bone rotations are turns from the reference pose." % os.environ["GUN"])
out["grip_refit"] = {"date": "2026-12-15", "tool": "tools/hands/sim/rifle_fit.py", "move_r_cm": round(tR.length, 2), "move_l_cm": round(tL.length, 2)}
json.dump(out, open(os.environ["OUTJ"], "w"), indent=1)
print("WROTE", os.environ["OUTJ"])
