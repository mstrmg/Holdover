"""Assets for the time of day, the weather and the sounds of the woods (Environment/HoldoverEnvironment.*).

Run headless, Unreal Editor closed, after tools/fx/gen_env_textures.py and tools/audio/make_ambience_audio.py,
and BEFORE make_woods_materials.py (the woods materials read the parameter collection made here):
  UnrealEditor-Cmd.exe <Holdover.uproject> -run=pythonscript -script="<path>/make_environment_assets.py" -unattended -nop4 -nosplash -NullRHI

Sources (<repo parent>/art/):  environment/textures/T_*.png, audio/ambience/<Set>/SW_*.wav
Creates (the game finds all of them by name; anything missing just switches that part off):
  /Game/Environment/MPC_HoldoverEnv     wind, rain, wetness, clouds, night and lightning, set by the game every frame
  /Game/Environment/Textures/T_*        the generated textures
  /Game/Environment/M_CloudShadow       the sun's light function: shadows of the clouds drifting over the woods
  /Game/Environment/M_SkyDome           clouds lit by the sun and the sky, stars and the Milky Way at night
  /Game/Environment/M_Rain              falling streaks; MI_RainNear, MI_RainFar, MI_RoofDrips
  /Game/Environment/M_FallingLeaf       the leaves torn off in gusts
  /Game/Environment/M_Firefly           the fireflies' blink
  /Game/Audio/Ambience/<Set>/SW_*       the recordings (looping where the game plays them as beds)
"""
import glob
import os

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
ART = os.environ.get("HOLDOVER_ART_ROOT", os.path.normpath(os.path.join(HERE, "..", "..", "..", "art")))
if not os.path.isdir(ART):
    ART = r"D:\Claude area\Holdover\art"

ENV = "/Game/Environment"
TEXF = ENV + "/Textures"
MPC_PATH = ENV + "/MPC_HoldoverEnv"
assets = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
MP = unreal.MaterialProperty


def log(msg):
    unreal.log("[environment_assets] " + msg)


def setp(obj, name, value):
    try:
        obj.set_editor_property(name, value)
        return True
    except Exception as e:  # noqa
        log("could not set %s.%s: %s" % (type(obj).__name__, name, e))
        return False


def ensure_dir(path):
    if not eal.does_directory_exist(path):
        eal.make_directory(path)


# ---------------------------------------------------------------- parameter collection
SCALARS = {
    "WindSpeed": 2.0,      # m/s felt by the plants (mean x gust)
    "WindGust": 0.5,       # 0 lull .. 1 strong gust, at the player
    "WindPhase": 0.0,      # running sway phase (seconds-ish, faster in stronger wind)
    "PlantSway": 1.0,      # small-plant sway multiplier from the settings
    "Rain": 0.0,           # 0 .. 1 how hard it rains
    "Wetness": 0.0,        # 0 dry .. 1 soaked
    "Puddles": 0.0,        # 0 .. 1 how far the puddles have filled
    "CloudCover": 0.08,
    "CloudDarkness": 0.0,
    "Night": 0.0,          # 0 day .. 1 full night (stars)
    "Lightning": 0.0,      # flash brightness right now
}
VECTORS = {
    "WindDir": (1, 0, 0, 0),         # where the wind blows to (xy)
    "CloudOffset": (0, 0, 0, 0),     # metres the cloud field has drifted
    "CloudLit": (3000, 3000, 3000, 1),  # cd/m2 of the sunlit side of a cloud
    "CloudShade": (900, 900, 900, 1),   # cd/m2 of its shaded underside
    "SunDir": (0, 0, 1, 0),          # toward the sun
    "RoofMin": (0, 0, 0, 0),         # world box of the shelter roof (cm), the rain stops under it
    "RoofMax": (0, 0, 0, 0),
}


def make_collection():
    ensure_dir(ENV)
    if eal.does_asset_exist(MPC_PATH):
        mpc = eal.load_asset(MPC_PATH)
    else:
        mpc = assets.create_asset("MPC_HoldoverEnv", ENV, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    # Keep the parameters that exist (their ids are what materials remember); add the missing ones.
    scalars = list(mpc.get_editor_property("scalar_parameters"))
    vectors = list(mpc.get_editor_property("vector_parameters"))
    have_s = {str(p.get_editor_property("parameter_name")) for p in scalars}
    have_v = {str(p.get_editor_property("parameter_name")) for p in vectors}
    for name, v in SCALARS.items():
        if name not in have_s:
            p = unreal.CollectionScalarParameter()
            p.set_editor_property("parameter_name", name)
            p.set_editor_property("default_value", v)
            scalars.append(p)
    for name, v in VECTORS.items():
        if name not in have_v:
            p = unreal.CollectionVectorParameter()
            p.set_editor_property("parameter_name", name)
            p.set_editor_property("default_value", unreal.LinearColor(*v))
            vectors.append(p)
    mpc.set_editor_property("scalar_parameters", scalars)
    mpc.set_editor_property("vector_parameters", vectors)
    eal.save_loaded_asset(mpc, only_if_is_dirty=False)
    log("parameter collection: %d scalars, %d vectors" % (len(scalars), len(vectors)))
    return mpc


# ---------------------------------------------------------------- textures
TEXTURES = {  # name -> sRGB
    "T_CloudNoise": False,
    "T_RainStreaks": False,
    "T_RainDrips": False,
    "T_Leaves": True,
    "T_Stars": True,
}


def import_textures():
    ensure_dir(TEXF)
    src = os.path.join(ART, "environment", "textures")
    tasks = []
    for name in TEXTURES:
        f = os.path.join(src, name + ".png")
        if not os.path.isfile(f):
            log("missing %s (run tools/fx/gen_env_textures.py)" % f)
            continue
        t = unreal.AssetImportTask()
        t.filename = f
        t.destination_path = TEXF
        t.automated = True
        t.replace_existing = True
        t.save = False
        tasks.append(t)
    if tasks:
        assets.import_asset_tasks(tasks)
    out = {}
    for name, srgb in TEXTURES.items():
        path = "%s/%s" % (TEXF, name)
        if not eal.does_asset_exist(path):
            continue
        tex = eal.load_asset(path)
        setp(tex, "srgb", srgb)
        setp(tex, "max_texture_size", 2048)
        setp(tex, "lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
        if not srgb:
            setp(tex, "compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
        eal.save_loaded_asset(tex, only_if_is_dirty=False)
        out[name] = tex
    log("textures: %s" % ", ".join(sorted(out)))
    return out


# ---------------------------------------------------------------- material helpers
class Graph:
    def __init__(self, path, mpc):
        if eal.does_asset_exist(path):
            self.m = eal.load_asset(path)
            mel.delete_all_material_expressions(self.m)
        else:
            folder, name = path.rsplit("/", 1)
            self.m = assets.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
        self.mpc = mpc
        self.y = 0

    def e(self, cls, x=-1200, y=None, **props):
        if y is None:
            y = self.y
            self.y += 110
        n = mel.create_material_expression(self.m, cls, x, y)
        for k, v in props.items():
            setp(n, k, v)
        return n

    def env(self, name):
        """A value from the parameter collection."""
        n = self.e(unreal.MaterialExpressionCollectionParameter)
        setp(n, "collection", self.mpc)
        setp(n, "parameter_name", name)
        return n

    def scalar(self, name, v):
        return self.e(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=v)

    def vector(self, name, v):
        return self.e(unreal.MaterialExpressionVectorParameter, parameter_name=name, default_value=unreal.LinearColor(*v))

    def texobj(self, name, tex):
        return self.e(unreal.MaterialExpressionTextureObjectParameter, parameter_name=name, texture=tex)

    def custom(self, code, inputs, out="float3", x=-400, y=0):
        """HLSL with named inputs: inputs = [(name, node, output pin)]."""
        n = self.e(unreal.MaterialExpressionCustom, x, y)
        setp(n, "code", code)
        setp(n, "output_type", {
            "float1": unreal.CustomMaterialOutputType.CMOT_FLOAT1, "float2": unreal.CustomMaterialOutputType.CMOT_FLOAT2,
            "float3": unreal.CustomMaterialOutputType.CMOT_FLOAT3, "float4": unreal.CustomMaterialOutputType.CMOT_FLOAT4}[out])
        ins = []
        for name, _, _ in inputs:
            ci = unreal.CustomInput()
            ci.set_editor_property("input_name", name)
            ins.append(ci)
        setp(n, "inputs", ins)
        for name, node, pin in inputs:
            if not mel.connect_material_expressions(node, pin, n, name):
                log("%s: could not connect %s" % (self.m.get_name(), name))
        return n

    def mask(self, src, r, g, b, a=False):
        n = self.e(unreal.MaterialExpressionComponentMask, -200, None, r=r, g=g, b=b, a=a)
        mel.connect_material_expressions(src, "", n, "")
        return n

    def out(self, node, prop, pin=""):
        mel.connect_material_property(node, pin, prop)

    def finish(self):
        mel.recompile_material(self.m)
        eal.save_loaded_asset(self.m, only_if_is_dirty=False)
        log("built " + self.m.get_name())
        return self.m


def instance(path, parent, scalars=None, textures=None, vectors=None):
    folder, name = path.rsplit("/", 1)
    mi = eal.load_asset(path) if eal.does_asset_exist(path) else assets.create_asset(
        name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, parent)
    for k, v in (scalars or {}).items():
        mel.set_material_instance_scalar_parameter_value(mi, k, v)
    for k, v in (textures or {}).items():
        if v:
            mel.set_material_instance_texture_parameter_value(mi, k, v)
    for k, v in (vectors or {}).items():
        mel.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v))
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi, only_if_is_dirty=False)
    log("instance " + name)
    return mi


def usage(mat, *names):
    for n in names:
        if hasattr(unreal.MaterialUsage, n):
            mel.set_material_usage(mat, getattr(unreal.MaterialUsage, n))


# Coverage: how much of the sky a cloud field of this density covers (Cover 0 = clear, 1 = overcast).
CLOUD_FIELD = """
float Thr = 1.0 - Cover * 1.12;
float Base = Clouds.SampleLevel(CloudsSampler, UV, Mip).r;
float Fine = Clouds.SampleLevel(CloudsSampler, UV * 4.13 + float2(0.37, 0.71), Mip).g;
float D = Base * 0.8 + Fine * 0.2;
float Soft = 0.16 + 0.3 * Cover;
"""


def cloud_shadow(mpc, tex):
    """Light function on the sun: the shadow of each cloud, cast along the sun's direction onto the ground."""
    g = Graph(ENV + "/M_CloudShadow", mpc)
    setp(g.m, "material_domain", unreal.MaterialDomain.MD_LIGHT_FUNCTION)
    wp = g.e(unreal.MaterialExpressionWorldPosition)
    code = """
float3 L = normalize(SunDir.xyz + float3(0, 0, 1e-4));
float HeightCm = CloudHeightM * 100.0;
float T = (HeightCm - P.z) / max(L.z, 0.06);
float2 Metres = (P.xy + L.xy * T) / 100.0;
float2 UV = (Metres - Offset.xy) / TileM;
float Mip = 0.0;
""" + CLOUD_FIELD + """
float C = smoothstep(Thr - 0.04, Thr + Soft, D);
// Under a solid overcast the sun is already dimmed by the game; no patchwork then.
float S = Strength * (1.0 - smoothstep(0.8, 0.97, Cover));
return 1.0 - C * S;
"""
    c = g.custom(code, [
        ("P", wp, ""), ("SunDir", g.env("SunDir"), ""), ("Offset", g.env("CloudOffset"), ""),
        ("Cover", g.env("CloudCover"), ""), ("Clouds", g.texobj("Clouds", tex), ""),
        ("CloudHeightM", g.scalar("CloudHeightM", 1400.0), ""), ("TileM", g.scalar("TileM", 5200.0), ""),
        ("Strength", g.scalar("ShadowStrength", 0.82), "")], out="float1")
    g.out(c, MP.MP_EMISSIVE_COLOR)
    return g.finish()


def sky_dome(mpc, clouds, stars):
    """A huge sphere round the eye: clouds over the sky atmosphere, stars and the Milky Way through the gaps at night."""
    g = Graph(ENV + "/M_SkyDome", mpc)
    setp(g.m, "blend_mode", unreal.BlendMode.BLEND_ALPHA_COMPOSITE)
    setp(g.m, "shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    setp(g.m, "two_sided", True)
    if hasattr(unreal, "MaterialTranslucencyPass"):
        setp(g.m, "translucency_pass", unreal.MaterialTranslucencyPass.MTP_BEFORE_DOF)
    cam = g.e(unreal.MaterialExpressionCameraVectorWS)
    code = """
float3 V = -normalize(CamVec);                 // looking out
float Up = V.z;
float2 Metres = V.xy / max(Up, 0.03) * CloudHeightM;
float2 UV = (Metres - Offset.xy) / TileM;
float Mip = saturate((0.12 - Up) / 0.12) * 4.0;    // far toward the horizon the field gets small: soften it
""" + CLOUD_FIELD + """
float C = smoothstep(Thr, Thr + Soft, D);
// High wisps (cirrus) on fair days.
float Hi = Clouds.SampleLevel(CloudsSampler, UV * 0.55 + float2(0.21, 0.53), Mip).b;
C = saturate(C + smoothstep(0.62, 0.95, Hi) * 0.35 * smoothstep(0.03, 0.25, Cover) * (1.0 - Cover));
float A = C * smoothstep(-0.01, 0.07, Up);
// Light: the thick middle of a cloud is darker underneath, the thin edges glow, brighter toward the sun.
float Thick = smoothstep(Thr, Thr + 0.55, D);
float3 Sun = normalize(SunDir.xyz + float3(0, 0, 1e-4));
float Toward = pow(saturate(dot(V, Sun)), 5.0);
float3 Col = lerp(Lit.rgb, Shade.rgb, Thick) + Lit.rgb * Toward * (1.0 - Thick) * 0.9;
// Stars (stereographic, zenith in the middle) where the sky is clear.
float2 SUV = V.xy / (1.0 + max(Up, 0.0)) * 0.5 + 0.5;
float3 St = Stars.Sample(StarsSampler, SUV).rgb * StarBrightness * Night * smoothstep(-0.02, 0.12, Up);
float3 E = Col * A + St * (1.0 - A);
return float4(E, A);
"""
    c = g.custom(code, [
        ("CamVec", cam, ""), ("Offset", g.env("CloudOffset"), ""), ("Cover", g.env("CloudCover"), ""),
        ("Lit", g.env("CloudLit"), ""), ("Shade", g.env("CloudShade"), ""), ("SunDir", g.env("SunDir"), ""),
        ("Night", g.env("Night"), ""), ("Clouds", g.texobj("Clouds", clouds), ""), ("Stars", g.texobj("Stars", stars), ""),
        ("CloudHeightM", g.scalar("CloudHeightM", 1400.0), ""), ("TileM", g.scalar("TileM", 5200.0), ""),
        ("StarBrightness", g.scalar("StarBrightness", 0.06), "")], out="float4")
    g.out(g.mask(c, True, True, True), MP.MP_EMISSIVE_COLOR)
    g.out(g.mask(c, False, False, False, True), MP.MP_OPACITY)
    return g.finish()


def rain(mpc, streaks, drips):
    """Falling streaks on the inside of a cylinder round the eye (or on the roof's drip curtains)."""
    g = Graph(ENV + "/M_Rain", mpc)
    setp(g.m, "blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    setp(g.m, "shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    setp(g.m, "two_sided", True)
    if hasattr(unreal, "MaterialTranslucencyPass"):
        setp(g.m, "translucency_pass", unreal.MaterialTranslucencyPass.MTP_BEFORE_DOF)
    setp(g.m, "enable_responsive_aa", True)   # thin fast streaks would otherwise smear away
    wp = g.e(unreal.MaterialExpressionWorldPosition)
    cp = g.e(unreal.MaterialExpressionCameraPositionWS)
    uv = g.e(unreal.MaterialExpressionTextureCoordinate)
    tm = g.e(unreal.MaterialExpressionTime)
    code = """
// Across: around the cylinder (mesh U) or along the roof edge (world Y). Down: world height, so the streaks
// always fall down whichever way the mesh is mapped.
float Across = lerp(MeshUV.x * TilesAround, P.y / TileWidthCm, WorldU);
float Down = -P.z / TileHeightCm;
float T = Time * Speed;
float4 S1 = Tex.Sample(TexSampler, float2(Across, Down - T));
// Second layer: a whole number of tiles round the cylinder too, or it shows a hard seam where the mesh wraps.
float Across2 = lerp(MeshUV.x * round(TilesAround * 1.37), P.y / TileWidthCm * 1.37, WorldU);
float4 S2 = Tex.Sample(TexSampler, float2(Across2 + 0.5, Down * 0.8 - T * 0.85));
float Heavy = saturate(Amount * 2.0 - 1.0);
float A = S1.r + S1.g * StreamMix * Heavy + Layer2 * (S2.r + S2.g * StreamMix * Heavy);
// Fade at the cylinder's ends, right in front of the eye, and under the shelter roof.
float Ends = lerp(1.0, smoothstep(0.0, 0.18, MeshUV.y) * smoothstep(1.0, 0.82, MeshUV.y), FadeEnds);
float Near = saturate((distance(P, Cam) - 35.0) / 90.0);
float3 Lo = RoofMin.xyz - float3(10, 10, 400), Hi = RoofMax.xyz + float3(10, 10, 0);
float Inside = all(P > Lo) && all(P < Hi) && (RoofMax.z > RoofMin.z) ? 1.0 : 0.0;
float Roof = 1.0 - Inside * UseRoofMask;
return saturate(A) * saturate(Amount * 1.6) * Opacity * Ends * Near * Roof;
"""
    o = g.custom(code, [
        ("P", wp, ""), ("Cam", cp, ""), ("MeshUV", uv, ""), ("Time", tm, ""), ("Tex", g.texobj("Streaks", streaks), ""),
        ("Amount", g.scalar("Amount", 1.0), ""), ("Opacity", g.scalar("Opacity", 0.32), ""),
        ("TilesAround", g.scalar("TilesAround", 9.0), ""), ("TileWidthCm", g.scalar("TileWidthCm", 160.0), ""),
        ("TileHeightCm", g.scalar("TileHeightCm", 220.0), ""), ("Speed", g.scalar("Speed", 4.2), ""),
        ("WorldU", g.scalar("WorldU", 0.0), ""), ("FadeEnds", g.scalar("FadeEnds", 1.0), ""),
        ("Layer2", g.scalar("Layer2", 0.6), ""), ("StreamMix", g.scalar("StreamMix", 0.0), ""),
        ("UseRoofMask", g.scalar("UseRoofMask", 1.0), ""),
        ("RoofMin", g.env("RoofMin"), ""), ("RoofMax", g.env("RoofMax"), "")], out="float1", y=200)
    fade = g.e(unreal.MaterialExpressionDepthFade, -150, 300)
    setp(fade, "fade_distance_default", 40.0)
    mel.connect_material_expressions(o, "", fade, "Opacity")
    g.out(fade, MP.MP_OPACITY)
    # Brightness: rain shows the light of the sky behind and above it (dark at night, lit up by lightning).
    col = g.custom("return (Lit.rgb * 0.35 + Shade.rgb * 0.65) * Brightness;", [
        ("Lit", g.env("CloudLit"), ""), ("Shade", g.env("CloudShade"), ""), ("Brightness", g.scalar("Brightness", 0.22), "")], y=-200)
    g.out(col, MP.MP_EMISSIVE_COLOR)
    m = g.finish()
    # Thin, faint and short: rain in daylight is seen as fine grey lines, never white dashes.
    instance(ENV + "/MI_RainNear", m, {"TilesAround": 16.0, "TileHeightCm": 130.0, "Speed": 6.8, "Opacity": 0.2, "Layer2": 0.6,
                                       "Brightness": 0.11})
    instance(ENV + "/MI_RainFar", m, {"TilesAround": 48.0, "TileHeightCm": 200.0, "Speed": 4.4, "Opacity": 0.14, "Layer2": 0.8,
                                      "Brightness": 0.09})
    # Two offset layers so the row of drips along the roof edge does not visibly repeat; faint, like the rain.
    instance(ENV + "/MI_RoofDrips", m, {"WorldU": 1.0, "FadeEnds": 0.0, "UseRoofMask": 0.0, "TileWidthCm": 260.0,
                                        "TileHeightCm": 110.0, "Speed": 3.4, "Opacity": 0.3, "Layer2": 0.7, "StreamMix": 1.0,
                                        "Brightness": 0.12}, {"Streaks": drips})
    return m


def falling_leaf(mpc, leaves):
    g = Graph(ENV + "/M_FallingLeaf", mpc)
    setp(g.m, "blend_mode", unreal.BlendMode.BLEND_MASKED)
    setp(g.m, "two_sided", True)
    setp(g.m, "shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    uv = g.e(unreal.MaterialExpressionTextureCoordinate)
    kind = g.e(unreal.MaterialExpressionPerInstanceCustomData, data_index=0)
    atlas = g.custom("float K = floor(Kind + 0.5); return (frac(UV) + float2(fmod(K, 2.0), floor(K / 2.0))) * 0.5;",
                     [("UV", uv, ""), ("Kind", kind, "")], out="float2", x=-700)
    s = g.e(unreal.MaterialExpressionTextureSampleParameter2D, -450, 0, parameter_name="Leaves", texture=leaves)
    mel.connect_material_expressions(atlas, "", s, "UVs")
    g.out(s, MP.MP_BASE_COLOR, "RGB")
    g.out(s, MP.MP_OPACITY_MASK, "A")
    sss = g.e(unreal.MaterialExpressionMultiply, -200, 200)
    mel.connect_material_expressions(s, "RGB", sss, "A")
    setp(sss, "const_b", 0.7)
    g.out(sss, MP.MP_SUBSURFACE_COLOR)
    g.out(g.scalar("Roughness", 0.65), MP.MP_ROUGHNESS)
    usage(g.m, "MATUSAGE_INSTANCED_STATIC_MESHES")
    return g.finish()


def firefly(mpc):
    g = Graph(ENV + "/M_Firefly", mpc)
    setp(g.m, "blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    setp(g.m, "shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    setp(g.m, "enable_responsive_aa", True)
    glow = g.e(unreal.MaterialExpressionPerInstanceCustomData, data_index=0)
    cam = g.e(unreal.MaterialExpressionCameraVectorWS)
    nrm = g.e(unreal.MaterialExpressionVertexNormalWS)
    c = g.custom("float Soft = pow(saturate(dot(normalize(N), normalize(V))), 2.0); return Color.rgb * Glow * Brightness * Soft;",
                 [("Glow", glow, ""), ("V", cam, ""), ("N", nrm, ""), ("Color", g.vector("Color", (0.62, 1.0, 0.1, 1)), ""),
                  ("Brightness", g.scalar("Brightness", 40.0), "")])
    g.out(c, MP.MP_EMISSIVE_COLOR)
    usage(g.m, "MATUSAGE_INSTANCED_STATIC_MESHES")
    return g.finish()


# ---------------------------------------------------------------- sounds
LOOPS = {"Wind_Leaves", "Wind_Strong", "Wind_Rustle", "Insects_Cicada", "Insects_Night", "Rain_Light", "Rain_Heavy",
         "Rain_Roof", "Traffic", "Forest_Air"}


def import_sounds():
    root = os.path.join(ART, "audio", "ambience")
    total = 0
    for set_dir in sorted(glob.glob(os.path.join(root, "*"))):
        if not os.path.isdir(set_dir):
            continue
        dest = "/Game/Audio/Ambience/" + os.path.basename(set_dir)
        files = sorted(glob.glob(os.path.join(set_dir, "SW_*.wav")))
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
        # Sounds dropped from the build (fewer cuts of a recording) must go too: the game loads every _NN by name.
        keep = {os.path.splitext(os.path.basename(f))[0] for f in files}
        for path in eal.list_assets(dest, recursive=False, include_folder=False):
            name = path.rsplit("/", 1)[-1].split(".")[0]
            if name.startswith("SW_") and name not in keep:
                obj = path.split(".")[0]
                ok = eal.delete_asset(obj)
                # delete_asset can refuse while the asset is loaded or referenced; then remove the file itself.
                f = os.path.join(unreal.Paths.project_content_dir(), obj[len("/Game/"):] + ".uasset")
                if os.path.isfile(f):
                    try:
                        os.remove(f)
                        ok = True
                    except OSError as e:
                        log("WARNING: could not remove %s: %s" % (f, e))
                log(("removed leftover " if ok else "WARNING: could not remove leftover ") + name)
        for f in files:
            name = os.path.splitext(os.path.basename(f))[0]
            prefix = name[3:].rsplit("_", 1)[0]
            wave = eal.load_asset("%s/%s" % (dest, name))
            if wave:
                setp(wave, "looping", prefix in LOOPS)
                eal.save_loaded_asset(wave, only_if_is_dirty=False)
                total += 1
    log("ambience sounds: %d" % total)


def main():
    log("art folder: " + ART)
    mpc = make_collection()
    tex = import_textures()
    cloud_shadow(mpc, tex.get("T_CloudNoise"))
    sky_dome(mpc, tex.get("T_CloudNoise"), tex.get("T_Stars"))
    rain(mpc, tex.get("T_RainStreaks"), tex.get("T_RainDrips"))
    falling_leaf(mpc, tex.get("T_Leaves"))
    firefly(mpc)
    import_sounds()
    for folder in (ENV, "/Game/Audio/Ambience"):
        if eal.does_directory_exist(folder):
            eal.save_directory(folder, only_if_is_dirty=False, recursive=True)
    log("done")


main()
