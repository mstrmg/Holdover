"""Exports SkinArms + Manny's armature (reference pose) to FBX and packs the textures for UE.
cwd /tmp/bt/hp: python3 /tmp/hands/export_skin.py  -> /tmp/hands/out/export/"""
import bpy, os, numpy as np
from PIL import Image
OUT = "/tmp/hands/out"; EX = OUT + "/export"; os.makedirs(EX, exist_ok=True)
bpy.ops.wm.open_mainfile(filepath=OUT + "/skin_baked.blend")
sc = bpy.context.scene
sk = sc.objects["SkinArms"]; ob = sk.parent
ob.data.pose_position = 'REST'
for pb in ob.pose.bones:
    pb.matrix_basis.identity()
mat = bpy.data.materials.new("M_ArmsSkin"); sk.data.materials.clear(); sk.data.materials.append(mat)
# keep only the packed UV map (UE channel 0) and drop the helper attributes
me = sk.data
for n in [u.name for u in me.uv_layers if u.name != "UVMap"]:
    me.uv_layers.remove(me.uv_layers[n])
for n in ("crease", "dorsal", "region", "armt"):
    if n in me.attributes: me.attributes.remove(me.attributes[n])
mw = ob.matrix_world.copy(); ob.parent = None; ob.matrix_world = mw
ob.name = "root"; ob.data.name = "root"   # the armature node becomes Manny's 'root' bone in UE
for o in sc.objects: o.select_set(o in (ob, sk))
bpy.context.view_layer.objects.active = ob
bpy.ops.export_scene.fbx(filepath=EX + "/SKM_ArmsSkin.fbx", use_selection=True, object_types={'ARMATURE', 'MESH'},
    use_mesh_modifiers=True, mesh_smooth_type='FACE', use_tspace=True, add_leaf_bones=False, bake_anim=False,
    use_armature_deform_only=False, apply_unit_scale=True, apply_scale_options='FBX_SCALE_NONE', axis_forward='-Z', axis_up='Y',
    armature_nodetype='NULL', primary_bone_axis='Y', secondary_bone_axis='X', path_mode='STRIP')
T = OUT + "/tex/"
Image.open(T + "T_Hands_BaseColor.png").convert("RGB").save(EX + "/T_ArmsSkin_BaseColor.png")
Image.open(T + "T_Hands_Normal.png").convert("RGB").save(EX + "/T_ArmsSkin_Normal.png")
r = np.array(Image.open(T + "T_Hands_Rough.png").convert("L")); nb = np.array(Image.open(T + "T_Hands_Nail.png").convert("RGB"))
Image.fromarray(np.stack([r, nb[..., 0], nb[..., 1]], 2)).save(EX + "/T_ArmsSkin_Mask.png")   # R rough, G nails, B sleeve
print("exported", os.listdir(EX))
