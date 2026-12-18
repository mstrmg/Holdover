# Headless driver for the Glock-17-style pistol (Pistol_G17). Runs Blender in the background, never touching an open
# Blender window. Stages (each its own Blender process, so a dropped remote session can't kill a half-done step):
#   blender.exe -b --factory-startup -P run_g17_headless.py -- build    -> pistol_g17_build.blend, g17_rig.json, checks
#   blender.exe -b <pistol_g17_build.blend> -P run_g17_headless.py -- bake   -> textures, export\*.fbx, pistol_g17.blend
#   blender.exe -b <pistol_g17.blend> -P run_g17_headless.py -- render [names...]  -> renders\*.png (1920x1080)
#   blender.exe -b <pistol_g17_build.blend> -P run_g17_headless.py -- preview [names...] -> checks/renders\*.png (quick look)
#   blender.exe -b <blend> -P run_g17_headless.py -- ortho [prefix]  -> checks\<prefix>_right/left.png (then compare_g17.py)
# The shared libraries were written for an interactive session (unwrap looks for a 3D view, the bake runs on timers),
# so this file swaps in synchronous versions of those two helpers; everything else is the normal pipeline.
import bpy, json, math, os, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
_REL = os.path.normpath(os.path.join(HERE, "..", ".."))
# art folder: HOLDOVER_ART if set, this file's grandparent when it runs from art\tools\v2, else Miles's PC path
ART = os.environ.get("HOLDOVER_ART") or (_REL if os.path.normcase(HERE).endswith(os.path.normcase(os.path.join("art", "tools", "v2")))
                                         else r"D:\Claude area\Holdover\art")
sys.path.insert(0, os.path.join(ART, "tools", "pylibs"))           # shapely for holdover_lib2._fit
GUN = "Pistol_G17"
FOLDER = os.path.join(ART, "weapons", "pistol_g17")
TEX_DIR = os.path.join(FOLDER, "textures")
TEX_PREFIX = "T_Pistol_G17"
BUILD_BLEND = os.path.join(FOLDER, "pistol_g17_build.blend")
FINAL_BLEND = os.path.join(FOLDER, "pistol_g17.blend")
RIG_JSON = os.path.join(FOLDER, "g17_rig.json")
argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
STAGE = argv[0] if argv else "build"

def log(*a):
    print("[g17]", time.strftime("%H:%M:%S"), *a, flush=True)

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

def bake_sync(prefix, names, tex_dir, logkey, blend_save=True, res=2048):
    hb = bpy.app.driver_namespace["hb"]
    obs = lambda: [bpy.data.objects[n] for n in names]
    hb["triangulate"](obs()); hb["set_flat"](obs(), True)
    for chan, smp in (("ROUGH", 16), ("METAL", 8), ("COLOR", 24), ("AO", 16)):
        log("bake", chan, hb["bake_channel"](prefix, obs(), tex_dir, chan, smp, res), "s")
    hb["set_flat"](obs(), False)
    log("bake NORMAL", hb["bake_channel"](prefix, obs(), tex_dir, "NORMAL", 8, res), "s")
    hb["pack_textures"](prefix, tex_dir); log("packed")

def clear_scene():
    for o in list(bpy.data.objects): bpy.data.objects.remove(o, do_unlink=True)
    for c in list(bpy.data.collections): bpy.data.collections.remove(c)
    for me in list(bpy.data.meshes): bpy.data.meshes.remove(me)

def ortho_pair(prefix):
    """orthographic right/left renders framed exactly like the two reference photos (for compare_g17.py)"""
    hb2 = bpy.app.driver_namespace["hb2"]
    sc = bpy.context.scene; sc.render.engine = "CYCLES"; sc.cycles.device = "GPU"; sc.cycles.use_denoising = False
    out = os.path.join(FOLDER, "checks"); os.makedirs(out, exist_ok=True)
    # right photo 3826x2892 at 0.0645 mm/px, origin px (548, 515); left photo 3780x2996 at 0.0676, origin (3104, 743), mirrored
    S, OX, OZ, W, H = 0.0645, 548, 515, 3826, 2892
    hb2["ortho_shot"](os.path.join(out, prefix + "_right.png"), ((W/2 - OX)*S, 0, (OZ - H/2)*S), "right", W*S, (W//2, H//2), 4, True)
    S, OX, OZ, W, H = 0.0676, 3104, 743, 3780, 2996
    hb2["ortho_shot"](os.path.join(out, prefix + "_left.png"), ((OX - W/2)*S, 0, (OZ - H/2)*S), "left", W*S, (W//2, H//2), 4, True)

# ---------------------------------------------------------------- stages
def stage_build():
    clear_scene(); gpu(); load_libs()
    g = {"FRAME_JSON": os.path.join(HERE, "g17_frame.json"), "__name__": "build_g17_v2"}
    t = time.time()
    exec(compile(open(os.path.join(HERE, "build_g17_v2.py"), encoding="utf-8").read(), "build_g17_v2.py", "exec"), g)
    log("built in %.0f s" % (time.time() - t), g["RESULT"])
    rig = bpy.app.driver_namespace["rig_Pistol_G17"]
    json.dump({"bones": rig["bones"], "part_bone": rig["part_bone"]}, open(RIG_JSON, "w"), indent=1)
    hb = bpy.app.driver_namespace["hb"]
    names = list(rig["part_bone"])
    log("overlaps", hb["overlaps"](names))
    dims = {}
    for n in names:
        o = bpy.data.objects[n]; bb = [o.matrix_world @ __import__("mathutils").Vector(c) for c in o.bound_box]
        dims[n] = [round(min(v[i] for v in bb)*1000, 1) for i in range(3)] + [round(max(v[i] for v in bb)*1000, 1) for i in range(3)]
    log("bounds mm (min xyz, max xyz)", json.dumps(dims))
    bpy.ops.wm.save_as_mainfile(filepath=BUILD_BLEND)
    log("saved", BUILD_BLEND)
    ortho_pair("ortho")
    log("ortho renders done")

def stage_bake():
    gpu(); hb = load_libs()
    rig = json.load(open(RIG_JSON))
    g = {"GUN_PARTS": list(rig["part_bone"]), "TEX_PREFIX": TEX_PREFIX, "TEX_DIR": TEX_DIR, "LOGKEY": "bake_g17", "__name__": "finish_gun"}
    t = time.time()
    exec(compile(open(os.path.join(HERE, "finish_gun.py"), encoding="utf-8").read(), "finish_gun.py", "exec"), g)
    log("finish+bake in %.0f s" % (time.time() - t))
    bones = [(n, tuple(h), p, tuple(a)) for n, h, p, a in rig["bones"]]
    res = hb["export_gun"](GUN, rig["part_bone"], bones, ["Magazine", "MagFollower"], {}, FOLDER,
                           bpy.data.materials["M_Pistol_G17"], TEX_PREFIX, mag_obj="MagRef")
    log("exported", res)
    bpy.ops.wm.save_as_mainfile(filepath=FINAL_BLEND)
    log("saved", FINAL_BLEND)

VIEWS = {
    # name: (camera location m, target m, lens mm)
    "left":        ((0.095, 0.80, -0.056), (0.095, 0, -0.056), 85),
    "right":       ((0.095, -0.80, -0.056), (0.095, 0, -0.056), 85),
    "left_34":     ((0.47, 0.52, 0.10), (0.092, 0, -0.050), 85),
    "right_34":    ((0.47, -0.52, 0.10), (0.092, 0, -0.050), 85),
    "top":         ((0.095, 0.0005, 0.80), (0.095, 0, -0.03), 85),
    "rear_34":     ((-0.40, -0.40, 0.20), (0.080, 0, -0.050), 85),
    "close_serrations": ((0.075, -0.175, 0.050), (0.026, 0, 0.0), 100),
    "close_sights_rear": ((-0.150, -0.030, 0.045), (0.010, 0, 0.012), 135),
    "close_front_sight": ((0.255, -0.060, 0.050), (0.172, 0, 0.011), 135),
    "close_rail":  ((0.280, -0.130, -0.080), (0.160, 0, -0.018), 100),
    "close_grip":  ((0.045, -0.250, -0.060), (0.028, 0, -0.075), 100),
    "close_grip_left": ((0.045, 0.250, -0.060), (0.028, 0, -0.075), 100),
    "close_marking_left": ((0.100, 0.150, 0.010), (0.098, 0, -0.002), 120),
    "close_marking_right": ((0.090, -0.150, 0.000), (0.086, 0, -0.008), 120),
    "close_controls_left": ((0.085, 0.230, -0.030), (0.075, 0, -0.025), 100),
    "front":       ((0.75, 0.0, 0.01), (0.10, 0, -0.03), 85),
    "sight_picture": ((-0.30, 0.0, 0.0193), (0.1725, 0, 0.01335), 200),       # eye on the line rear-sight top to front-sight top
}

def stage_render(names, folder=FOLDER, samples=96):
    gpu(); hb = load_libs()
    sc = bpy.context.scene; vl = bpy.context.view_layer
    src = bpy.data.collections.get("G17"); exp = bpy.data.collections.get("EXPORT_" + GUN)
    use_export = exp is not None and bpy.data.objects.get("SK_" + GUN) is not None
    if use_export:
        vl.layer_collection.children[exp.name].hide_viewport = False
        for o in exp.objects:
            o.hide_render = not o.name.startswith("SK_")            # the SM_ magazine copy stays hidden: SK_ already has the mag
            o.hide_set(False)
        src.hide_render = True
    for c in ("_cutters",):
        if bpy.data.collections.get(c): bpy.data.collections[c].hide_render = True
    hb["setup_preview"]((0.09, 0, -0.055))
    sc.render.film_transparent = False
    for n in names or list(VIEWS):
        loc, tgt, lens = VIEWS[n]
        t = time.time(); hb["shoot"](folder, n, loc, tgt, lens, samples)
        log("render", n, "%.0f s" % (time.time() - t))

if STAGE == "build": stage_build()
elif STAGE == "bake": stage_bake()
elif STAGE == "render": stage_render(argv[1:])
elif STAGE == "preview": stage_render(argv[1:] or ["right_34", "left_34", "rear_34", "close_serrations", "front"], os.path.join(FOLDER, "checks"), 32)
elif STAGE == "ortho":
    gpu(); load_libs(); ortho_pair(argv[1] if len(argv) > 1 else "ortho")
log("stage", STAGE, "finished")
