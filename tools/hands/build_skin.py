"""Builds the realistic arms mesh 'SkinArms' on Manny's armature from skin_fit.npz (fit_skin.py) inside a Manny blend.
Usage (cwd /tmp/bt/hp): BLEND=out/Pistol_M9.blend [RENDER=1] [SAVE=path.blend] python3 /tmp/hands/build_skin.py"""
import bpy, bmesh, json, numpy as np, os, math
from mathutils import Vector
from mathutils.bvhtree import BVHTree
D = "/tmp/mpfb2/src/mpfb/data"; OUT = "/tmp/hands/out"
z = np.load(OUT + "/skin_fit.npz"); Q, keep, F, FT, VT = z["Q"], z["keep"], z["F"], z["FT"], z["VT"]
WJ = json.load(open(D + "/rigs/standard/weights.game_engine.json"))["weights"]
ARM = json.load(open(OUT + "/skin_bones.json"))["weights_bones"]
bpy.ops.wm.open_mainfile(filepath=os.environ.get("BLEND", "/tmp/bt/hp/out/Pistol_M9.blend"))
sc = bpy.context.window.scene
ob = next(o for o in sc.objects if o.type == 'ARMATURE' and o.name.startswith("Manny"))
mm = next(o for o in sc.objects if o.type == 'MESH' and o.parent == ob)

# ---- mesh ----
idx = np.nonzero(keep)[0]; remap = -np.ones(len(keep), int); remap[idx] = np.arange(len(idx))
me = bpy.data.meshes.new("SkinArms")
faces = [[int(remap[v]) for v in f if v >= 0] for f in F]
me.from_pydata([tuple(Q[i]) for i in idx], [], faces)
uv = me.uv_layers.new(name="UVOrig")
li = 0
for fi, f in enumerate(FT):
    for t in f:
        if t < 0: continue
        uv.data[li].uv = VT[t]; li += 1
me.validate(); me.update()
for p in me.polygons: p.use_smooth = True
sk = bpy.data.objects.new("SkinArms", me); sc.collection.objects.link(sk)
sk.parent = ob; sk.matrix_parent_inverse.identity(); sk.matrix_basis.identity()

# ---- weights: MPFB weights, with the arm/hand bone split onto Manny's twist and metacarpal bones ----
MV = np.array([v.co for v in mm.data.vertices])
gi = {g.index: g.name for g in mm.vertex_groups}
MW = {g.name: np.zeros(len(MV)) for g in mm.vertex_groups}
for v in mm.data.vertices:
    for g in v.groups: MW[gi[g.group]][v.index] = g.weight
bm = bmesh.new(); bm.from_mesh(mm.data); bm.verts.ensure_lookup_table(); bm.faces.ensure_lookup_table()
tree = BVHTree.FromBMesh(bm)
def manny_w_at(p, names):
    loc, n, fi, d = tree.find_nearest(Vector(p))
    if fi is None: return None
    vs = bm.faces[fi].verts
    dd = np.array([max((v.co - loc).length, 1e-4) for v in vs]); iw = (1 / dd) / (1 / dd).sum()
    return np.array([sum(iw[k] * MW.get(n_, np.zeros(len(MV)))[v.index] for k, v in enumerate(vs)) for n_ in names])
SPLIT = {}
for s in "lr":
    SPLIT["upperarm_" + s] = ["upperarm_" + s, "upperarm_twist_01_" + s, "upperarm_twist_02_" + s]
    SPLIT["lowerarm_" + s] = ["lowerarm_" + s, "lowerarm_twist_01_" + s, "lowerarm_twist_02_" + s]
    SPLIT["hand_" + s] = ["hand_" + s] + ["%s_metacarpal_%s" % (f, s) for f in ("index", "middle", "ring", "pinky")]
NV = len(Q)
WM = {b: np.zeros(NV) for b in ARM}
for b in ARM:
    if b in WJ:
        for vi, w in WJ[b]: WM[b][vi] = w
wsum = sum(WM.values())
final = {}
for b in ARM:
    w = WM[b] / np.maximum(wsum, 1e-6)
    if b in SPLIT:
        names = SPLIT[b]
        for vi in np.nonzero((w > 1e-4) & keep)[0]:
            r = manny_w_at(Q[vi], names)
            if r is None or r.sum() < 0.05: r = np.eye(len(names))[0]
            r = r / r.sum()
            for k, n_ in enumerate(names):
                final.setdefault(n_, {})[vi] = final.get(n_, {}).get(vi, 0) + w[vi] * r[k]
    else:
        for vi in np.nonzero((w > 1e-4) & keep)[0]:
            final.setdefault(b, {})[vi] = final.get(b, {}).get(vi, 0) + w[vi]
# soften the elbow: smooth the upper-arm / forearm weights over the surface so a sharp bend does not pinch
ELB = [n_ for n_ in final if n_.startswith(("upperarm", "lowerarm"))]
nk = len(idx)
Wk = {n_: np.zeros(nk) for n_ in ELB}
for n_ in ELB:
    for vi, w in final[n_].items(): Wk[n_][remap[vi]] = w
nbr = [set() for _ in range(nk)]
for f in faces:
    for a in f:
        nbr[a].update(f)
nbr = [np.array(sorted(s_ - {i})) for i, s_ in enumerate(nbr)]
tot = sum(Wk.values())
zone = tot > 0.5
for it in range(int(os.environ.get("ELBOW_SMOOTH", "8"))):
    new = {}
    for n_ in ELB:
        w = Wk[n_]; m = np.array([w[nb].mean() if len(nb) else w[i] for i, nb in enumerate(nbr)])
        new[n_] = np.where(zone, 0.5 * w + 0.5 * m, w)
    s_ = sum(new.values()); scale = np.where(s_ > 1e-6, tot / np.maximum(s_, 1e-6), 1.0)
    Wk = {n_: new[n_] * scale for n_ in ELB}
for n_ in ELB:
    final[n_] = {int(idx[k]): float(Wk[n_][k]) for k in np.nonzero(Wk[n_] > 1e-4)[0]}
for n_, d in final.items():
    g = sk.vertex_groups.new(name=n_)
    for vi, w in d.items(): g.add([int(remap[vi])], float(w), 'REPLACE')
mod = sk.modifiers.new("Armature", 'ARMATURE'); mod.object = ob
sub = sk.modifiers.new("Subsurf", 'SUBSURF'); sub.levels = 1; sub.render_levels = 1
print("SkinArms verts", len(me.vertices), "groups", len(sk.vertex_groups))

if os.environ.get("RENDER"):
    mat = bpy.data.materials.new("SkinPreview"); mat.use_nodes = True
    b = mat.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (0.62, 0.42, 0.33, 1); b.inputs["Roughness"].default_value = 0.5
    sk.data.materials.append(mat)
    sc.render.engine = 'CYCLES'; sc.cycles.samples = 24; sc.cycles.use_denoising = True
    sc.render.resolution_x, sc.render.resolution_y = 960, 540
    for name, hide in (("manny", False), ("skin", True)):
        mm.hide_render = hide; sk.hide_render = not hide
        for cam in ("EyeCam", "QCam"):
            sc.camera = sc.objects[cam]
            sc.render.filepath = "%s/prev_%s_%s.png" % (OUT, name, cam); bpy.ops.render.render(write_still=True)
if os.environ.get("SAVE"):
    bpy.ops.wm.save_as_mainfile(filepath=os.environ["SAVE"])
