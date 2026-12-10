import bpy, sys, os, math, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import scene as SC, solver as SV
GUN = os.environ.get("GUN", "1911"); HOLD = os.environ.get("HOLD", "Pistol_1911")
READY = {"Pistol_1911": dict(grip=(32, 6, -18), yaw=-2, pitch=-5), "Rifle_AK": dict(grip=(24, 10, -24), yaw=-3, pitch=-5)}[HOLD]
cases = json.loads(os.environ.get("CASES", '[["aim",0,0],["aim",-45,0],["ready",-45,0]]'))
OUT = os.environ.get("OUT", "/tmp/work/sim/out"); os.makedirs(OUT, exist_ok=True)
RES = tuple(json.loads(os.environ.get("RES", "[960,540]")))
SV.CROSS['on'] = bool(int(os.environ.get('CROSSFIX','0')))
SV.CROSS.update(json.loads(os.environ.get('CROSSOPT','{}')))
bpy.ops.wm.read_factory_settings(use_empty=True)
arm = SC.load_skin()
skin = [o for o in bpy.data.objects if o.type == 'MESH'][0]
arm.name = "root"
SC.skin_material(skin, SC.SKIN_TEX)
if os.environ.get("BODY"):
    exec(open(os.environ["BODY"]).read())
gun = SC.load_gun(GUN)
d, CS0, G0, eye = SC.hold_pose(arm, HOLD)
SC.setup_render(RES, int(os.environ.get("SAMPLES", "16")))
for mode, pitch, lean in cases:
    CS, G, info = SV.solve(arm, CS0, G0, eye, pitch, mode, lean, READY)
    SC.apply_pose(arm, CS); SC.place_gun(gun, G)
    SC.eye_camera(eye, pitch)
    tag = "%s_%s_p%d_l%d%s" % (HOLD, mode, -pitch, int(lean * 100), "_x" if SV.CROSS["on"] else "")
    print("INFO", tag, {k: (round(v, 2) if isinstance(v, float) else tuple(round(x, 1) for x in v)) for k, v in info.items()})
    bpy.context.scene.render.filepath = "%s/%s.png" % (OUT, tag)
    bpy.ops.render.render(write_still=True)
    if os.environ.get("SIDE"):
        cam = SC.side_camera(eye + SC.Vector((0, -25, -30)), eye + SC.Vector((-140, -60, -10)))
        bpy.context.scene.camera = cam
        bpy.context.scene.render.filepath = "%s/%s_side.png" % (OUT, tag); bpy.ops.render.render(write_still=True)
        bpy.data.objects.remove(cam)
    if os.environ.get("FRONT"):
        cam = SC.side_camera(eye + SC.Vector((0, 10, -60)), eye + SC.Vector((-120, -180, -20)), 30)
        bpy.context.scene.camera = cam
        bpy.context.scene.render.filepath = "%s/%s_front.png" % (OUT, tag); bpy.ops.render.render(write_still=True)
        bpy.data.objects.remove(cam)
    if os.environ.get("SHOULDER"):
        cam = SC.side_camera(eye + SC.Vector((-14, 5, -12)), eye + SC.Vector((-60, -60, 10)), 40)
        bpy.context.scene.camera = cam
        bpy.context.scene.render.filepath = "%s/%s_shoulder.png" % (OUT, tag); bpy.ops.render.render(write_still=True)
        bpy.data.objects.remove(cam)
    if os.environ.get("TOP"):
        cam = SC.side_camera(eye + SC.Vector((0, -30, -25)), eye + SC.Vector((0, -32, 120)), 28)
        bpy.context.scene.camera = cam
        bpy.context.scene.render.filepath = "%s/%s_top.png" % (OUT, tag); bpy.ops.render.render(write_still=True)
        bpy.data.objects.remove(cam)
