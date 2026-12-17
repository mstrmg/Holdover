# Stripper clips with their rounds for the fixed-magazine rifles (2026-12-17):
#   SM_Rifle_Mosin_ClipLoaded.fbx  5 x 7.62x54R, SM_Rifle_SKS_ClipLoaded.fbx  10 x 7.62x39
#   SM_Rifle_SKS_Clip.fbx          the empty SKS clip again, at its real length: the first one was 66 mm long, but ten
#                                  7.62x39 rounds lie side by side in one slightly curved row of about 115 mm
# Headless, with holdover_lib.py and holdover_lib2.py next to it (an open Blender window is never touched):
#   blender.exe -b --factory-startup -P build_loaded_clips.py [-- preview]
# Run it again after any "bake" of Rifle_SKS with run_gun_headless.py, which writes the old short empty clip.
# Axes as SM_<Gun>_Clip: X forward (bullets), Z up along the clip, origin at the bottom end, on the plate's front face.
# Material slots are named for import_guns.py's plain materials (Steel, Brass, Copper, Lacquer). No markings.
import bpy, bmesh, math, os, sys
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree
HERE = os.path.dirname(os.path.abspath(__file__)); _REL = os.path.normpath(os.path.join(HERE, "..", ".."))
ART = os.environ.get("HOLDOVER_ART") or (_REL if os.path.normcase(HERE).endswith(os.path.normcase(os.path.join("art", "tools", "v2")))
                                         else "D:/Claude area/Holdover/art")
sys.path.insert(0, os.path.join(ART, "tools", "pylibs"))
for o in list(bpy.data.objects): bpy.data.objects.remove(o, do_unlink=True)
for f in ("holdover_lib.py", "holdover_lib2.py"):
    exec(compile(open(os.path.join(HERE, f), encoding="utf-8").read(), f, "exec"), {"__name__": f[:-3]})
hb = bpy.app.driver_namespace["hb"]; hb2 = bpy.app.driver_namespace["hb2"]; MM = hb["MM"]
G = hb["coll"]("Clips"); CUT = hb["coll"]("_cutters"); SEG = 20


def round_mesh(name, case, bullet, case_mat, bullet_mat):
    return hb["join"](name, [hb["lathe"](name, case, G, case_mat, SEG), hb["lathe"](name + "_b", bullet, G, bullet_mat, SEG)])


def sweep(name, section, frames, mat):
    """a closed (x, y) section carried along a list of matrices (mm)"""
    bm = bmesh.new(); R = [[bm.verts.new((m @ Vector((x, y, 0)))*MM) for x, y in section] for m in frames]; n = len(section)
    for a, b in zip(R, R[1:]):
        for i in range(n): bm.faces.new((a[i], a[(i + 1) % n], b[(i + 1) % n], b[i]))
    bm.faces.new(R[0]); bm.faces.new(R[-1]); bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return hb["new_obj"](name, bm, G, mat)


def place(src, name, m):
    ob = src.copy(); ob.data = src.data.copy(); ob.name = name; G.objects.link(ob)
    t = m.copy(); t.translation = t.translation*MM; ob.data.transform(t); return ob


def cut_windows(clip, frames):
    """the open window near each end of the plate"""
    cs = []
    for k, m in enumerate(frames):
        c = hb["box"]("c_win%d" % k, -3, 1, -3.2, 3.2, -2.2, 2.2, CUT); t = m.copy(); t.translation = t.translation*MM; c.data.transform(t); cs.append(c)
    hb2["boolean"](clip, cs)


def hits(obs):
    T = []
    for o in obs:
        bm = bmesh.new(); bm.from_mesh(o.data); bmesh.ops.triangulate(bm, faces=bm.faces[:]); T.append(BVHTree.FromBMesh(bm)); bm.free()
    return [(obs[i].name, obs[j].name, len(T[i].overlap(T[j]))) for i in range(len(obs)) for j in range(i + 1, len(obs)) if T[i].overlap(T[j])]


def export(name, parts, folder):
    """join copies of the parts into one triangulated mesh and write it like export_gun() does"""
    dg = bpy.context.evaluated_depsgraph_get(); cs = []
    for p in parts:
        me = bpy.data.meshes.new_from_object(p.evaluated_get(dg), preserve_all_data_layers=True, depsgraph=dg); c = bpy.data.objects.new("x_" + p.name, me); G.objects.link(c); cs.append(c)
    ob = hb["join"](name, cs) if len(cs) > 1 else cs[0]
    ob.name = name; ob.data.name = name
    bm = bmesh.new(); bm.from_mesh(ob.data); bmesh.ops.triangulate(bm, faces=bm.faces[:]); bm.to_mesh(ob.data); bm.free()
    hb["finish"](ob, 35)
    for o in bpy.context.view_layer.objects: o.select_set(False)
    ob.select_set(True); bpy.context.view_layer.objects.active = ob
    path = os.path.join(ART, "weapons", folder, "export", name + ".fbx")
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={"MESH"}, apply_scale_options="FBX_SCALE_ALL", axis_forward="X", axis_up="Z",
                             add_leaf_bones=False, bake_anim=False, mesh_smooth_type="FACE", use_tspace=True, path_mode="STRIP", use_mesh_modifiers=True)
    lo = [min(v.co[i] for v in ob.data.vertices)*1000 for i in range(3)]; hi = [max(v.co[i] for v in ob.data.vertices)*1000 for i in range(3)]
    print("[clips]", name, "tris", len(ob.data.polygons), "slots", [m.name for m in ob.data.materials], "mm", [round(v, 1) for v in lo], [round(v, 1) for v in hi], "->", path, flush=True)
    ob.hide_render = True
    return ob


# ---------------- Mosin: 5 rounds, straight clip ----------------
brass = hb["plain_mat"]("Mosin_Brass", (0.80, 0.58, 0.28), 1.0, 0.28); copper = hb["plain_mat"]("Mosin_Copper", (0.72, 0.36, 0.20), 1.0, 0.32)
steel = hb["plain_mat"]("Mosin_ClipSteel", (0.05, 0.05, 0.055), 0.3, 0.45)
r54 = round_mesh("r54", [(0, 0.01), (0, 6.9), (0.3, 7.2), (1.3, 7.2), (1.6, 6.9), (1.7, 6.25), (42.0, 5.85), (45.6, 4.3), (53.6, 4.25), (53.6, 0.01)],
                 [(53.5, 0.01), (53.5, 3.96), (60.0, 3.9), (68.0, 3.2), (74.0, 1.8), (77.0, 0.01)], brass, copper)
SEC_M = [(-1.2, -8.4), (3.2, -8.4), (3.2, -6.6), (2.4, -6.6), (2.4, -7.6), (0.0, -7.6), (0.0, 7.6), (2.4, 7.6), (2.4, 6.6), (3.2, 6.6), (3.2, 8.4), (-1.2, 8.4)]
mclip = sweep("MosinClip", SEC_M, [Matrix.Translation((0, 0, z)) for z in (0.0, 62.0)], steel)                # the same clip as SM_Rifle_Mosin_Clip
# The rims are wider than the spacing, so each sits in front of the one below (it must not catch on it when it is pushed
# down) and the rounds point up a few degrees.
PITCH, TILT = 13.65, math.radians(6.9)                                                                        # the end rims stand 3 mm past the 62 mm clip
mrounds = [place(r54, "Mosin_round%d" % i, Matrix.Translation((0.8, 0, 31.0 + (i - 2)*PITCH)) @ Matrix.Rotation(-TILT, 4, "Y")) for i in range(5)]

# ---------------- SKS: 10 rounds, curved clip ----------------
lacq = hb["plain_mat"]("SKS_Lacquer", (0.28, 0.24, 0.14), 0.8, 0.4); copper2 = hb["plain_mat"]("SKS_Copper", (0.72, 0.36, 0.20), 1.0, 0.32)
steel2 = hb["plain_mat"]("SKS_ClipSteel", (0.05, 0.05, 0.055), 0.3, 0.45)
r39 = round_mesh("r39", [(0, 0.01), (0, 5.3), (0.3, 5.6), (1.5, 5.6), (1.6, 4.6), (2.6, 4.6), (2.9, 5.6), (30.0, 5.0), (31.5, 4.6), (35.0, 4.35), (38.6, 4.3), (38.6, 0.01)],
                 [(38.5, 0.01), (38.5, 3.95), (44.0, 3.9), (52.0, 3.0), (55.0, 1.4), (56.0, 0.01)], lacq, copper2)
P39 = 11.4; RAD = 30.0/(1 - 10.1/P39); LEN = 10*P39 + 3.0                                                # the cases taper, so touching rounds fan into an arc
XEND = RAD - RAD*math.cos(LEN/2/RAD); ZEND = RAD*math.sin(LEN/2/RAD)
def arc(s):
    """frame on the plate's front face, s mm along the clip from its middle: X forward, square to the curve"""
    a = s/RAD; return Matrix.Translation((RAD - RAD*math.cos(a) - XEND, 0, RAD*math.sin(a) + ZEND)) @ Matrix.Rotation(a, 4, "Y")
SEC_S = [(-1.0, -6.9), (2.5, -6.9), (2.5, -4.9), (1.7, -4.9), (1.7, -5.9), (0.0, -5.9), (0.0, 5.9), (1.7, 5.9), (1.7, 4.9), (2.5, 4.9), (2.5, 6.9), (-1.0, 6.9)]
sclip = sweep("SKSClip", SEC_S, [arc(-LEN/2 + LEN*i/16) for i in range(17)], steel2)
srounds = [place(r39, "SKS_round%d" % i, arc((i - 4.5)*P39) @ Matrix.Translation((0.12, 0, 0))) for i in range(10)]
print("[clips] touching parts, Mosin:", hits([mclip] + mrounds) or "none", "SKS:", hits([sclip] + srounds) or "none", flush=True)
cut_windows(mclip, [Matrix.Translation((0, 0, z)) for z in (6.0, 56.0)]); cut_windows(sclip, [arc(-LEN/2 + 6), arc(LEN/2 - 6)])
for o in [mclip, sclip] + mrounds + srounds: hb["finish"](o, 35)
for o in (r54, r39): o.hide_render = True
for o in CUT.objects: o.hide_render = True

export("SM_Rifle_Mosin_ClipLoaded", [mclip] + mrounds, "rifle_mosin")
export("SM_Rifle_SKS_ClipLoaded", [sclip] + srounds, "rifle_sks")
export("SM_Rifle_SKS_Clip", [sclip], "rifle_sks")

if "preview" in sys.argv:
    out = os.path.join(ART, "weapons", "rifle_mosin", "checks", "clips"); os.makedirs(os.path.join(out, "renders"), exist_ok=True)
    for o in [sclip] + srounds: o.data.transform(Matrix.Translation((0, -0.11, 0)))
    hb["setup_preview"]((0.03, -0.05, 0.05)); bpy.context.scene.render.film_transparent = False
    for n, loc, tgt, lens in (("side", (0.03, -0.55, 0.055), (0.03, 0.0, 0.055), 80), ("quarter", (0.30, -0.38, 0.17), (0.02, -0.055, 0.045), 70), ("back", (-0.36, -0.22, 0.13), (0.0, -0.055, 0.05), 70)):
        hb["shoot"](out, n, loc, tgt, lens, 48)
print("[clips] done", flush=True)
