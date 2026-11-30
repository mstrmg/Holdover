"""Renders SkinArms vs Manny in a saved blend. BLEND=... GUN=Pistol_M9 TAG=x VIEWS=eye,left,right python3 preview.py"""
import bpy, os, json
from mathutils import Vector
GUN = os.environ.get("GUN", "Pistol_M9"); TAG = os.environ.get("TAG", "")
bpy.ops.wm.open_mainfile(filepath=os.environ.get("BLEND", "/tmp/hands/out/skin_m9.blend"))
sc = bpy.context.scene; RIFLE = GUN.startswith("Rifle")
ob = next(o for o in sc.objects if o.type == 'ARMATURE' and o.name.startswith("Manny"))
ob.data.pose_position = "POSE"
g = sc.objects["GunAK" if RIFLE else "GunRig"]
mm = next(o for o in sc.objects if o.type == 'MESH' and o.parent == ob and o.name != "SkinArms"); sk = sc.objects["SkinArms"]
J = json.load(open("/home/claude/Holdover/Holdover/Data/HoldPoses/%s.json" % GUN))
E = ob.matrix_world @ Vector((J["eye"][0], -J["eye"][1], J["eye"][2]))
fwd = (g.matrix_world.to_3x3().normalized() @ Vector((1, 0, 0))).normalized()
for o in sc.objects:
    if o.type == "CAMERA": o.hide_render = True
cd = bpy.data.cameras.new("C"); cam = bpy.data.objects.new("C", cd); sc.collection.objects.link(cam); sc.camera = cam
sc.render.engine = "CYCLES"; sc.cycles.device = "CPU"; sc.cycles.samples = int(os.environ.get("SAMPLES", "24")); sc.cycles.use_denoising = True
sc.cycles.max_bounces = 3
sc.render.resolution_x, sc.render.resolution_y = 960, 540
w = bpy.data.worlds.new("W"); sc.world = w; w.use_nodes = True
w.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.57, 0.6, 1); w.node_tree.nodes["Background"].inputs[1].default_value = 1.0
sun = bpy.data.lights.new("S", "SUN"); sun.energy = 3.0; so = bpy.data.objects.new("S", sun); sc.collection.objects.link(so)
so.rotation_euler = (0.7, 0.2, 0.6)
if os.environ.get("TEXMAT"):
    T = "/tmp/hands/out/tex/"
    m = bpy.data.materials.new("SkinTex"); m.use_nodes = True; nt = m.node_tree; b = nt.nodes["Principled BSDF"]
    def img(n, color):
        t = nt.nodes.new("ShaderNodeTexImage"); t.image = bpy.data.images.load(T + n)
        if not color: t.image.colorspace_settings.name = "Non-Color"
        u = nt.nodes.new("ShaderNodeUVMap"); u.uv_map = "UVMap"; nt.links.new(u.outputs[0], t.inputs[0]); return t
    nt.links.new(img("T_Hands_BaseColor.png", True).outputs[0], b.inputs["Base Color"])
    nt.links.new(img("T_Hands_Rough.png", False).outputs[0], b.inputs["Roughness"])
    nm = nt.nodes.new("ShaderNodeNormalMap"); nm.uv_map = "UVMap"
    nt.links.new(img("T_Hands_Normal.png", False).outputs[0], nm.inputs["Color"]); nt.links.new(nm.outputs[0], b.inputs["Normal"])
    b.inputs["Subsurface Weight"].default_value = 0.25; b.inputs["Subsurface Radius"].default_value = (1.0, 0.35, 0.2)
    b.inputs["Subsurface Scale"].default_value = 0.004
    sk.data.materials.clear(); sk.data.materials.append(m)
if os.environ.get("MANNY"):
    mm.hide_render = False; sk.hide_render = True
else:
    mm.hide_render = True; sk.hide_render = False
gm = sc.objects.get("NewGun")
if gm and gm.data.materials:
    gmat = gm.data.materials[0]; gmat.node_tree.nodes["Principled BSDF"].inputs[0].default_value = (0.05, 0.05, 0.055, 1)
def look(pos, tgt, lens):
    cam.location = pos; d = (Vector(tgt) - Vector(pos)).normalized()
    cam.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler(); cd.lens = lens
def shot(name):
    sc.render.filepath = "/tmp/hands/out/v_%s_%s%s.png" % (GUN, name, TAG); bpy.ops.render.render(write_still=True)
gc = g.matrix_world.translation; side = Vector((-fwd.y, fwd.x, 0)).normalized()
views = os.environ.get("VIEWS", "eye,left,right").split(",")
for v in views:
    if v == "eye": look(E, E + fwd, 18.0); cd.sensor_width = 36; cd.clip_start = 0.10; shot("eye"); cd.clip_start = 0.01
    if v == "left": look(gc + side * 0.55 + Vector((0, 0, 0.12)) + fwd * 0.05, gc + fwd * 0.02, 50); shot("left")
    if v == "right": look(gc - side * 0.55 + Vector((0, 0, 0.10)) + fwd * 0.05, gc + fwd * 0.02, 50); shot("right")
    if v == "front": look(gc + fwd * 0.9 + Vector((0, 0, 0.25)) - side * 0.3, gc - fwd * 0.1, 35); shot("front")
    if v == "close": look(gc + side * 0.25 + Vector((0, 0, 0.08)) - fwd * 0.05, gc - fwd * 0.04, 50); shot("close")
    if v == "under": look(gc + fwd * 0.35 - Vector((0, 0, 0.30)) + side * 0.2, gc + fwd * 0.03 - Vector((0, 0, 0.06)), 50); shot("under")
    if v == "down": look(E, E + fwd * 0.35 - Vector((0, 0, 1.0)), 14.0); cd.sensor_width = 36; cd.clip_start = 0.08; shot("down"); cd.clip_start = 0.01
    if v == "shoulder": look(E + side * 0.7 - fwd * 0.1 - Vector((0, 0, 0.15)), E - side * 0.05 - Vector((0, 0, 0.2)), 35); shot("shoulder")
    if v == "ready": look(E + side * 0.12 + Vector((0, 0, 0.10)) - fwd * 0.05, gc + fwd * 0.12, 22.0); cd.clip_start = 0.08; shot("ready"); cd.clip_start = 0.01
