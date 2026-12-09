# Python port of UHoldoverBodyRig::UpdateArmsFromHold + SolveArmTo (first frame, no smoothing), in Blender armature space
# (cm; forward -Y, up +Z, the character's right = -X). LEAN = new: the arms (from the upper arms down) turn with the
# view about the eye when looking down, the torso stays upright.
import math
from mathutils import Matrix, Vector, Quaternion
import scene as SC

P = dict(ElbowOutward=0.45, ArmsLeftElbowOutward=0.1, ArmsMaxReach=0.97, WristBendLimit=35.0, WristSideLimit=22.0,
         ArmEyeClearance=9.0, ArmEyeRadius=(5.5, 4.0), ElbowHintBias=0.3, PalmToWrist=4.5, PalmDepth=1.5)
UP = Vector((0, 0, 1)); RIGHT = Vector((-1, 0, 0)); FWD = Vector((0, -1, 0))

def find_between(a, b):
    a = a.normalized(); b = b.normalized()
    return a.rotation_difference(b)

def hand_axes(arm, CSref, side):
    hand = CSref["hand_" + side]
    F = (CSref["middle_01_" + side].translation - hand.translation).normalized()
    Ac = CSref["index_01_" + side].translation - CSref["pinky_01_" + side].translation
    Pm = F.cross(Ac).normalized()
    if Pm.z > 0: Pm = -Pm
    R = hand.to_3x3().inverted()
    return R @ F, R @ Pm

CROSS = dict(on=False, margin=4.0, weight=20.0, clear=(9.0, 7.5), up=40.0, span=36)
def solve_arm(CS, side, wrist, hand_rot, eye, local_fingers, local_palm, outward, frame=None, posed_in=0.0, other=None, posed_out=0.0):
    """Returns new CS for upperarm, lowerarm, hand (4x4)."""
    up, lo, ha = "upperarm_" + side, "lowerarm_" + side, "hand_" + side
    A = CS[up].translation.copy(); B = CS[lo].translation.copy(); C = CS[ha].translation.copy()
    L1 = (B - A).length; L2 = (C - B).length
    to = wrist - A; reach = to.length
    U = to / reach
    D = min(max(reach, abs(L1 - L2) + 0.1), L1 + L2 - 0.01)
    left = side == "l"
    F3 = frame if frame is not None else Matrix.Identity(3)
    UP = F3 @ Vector((0, 0, 1)); RIGHT = F3 @ Vector((-1, 0, 0)); FWD = F3 @ Vector((0, -1, 0))
    inward = RIGHT if left else -RIGHT
    default_hint = -UP + RIGHT * (-outward if left else outward) - FWD * 0.2
    # elbow from the hand-made forearm direction
    HandRot = hand_rot  # 3x3
    forearm_in_hand = CS[ha].to_3x3().inverted() @ (B - C)
    forearm_in_hand.normalize()
    wanted = wrist + (HandRot @ forearm_in_hand) * L2
    hint = wanted - A
    N = hint - U * hint.dot(U)
    HN = hint.normalized(); Perp = HN - U * HN.dot(U)
    wb = P["ElbowHintBias"] * min(max(1 - Perp.length / 0.35, 0), 1)
    DP = default_hint - U * default_hint.dot(U)
    if wb > 0 and DP.length > 1e-6:
        N = Perp + DP.normalized() * wb
    N.normalize()
    cosA = min(max((L1 * L1 + D * D - L2 * L2) / (2 * L1 * D), -1), 1); sinA = math.sqrt(max(0, 1 - cosA * cosA))
    HandPos = A + U * D
    Fingers = (HandRot @ local_fingers).normalized(); Palm = (HandRot @ local_palm).normalized()
    Side = Palm.cross(Fingers).normalized(); Swing = U.cross(N).normalized()
    best = None
    for K in range(-CROSS["span"], CROSS["span"] + 1):
        deg = 2.5 * K; a = math.radians(deg)
        cand = (N * math.cos(a) + Swing * math.sin(a)).normalized()
        E = A + U * (L1 * cosA) + cand * (L1 * sinA)
        F = (HandPos - E).normalized()
        along = F.dot(Fingers)
        bend = math.degrees(abs(math.atan2(F.dot(Palm), along)))
        sway = math.degrees(abs(math.atan2(F.dot(Side), along)))
        over = max(0, bend - P["WristBendLimit"]) ** 2 + max(0, sway - P["WristSideLimit"]) ** 2
        cost = over + CROSS["up"] * max(0, cand.dot(UP)) + 0.002 * deg * deg
        near = min(dist_seg(eye, A, E) - P["ArmEyeRadius"][0], dist_seg(eye, E, HandPos) - P["ArmEyeRadius"][1])
        cost += 20 * max(0, P["ArmEyeClearance"] - near) ** 2
        if CROSS["on"]:
            # stay on its own side: the elbow may not swing further in past the hand than the hand-made pose has it
            inn = (E - HandPos).dot(inward) - max(posed_in, 0.0) - CROSS["margin"]
            cost += CROSS["weight"] * max(0, inn) ** 2
            outw = (E - A).dot(-inward) - posed_out - CROSS.get("out_margin", 1e9)
            cost += CROSS.get("out_w", 0.0) * max(0, outw) ** 2
            if other is not None:
                oA, oE, oH = other
                g1 = seg_seg(A, E, oA, oE, 8); g2 = seg_seg(E, HandPos, oE, oH, 8)
                cost += CROSS["weight"] * (max(0, CROSS["clear"][0] - g1) ** 2 + max(0, CROSS["clear"][1] - g2) ** 2)
        if best is None or cost < best[0]: best = (cost, cand)
    N = best[1]
    Elbow = A + U * (L1 * cosA) + N * (L1 * sinA)
    D1 = find_between(B - A, Elbow - A)
    D2 = find_between(D1 @ (C - B), HandPos - Elbow)
    U3 = CS[up].to_3x3(); L3 = CS[lo].to_3x3()
    newU = (D1.to_matrix() @ U3).to_4x4(); newU.translation = A
    newL3 = D2.to_matrix() @ D1.to_matrix() @ L3
    # forearm roll keeps the source wrist twist
    src_rel = L3.inverted() @ CS[ha].to_3x3()
    new_rel = newL3.inverted() @ HandRot
    delta = (new_rel @ src_rel.inverted()).to_quaternion()
    axis = (newL3.inverted() @ (HandPos - Elbow)).normalized()
    v = Vector((delta.x, delta.y, delta.z)); p = axis * v.dot(axis)
    tw = Quaternion((delta.w, p.x, p.y, p.z))
    if tw.magnitude > 1e-6:
        tw.normalize(); newL3 = newL3 @ tw.to_matrix()
    newL = newL3.to_4x4(); newL.translation = Elbow
    newH = HandRot.to_4x4(); newH.translation = HandPos
    return newU, newL, newH, Elbow

def dist_seg(p, a, b):
    ab = b - a; t = max(0, min(1, (p - a).dot(ab) / max(ab.dot(ab), 1e-9)))
    return (a + ab * t - p).length

def pitch_about(eye, deg):
    return Matrix.Translation(eye) @ Matrix.Rotation(math.radians(-deg), 4, 'X') @ Matrix.Translation(-eye)

def posed_inward(CS0, side):
    E = CS0["lowerarm_" + side].translation; H = CS0["hand_" + side].translation
    inward = Vector((1, 0, 0)) if side == "r" else Vector((-1, 0, 0))
    return (E - H).dot(inward)

def posed_outward(CS0, side):
    E = CS0["lowerarm_" + side].translation; A = CS0["upperarm_" + side].translation
    out = Vector((-1, 0, 0)) if side == "r" else Vector((1, 0, 0))
    return (E - A).dot(out)

def solve(arm, CS0, G0, eye, pitch, mode="aim", lean=0.0, ready=None, lean_bones=("upperarm_l", "upperarm_r")):
    """CS0, G0: hold pose bones and gun (armature space). Returns posed CS, gun matrix, info."""
    L = SC.locals_of(arm, CS0)
    lf = {}; 
    for s in "lr": lf[s] = hand_axes(arm, {b.name: b.matrix_local for b in arm.data.bones}, s)
    Rp = pitch_about(eye, pitch)
    if mode == "aim":
        G = Rp @ G0
    else:
        # ready: gun turned by the ready rotation (camera space), its grip (hand_r here) at the ready grip point
        grip_local = G0.inverted() @ CS0["hand_r"].translation
        f, r, u = ready["grip"]; yaw, pit = ready["yaw"], ready["pitch"]
        cam_level = Vector((-r, -f, u)) + eye
        Rr = Matrix.Rotation(math.radians(-yaw), 4, 'Z') @ Matrix.Rotation(math.radians(-pit), 4, 'X')  # yaw left +, nose down
        Gl = Matrix.Translation(eye) @ Rr @ Matrix.Translation(-eye) @ G0  # turned about the eye
        Gl.translation = Vector((0, 0, 0)); Gl.translation = cam_level - Gl.to_3x3() @ grip_local
        G = Rp @ Gl
    CS = dict(CS0)
    if lean:
        Rl = pitch_about(eye, pitch * lean)
        for b in lean_bones: CS[b] = Rl @ CS[b]
        CS = SC.rebuild(arm, CS, L, set(lean_bones))
    HR = G @ (G0.inverted() @ CS0["hand_r"]); HL = G @ (G0.inverted() @ CS0["hand_l"])
    # slide to reach
    off = Vector((0, 0, 0))
    upper = (CS["upperarm_r"].translation - CS["lowerarm_r"].translation).length
    lower = (CS["lowerarm_r"].translation - CS["hand_r"].translation).length
    reach = (upper + lower) * P["ArmsMaxReach"]
    def slide(side, target):
        nonlocal off
        posed = (CS0["upperarm_" + side].translation - CS0["hand_" + side].translation).length + 0.5
        lim = min(max(reach, posed), upper + lower - 0.05)
        to = target - (CS["upperarm_" + side].translation + off)
        if to.length > lim: off += to.normalized() * (to.length - lim)
    slide("r", HR.translation); slide("l", HL.translation); slide("r", HR.translation)
    if off.length > 0:
        T = Matrix.Translation(off); CS = {k: T @ v for k, v in CS.items()}
    info = {"slide": off.length}
    frame = Matrix.Rotation(math.radians(-pitch * lean), 3, 'X') if lean else None
    other = None
    for s, H, out in (("r", HR, P["ElbowOutward"]), ("l", HL, P["ArmsLeftElbowOutward"])):
        nu, nl, nh, el = solve_arm(CS, s, H.translation, H.to_3x3(), eye, lf[s][0], lf[s][1], out, frame, posed_inward(CS0, s), other, posed_outward(CS0, s))
        other = (nu.translation, el, nh.translation)
        CS["upperarm_" + s] = nu; CS["lowerarm_" + s] = nl; CS["hand_" + s] = nh
        Lc = SC.locals_of(arm, CS0)
        # twist bones and fingers follow
        CS = SC.rebuild(arm, CS, Lc, {"upperarm_" + s, "lowerarm_" + s, "hand_" + s})
        info["elbow_" + s] = el
    # forearm crossing measure: closest distance between the two forearm segments
    info["forearm_gap"] = seg_seg(CS["lowerarm_l"].translation, CS["hand_l"].translation, CS["lowerarm_r"].translation, CS["hand_r"].translation)
    info["upper_gap"] = seg_seg(CS["upperarm_l"].translation, CS["lowerarm_l"].translation, CS["upperarm_r"].translation, CS["lowerarm_r"].translation)
    return CS, G, info

def seg_seg(a, b, c, d, n=24):
    best = 1e9
    for i in range(n + 1):
        p = a.lerp(b, i / n)
        best = min(best, dist_seg(p, c, d))
    return best
