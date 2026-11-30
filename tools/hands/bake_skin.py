"""Adds detail attributes, a packed UV map and a procedural skin material to SkinArms, bakes 2K textures,
swaps in an image-based preview material and exports the FBX.
cwd /tmp/bt/hp: BLEND=/tmp/hands/out/skin_m9.blend python3 /tmp/hands/bake_skin.py"""
import bpy, bmesh, numpy as np, os, math
from mathutils import Vector
OUT = "/tmp/hands/out"; TEX = OUT + "/tex"; os.makedirs(TEX, exist_ok=True)
RES = int(os.environ.get("RES", "2048"))
bpy.ops.wm.open_mainfile(filepath=os.environ.get("BLEND", OUT + "/skin_m9.blend"))
sc = bpy.context.scene
sk = sc.objects["SkinArms"]; ob = sk.parent; me = sk.data
ob.data.pose_position = 'REST'
B = ob.data.bones
P = np.array([v.co for v in me.vertices]); N = np.array([v.normal for v in me.vertices])
vg = {g.index: g.name for g in sk.vertex_groups}
W = {}
for v in me.vertices:
    for g in v.groups: W.setdefault(vg[g.group], np.zeros(len(P)))[v.index] = g.weight
def w(n): return W.get(n, np.zeros(len(P)))
def head(n): return np.array(B[n].head_local)
def nrm(a): return a / np.linalg.norm(a)

# ---- attributes: knuckle crease coordinate, back-of-hand side, region ----
crease = np.full(len(P), 9.0); jointy = np.zeros(len(P)); dorsal = np.zeros(len(P)); region = np.zeros(len(P))
for s in "lr":
    hand = head("hand_" + s)
    back = nrm(np.cross(head("index_01_" + s) - head("pinky_01_" + s), head("middle_01_" + s) - hand))
    # make 'back' point to the back of the hand: nails sit on the back side of the fingertips
    tipv = w("middle_03_" + s) > 0.8
    off = (P[tipv] - head("middle_03_" + s)) @ back
    # the side with the flatter (nail) surface is unclear from geometry; use the knuckle bulge: back of hand is
    # where the MCP knuckles stick out (vertices around middle_01 head farthest along +back vs -back)
    k = (np.linalg.norm(P - head("middle_01_" + s), axis=1) < 2.5)
    if k.any() and np.max((P[k] - head("middle_01_" + s)) @ back) < -np.min((P[k] - head("middle_01_" + s)) @ back):
        back = -back
    handw = sum(w(n) for n in W if n.endswith("_" + s) and not n.startswith(("upperarm", "lowerarm", "clavicle")))
    fingw = sum(w(n) for n in W if n.endswith("_" + s) and n.split("_")[0] in ("thumb", "index", "middle", "ring", "pinky") and "metacarpal" not in n)
    side = handw > 0.3
    dorsal[side] = np.clip(((N[side]) @ back), -1, 1)
    region = np.maximum(region, np.clip(handw, 0, 1) + np.clip(fingw, 0, 1))
    for f in ("thumb", "index", "middle", "ring", "pinky"):
        js = [(f + "_01_" + s, f + "_02_" + s), (f + "_02_" + s, f + "_03_" + s), (f + "_03_" + s, None)]
        if f == "thumb": js = js[1:]
        fw = sum(w("%s_0%d_%s" % (f, i, s)) for i in (1, 2, 3)) + (0 if f == "thumb" else w("%s_metacarpal_%s" % (f, s)) * 0)
        sel = fw > 0.2
        for a, b in js:
            if b is None: continue
            J = head(b); d = nrm(head(b) - head(a))
            t = (P - J) @ d
            better = sel & (np.abs(t) < np.abs(crease))
            crease[better] = t[better]
        # MCP knuckle (between metacarpal and _01) also creases on the back of the hand
        if f != "thumb":
            J = head(f + "_01_" + s); d = nrm(head(f + "_02_" + s) - J); t = (P - J) @ d
            sel2 = (w(f + "_01_" + s) + w("hand_" + s) + w(f + "_metacarpal_" + s)) > 0.3
            r = np.linalg.norm((P - J) - np.outer(t, d), axis=1)
            better = sel2 & (np.abs(t) < np.abs(crease)) & (r < 2.2)
            crease[better] = t[better]
# ---- short T-shirt sleeve over the upper arm: position along the upper arm (0 shoulder joint, 1 elbow) ----
SLEEVE_END = float(os.environ.get("SLEEVE_END", "0.52"))
armt = np.full(len(P), 9.0)
for s in "lr":
    H = head("upperarm_" + s); Lb = head("lowerarm_" + s); u = Lb - H; Lu = np.linalg.norm(u); u = u / Lu
    side = (P[:, 0] > 0) if H[0] > 0 else (P[:, 0] <= 0)
    armt[side] = ((P[side] - H) @ u) / Lu
upw = sum(w(n) for n in W if n.startswith(("upperarm", "clavicle")))
armt = np.where(upw > 0.02, armt, np.maximum(armt, 1.5))    # forearm and hand never belong to the sleeve
sl = np.clip((SLEEVE_END + 0.015 - armt) / 0.03, 0, 1)
# cloth stands off the skin a little, with a slightly thicker hem
lip = np.exp(-((armt - (SLEEVE_END - 0.02)) / 0.025) ** 2) * (armt < SLEEVE_END + 0.02)
off = sl * 0.32 + lip * 0.12
for i, v in enumerate(me.vertices):
    if off[i] > 0: v.co = v.co + v.normal * float(off[i])
me.update()
for name, arr in (("crease", crease), ("dorsal", dorsal), ("region", region), ("armt", armt)):
    a = me.attributes.get(name) or me.attributes.new(name, 'FLOAT', 'POINT')
    a.data.foreach_set("value", arr.astype(np.float32))

# ---- packed UV map for the 2K bake ----
if "UVMap" not in me.uv_layers:
    uv = me.uv_layers.new(name="UVMap")
me.uv_layers.active = me.uv_layers["UVMap"]
bpy.context.view_layer.objects.active = sk
for o in sc.objects: o.select_set(o == sk)
# hands get more texture detail than the arms: grow their UVs before packing (packing keeps relative sizes)
HAND_UV = float(os.environ.get("HAND_UV", "1.7"))
uvd = me.uv_layers["UVMap"].data
for p in me.polygons:
    if np.mean([region[v] for v in p.vertices]) > 0.3:
        for li in p.loop_indices: uvd[li].uv = uvd[li].uv * HAND_UV
bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='SELECT')
bpy.ops.uv.select_all(action='SELECT')
bpy.ops.uv.pack_islands(rotate=True, margin=0.004)
bpy.ops.object.mode_set(mode='OBJECT')
me.uv_layers["UVMap"].active_render = True

# ---- procedural skin (source for the bake) ----
mat = bpy.data.materials.new("SkinProc"); mat.use_nodes = True
nt = mat.node_tree; nd = nt.nodes; L = nt.links
for n in list(nd): nd.remove(n)
outn = nd.new("ShaderNodeOutputMaterial"); bsdf = nd.new("ShaderNodeBsdfPrincipled"); L.new(bsdf.outputs[0], outn.inputs[0])
tc = nd.new("ShaderNodeTexCoord")
def attr(n):
    a = nd.new("ShaderNodeAttribute"); a.attribute_name = n; return a.outputs["Fac"]
def math_(op, a, b=None, c=None, clamp=False):
    m = nd.new("ShaderNodeMath"); m.operation = op; m.use_clamp = clamp
    for i, x in enumerate((a, b, c)):
        if x is None: continue
        if isinstance(x, (int, float)): m.inputs[i].default_value = x
        else: L.new(x, m.inputs[i])
    return m.outputs[0]
def noise(scale, detail=4, rough=0.5, dist=0.0, coord=None):
    n = nd.new("ShaderNodeTexNoise"); n.inputs["Scale"].default_value = scale; n.inputs["Detail"].default_value = detail
    n.inputs["Roughness"].default_value = rough; n.inputs["Distortion"].default_value = dist
    L.new(coord or tc.outputs["Object"], n.inputs["Vector"]); return n
def mix(fac, a, b):
    m = nd.new("ShaderNodeMix"); m.data_type = 'RGBA'; m.blend_type = 'MIX'
    for sock, x in ((m.inputs[0], fac), (m.inputs[6], a), (m.inputs[7], b)):
        if isinstance(x, (int, float)): sock.default_value = x
        elif isinstance(x, tuple): sock.default_value = x
        else: L.new(x, sock)
    return m.outputs[2]
def mixf(fac, a, b):
    m = nd.new("ShaderNodeMix"); m.data_type = 'FLOAT'
    for sock, x in ((m.inputs[0], fac), (m.inputs[2], a), (m.inputs[3], b)):
        if isinstance(x, (int, float)): sock.default_value = x
        else: L.new(x, sock)
    return m.outputs[0]
def ramp(x, a, b):  # smoothstep a..b
    m = nd.new("ShaderNodeMapRange"); m.interpolation_type = 'SMOOTHSTEP'
    m.inputs[1].default_value = a; m.inputs[2].default_value = b; L.new(x, m.inputs[0]); return m.outputs[0]
nail_img = nd.new("ShaderNodeTexImage"); nail_img.image = bpy.data.images.load("/tmp/mpfb2/src/mpfb/data/textures/mpfb_fingernails.jpg")
nail_img.image.colorspace_settings.name = "Non-Color"; nail_img.interpolation = 'Cubic'
uvn = nd.new("ShaderNodeUVMap"); uvn.uv_map = "UVOrig"; L.new(uvn.outputs[0], nail_img.inputs[0])
nail = ramp(nail_img.outputs[0], 0.25, 0.75)
cr = attr("crease"); dors = attr("dorsal"); reg = attr("region")
# object coordinates are Manny cm (object scale 0.01 is on the armature)
skin = (0.56, 0.30, 0.21, 1)       # light-medium skin, linear
red = (0.55, 0.20, 0.14, 1); pale = (0.64, 0.38, 0.28, 1); brown = (0.30, 0.15, 0.09, 1)
c = mix(math_('MULTIPLY', noise(0.18, 3).outputs[0], 0.3), skin, red)           # blotchy redness (5 cm)
c = mix(math_('MULTIPLY', ramp(noise(1.2, 6).outputs[0], 0.45, 0.75), 0.25), c, pale)  # fine mottling
vor = nd.new("ShaderNodeTexVoronoi"); vor.inputs["Scale"].default_value = 0.6; L.new(tc.outputs["Object"], vor.inputs["Vector"])
spots = math_('MULTIPLY', ramp(vor.outputs["Color"], 0.965, 0.985), ramp(math_('SUBTRACT', 0.12, vor.outputs["Distance"]), 0.0, 0.05))
c = mix(math_('MULTIPLY', spots, 0.25), c, brown)                                     # sparse freckles / moles
jointy = math_('MULTIPLY', ramp(math_('SUBTRACT', 0.9, math_('ABSOLUTE', cr)), 0.0, 0.9), ramp(dors, 0.05, 0.5))
c = mix(math_('MULTIPLY', jointy, 0.45), c, red)                                     # redder knuckles
palm = math_('MULTIPLY', ramp(reg, 0.3, 1.2), ramp(math_('MULTIPLY', dors, -1), 0.1, 0.6))
c = mix(math_('MULTIPLY', palm, 0.45), c, (0.66, 0.32, 0.24, 1))                    # pinker palm and finger pads
tipred = math_('MULTIPLY', ramp(reg, 1.3, 2.0), 0.25)
c = mix(tipred, c, (0.60, 0.26, 0.20, 1))
# knuckle wrinkle lines (back side only)
wav = nd.new("ShaderNodeTexWave"); wav.wave_type = 'BANDS'; wav.bands_direction = 'X'
wav.inputs["Scale"].default_value = 1.0; wav.inputs["Distortion"].default_value = 3.0; wav.inputs["Detail"].default_value = 2
cv = nd.new("ShaderNodeCombineXYZ"); L.new(math_('MULTIPLY', cr, 0.9), cv.inputs[0])
L.new(math_('MULTIPLY', noise(2.0, 2).outputs[0], 0.4), cv.inputs[1]); L.new(cv.outputs[0], wav.inputs["Vector"])
lines = math_('MULTIPLY', ramp(wav.outputs["Fac"], 0.75, 1.0), math_('MULTIPLY', jointy, 1.0))
c = mix(math_('MULTIPLY', lines, 0.35), c, (0.32, 0.16, 0.11, 1))
nailc = mix(ramp(noise(3.0, 2).outputs[0], 0.3, 0.7), (0.50, 0.27, 0.22, 1), (0.56, 0.32, 0.27, 1))
c = mix(nail, c, nailc)
at = attr("armt")
sleeve = ramp(math_('SUBTRACT', SLEEVE_END, at), -0.002, 0.002)
hem = math_('MULTIPLY', ramp(math_('SUBTRACT', SLEEVE_END - 0.012, at), -0.0015, 0.0), ramp(math_('SUBTRACT', at, SLEEVE_END - 0.022), -0.0015, 0.0))
knit = nd.new("ShaderNodeTexWave"); knit.wave_type = 'BANDS'; knit.bands_direction = 'Z'; knit.inputs["Scale"].default_value = 6.0
knit.inputs["Distortion"].default_value = 0.6; L.new(tc.outputs["Object"], knit.inputs["Vector"])
cloth = mix(math_('MULTIPLY', noise(1.5, 6).outputs[0], 0.5), (0.30, 0.30, 0.29, 1), (0.36, 0.36, 0.35, 1))
cloth = mix(math_('MULTIPLY', hem, 0.6), cloth, (0.20, 0.20, 0.19, 1))
c = mix(sleeve, c, cloth)
L.new(c, bsdf.inputs["Base Color"])
rough = math_('ADD', 0.5, math_('MULTIPLY', math_('SUBTRACT', noise(2.5, 4).outputs[0], 0.5), 0.16))
rough = math_('ADD', rough, math_('MULTIPLY', lines, 0.1))
rough = mixf(nail, rough, 0.32)
rough = mixf(sleeve, rough, 0.88)
L.new(rough, bsdf.inputs["Roughness"])
# height: pores + fine skin texture + knuckle lines + nail edge
pv = nd.new("ShaderNodeTexVoronoi"); pv.inputs["Scale"].default_value = 9.0; L.new(tc.outputs["Object"], pv.inputs["Vector"])
pores = ramp(pv.outputs["Distance"], 0.0, 0.35)
fine = noise(6.0, 8, 0.6).outputs[0]
h = math_('ADD', math_('MULTIPLY', pores, 0.25), math_('MULTIPLY', fine, 0.45))
h = math_('SUBTRACT', h, math_('MULTIPLY', lines, 1.4))
h = math_('ADD', math_('MULTIPLY', h, math_('SUBTRACT', 1.0, nail)), math_('MULTIPLY', nail, 1.2))
folds = noise(0.35, 3, 0.5, 1.5).outputs[0]
clothh = math_('ADD', math_('MULTIPLY', knit.outputs["Fac"], float(os.environ.get("KNIT", "0.0"))), math_('MULTIPLY', folds, 2.5))   # knit bands alias into moire in game: off by default
clothh = math_('SUBTRACT', clothh, math_('MULTIPLY', hem, 0.6))
h = mixf(sleeve, h, clothh)
bump = nd.new("ShaderNodeBump"); bump.inputs["Strength"].default_value = 0.22; bump.inputs["Distance"].default_value = 0.0006
L.new(h, bump.inputs["Height"]); L.new(bump.outputs[0], bsdf.inputs["Normal"])
L.new(rough, bsdf.inputs["Roughness"])
bsdf.inputs["Subsurface Weight"].default_value = 0.0
sk.data.materials.clear(); sk.data.materials.append(mat)

# ---- bake ----
sc.render.engine = 'CYCLES'; sc.cycles.device = 'CPU'
def target(name, color):
    img = bpy.data.images.new(name, RES, RES, alpha=False, float_buffer=False)
    if not color: img.colorspace_settings.name = "Non-Color"
    t = nd.new("ShaderNodeTexImage"); t.image = img; nd.active = t; t.select = True
    return img, t
def save(img, path):
    img.filepath_raw = path; img.file_format = 'PNG'; img.save()
bk = sc.render.bake; bk.margin = 12; bk.use_selected_to_active = False
for o in sc.objects: o.select_set(o == sk)
sc.cycles.samples = 1
img, t = target("T_Hands_BaseColor", True)
bk.use_pass_direct = False; bk.use_pass_indirect = False; bk.use_pass_color = True
bpy.ops.object.bake(type='DIFFUSE', uv_layer="UVMap"); save(img, TEX + "/T_Hands_BaseColor.png"); nd.remove(t)
img, t = target("T_Hands_Rough", False)
bpy.ops.object.bake(type='ROUGHNESS', uv_layer="UVMap"); save(img, TEX + "/T_Hands_Rough.png"); nd.remove(t)
sc.cycles.samples = 4
img, t = target("T_Hands_Normal", False)
bk.normal_space = 'TANGENT'
bpy.ops.object.bake(type='NORMAL', uv_layer="UVMap"); save(img, TEX + "/T_Hands_Normal.png"); nd.remove(t)
# nail mask for the UE material (less scattering on nails)
cm = nd.new("ShaderNodeCombineColor"); L.new(nail, cm.inputs[0]); L.new(sleeve, cm.inputs[1])
em = nd.new("ShaderNodeEmission"); L.new(cm.outputs[0], em.inputs[0]); L.new(em.outputs[0], outn.inputs[0])
img, t = target("T_Hands_Nail", False); sc.cycles.samples = 1
bpy.ops.object.bake(type='EMIT', uv_layer="UVMap"); save(img, TEX + "/T_Hands_Nail.png"); nd.remove(t)
L.new(bsdf.outputs[0], outn.inputs[0])
bpy.ops.wm.save_as_mainfile(filepath=OUT + "/skin_baked.blend")
print("baked to", TEX)
