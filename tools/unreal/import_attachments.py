"""Import the gun attachments (optics, mounts, suppressors) into /Game/Attachments/ and make their materials.

Run headless:
  UnrealEditor-Cmd.exe <Holdover.uproject> -run=pythonscript -script="<path>/import_attachments.py" -unattended -nop4 -nosplash -NullRHI

Source files: <repo parent>/art/attachments/export/ (from tools/blender/finish_attachments.py):
  SM_Opt_MiniDot/TubeDot/Prism4x.fbx, SM_Mount_M16/AK/FAL/M9/1911.fbx, SM_Sup_9mm/45/556/AK/FAL.fbx,
  T_Att_Optics/Mounts/Sups_BaseColor/ORM/Normal.png (2K)

Materials made here (all in code, no hand work):
  M_Attachment     the parts' metal (same texture layout as M_Gun) plus a heat glow: HeatC (degrees above the air),
                   GlowFromC (where the glow starts). The game sets HeatC on the suppressors.
  M_OpticDot       glass that shows the collimated red dot: DotUV (screen u, v, radius, aspect), DotColor, DotBrightness
  M_OpticScope     the prism's rear lens: the magnified picture (ScopeTex), field stop, scope shadow, etched and lit reticle
  M_OpticClear     plain coated glass
  M_OpticObjective the coated front lens of the prism seen from outside
  M_HeatHaze       shimmer of hot air above a suppressor (screen refraction), Haze 0..1
"""
import os

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
ART = os.environ.get("HOLDOVER_ART_ATT", os.path.normpath(os.path.join(HERE, "..", "..", "..", "art", "attachments", "export")))
if not os.path.isdir(ART):
    ART = r"D:\Claude area\Holdover\art\attachments\export"
DEST = "/Game/Attachments"
MAX_TEXTURE = 2048

MESHES = {
    "SM_Opt_MiniDot": "Optics", "SM_Opt_TubeDot": "Optics", "SM_Opt_Prism4x": "Optics",
    "SM_Mount_M16": "Mounts", "SM_Mount_AK": "Mounts", "SM_Mount_FAL": "Mounts", "SM_Mount_M9": "Mounts", "SM_Mount_1911": "Mounts",
    "SM_Sup_9mm": "Sups", "SM_Sup_45": "Sups", "SM_Sup_556": "Sups", "SM_Sup_AK": "Sups", "SM_Sup_FAL": "Sups",
}
LENS = {"Lens_Dot": "M_OpticDot", "Lens_Clear": "M_OpticClear", "Lens_Scope": "M_OpticScope", "Lens_Objective": "M_OpticObjective"}

assets = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
MP = unreal.MaterialProperty


def log(msg):
    unreal.log("[import_attachments] " + msg)


def setp(obj, name, value):
    try:
        obj.set_editor_property(name, value)
        return True
    except Exception as e:  # noqa
        log("option %s.%s not set: %s" % (type(obj).__name__, name, e))
        return False


def use_legacy_fbx():
    for cvar in ("Interchange.FeatureFlags.Import.FBX", "Interchange.FeatureFlags.Import.FBX.ToLevel"):
        try:
            unreal.SystemLibrary.execute_console_command(None, cvar + " 0")
        except Exception as e:  # noqa
            log("could not set %s: %s" % (cvar, e))


def run_task(filename, dest, options=None, name=None):
    task = unreal.AssetImportTask()
    task.filename = filename
    task.destination_path = dest
    if name:
        task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    if options is not None:
        task.options = options
    assets.import_asset_tasks([task])
    return list(task.imported_object_paths or [])


def fbx_options():
    ui = unreal.FbxImportUI()
    setp(ui, "import_mesh", True)
    setp(ui, "import_as_skeletal", False)
    setp(ui, "mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    setp(ui, "import_animations", False)
    setp(ui, "import_materials", False)
    setp(ui, "import_textures", False)
    setp(ui, "automated_import_should_detect_type", False)
    d = ui.get_editor_property("static_mesh_import_data")
    setp(d, "combine_meshes", True)
    setp(d, "auto_generate_collision", False)
    setp(d, "convert_scene", True)
    setp(d, "force_front_x_axis", False)  # same as the guns: Blender +X stays forward
    setp(d, "convert_scene_unit", True)
    setp(d, "import_uniform_scale", 1.0)
    return ui


def import_texture(path, dest, kind):
    name = os.path.splitext(os.path.basename(path))[0]
    run_task(path, dest, None, name)
    tex = eal.load_asset(dest + "/" + name)
    if not tex:
        log("ERROR texture missing after import: " + name)
        return None
    if kind == "Normal":
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP)
    elif kind == "ORM":
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
        tex.set_editor_property("srgb", False)
    else:
        tex.set_editor_property("srgb", True)
    tex.set_editor_property("max_texture_size", MAX_TEXTURE)
    eal.save_loaded_asset(tex)
    return tex


def set_usages(mat, skeletal=False):
    keys = ["STATIC_MESH", "FIRST_PERSON"] + (["SKELETAL_MESH"] if skeletal else [])
    for n in dir(unreal.MaterialUsage):
        if n.startswith("MATUSAGE_") and any(k in n for k in keys):
            mel.set_material_usage(mat, getattr(unreal.MaterialUsage, n))
    try:
        mat.set_editor_property("used_with_first_person", True)
    except Exception:  # noqa
        pass


def new_material(name):
    path = DEST + "/" + name
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    return assets.create_asset(name, DEST, unreal.Material, unreal.MaterialFactoryNew())


def scalar(mat, name, value, x, y):
    e = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y)
    e.set_editor_property("parameter_name", name)
    e.set_editor_property("default_value", value)
    return e


def vector(mat, name, value, x, y):
    e = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, x, y)
    e.set_editor_property("parameter_name", name)
    e.set_editor_property("default_value", unreal.LinearColor(*value))
    return e


def custom(mat, code, inputs, out_type, x, y, desc="Custom"):
    """HLSL node. inputs: list of (name, expression)."""
    c = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, x, y)
    c.set_editor_property("code", code)
    c.set_editor_property("description", desc)
    c.set_editor_property("output_type", out_type)
    ins = []
    for n, _ in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    c.set_editor_property("inputs", ins)
    for n, e in inputs:
        mel.connect_material_expressions(e, "", c, n)
    return c


def finish(mat, name):
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    log("made " + name)
    return mat


# ---------------------------------------------------------------- materials

def make_attachment_master(defaults):
    mat = new_material("M_Attachment")
    TP = unreal.MaterialExpressionTextureSampleParameter2D
    base = mel.create_material_expression(mat, TP, -700, -300)
    base.set_editor_property("parameter_name", "BaseColor")
    base.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    orm = mel.create_material_expression(mat, TP, -700, 0)
    orm.set_editor_property("parameter_name", "ORM")
    orm.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    nrm = mel.create_material_expression(mat, TP, -700, 300)
    nrm.set_editor_property("parameter_name", "Normal")
    nrm.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    # Parameter defaults must match each sampler type (see import_guns.py), so use real textures.
    for node, key in ((base, "BaseColor"), (orm, "ORM"), (nrm, "Normal")):
        if defaults.get(key):
            node.set_editor_property("texture", defaults[key])
    mel.connect_material_property(base, "RGB", MP.MP_BASE_COLOR)
    mel.connect_material_property(orm, "R", MP.MP_AMBIENT_OCCLUSION)
    mel.connect_material_property(orm, "G", MP.MP_ROUGHNESS)
    mel.connect_material_property(orm, "B", MP.MP_METALLIC)
    mel.connect_material_property(nrm, "RGB", MP.MP_NORMAL)
    # Heat glow: steel starts to show a dull red around 450-500 C above the air, orange as it gets hotter.
    heat = scalar(mat, "HeatC", 0.0, -700, 600)
    frm = scalar(mat, "GlowFromC", 450.0, -700, 700)
    strength = scalar(mat, "GlowStrength", 30.0, -700, 800)
    glow = custom(mat, """
float x = saturate((HeatC - GlowFromC) / 350.0);
float3 c = float3(1.0, 0.16 + 0.45 * x, 0.03 + 0.2 * x * x);
return c * x * x * Strength;
""", [("HeatC", heat), ("GlowFromC", frm), ("Strength", strength)], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -350, 650, "Heat glow")
    mel.connect_material_property(glow, "", MP.MP_EMISSIVE_COLOR)
    set_usages(mat)
    return finish(mat, "M_Attachment")


def make_dot():
    mat = new_material("M_OpticDot")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    setp(mat, "two_sided", True)
    dot = vector(mat, "DotUV", (0.5, 0.5, 0.0005, 1.777), -700, 0)
    col = vector(mat, "DotColor", (1.0, 0.05, 0.02, 1.0), -700, 200)
    br = scalar(mat, "DotBrightness", 60.0, -700, 400)
    tint = vector(mat, "LensTint", (0.35, 0.22, 0.2, 1.0), -700, 600)
    # The dot sits where the optic's axis points on the screen (computed by the game every frame), so it is in focus
    # with the target and stays on it whatever the eye does. Distances in screen widths.
    em = custom(mat, """
float2 uv = GetViewportUV(Parameters);
float2 d = float2(uv.x - DotUV.x, (uv.y - DotUV.y) / max(DotUV.w, 0.01));
float dist = length(d);
float r = DotUV.z;
float aa = max(fwidth(dist), 1e-6);
float core = saturate((r + aa - dist) / (2.0 * aa));
float halo = exp(-max(dist - r, 0.0) / (r * 1.2 + aa)) * 0.10;
return DotColor.rgb * Bright * (core + halo) + Tint.rgb * 0.004;
""", [("DotUV", dot), ("DotColor", col), ("Bright", br), ("Tint", tint)], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -300, 0, "Red dot")
    op = custom(mat, """
float2 uv = GetViewportUV(Parameters);
float2 d = float2(uv.x - DotUV.x, (uv.y - DotUV.y) / max(DotUV.w, 0.01));
float dist = length(d);
float r = DotUV.z;
float aa = max(fwidth(dist), 1e-6);
float core = saturate((r + aa - dist) / (2.0 * aa));
return saturate(0.07 + core);
""", [("DotUV", dot)], unreal.CustomMaterialOutputType.CMOT_FLOAT1, -300, 300, "Dot opacity")
    mel.connect_material_property(em, "", MP.MP_EMISSIVE_COLOR)
    mel.connect_material_property(op, "", MP.MP_OPACITY)
    set_usages(mat)
    return finish(mat, "M_OpticDot")


def make_scope():
    mat = new_material("M_OpticScope")
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    tex = mel.create_material_expression(mat, unreal.MaterialExpressionTextureObjectParameter, -800, -200)
    tex.set_editor_property("parameter_name", "ScopeTex")
    black = unreal.load_asset("/Engine/EngineResources/Black")
    if black:
        tex.set_editor_property("texture", black)
    vt = vector(mat, "ViewTan", (1.0, 0.5625, 0, 0), -800, 0)
    at = vector(mat, "AxisTan", (0, 0, 0, 0), -800, 150)
    op = vector(mat, "ScopeOptics", (4.0, 0.244, 0.0703, 0), -800, 300)
    eye = vector(mat, "ScopeEye", (9, 9, 9, 0), -800, 450)
    sb = scalar(mat, "ScopeBrightness", 0.88, -800, 600)
    rb = scalar(mat, "ReticleBrightness", 8.0, -800, 700)
    rc = vector(mat, "ReticleColor", (1.0, 0.05, 0.02, 1.0), -800, 800)
    # Pixel -> apparent angle from the optic's axis -> world angle (divided by the magnification) -> the captured
    # picture. Field stop at the apparent field, scope shadow when the eye leaves the exit pupil, reticle in world MOA.
    code = """
float2 uv = GetViewportUV(Parameters);
float2 t = (uv * 2.0 - 1.0) * ViewTan.xy;
float2 ang = float2(atan(t.x) - atan(AxisTan.x), atan(t.y) - atan(AxisTan.y));
float halfA = Optics.y;
float2 e = Eye.xy;
float el = length(e);
float eff = el + abs(Eye.z);
float over = max(eff - 0.5, 0.0);
float2 edir = el > 1e-4 ? e / el : float2(0.0, 0.0);
float2 shift = edir * over * halfA * 1.4;
float rv = halfA * saturate(1.0 - 0.45 * over);
float soft = halfA * 0.05 + over * halfA * 0.25;
float vis = saturate((rv + soft - length(ang + shift)) / (2.0 * soft));
float fs = halfA * 0.01;
float stopA = saturate((halfA + fs - length(ang)) / (2.0 * fs));
float2 sa = ang / max(Optics.x, 1.0);
float2 suv = 0.5 + 0.5 * tan(sa) / max(Optics.z, 1e-4);
float3 col = Texture2DSampleLevel(Tex, TexSampler, suv, 0).rgb * Bright;
float c = cos(AxisTan.z), s = sin(AxisTan.z);
float2 m = sa * 3437.75;
float2 r = float2(c * m.x + s * m.y, -s * m.x + c * m.y);
float w = max(max(fwidth(r.x), fwidth(r.y)), 0.05);
float lw = max(0.25, w * 0.75);
float dotR = max(0.75, w * 1.2);
float dotA = saturate((dotR + w - length(r)) / (2.0 * w));
float ringA = saturate((max(0.35, w * 0.8) + w - abs(length(r) - 16.0)) / (2.0 * w));
float angDown = atan2(abs(r.x), r.y);
ringA *= step(0.61, angDown);
float post = saturate((lw + w - abs(r.x)) / (2.0 * w)) * step(19.0, r.y) * step(r.y, 70.0);
float hash = 0.0;
float hy[5] = {25.0, 31.0, 38.5, 47.5, 58.0};
float hw[5] = {7.0, 6.0, 5.0, 4.0, 3.0};
for (int i = 0; i < 5; i++) { hash = max(hash, saturate((lw + w - abs(r.y - hy[i])) / (2.0 * w)) * step(abs(r.x), hw[i])); }
float side = saturate((lw * 0.8 + w - abs(r.y)) / (2.0 * w)) * step(26.0, abs(r.x));
float top = saturate((lw * 0.8 + w - abs(r.x)) / (2.0 * w)) * step(r.y, -26.0);
float etched = max(max(post, hash), max(side, top));
col = lerp(col, float3(0.0, 0.0, 0.0), etched * 0.92);
col += RetColor.rgb * RetBright * max(dotA, ringA);
return col * vis * stopA + float3(0.002, 0.0025, 0.003);
"""
    em = custom(mat, code, [("Tex", tex), ("ViewTan", vt), ("AxisTan", at), ("Optics", op), ("Eye", eye), ("Bright", sb),
                            ("RetBright", rb), ("RetColor", rc)], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -300, 0, "Prism view")
    mel.connect_material_property(em, "", MP.MP_EMISSIVE_COLOR)
    set_usages(mat)
    return finish(mat, "M_OpticScope")


def make_glass(name, color, opacity, rough):
    mat = new_material(name)
    if opacity < 1.0:
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
        setp(mat, "translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE)
    bc = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -400, 0)
    bc.set_editor_property("constant", unreal.LinearColor(*color))
    mel.connect_material_property(bc, "", MP.MP_BASE_COLOR)
    for prop, v, y in ((MP.MP_SPECULAR, 1.0, 150), (MP.MP_ROUGHNESS, rough, 250), (MP.MP_METALLIC, 0.0, 350)):
        k = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -400, y)
        k.set_editor_property("r", v)
        mel.connect_material_property(k, "", prop)
    if opacity < 1.0:
        k = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -400, 450)
        k.set_editor_property("r", opacity)
        mel.connect_material_property(k, "", MP.MP_OPACITY)
    set_usages(mat)
    return finish(mat, name)


def make_haze():
    mat = new_material("M_HeatHaze")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    setp(mat, "two_sided", True)
    try:
        mat.set_editor_property("refraction_method", unreal.RefractionMode.RM_PIXEL_NORMAL_OFFSET)
    except Exception as e:  # noqa
        log("refraction mode not set (%s): the haze uses the default refraction" % e)
    haze = scalar(mat, "Haze", 0.0, -700, 0)
    strength = scalar(mat, "HazeStrength", 0.45, -700, 100)
    tc = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -700, 200)
    tm = mel.create_material_expression(mat, unreal.MaterialExpressionTime, -700, 300)
    # Rising, wobbling hot air: two drifting sine fields, strongest in the middle of the card and fading to its edges.
    n = custom(mat, """
float2 p = UV;
float edge = sin(3.14159 * saturate(p.x)) * pow(sin(3.14159 * saturate(p.y)), 1.5);
float a = sin(p.x * 37.0 + T * 3.1 + sin(p.y * 23.0 - T * 7.3) * 1.7);
float b = cos(p.y * 29.0 - T * 8.7 + sin(p.x * 17.0 + T * 2.3) * 1.3);
float k = Haze * Strength * edge;
return normalize(float3(a * k, b * k, 1.0));
""", [("UV", tc), ("T", tm), ("Haze", haze), ("Strength", strength)], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -300, 100, "Heat shimmer")
    mel.connect_material_property(n, "", MP.MP_NORMAL)
    zero = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -300, 300)
    zero.set_editor_property("r", 0.0)
    mel.connect_material_property(zero, "", MP.MP_OPACITY)
    ior = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -300, 400)
    ior.set_editor_property("r", 1.0)
    mel.connect_material_property(ior, "", MP.MP_REFRACTION)
    set_usages(mat)
    return finish(mat, "M_HeatHaze")


def make_instance(name, master, textures):
    path = DEST + "/" + name
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mi = assets.create_asset(name, DEST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, master)
    for param, tex in textures.items():
        if tex:
            mel.set_material_instance_texture_parameter_value(mi, param, tex)
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi)
    return mi


def main():
    use_legacy_fbx()
    log("source " + ART)
    tex_dest = DEST + "/Textures"
    textures = {}
    for s in ("Optics", "Mounts", "Sups"):
        textures[s] = {}
        for kind in ("BaseColor", "ORM", "Normal"):
            p = os.path.join(ART, "T_Att_%s_%s.png" % (s, kind))
            textures[s][kind] = import_texture(p, tex_dest, kind) if os.path.isfile(p) else None
            if not textures[s][kind]:
                log("WARNING missing " + p)
    master = make_attachment_master(textures["Sups"])
    mis = {s: make_instance("MI_Att_" + s, master, textures[s]) for s in textures}
    lens = {"M_OpticDot": make_dot(), "M_OpticScope": make_scope(),
            "M_OpticClear": make_glass("M_OpticClear", (0.02, 0.025, 0.03), 0.1, 0.03),
            "M_OpticObjective": make_glass("M_OpticObjective", (0.008, 0.014, 0.016), 1.0, 0.04)}
    make_haze()

    for name, s in MESHES.items():
        f = os.path.join(ART, name + ".fbx")
        if not os.path.isfile(f):
            log("WARNING missing " + f)
            continue
        if eal.does_asset_exist(DEST + "/" + name):
            eal.delete_asset(DEST + "/" + name)
        run_task(f, DEST, fbx_options(), name)
        sm = eal.load_asset(DEST + "/" + name)
        if not isinstance(sm, unreal.StaticMesh):
            log("ERROR %s did not import as a static mesh" % name)
            continue
        mats = list(sm.get_editor_property("static_materials"))
        names = []
        for m in mats:
            slot = str(m.get_editor_property("material_slot_name"))
            names.append(slot)
            m.set_editor_property("material_interface", lens[LENS[slot]] if slot in LENS else mis[s])
        sm.set_editor_property("static_materials", mats)
        eal.save_loaded_asset(sm)
        ext = sm.get_bounds().box_extent
        log("%s: slots %s, size cm X=%.1f Y=%.1f Z=%.1f" % (name, ", ".join(names), ext.x * 2, ext.y * 2, ext.z * 2))
    eal.save_directory(DEST, only_if_is_dirty=False, recursive=True)
    log("ALL DONE")


main()
