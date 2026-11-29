import bpy, sys, os, math, json
from mathutils import Vector, Matrix
GUN = os.environ["GUN"]; TAG = os.environ.get("TAG", "")

bpy.ops.wm.open_mainfile(filepath="/tmp/bt/hp/out/%s.blend" % GUN)
sc = bpy.context.scene
RIFLE = GUN.startswith("Rifle")
ob = sc.objects["MannyAK" if RIFLE else "Manny"]; g = sc.objects["GunAK" if RIFLE else "GunRig"]
J = json.load(open("/home/claude/Holdover/Holdover/Data/HoldPoses/%s.json" % ("Rifle" if RIFLE else "Pistol")))
E = ob.matrix_world @ Vector((J["eye"][0], -J["eye"][1], J["eye"][2]))
fwd = (g.matrix_world.to_3x3().normalized() @ Vector((1, 0, 0))).normalized()
for o in sc.objects:
    if o.type == "CAMERA": o.hide_render = True
cam_d = bpy.data.cameras.new("C"); cam = bpy.data.objects.new("C", cam_d); sc.collection.objects.link(cam); sc.camera = cam
cam_d.clip_start = 0.01
EYE_CLIP = 0.10
sc.render.engine = "CYCLES"; sc.cycles.device = "CPU"; sc.cycles.samples = 12; sc.cycles.use_denoising = False
sc.cycles.max_bounces = 2
sc.render.resolution_x, sc.render.resolution_y = 960, 540
sc.render.image_settings.file_format = "PNG"
w = bpy.data.worlds.new("W"); sc.world = w; w.use_nodes = True; w.node_tree.nodes["Background"].inputs[1].default_value = 1.0
w.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.57, 0.6, 1)
sun = bpy.data.lights.new("S", "SUN"); sun.energy = 3.0; so = bpy.data.objects.new("S", sun); sc.collection.objects.link(so)
so.rotation_euler = (0.7, 0.2, 0.6)
for m in bpy.data.materials: m.diffuse_color = m.diffuse_color
mm = sc.objects["MannyAKMesh" if RIFLE else "MannyMesh"]
skin = bpy.data.materials.new("Skin"); skin.use_nodes = True; skin.node_tree.nodes["Principled BSDF"].inputs[0].default_value = (0.75, 0.55, 0.45, 1)
mm.data.materials.clear(); mm.data.materials.append(skin)
gm = sc.objects["NewGun"]; gmat = gm.data.materials[0]; gmat.use_nodes = True; gmat.node_tree.nodes["Principled BSDF"].inputs[0].default_value = (0.05, 0.05, 0.055, 1)
def look(pos, tgt, lens):
    cam.location = pos; d = (Vector(tgt) - Vector(pos)).normalized()
    cam.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler(); cam_d.lens = lens
VIEWS = os.environ.get("VIEWS", "eye,left,right,front,top,under").split(",")
def shot(name):
    if name not in VIEWS: return
    sc.render.filepath = "/tmp/bt/hp/rend/%s_%s%s.png" % (GUN, name, TAG); bpy.ops.render.render(write_still=True)
# eye view: 90 degree horizontal field of view
look(E, E + fwd, 18.0); cam_d.sensor_width = 36; cam_d.clip_start = EYE_CLIP; shot("eye"); cam_d.clip_start = 0.01
gc = g.matrix_world.translation
side = Vector((-fwd.y, fwd.x, 0)).normalized()     # gun's left
look(gc + side * 0.55 + Vector((0, 0, 0.12)) + fwd * 0.05, gc + fwd * 0.02, 50); shot("left")
look(gc - side * 0.55 + Vector((0, 0, 0.10)) + fwd * 0.05, gc + fwd * 0.02, 50); shot("right")
look(gc - side * 0.30 + Vector((0, 0, 0.04)) + fwd * 0.02, gc + fwd * 0.02, 50); shot("rightclose")
look(gc + fwd * 0.9 + Vector((0, 0, 0.25)) - side * 0.3, gc - fwd * 0.1, 35); shot("front")
look(E + Vector((0,0,0.6)) - fwd*0.4, gc, 30); shot("top")
look(gc + fwd * 0.35 - Vector((0, 0, 0.30)) + side * 0.2, gc + fwd * 0.03 - Vector((0, 0, 0.06)), 50); shot("under")
