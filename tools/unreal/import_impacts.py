"""Imports the bullet impact textures and sounds and builds their materials.

Run headless after tools/fx/gen_impact_textures.py and tools/audio/make_impact_audio.py (Unreal Editor closed):
  UnrealEditor-Cmd.exe <Holdover.uproject> -run=pythonscript -script="<path>/import_impacts.py" -unattended -nop4 -nosplash -NullRHI

Sources (<repo parent>/art/):  fx/impacts/*.png   audio/Impacts/*.wav
Creates:
  /Game/FX/Impacts/T_Impact*                          textures
  /Game/FX/Impacts/M_ImpactMark + MI_Mark_<Paper|Steel|Wood|Ground>   decal material and one instance per atlas
  /Game/FX/Impacts/M_ImpactBits                       flying pieces (instanced cards, frame + brightness per instance)
  /Game/FX/Impacts/M_ImpactDust                       dust and jets (frame, opacity, colour per instance)
  /Game/FX/Impacts/M_ImpactSpark                      sparks and the rifle flash on steel (brightness, colour per instance)
  /Game/Audio/Impacts/SW_*                            impact sounds
The game finds all of these by name (Impacts/HoldoverImpactSubsystem.cpp).
"""
import glob
import os

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
ART = os.environ.get("HOLDOVER_ART_ROOT", os.path.normpath(os.path.join(HERE, "..", "..", "..", "art")))
if not os.path.isdir(ART):
    ART = r"D:\Claude area\Holdover\art"
DEST = "/Game/FX/Impacts"

assets = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
MP = unreal.MaterialProperty


def log(msg):
    unreal.log("[import_impacts] " + msg)


def setp(obj, name, value):
    try:
        obj.set_editor_property(name, value)
        return True
    except Exception as e:  # noqa
        log("could not set %s.%s: %s" % (type(obj).__name__, name, e))
        return False


def import_files(files, dest):
    tasks = []
    for f in files:
        t = unreal.AssetImportTask()
        t.filename = f
        t.destination_path = dest
        t.automated = True
        t.replace_existing = True
        t.save = False
        tasks.append(t)
    if tasks:
        assets.import_asset_tasks(tasks)
    log("imported %d files into %s" % (len(tasks), dest))


# ---------------------------------------------------------------- textures
def import_textures():
    src = os.path.join(ART, "fx", "impacts")
    files = sorted(glob.glob(os.path.join(src, "T_Impact*.png")))
    import_files(files, DEST)
    for f in files:
        name = os.path.splitext(os.path.basename(f))[0]
        tex = unreal.load_asset(DEST + "/" + name)
        if not tex:
            log("missing texture " + name)
            continue
        setp(tex, "max_texture_size", 2048)
        setp(tex, "lod_group", unreal.TextureGroup.TEXTUREGROUP_EFFECTS)
        if name.endswith("_N"):
            setp(tex, "srgb", False)
            setp(tex, "compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
            setp(tex, "flip_green_channel", False)
        elif name.endswith("_M"):
            setp(tex, "srgb", False)
            setp(tex, "compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
        elif name == "T_ImpactDust":
            setp(tex, "srgb", False)
            setp(tex, "compression_settings", unreal.TextureCompressionSettings.TC_GRAYSCALE)
        else:
            setp(tex, "srgb", True)
        # Every atlas frame has an empty border, so clamping keeps neighbours from bleeding in at small mips.
        setp(tex, "address_x", unreal.TextureAddress.TA_CLAMP)
        setp(tex, "address_y", unreal.TextureAddress.TA_CLAMP)
        eal.save_loaded_asset(tex)


# ---------------------------------------------------------------- helpers
SUBUV = """float F = floor(Frame + 0.5);
float Col = fmod(F, 4.0);
float Row = floor(F / 4.0);
return (clamp(frac(UV), 0.002, 0.998) + float2(Col, Row)) / 4.0;"""


def new_material(name):
    path = DEST + "/" + name
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    return assets.create_asset(name, DEST, unreal.Material, unreal.MaterialFactoryNew())


def expr(mat, cls, x, y, **props):
    e = mel.create_material_expression(mat, cls, x, y)
    for k, v in props.items():
        setp(e, k, v)
    return e


def link(a, a_out, b, b_in):
    if not mel.connect_material_expressions(a, a_out, b, b_in):
        log("could not connect %s.%s -> %s.%s" % (type(a).__name__, a_out, type(b).__name__, b_in))


CARD_UV = """// The engine plane is 100 x 100 around its centre. Texture V runs from the card's -X end (V = 1, the image's
// bottom row, where a jet frame starts) to its +X end (V = 0), U across it.
return float2(P.y / 100.0 + 0.5, 0.5 - P.x / 100.0);"""


def card_uv(mat, x, y):
    """Texture coordinates from the card's own local position (falls back to the mesh UVs if that fails)."""
    try:
        cls = getattr(unreal, "MaterialExpressionPreSkinnedPosition", None) or getattr(unreal, "MaterialExpressionLocalPosition")
        pos = expr(mat, cls, x - 300, y)
        interp = expr(mat, unreal.MaterialExpressionVertexInterpolator, x - 150, y)
        if not mel.connect_material_expressions(pos, "", interp, ""):
            raise RuntimeError("interpolator input")
        c = expr(mat, unreal.MaterialExpressionCustom, x, y, code=CARD_UV, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT2)
        i_p = unreal.CustomInput()
        i_p.set_editor_property("input_name", "P")
        c.set_editor_property("inputs", [i_p])
        link(interp, "", c, "P")
        return c
    except Exception as e:  # noqa
        log("card UVs from local position failed (%s): using mesh UVs" % e)
        return None


def subuv(mat, frame_expr, x, y, uv_expr=None):
    uv = uv_expr or expr(mat, unreal.MaterialExpressionTextureCoordinate, x - 250, y)
    c = expr(mat, unreal.MaterialExpressionCustom, x, y, code=SUBUV, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT2)
    i_uv = unreal.CustomInput()
    i_uv.set_editor_property("input_name", "UV")
    i_fr = unreal.CustomInput()
    i_fr.set_editor_property("input_name", "Frame")
    c.set_editor_property("inputs", [i_uv, i_fr])
    link(uv, "", c, "UV")
    link(frame_expr, "", c, "Frame")
    return c


def custom_data(mat, index, x, y, default=0.0):
    e = expr(mat, unreal.MaterialExpressionPerInstanceCustomData, x, y, data_index=index)
    setp(e, "const_default_value", default)
    return e


def tex_sample(mat, tex, uvs, x, y, sampler=None, param=None):
    if param:
        s = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, x, y, parameter_name=param, texture=tex)
    else:
        s = expr(mat, unreal.MaterialExpressionTextureSample, x, y, texture=tex)
    if sampler is not None:
        setp(s, "sampler_type", sampler)
    link(uvs, "", s, "UVs")
    return s


# ---------------------------------------------------------------- decals
def build_mark_material():
    mat = new_material("M_ImpactMark")
    setp(mat, "material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    setp(mat, "blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    frame = expr(mat, unreal.MaterialExpressionScalarParameter, -900, 0, parameter_name="Frame", default_value=0.0)
    uvs = subuv(mat, frame, -650, 0)
    bc_t = unreal.load_asset(DEST + "/T_ImpactPaper_BC")
    n_t = unreal.load_asset(DEST + "/T_ImpactPaper_N")
    m_t = unreal.load_asset(DEST + "/T_ImpactPaper_M")
    bc = tex_sample(mat, bc_t, uvs, -350, -200, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, "BaseColorTex")
    nm = tex_sample(mat, n_t, uvs, -350, 100, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, "NormalTex")
    mk = tex_sample(mat, m_t, uvs, -350, 400, unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, "MaskTex")
    tint = expr(mat, unreal.MaterialExpressionVectorParameter, -350, -400, parameter_name="Tint",
                default_value=unreal.LinearColor(1, 1, 1, 1))
    mul = expr(mat, unreal.MaterialExpressionMultiply, -100, -250)
    link(bc, "RGB", mul, "A")
    link(tint, "", mul, "B")
    mel.connect_material_property(mul, "", MP.MP_BASE_COLOR)
    # Opacity: the alpha, faded when the decal is seen at a steep angle to its box (stops smearing down the sides of
    # a post or onto the floor under a plate).
    fade = expr(mat, unreal.MaterialExpressionScalarParameter, -350, 650, parameter_name="Opacity", default_value=1.0)
    om = expr(mat, unreal.MaterialExpressionMultiply, -100, 500)
    link(bc, "A", om, "A")
    link(fade, "", om, "B")
    mel.connect_material_property(om, "", MP.MP_OPACITY)
    mel.connect_material_property(nm, "RGB", MP.MP_NORMAL)
    mel.connect_material_property(mk, "R", MP.MP_ROUGHNESS)
    mel.connect_material_property(mk, "G", MP.MP_METALLIC)
    # Specular from the mask's blue channel: low on soil and in holes, so they stay dark instead of mirroring the sky.
    mel.connect_material_property(mk, "B", MP.MP_SPECULAR)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    log("built M_ImpactMark")
    return mat


def build_mark_instances(parent):
    for atlas in ("Paper", "Steel", "Wood", "Ground"):
        name = "MI_Mark_" + atlas
        path = DEST + "/" + name
        if eal.does_asset_exist(path):
            eal.delete_asset(path)
        mi = assets.create_asset(name, DEST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(mi, parent)
        for param, suffix in (("BaseColorTex", "_BC"), ("NormalTex", "_N"), ("MaskTex", "_M")):
            tex = unreal.load_asset(DEST + "/T_Impact" + atlas + suffix)
            if tex:
                mel.set_material_instance_texture_parameter_value(mi, param, tex)
            else:
                log("missing T_Impact%s%s" % (atlas, suffix))
        mel.update_material_instance(mi)
        eal.save_loaded_asset(mi)
        log("built " + name)


# ---------------------------------------------------------------- flying pieces
def instanced(mat):
    setp(mat, "used_with_instanced_static_meshes", True)


def build_bits_material():
    mat = new_material("M_ImpactBits")
    instanced(mat)
    setp(mat, "blend_mode", unreal.BlendMode.BLEND_MASKED)
    setp(mat, "two_sided", True)
    setp(mat, "opacity_mask_clip_value", 0.4)
    frame = custom_data(mat, 0, -900, 0)
    bright = custom_data(mat, 1, -400, -350, 1.0)
    uvs = subuv(mat, frame, -650, 0)
    bc = tex_sample(mat, unreal.load_asset(DEST + "/T_ImpactBits_BC"), uvs, -350, -150, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    nm = tex_sample(mat, unreal.load_asset(DEST + "/T_ImpactBits_N"), uvs, -350, 200, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    mul = expr(mat, unreal.MaterialExpressionMultiply, -100, -200)
    link(bc, "RGB", mul, "A")
    link(bright, "", mul, "B")
    mel.connect_material_property(mul, "", MP.MP_BASE_COLOR)
    mel.connect_material_property(bc, "A", MP.MP_OPACITY_MASK)
    mel.connect_material_property(nm, "RGB", MP.MP_NORMAL)
    rough = expr(mat, unreal.MaterialExpressionConstant, -100, 350, r=0.8)
    mel.connect_material_property(rough, "", MP.MP_ROUGHNESS)
    # Leaves and paper let a little light through when the sun is behind them.
    sss = expr(mat, unreal.MaterialExpressionMultiply, -100, 450)
    k = expr(mat, unreal.MaterialExpressionConstant, -250, 500, r=0.0)
    link(mul, "", sss, "A")
    link(k, "", sss, "B")
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    log("built M_ImpactBits")


def build_dust_material():
    mat = new_material("M_ImpactDust")
    instanced(mat)
    setp(mat, "blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    setp(mat, "two_sided", True)
    # Volumetric, per vertex: soft lighting with no hard edges (per-pixel surface lighting gave the puffs blocky,
    # straight-edged patches in round 4). Shade under the canopy comes from the darker colours the game passes in.
    mode = getattr(unreal.TranslucencyLightingMode, "TLM_VOLUMETRIC_PER_VERTEX_DIRECTIONAL", None)
    setp(mat, "translucency_lighting_mode", mode if mode is not None else unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL)
    frame = custom_data(mat, 0, -900, 0)
    opacity = custom_data(mat, 1, -400, 300, 0.3)
    r = custom_data(mat, 2, -700, -400, 0.3)
    g = custom_data(mat, 3, -700, -300, 0.25)
    b = custom_data(mat, 4, -700, -200, 0.2)
    rg = expr(mat, unreal.MaterialExpressionAppendVector, -500, -350)
    link(r, "", rg, "A")
    link(g, "", rg, "B")
    rgb = expr(mat, unreal.MaterialExpressionAppendVector, -350, -300)
    link(rg, "", rgb, "A")
    link(b, "", rgb, "B")
    mel.connect_material_property(rgb, "", MP.MP_BASE_COLOR)
    uvs = subuv(mat, frame, -650, 0, uv_expr=card_uv(mat, -1150, 0))
    tex = tex_sample(mat, unreal.load_asset(DEST + "/T_ImpactDust"), uvs, -350, 0, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)
    m1 = expr(mat, unreal.MaterialExpressionMultiply, -100, 150)
    link(tex, "R", m1, "A")
    link(opacity, "", m1, "B")
    fade = expr(mat, unreal.MaterialExpressionDepthFade, 50, 300)
    setp(fade, "fade_distance_default", 12.0)
    link(m1, "", fade, "Opacity")
    mel.connect_material_property(fade, "", MP.MP_OPACITY)
    rough = expr(mat, unreal.MaterialExpressionConstant, -100, 450, r=1.0)
    mel.connect_material_property(rough, "", MP.MP_ROUGHNESS)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    log("built M_ImpactDust")


SPARK = """float2 d = UV * 2.0 - 1.0;
// A soft round glow in the card's own space: on a square card a round flash, on a long thin card a streak whose
// ends taper off, a little brighter at its head.
float r2 = d.x * d.x + d.y * d.y;
return exp(-r2 * 5.0) * saturate(1.0 - r2) * (0.45 + 0.55 * saturate(d.x * 0.5 + 0.5));"""


def build_spark_material():
    mat = new_material("M_ImpactSpark")
    instanced(mat)
    setp(mat, "blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    setp(mat, "shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    setp(mat, "two_sided", True)
    setp(mat, "enable_responsive_aa", True)
    bright = custom_data(mat, 0, -700, 0, 1.0)
    r = custom_data(mat, 1, -900, -400, 1.0)
    g = custom_data(mat, 2, -900, -300, 0.7)
    b = custom_data(mat, 3, -900, -200, 0.4)
    rg = expr(mat, unreal.MaterialExpressionAppendVector, -700, -350)
    link(r, "", rg, "A")
    link(g, "", rg, "B")
    rgb = expr(mat, unreal.MaterialExpressionAppendVector, -550, -300)
    link(rg, "", rgb, "A")
    link(b, "", rgb, "B")
    uv = expr(mat, unreal.MaterialExpressionTextureCoordinate, -900, 200)
    shape = expr(mat, unreal.MaterialExpressionCustom, -650, 200, code=SPARK, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    i_uv = unreal.CustomInput()
    i_uv.set_editor_property("input_name", "UV")
    shape.set_editor_property("inputs", [i_uv])
    link(uv, "", shape, "UV")
    m1 = expr(mat, unreal.MaterialExpressionMultiply, -400, -100)
    link(rgb, "", m1, "A")
    link(shape, "", m1, "B")
    m2 = expr(mat, unreal.MaterialExpressionMultiply, -250, 0)
    link(m1, "", m2, "A")
    link(bright, "", m2, "B")
    gain = expr(mat, unreal.MaterialExpressionConstant, -400, 150, r=6.0)
    m3a = expr(mat, unreal.MaterialExpressionMultiply, -100, 50)
    link(m2, "", m3a, "A")
    link(gain, "", m3a, "B")
    # Fade where the flash card cuts into the plate, so it never ends in a straight edge.
    soft = expr(mat, unreal.MaterialExpressionDepthFade, -250, 250)
    setp(soft, "fade_distance_default", 1.5)
    m3 = expr(mat, unreal.MaterialExpressionMultiply, -50, 120)
    link(m3a, "", m3, "A")
    link(soft, "", m3, "B")
    out = m3
    try:
        # Brightness relative to how the eye is adapted, like the muzzle flash: sparks read in sun and shade alike.
        eye = expr(mat, unreal.MaterialExpressionEyeAdaptationInverse, 100, 50)
        if mel.connect_material_expressions(m3, "", eye, ""):  # its one input (LightValueInput in 5.8)
            out = eye
        else:
            log("EyeAdaptationInverse input not connected; spark brightness is absolute")
    except Exception as e:  # noqa
        log("no EyeAdaptationInverse node: %s" % e)
    mel.connect_material_property(out, "", MP.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    log("built M_ImpactSpark")


# ---------------------------------------------------------------- sounds
def import_sounds():
    files = sorted(glob.glob(os.path.join(ART, "audio", "Impacts", "*.wav")))
    import_files(files, "/Game/Audio/Impacts")


def main():
    log("art folder: " + ART)
    import_textures()
    parent = build_mark_material()
    build_mark_instances(parent)
    build_bits_material()
    build_dust_material()
    build_spark_material()
    import_sounds()
    for folder in (DEST, "/Game/Audio/Impacts"):
        if eal.does_directory_exist(folder):
            eal.save_directory(folder, only_if_is_dirty=False, recursive=True)
    log("done")


main()
