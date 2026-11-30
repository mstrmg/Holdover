"""Import the realistic first-person arms (tools/hands/) into /Game/Characters/Hands/.

Run headless:
  UnrealEditor-Cmd.exe <Holdover.uproject> -run=pythonscript -script="<path>/import_hands.py" -unattended -nop4 -nosplash -NullRHI

Source files: <repo parent>/art/hands/export/
  SKM_ArmsSkin.fbx (Manny's skeleton in its reference pose + the arms mesh), T_ArmsSkin_BaseColor.png,
  T_ArmsSkin_Normal.png (OpenGL green, flipped on import), T_ArmsSkin_Mask.png (R = roughness, G = nails)
The game (HoldoverCharacter::ArmsSkinMesh) loads /Game/Characters/Hands/SKM_ArmsSkin.
"""
import os

import unreal

DEST = "/Game/Characters/Hands"
MAX_TEXTURE = 2048  # project rule: 2K max
HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.environ.get("HOLDOVER_HANDS", os.path.normpath(os.path.join(HERE, "..", "..", "..", "art", "hands", "export")))
if not os.path.isdir(SRC):
    SRC = r"D:\Claude area\Holdover\art\hands\export"

assets = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary


def log(msg):
    unreal.log("[import_hands] " + msg)


def setp(obj, name, value):
    try:
        obj.set_editor_property(name, value)
    except Exception as e:  # noqa
        log("option %s.%s not set: %s" % (type(obj).__name__, name, e))


def use_legacy_fbx():
    for cvar in ("Interchange.FeatureFlags.Import.FBX", "Interchange.FeatureFlags.Import.FBX.ToLevel"):
        try:
            unreal.SystemLibrary.execute_console_command(None, cvar + " 0")
        except Exception as e:  # noqa
            log("could not set %s: %s" % (cvar, e))


def run_task(filename, options=None, name=None):
    task = unreal.AssetImportTask()
    task.filename = filename
    task.destination_path = DEST
    if name:
        task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    if options is not None:
        task.options = options
    assets.import_asset_tasks([task])
    paths = list(task.imported_object_paths or [])
    log("imported %s -> %s" % (os.path.basename(filename), paths))
    return paths


def fbx_options():
    ui = unreal.FbxImportUI()
    setp(ui, "import_mesh", True)
    setp(ui, "import_as_skeletal", True)
    setp(ui, "mesh_type_to_import", unreal.FBXImportType.FBXIT_SKELETAL_MESH)
    setp(ui, "import_animations", False)
    setp(ui, "import_materials", False)
    setp(ui, "import_textures", False)
    setp(ui, "create_physics_asset", False)
    setp(ui, "automated_import_should_detect_type", False)
    d = ui.get_editor_property("skeletal_mesh_import_data")
    setp(d, "import_morph_targets", False)
    setp(d, "use_t0_as_ref_pose", False)
    setp(d, "convert_scene", True)
    setp(d, "force_front_x_axis", False)
    setp(d, "convert_scene_unit", True)
    setp(d, "import_uniform_scale", 1.0)
    setp(d, "normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS)
    return ui


def import_texture(kind):
    name = "T_ArmsSkin_" + kind
    path = os.path.join(SRC, name + ".png")
    if not os.path.isfile(path):
        log("ERROR missing " + path)
        return None
    run_task(path, None, name)
    tex = eal.load_asset(DEST + "/" + name)
    if kind == "Normal":
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("flip_green_channel", True)  # Blender bakes OpenGL normals
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_CHARACTER_NORMAL_MAP)
    elif kind == "Mask":
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
        tex.set_editor_property("srgb", False)
    else:
        tex.set_editor_property("srgb", True)
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_CHARACTER)
    tex.set_editor_property("max_texture_size", MAX_TEXTURE)
    eal.save_loaded_asset(tex)
    return tex


def set_usages(mat):
    wanted = [n for n in dir(unreal.MaterialUsage) if n.startswith("MATUSAGE_") and any(
        k in n for k in ("SKELETAL_MESH", "FIRST_PERSON"))]
    for n in wanted:
        mel.set_material_usage(mat, getattr(unreal.MaterialUsage, n))
    log("material usages set: " + ", ".join(wanted))


def build_material(tex):
    path = DEST + "/M_ArmsSkin"
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mat = assets.create_asset("M_ArmsSkin", DEST, unreal.Material, unreal.MaterialFactoryNew())
    setp(mat, "shading_model", unreal.MaterialShadingModel.MSM_SUBSURFACE_PROFILE)  # engine default skin profile
    TS = unreal.MaterialExpressionTextureSample
    MP = unreal.MaterialProperty

    base = mel.create_material_expression(mat, TS, -900, -300)
    base.set_editor_property("texture", tex["BaseColor"])
    base.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    tint = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -900, -480)
    tint.set_editor_property("parameter_name", "Tint")
    tint.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))
    mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -500, -350)
    mel.connect_material_expressions(base, "RGB", mul, "A")
    mel.connect_material_expressions(tint, "", mul, "B")
    mel.connect_material_property(mul, "", MP.MP_BASE_COLOR)

    mask = mel.create_material_expression(mat, TS, -900, 0)
    mask.set_editor_property("texture", tex["Mask"])
    mask.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    mel.connect_material_property(mask, "R", MP.MP_ROUGHNESS)
    spec = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -500, 100)
    spec.set_editor_property("r", 0.35)  # skin reflects about 2.8 %
    mel.connect_material_property(spec, "", MP.MP_SPECULAR)
    # Scattering amount (Opacity in Subsurface Profile): full in skin, low in nails, none on the sleeve.
    lerp = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -500, 200)
    lerp.set_editor_property("const_a", 1.0)
    lerp.set_editor_property("const_b", 0.25)
    mel.connect_material_expressions(mask, "G", lerp, "Alpha")
    # The T-shirt sleeve (mask B) is cloth: no skin scattering there.
    cloth = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -300, 200)
    cloth.set_editor_property("const_b", 0.0)
    mel.connect_material_expressions(lerp, "", cloth, "A")
    mel.connect_material_expressions(mask, "B", cloth, "Alpha")
    mel.connect_material_property(cloth, "", MP.MP_OPACITY)

    nrm = mel.create_material_expression(mat, TS, -900, 350)
    nrm.set_editor_property("texture", tex["Normal"])
    nrm.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    mel.connect_material_property(nrm, "RGB", MP.MP_NORMAL)
    set_usages(mat)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    log("built " + path)
    return mat


def main():
    log("source " + SRC)
    use_legacy_fbx()
    if eal.does_directory_exist(DEST):
        eal.delete_directory(DEST)
        log("cleared old " + DEST)
    tex = {k: import_texture(k) for k in ("BaseColor", "Normal", "Mask")}
    mat = build_material(tex)
    run_task(os.path.join(SRC, "SKM_ArmsSkin.fbx"), fbx_options(), "SKM_ArmsSkin")
    sk = eal.load_asset(DEST + "/SKM_ArmsSkin")
    if not isinstance(sk, unreal.SkeletalMesh):
        log("ERROR SKM_ArmsSkin did not import as a skeletal mesh (%s)" % type(sk).__name__)
        return
    mats = list(sk.get_editor_property("materials"))
    for m in mats:
        m.set_editor_property("material_interface", mat)
    sk.set_editor_property("materials", mats)
    b = sk.get_bounds()
    log("SKM_ArmsSkin: %d material slots, bounds size cm X=%.1f Y=%.1f Z=%.1f, origin %s" % (
        len(mats), b.box_extent.x * 2, b.box_extent.y * 2, b.box_extent.z * 2, b.origin))
    try:
        pose = unreal.AnimPoseExtensions.get_reference_pose(sk.get_editor_property("skeleton"))
        names = [str(n) for n in unreal.AnimPoseExtensions.get_bone_names(pose)]
        log("%d bones, root %s" % (len(names), names[0] if names else "-"))
        for n in ("hand_l", "hand_r", "index_03_l"):
            if n in names:
                t = unreal.AnimPoseExtensions.get_ref_bone_pose(pose, n, unreal.AnimPoseSpaces.WORLD).translation
                log("%s at (%.1f, %.1f, %.1f)  (Manny: hand_l is about (47.8, 15.7, 104.5))" % (n, t.x, t.y, t.z))
    except Exception as e:  # noqa
        log("bone check failed: %s" % e)
    eal.save_directory(DEST, only_if_is_dirty=False, recursive=True)
    log("done")


main()
