# Headless driver for the rifles (same pipeline as run_g17_headless.py, gun settings in guns_headless.json).
# Every stage is its own background Blender process; an open Blender window is never touched.
#   blender.exe -b --factory-startup -P run_gun_headless.py -- <GunId> build     -> <gun>_build.blend, <gun>_rig.json, checks
#   blender.exe -b <folder>\<gun>_build.blend -P run_gun_headless.py -- <GunId> bake    -> textures, export\*.fbx, <gun>.blend
#   blender.exe -b <folder>\<gun>.blend -P run_gun_headless.py -- <GunId> render [views]  -> renders\*.png (1920x1080)
#   blender.exe -b <folder>\<gun>_build.blend -P run_gun_headless.py -- <GunId> preview [views] -> checks\renders\*.png
# The build script must leave bpy.app.driver_namespace["rig_<GunId>"] = {"bones": [...], "part_bone": {...}}.
import bpy, json, math, os, sys, time
from mathutils import Vector
HERE = os.path.dirname(os.path.abspath(__file__))
_REL = os.path.normpath(os.path.join(HERE, "..", ".."))
# art folder: HOLDOVER_ART if set, this file's grandparent when it runs from art\tools\v2, else Miles's PC path
ART = os.environ.get("HOLDOVER_ART") or (_REL if os.path.normcase(HERE).endswith(os.path.normcase(os.path.join("art", "tools", "v2")))
                                         else r"D:\Claude area\Holdover\art")
sys.path.insert(0, os.path.join(ART, "tools", "pylibs"))
argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
GUN = argv[0]; STAGE = argv[1] if len(argv) > 1 else "build"; EXTRA = argv[2:]
CFG = json.load(open(os.path.join(HERE, "guns_headless.json"), encoding="utf-8"))[GUN]
FOLDER = os.path.join(ART, "weapons", CFG["folder"])
TEX_DIR = os.path.join(FOLDER, "textures")
BUILD_BLEND = os.path.join(FOLDER, CFG["folder"] + "_build.blend")
FINAL_BLEND = os.path.join(FOLDER, CFG["folder"] + ".blend")
RIG_JSON = os.path.join(FOLDER, CFG["folder"] + "_rig.json")

def log(*a):
    print("[gun]", time.strftime("%H:%M:%S"), *a, flush=True)

def gpu():
    try:
        p = bpy.context.preferences.addons["cycles"].preferences
        for kind in ("HIP", "CUDA", "OPTIX", "ONEAPI", "METAL"):
            try:
                p.compute_device_type = kind
            except TypeError:
                continue
            p.get_devices()
            devs = [d for d in p.devices if d.type == kind]
            if devs:
                for d in p.devices: d.use = d.type == kind
                log("GPU", kind, [d.name for d in devs]); return True
    except Exception as e:
        log("GPU setup failed", repr(e))
    log("no GPU found, rendering on the CPU"); return False

def load_libs():
    for f in ("holdover_lib.py", "holdover_lib2.py"):
        exec(compile(open(os.path.join(HERE, f), encoding="utf-8").read(), f, "exec"), {"__name__": f[:-3]})
    hb = bpy.app.driver_namespace["hb"]
    hb["unwrap"] = unwrap_headless; hb["bake_queue"] = bake_sync
    return hb

def unwrap_headless(obs, margin=0.003, angle=50):
    vl = bpy.context.view_layer
    for o in vl.objects: o.select_set(False)
    for o in obs:
        o.hide_set(False); o.select_set(True)
        if not o.data.uv_layers: o.data.uv_layers.new(name="UVMap")
    vl.objects.active = obs[0]
    bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(angle), island_margin=0.0, area_weight=0.0, correct_aspect=True, scale_to_bounds=False)
    bpy.ops.uv.select_all(action="SELECT"); bpy.ops.uv.average_islands_scale()
    bpy.ops.uv.pack_islands(udim_source="CLOSEST_UDIM", rotate=True, margin_method="FRACTION", margin=margin)
    bpy.ops.object.mode_set(mode="OBJECT")

def crisp_flats(ob, min_mm2=20.0):
    """mark the rims of big flat faces sharp: thin bevel triangles otherwise tilt their corner normals and the shading shows a crease"""
    import bmesh
    bm = bmesh.new(); bm.from_mesh(ob.data); seen = set(); n = 0
    for f0 in bm.faces:
        if f0 in seen: continue
        reg, todo = {f0}, [f0]
        while todo:
            for e in todo.pop().edges:
                for g in e.link_faces:
                    if g not in reg and g.normal.dot(f0.normal) > 0.99996: reg.add(g); todo.append(g)
        seen |= reg
        if sum(f.calc_area() for f in reg)*1e6 < min_mm2: continue
        for f in reg:
            for e in f.edges:
                if any(g not in reg and g.normal.dot(f0.normal) < 0.956 for g in e.link_faces): e.smooth = False; n += 1   # over 17 degrees
    bm.to_mesh(ob.data); bm.free(); ob.data.update(); return n

def bake_sync(prefix, names, tex_dir, logkey, blend_save=True, res=2048):
    hb = bpy.app.driver_namespace["hb"]
    obs = lambda: [bpy.data.objects[n] for n in names]
    hb["triangulate"](obs())
    for n in CFG.get("crisp", []): log("crisp edges", n, crisp_flats(bpy.data.objects[n]))
    hb["set_flat"](obs(), True)
    for chan, smp in (("ROUGH", 16), ("METAL", 8), ("COLOR", 24), ("AO", 16)):
        log("bake", chan, hb["bake_channel"](prefix, obs(), tex_dir, chan, smp, res), "s")
    hb["set_flat"](obs(), False)
    log("bake NORMAL", hb["bake_channel"](prefix, obs(), tex_dir, "NORMAL", 8, res), "s")
    hb["pack_textures"](prefix, tex_dir); log("packed")

def clear_scene():
    for o in list(bpy.data.objects): bpy.data.objects.remove(o, do_unlink=True)
    for c in list(bpy.data.collections): bpy.data.collections.remove(c)
    for me in list(bpy.data.meshes): bpy.data.meshes.remove(me)

def ortho_shots():
    """orthographic renders framed like each reference photo (level, at the photo's scale); compare_gun.py tilts and diffs them"""
    hb2 = bpy.app.driver_namespace["hb2"]
    sc = bpy.context.scene; sc.render.engine = "CYCLES"; sc.cycles.device = "GPU"; sc.cycles.use_denoising = False
    out = os.path.join(FOLDER, "checks"); os.makedirs(out, exist_ok=True)
    for ph in CFG["photos"]:
        S, OX, OZ, W, H = ph["S"], ph["OX"], ph["OZ"], ph["W"], ph["H"]
        cx = (W/2 - OX)*S if ph["side"] == "right" else (OX - W/2)*S
        hb2["ortho_shot"](os.path.join(out, "ortho_%s.png" % ph["side"]), (cx, 0, (OZ - H/2)*S), ph["side"], W*S, (int(W*ph.get("render_scale", 0.5)), int(H*ph.get("render_scale", 0.5))), 4, True)

def stage_build():
    clear_scene(); gpu(); load_libs()
    g = {"FRAME_JSON": os.path.join(HERE, CFG["frame"]), "__name__": CFG["build"][:-3]}
    t = time.time()
    exec(compile(open(os.path.join(HERE, CFG["build"]), encoding="utf-8").read(), CFG["build"], "exec"), g)
    log("built in %.0f s" % (time.time() - t), g.get("RESULT"))
    rig = bpy.app.driver_namespace["rig_" + GUN]
    json.dump({"bones": rig["bones"], "part_bone": rig["part_bone"]}, open(RIG_JSON, "w"), indent=1)
    hb = bpy.app.driver_namespace["hb"]
    names = list(rig["part_bone"])
    log("overlaps", hb["overlaps"](names))
    lo = [1e9]*3; hi = [-1e9]*3; dims = {}
    for n in names:
        o = bpy.data.objects[n]; bb = [o.matrix_world @ Vector(c) for c in o.bound_box]
        dims[n] = [round(min(v[i] for v in bb)*1000, 1) for i in range(3)] + [round(max(v[i] for v in bb)*1000, 1) for i in range(3)]
        for i in range(3): lo[i] = min(lo[i], dims[n][i]); hi[i] = max(hi[i], dims[n][i + 3])
    log("bounds mm (min xyz, max xyz)", json.dumps(dims))
    log("overall mm", lo, hi, "size", [round(hi[i] - lo[i], 1) for i in range(3)])
    bpy.ops.wm.save_as_mainfile(filepath=BUILD_BLEND)
    log("saved", BUILD_BLEND)
    ortho_shots(); log("ortho renders done")

def stage_bake():
    gpu(); hb = load_libs()
    rig = json.load(open(RIG_JSON))
    g = {"GUN_PARTS": list(rig["part_bone"]), "TEX_PREFIX": CFG["tex"], "TEX_DIR": TEX_DIR, "LOGKEY": "bake", "__name__": "finish_gun"}
    t = time.time()
    exec(compile(open(os.path.join(HERE, "finish_gun.py"), encoding="utf-8").read(), "finish_gun.py", "exec"), g)
    log("finish+bake in %.0f s" % (time.time() - t))
    bones = [(n, tuple(h), p, tuple(a)) for n, h, p, a in rig["bones"]]
    res = hb["export_gun"](GUN, rig["part_bone"], bones, CFG["mag_parts"], CFG["statics"], FOLDER,
                           bpy.data.materials["M_" + CFG["tex"][2:]], CFG["tex"], mag_obj=CFG["mag_obj"])
    log("exported", res)
    bpy.ops.wm.save_as_mainfile(filepath=FINAL_BLEND)
    log("saved", FINAL_BLEND)

def stage_render(names, folder=FOLDER, samples=96):
    gpu(); hb = load_libs()
    sc = bpy.context.scene; vl = bpy.context.view_layer
    src = bpy.data.collections.get(CFG["coll"]); exp = bpy.data.collections.get("EXPORT_" + GUN)
    if exp is not None and bpy.data.objects.get("SK_" + GUN) is not None:
        vl.layer_collection.children[exp.name].hide_viewport = False
        for o in exp.objects:
            o.hide_render = not o.name.startswith("SK_")            # loose copies (mag, clip, ammo) stay hidden
            o.hide_set(False)
        src.hide_render = True
    else:
        for n in CFG["statics"].values():
            if bpy.data.objects.get(n): bpy.data.objects[n].hide_render = True
    if bpy.data.collections.get("_cutters"): bpy.data.collections["_cutters"].hide_render = True
    hb["setup_preview"](tuple(CFG["preview_target"]))
    sc.render.film_transparent = False
    for n in names or list(CFG["views"]):
        loc, tgt, lens = CFG["views"][n]
        t = time.time(); hb["shoot"](folder, n, tuple(loc), tuple(tgt), lens, samples)
        log("render", n, "%.0f s" % (time.time() - t))

if STAGE == "build": stage_build()
elif STAGE == "bake": stage_bake()
elif STAGE == "render": stage_render(EXTRA)
elif STAGE == "preview": stage_render(EXTRA or ["right_34", "left_34", "close_action", "rear_34"], os.path.join(FOLDER, "checks"), 32)
elif STAGE == "ortho":
    gpu(); load_libs(); ortho_shots()
log("stage", STAGE, "finished")
