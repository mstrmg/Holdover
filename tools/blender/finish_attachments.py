# Unwrap, bake (2K) and export the gun attachments built by build_attachments.py.
#
# Run after build_attachments.py in the same Blender session (or headless with the bpy module):
#   ATT_ROOT  folder that receives export/ and textures/ (default: <repo>/../art/attachments)
#
# Three texture sets, each 2048 px (project rule): T_Att_Optics (3 optics), T_Att_Mounts (5 mounts), T_Att_Sups
# (5 suppressors). Lens objects are not baked: they keep their material names (Lens_Dot, Lens_Clear, Lens_Scope,
# Lens_Objective) as material slots, and the game puts its own lens materials there.
#
# Output (export/): SM_<asset>.fbx for every ATT_<asset> collection, T_Att_<set>_BaseColor/ORM/Normal.png.
# Exports are forward X, up Z, 1 Blender m = 100 UU, like the guns.
import bpy, bmesh, math, os, shutil, time
from mathutils import Matrix

hb = bpy.app.driver_namespace["hb"]
LENS = {"Lens_Dot", "Lens_Clear", "Lens_Scope", "Lens_Objective"}
HERE = os.path.dirname(os.path.abspath(__file__)) if "__file__" in globals() else os.getcwd()
ROOT = os.environ.get("ATT_ROOT") or os.path.normpath(os.path.join(HERE, "..", "..", "..", "art", "attachments"))
EXP = os.path.join(ROOT, "export"); TEX = os.path.join(ROOT, "textures")
os.makedirs(EXP, exist_ok=True); os.makedirs(TEX, exist_ok=True)
SETS = {"Optics": "ATT_Opt_", "Mounts": "ATT_Mount_", "Sups": "ATT_Sup_"}
RES = int(os.environ.get("ATT_RES", "2048"))
LOG = []

def log(*a):
    s = " ".join(str(x) for x in a); LOG.append(s); print("[finish_attachments]", s, flush=True)

def is_lens(o):
    mats = {s.material.name for s in o.material_slots if s.material}
    return bool(mats) and mats <= LENS

def collections(prefix):
    return [c for c in bpy.data.collections if c.name.startswith(prefix)]

def prepare(o):
    """bake live modifiers in, clean degenerate faces, mark sharp edges again (same steps as the guns' finish)"""
    for m in [m for m in o.modifiers if m.type != "WEIGHTED_NORMAL"]:
        with bpy.context.temp_override(object=o, active_object=o):
            bpy.ops.object.modifier_apply(modifier=m.name)
    bm = bmesh.new(); bm.from_mesh(o.data)
    bmesh.ops.dissolve_degenerate(bm, dist=1e-5, edges=bm.edges)
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.calc_area() < 1e-11], context="FACES_ONLY")
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    bm.to_mesh(o.data); bm.free()
    hb["kill_slivers"](o.data)
    o.data.set_sharp_from_angle(angle=math.radians(50))
    while o.data.uv_layers: o.data.uv_layers.remove(o.data.uv_layers[0])
    o.data.uv_layers.new(name="UVMap")

def unwrap(obs, margin=0.004, angle=66):
    """smart UV project + pack, without a 3D view (works headless)"""
    vl = bpy.context.view_layer
    for o in vl.objects: o.select_set(False)
    for o in obs: o.hide_set(False); o.select_set(True)
    vl.objects.active = obs[0]
    with bpy.context.temp_override(active_object=obs[0], object=obs[0], selected_objects=obs, selected_editable_objects=obs):
        bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.uv.smart_project(angle_limit=math.radians(angle), island_margin=0.0, area_weight=0.0, correct_aspect=True, scale_to_bounds=False)
        bpy.ops.uv.select_all(action="SELECT"); bpy.ops.uv.average_islands_scale()
        bpy.ops.uv.pack_islands(udim_source="CLOSEST_UDIM", rotate=True, margin_method="FRACTION", margin=margin)
        bpy.ops.object.mode_set(mode="OBJECT")

def bake_set(name, prefix):
    cols = collections(prefix)
    body = [o for c in cols for o in c.objects if o.type == "MESH" and not is_lens(o)]
    lens = [o for c in cols for o in c.objects if o.type == "MESH" and is_lens(o)]
    log(name, "body parts", len(body), "lens parts", len(lens))
    for o in body + lens: prepare(o)
    unwrap(body)
    for o in lens:  # lenses get a simple planar map (their materials don't use it)
        unwrap([o], 0.01)
    tp = "T_Att_" + name
    hb["triangulate"](body); hb["set_flat"](body, True)
    for chan, smp in (("ROUGH", 16), ("METAL", 8), ("COLOR", 24), ("AO", 16)):
        log(tp, chan, hb["bake_channel"](tp, body, TEX, chan, smp, RES), "s")
    hb["set_flat"](body, False)
    log(tp, "NORMAL", hb["bake_channel"](tp, body, TEX, "NORMAL", 8, RES), "s")
    hb["pack_textures"](tp, TEX)
    mat = bpy.data.materials["M_" + tp[2:]]
    for suf in ("BaseColor", "ORM", "Normal"):
        f = "%s_%s.png" % (tp, suf); shutil.copy2(os.path.join(TEX, f), os.path.join(EXP, f))
    return cols, mat

def export_asset(col, body_mat):
    """one static mesh per collection: every part joined, body faces on the baked material, lens faces keep theirs"""
    vl = bpy.context.view_layer; dg = bpy.context.evaluated_depsgraph_get()
    copies = []
    for o in [o for o in col.objects if o.type == "MESH"]:
        hb["finish"](o)
        t = o.modifiers.new("_tri", "TRIANGULATE"); t.keep_custom_normals = True; t.min_vertices = 4
        dg = bpy.context.evaluated_depsgraph_get()
        me = bpy.data.meshes.new_from_object(o.evaluated_get(dg), preserve_all_data_layers=True, depsgraph=dg)
        o.modifiers.remove(t); me.transform(o.matrix_world)
        if not is_lens(o):
            me.materials.clear(); me.materials.append(body_mat)
            for p in me.polygons: p.material_index = 0
        cp = bpy.data.objects.new("x_" + o.name, me); bpy.context.scene.collection.objects.link(cp); copies.append(cp)
    with bpy.context.temp_override(active_object=copies[0], selected_editable_objects=copies, selected_objects=copies):
        bpy.ops.object.join()
    ob = copies[0]; nm = "SM_" + col.name[4:]; ob.name = nm; ob.data.name = nm
    for o in vl.objects: o.select_set(False)
    ob.select_set(True); vl.objects.active = ob
    path = os.path.join(EXP, nm + ".fbx")
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={"MESH"}, apply_scale_options="FBX_SCALE_ALL",
        axis_forward="X", axis_up="Z", mesh_smooth_type="FACE", use_tspace=True, path_mode="STRIP", use_mesh_modifiers=True)
    slots = [s.material.name for s in ob.material_slots if s.material]
    log("exported", nm, len(ob.data.polygons), "tris", slots)
    bpy.data.objects.remove(ob, do_unlink=True)

t0 = time.time()
for name, prefix in SETS.items():
    cols, mat = bake_set(name, prefix)
    for c in cols: export_asset(c, mat)
log("all done in", round(time.time() - t0), "s ->", EXP)
