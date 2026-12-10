# Shared preview scene: Manny skeleton + realistic arms skin (+ optional body skin) + a rebuilt gun, posed from a hold pose
import bpy, json, math, os
from mathutils import Matrix, Vector, Quaternion
REPO = os.environ.get("REPO", os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..")))
SKIN_FBX = os.environ.get("SKIN_FBX", "/mnt/project-files/holdover_hands/export2/SKM_ArmsSkin.fbx")
SKIN_TEX = os.environ.get("SKIN_TEX", "/mnt/project-files/holdover_hands/export2")
S = Matrix.Diagonal((1, -1, 1))

def ue2b(v): return Vector((v[0], -v[1], v[2]))
def rot_ue2b(cols):
    R = Matrix((cols[0], cols[1], cols[2])).transposed()  # columns = axes
    return S @ R @ S

def load_skin():
    bpy.ops.import_scene.fbx(filepath=SKIN_FBX)
    arm = [o for o in bpy.context.scene.objects if o.type == 'ARMATURE'][-1]
    return arm

def skin_material(ob, tex_dir, prefix="T_ArmsSkin"):
    m = bpy.data.materials.new("SkinPreview"); m.use_nodes = True
    nt = m.node_tree; bs = nt.nodes["Principled BSDF"]
    def img(kind, non_color=False):
        t = nt.nodes.new("ShaderNodeTexImage"); t.image = bpy.data.images.load(os.path.join(tex_dir, "%s_%s.png" % (prefix, kind)))
        if non_color: t.image.colorspace_settings.name = "Non-Color"
        return t
    bc = img("BaseColor"); nt.links.new(bc.outputs[0], bs.inputs["Base Color"])
    mk = img("Mask", True); sep = nt.nodes.new("ShaderNodeSeparateColor"); nt.links.new(mk.outputs[0], sep.inputs[0])
    nt.links.new(sep.outputs[0], bs.inputs["Roughness"])
    nm = img("Normal", True); nmap = nt.nodes.new("ShaderNodeNormalMap"); nt.links.new(nm.outputs[0], nmap.inputs[1]); nt.links.new(nmap.outputs[0], bs.inputs["Normal"])
    # subsurface on skin, none on cloth (mask B)
    inv = nt.nodes.new("ShaderNodeMath"); inv.operation = 'SUBTRACT'; inv.inputs[0].default_value = 1.0
    nt.links.new(sep.outputs[2], inv.inputs[1])
    mul = nt.nodes.new("ShaderNodeMath"); mul.operation = 'MULTIPLY'; mul.inputs[1].default_value = 0.25
    nt.links.new(inv.outputs[0], mul.inputs[0]); nt.links.new(mul.outputs[0], bs.inputs["Subsurface Weight"])
    bs.inputs["Subsurface Radius"].default_value = (1.0, 0.35, 0.2); bs.inputs["Subsurface Scale"].default_value = 0.4
    bs.inputs["Specular IOR Level"].default_value = 0.35
    ob.data.materials.clear(); ob.data.materials.append(m)

def load_gun(gun):
    """Append the rebuilt gun parts (meters, X forward, Z up) under one empty."""
    path = os.path.join(os.environ.get("GUN_DIR", "/tmp/work/gun"), "%s.blend" % gun)
    with bpy.data.libraries.load(path) as (src, dst):
        dst.objects = [n for n in src.objects]
    root = bpy.data.objects.new("Gun", None); bpy.context.scene.collection.objects.link(root)
    for o in dst.objects:
        if o is None: continue
        if o.name.startswith("c_") or o.name.startswith("Casing") or o.name.startswith("Round") or o.name in ("MagRef",) or o.type != 'MESH':
            continue
        if o.users_collection: continue
        bpy.context.scene.collection.objects.link(o)
        if o.parent is None: o.parent = root
    return root

def hold_pose(arm, name):
    d = json.load(open(os.environ.get("HOLD_JSON") or os.path.join(REPO, "Holdover/Data/HoldPoses/%s.json" % name)))
    B = arm.data.bones
    rest = {b.name: b.matrix_local.copy() for b in B}
    CS = {}
    for b in B:  # parents come first in bones order
        j = d["bones"].get(b.name)
        if j:
            Q = rot_ue2b([j["dx"], j["dy"], j["dz"]])
            M = (Q @ rest[b.name].to_3x3()).to_4x4(); M.translation = ue2b(j["loc"])
            CS[b.name] = M
        else:
            p = b.parent
            CS[b.name] = (CS[p.name] @ (rest[p.name].inverted() @ rest[b.name])) if p else rest[b.name].copy()
    g = d["gun"]
    G = rot_ue2b([g["x"], g["y"], g["z"]]).to_4x4(); G.translation = ue2b(g["loc"])
    return d, CS, G, ue2b(d["eye"])

def locals_of(arm, CS):
    return {b.name: (CS[b.parent.name].inverted() @ CS[b.name]) if b.parent else CS[b.name].copy() for b in arm.data.bones}

def rebuild(arm, CS, L, changed):
    """Recompute children of changed bones from their locals."""
    out = dict(CS)
    for b in arm.data.bones:
        if b.name in changed: continue
        if b.parent and (b.parent.name in changed or any(a.name in changed for a in b.parent.parent_recursive)):
            out[b.name] = out[b.parent.name] @ L[b.name]
    return out

def apply_pose(arm, CS):
    for b in arm.data.bones:  # parents first
        pb = arm.pose.bones[b.name]
        pb.matrix = CS[b.name]
        bpy.context.view_layer.update()

def place_gun(root, G):
    root.matrix_world = bpy.data.objects["root"].matrix_world @ G @ Matrix.Scale(100.0, 4)

def setup_render(res=(960, 540), samples=24):
    sc = bpy.context.scene
    sc.render.engine = 'CYCLES'; sc.cycles.device = 'CPU'; sc.cycles.samples = samples
    sc.cycles.use_denoising = True
    sc.render.resolution_x, sc.render.resolution_y = res; sc.render.resolution_percentage = 100
    sc.view_settings.view_transform = 'AgX'
    w = bpy.data.worlds.new("W"); sc.world = w; w.use_nodes = True
    bg = w.node_tree.nodes["Background"]; bg.inputs[0].default_value = (0.55, 0.6, 0.66, 1); bg.inputs[1].default_value = 0.8
    sun = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", 'SUN')); sc.collection.objects.link(sun)
    sun.data.energy = 3.5; sun.data.angle = math.radians(3)
    sun.rotation_euler = (math.radians(50), math.radians(10), math.radians(150))
    # ground
    bpy.ops.mesh.primitive_plane_add(size=40, location=(0, 0, 0))
    gm = bpy.data.materials.new("Ground"); gm.use_nodes = True
    gb = gm.node_tree.nodes["Principled BSDF"]; gb.inputs["Base Color"].default_value = (0.16, 0.14, 0.11, 1); gb.inputs["Roughness"].default_value = 0.95
    bpy.context.object.data.materials.append(gm)

def eye_camera(eye_arm, pitch_deg, hfov=90.0, yaw_deg=0.0):
    sc = bpy.context.scene
    cam = bpy.data.objects.get("Eye")
    if not cam:
        cam = bpy.data.objects.new("Eye", bpy.data.cameras.new("Eye")); sc.collection.objects.link(cam)
    cam.data.sensor_fit = 'HORIZONTAL'; cam.data.angle = math.radians(hfov); cam.data.clip_start = 0.01
    # camera looks down its -Z; level = looking along armature -Y
    base = Matrix.Rotation(math.radians(180), 4, 'Z') @ Matrix.Rotation(math.radians(90), 4, 'X')
    R = Matrix.Rotation(math.radians(yaw_deg), 4, 'Z') @ Matrix.Rotation(math.radians(-pitch_deg), 4, 'X') @ base
    arm = bpy.data.objects["root"]
    cam.matrix_world = arm.matrix_world @ Matrix.Translation(eye_arm) @ R @ Matrix.Scale(100, 4)
    cam.scale = (1, 1, 1)
    sc.camera = cam
    return cam

def side_camera(target_arm, frm_arm, lens=35):
    sc = bpy.context.scene
    cam = bpy.data.objects.new("Side", bpy.data.cameras.new("Side")); sc.collection.objects.link(cam)
    cam.data.lens = lens; cam.data.clip_start = 0.01
    arm = bpy.data.objects["root"]
    t = arm.matrix_world @ target_arm; f = arm.matrix_world @ frm_arm
    cam.location = f
    cam.rotation_euler = (t - f).to_track_quat('-Z', 'Y').to_euler()
    return cam
