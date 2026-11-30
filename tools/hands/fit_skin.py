"""Fits the MPFB2 (MakeHuman, CC0) base-mesh arms and hands onto Manny's reference skeleton.
Run from cwd /tmp/bt/hp: python3 /tmp/hands/fit_skin.py   -> /tmp/hands/out/skin_fit.npz + diagnostics"""
import bpy, json, numpy as np, os, math
from mathutils import Vector
D = "/tmp/mpfb2/src/mpfb/data"
OUT = "/tmp/hands/out"; os.makedirs(OUT, exist_ok=True)

# ---- MPFB base mesh (body group only) ----
V = []; VT = []; F = []; FT = []; grp = None; GV = {}
for line in open(D + "/3dobjs/base.obj"):
    if line.startswith('v '): V.append([float(x) for x in line.split()[1:4]])
    elif line.startswith('vt '): VT.append([float(x) for x in line.split()[1:3]])
    elif line.startswith('g '): grp = line.split()[1]
    elif line.startswith('f '):
        p = [t.split('/') for t in line.split()[1:]]
        if grp == 'body':
            F.append([int(a[0]) - 1 for a in p]); FT.append([int(a[1]) - 1 for a in p])
        else:
            GV.setdefault(grp, set()).update(int(a[0]) - 1 for a in p)
V = np.array(V); P = np.stack([V[:, 0], -V[:, 2], V[:, 1]], 1) * 10.0   # cm, Blender axes (front = -Y)
RIG = json.load(open(D + "/rigs/standard/rig.game_engine.json"))
WJ = json.load(open(D + "/rigs/standard/weights.game_engine.json"))["weights"]
NV = len(P)
def cube(name): return P[sorted(GV[name])].mean(0)   # joint helper cube centre on the raw base mesh
def mp_head(b): return cube(RIG[b]["head"]["cube_name"])
def mp_tail(b): return cube(RIG[b]["tail"]["cube_name"])
WM = {b: np.zeros(NV) for b in WJ}
for b, lst in WJ.items():
    for vi, w in lst: WM[b][vi] = w

# ---- Manny ----
bpy.ops.wm.open_mainfile(filepath="/tmp/bt/hp/out/Pistol_M9.blend")
sc = bpy.context.window.scene
ob = sc.objects["Manny"]; mm = sc.objects["MannyMesh"]
B = ob.data.bones
def mn_head(b): return np.array(B[b].head_local)
MV = np.array([v.co for v in mm.data.vertices])
MW = {g.name: np.zeros(len(MV)) for g in mm.vertex_groups}
gi = {g.index: g.name for g in mm.vertex_groups}
for v in mm.data.vertices:
    for g in v.groups: MW[gi[g.group]][v.index] = g.weight
def mnw(names):
    return sum((MW[n] for n in names if n in MW), np.zeros(len(MV)))

FING = ["thumb", "index", "middle", "ring", "pinky"]
def nrm(v): return v / np.linalg.norm(v)
def tip(pts, wts, h, d):
    sel = wts > 0.5
    return h + d * np.max((pts[sel] - h) @ d)
def radius(pts, wts, h, e, t0=0.25, t1=0.75):
    d = e - h; L = np.linalg.norm(d); d = d / L
    sel = wts > 0.6
    q = pts[sel] - h; t = q @ d
    k = (t > t0 * L) & (t < t1 * L)
    r = np.linalg.norm(q[k] - np.outer(t[k], d), axis=1)
    return float(np.median(r)) if k.sum() > 5 else None

A = {}; report = {}
for s in "lr":
    def nm(b): return b + "_" + s
    # bone segments: name -> (head, end) in both rigs
    seg_mp, seg_mn = {}, {}
    seg_mp[nm("clavicle")] = (mp_head(nm("clavicle")), mp_head(nm("upperarm")))
    seg_mn[nm("clavicle")] = (mn_head(nm("clavicle")), mn_head(nm("upperarm")))
    seg_mp[nm("upperarm")] = (mp_head(nm("upperarm")), mp_head(nm("lowerarm")))
    seg_mn[nm("upperarm")] = (mn_head(nm("upperarm")), mn_head(nm("lowerarm")))
    seg_mp[nm("lowerarm")] = (mp_head(nm("lowerarm")), mp_head(nm("hand")))
    seg_mn[nm("lowerarm")] = (mn_head(nm("lowerarm")), mn_head(nm("hand")))
    seg_mp[nm("hand")] = (mp_head(nm("hand")), mp_head(nm("middle_01")))
    seg_mn[nm("hand")] = (mn_head(nm("hand")), mn_head(nm("middle_01")))
    for f in FING:
        for i in (1, 2):
            seg_mp[nm("%s_0%d" % (f, i))] = (mp_head(nm("%s_0%d" % (f, i))), mp_head(nm("%s_0%d" % (f, i + 1))))
            seg_mn[nm("%s_0%d" % (f, i))] = (mn_head(nm("%s_0%d" % (f, i))), mn_head(nm("%s_0%d" % (f, i + 1))))
        b3 = nm(f + "_03")
        h = mp_head(b3); d = nrm(h - mp_head(nm(f + "_02")))
        seg_mp[b3] = (h, tip(P, WM[b3], h, d))
        h = mn_head(b3); d = nrm(h - mn_head(nm(f + "_02")))
        seg_mn[b3] = (h, tip(MV, MW[b3], h, d))
    # palm normal per rig
    def palm(head):
        return nrm(np.cross(head(nm("index_01")) - head(nm("pinky_01")), head(nm("middle_01")) - head(nm("hand"))))
    n_mp, n_mn = palm(mp_head), palm(mn_head)
    up = np.array([0, 0, 1.0]); fwd = np.array([0, -1.0, 0])
    def frame(h, e, r):
        y = nrm(e - h); x = nrm(r - (r @ y) * y); z = np.cross(x, y)
        return np.stack([x, y, z], 1)
    fore_mp = nrm(seg_mp[nm("lowerarm")][1] - seg_mp[nm("lowerarm")][0])
    fore_mn = nrm(seg_mn[nm("lowerarm")][1] - seg_mn[nm("lowerarm")][0])
    upd_mp = nrm(seg_mp[nm("upperarm")][1] - seg_mp[nm("upperarm")][0])
    upd_mn = nrm(seg_mn[nm("upperarm")][1] - seg_mn[nm("upperarm")][0])
    report[s] = {"elbow_bend_mp": math.degrees(math.acos(fore_mp @ upd_mp)), "elbow_bend_mn": math.degrees(math.acos(fore_mn @ upd_mn)),
                 "palm_mp": n_mp.round(2).tolist(), "palm_mn": n_mn.round(2).tolist()}
    # Manny groups for measuring radius (twist and metacarpal bones folded in)
    mgrp = {nm("upperarm"): [nm("upperarm"), nm("upperarm_twist_01"), nm("upperarm_twist_02")],
            nm("lowerarm"): [nm("lowerarm"), nm("lowerarm_twist_01"), nm("lowerarm_twist_02")]}
    for b in seg_mp:
        hp, ep = seg_mp[b]; hm, em = seg_mn[b]
        if b.startswith("clavicle"): rp, rm = up, up
        elif b.startswith("upperarm"):
            rp = fore_mp if report[s]["elbow_bend_mp"] > 12 else fwd
            rm = fore_mn
        else: rp, rm = n_mp, n_mn
        Rp = frame(hp, ep, rp); Rm = frame(hm, em, rm)
        ax = np.linalg.norm(em - hm) / np.linalg.norm(ep - hp)
        if b.startswith("hand"):
            rad = np.linalg.norm(mn_head(nm("index_01")) - mn_head(nm("pinky_01"))) / np.linalg.norm(mp_head(nm("index_01")) - mp_head(nm("pinky_01")))
            rad *= 0.92   # a touch slimmer palm than the mannequin's
            rmn = rmp = None
        elif b.startswith("clavicle"):
            rad = ax; rmn = rmp = None
        else:
            rmn = radius(MV, mnw(mgrp.get(b, [b])), hm, em); rmp = radius(P, WM[b], hp, ep)
            # slimmer than the mannequin (real fingers and forearms), but close enough that grips still touch
            slim = 0.8 if b.split("_")[0] in ("thumb", "index", "middle", "ring", "pinky") else 0.88
            rad = (slim * rmn / rmp) if (rmn and rmp) else ax
        rad = float(np.clip(rad, 0.75, 1.45))
        M = Rm @ np.diag([rad, ax, rad]) @ Rp.T
        A[b] = (M, hp, hm)
        report[b] = {"len_mp": round(float(np.linalg.norm(ep - hp)), 2), "len_mn": round(float(np.linalg.norm(em - hm)), 2),
                     "axial": round(float(ax), 3), "radial": round(rad, 3), "r_mn": rmn and round(rmn, 2), "r_mp": rmp and round(rmp, 2)}

# ---- LBS of the kept vertices ----
arm = set(A.keys())
wsum = sum((WM[b] for b in arm if b in WM), np.zeros(NV))
allw = sum(WM.values())
keep = (wsum / np.maximum(allw, 1e-6) > 0.5) & (allw > 0)
# drop the clavicle-only region (torso side): keep verts that have some upper-arm-or-below weight or sit near the shoulder
below = sum((WM[b] for b in arm if not b.startswith("clavicle")), np.zeros(NV))
keep &= below > 0.45   # start at the shoulder joint; the mannequin's own shoulder covers the rest
Q = np.zeros_like(P)
for b in arm:
    if b not in WM: continue
    M, hp, hm = A[b]
    w = WM[b] / np.maximum(wsum, 1e-6)
    Q += w[:, None] * ((P - hp) @ M.T + hm)
# Shoulder edge: the crop follows the weight contour, so it is ragged, and its teeth poked out of the mannequin's
# chest in game (a loose shard, a flap behind the stock). Drop stray islands, then pull the last few rings of
# vertices at the open edge in toward the upper-arm axis so the whole edge tucks inside the body.
import scipy.sparse as sp, scipy.sparse.csgraph as csg
fk0 = [f for f in F if all(keep[v] for v in f)]
ek = np.array([(f[k], f[(k + 1) % len(f)]) for f in fk0 for k in range(len(f))]).T
G = sp.coo_matrix((np.ones(ek.shape[1]), (ek[0], ek[1])), shape=(NV, NV)).tocsr(); G = ((G + G.T) > 0).astype(np.int8)
nc, lab = csg.connected_components(G, directed=False)
sizes = np.bincount(lab[keep], minlength=nc); keep &= np.isin(lab, np.argsort(sizes)[-2:])
from collections import Counter
cnt = Counter(tuple(sorted((f[k], f[(k + 1) % len(f)]))) for f in fk0 if all(keep[v] for v in f) for k in range(len(f)))
bnd = {v for e, c in cnt.items() if c == 1 for v in e}
ring = np.full(NV, 99); ring[list(bnd)] = 0; cur = set(bnd)
for r in range(1, 6):
    nxt = set()
    for v in cur:
        for u in G.indices[G.indptr[v]:G.indptr[v + 1]]:
            if keep[u] and ring[u] > r: ring[u] = r; nxt.add(u)
    cur = nxt
TUCK = [float(x) for x in os.environ.get("TUCK", "0.55,0.4,0.25,0.12,0.05").split(",")]
for s in "lr":
    H = mn_head("upperarm_" + s); L = mn_head("lowerarm_" + s); u = (L - H) / np.linalg.norm(L - H)
    side = keep & ((Q[:, 0] > 0) if H[0] > 0 else (Q[:, 0] <= 0)) & (ring < len(TUCK))
    d = Q[side] - H; rad = d - np.outer(d @ u, u)
    Q[side] -= rad * np.array([TUCK[r] for r in ring[side]])[:, None]
print("edge verts", len(bnd), "tucked", int((keep & (ring < len(TUCK))).sum()))
fk = [i for i, f in enumerate(F) if all(keep[v] for v in f)]
print("kept verts", int(keep.sum()), "faces", len(fk))
np.savez(OUT + "/skin_fit.npz", Q=Q, P=P, keep=keep, F=np.array([F[i] + ([-1] if len(F[i]) == 3 else []) for i in fk]),
         FT=np.array([FT[i] + ([-1] if len(FT[i]) == 3 else []) for i in fk]), VT=np.array(VT))
json.dump({"weights_bones": sorted(arm)}, open(OUT + "/skin_bones.json", "w"))
json.dump(report, open(OUT + "/fit_report.json", "w"), indent=1)
for k, v in report.items(): print(k, v)
