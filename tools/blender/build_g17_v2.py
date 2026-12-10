# Glock-17-style polymer striker pistol (GunId Pistol_G17), built 2026-12-09 from real Gen 4 side photos at true size
# (spec 202 mm long, slide 186 x 25.5 mm, grip 32 mm wide, 114 mm barrel; as traced 200.9 / 185.2 mm). No maker names or logos: the only markings are
# "9x19" and a made-up serial. Run after holdover_lib.py and holdover_lib2.py with FRAME_JSON set (g17_frame.json from
# trace_g17.py). Authored directly in gun space: slide rear X = 0, bore axis Z = 0, X forward, Y left, Z up, mm.
import bpy, bmesh, json, math, os
from mathutils import Vector, Matrix
globals().update(bpy.app.driver_namespace["hb"]); globals().update(bpy.app.driver_namespace["hb2"]); hb = bpy.app.driver_namespace["hb"]
FR = json.load(open(FRAME_JSON))
G = coll("G17")
CUT = coll("_cutters")
SB = FR["_scale"]["slide_bottom"]          # slide bottom / frame top, -9.8
ST = 10.95                                  # slide top
W_SL = 12.75    # slide half width (25.5 mm)
W_FR = 12.45    # frame half width under the slide and along the dust cover
W_GR = 15.9     # grip half width (32 mm across the grip)
W_GD = 5.7      # trigger guard half width
SM = 2          # Chaikin passes on every traced outline
from shapely.geometry import Polygon as _SP, LinearRing as _LR, box as _BX
def seg(polys, L=1.2):
    """split long edges before the Chaikin smoothing in slab(): each Chaikin pass cuts a quarter of the neighbouring edges
    off every corner, so one long straight edge turned a slide corner into a 45 mm chamfer"""
    def ring(r):
        rr = _LR([tuple(v) for v in r]).segmentize(L); return [tuple(v) for v in list(rr.coords)[:-1]]
    if isinstance(polys, dict): polys = [polys]
    if polys and not isinstance(polys[0], dict): return ring(polys)
    return [{"outer": ring(p["outer"]), "holes": [ring(h) for h in p.get("holes", [])]} for p in polys]

# ---------------- materials ----------------
def polymer(name, base, rough=0.62, grain=1.0):
    """black glass-filled polymer: faint colour/roughness drift and a fine matte grain (bump, baked into the normal map)"""
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    m.use_nodes = True; nt = m.node_tree; nt.nodes.clear(); N = nt.nodes; L = nt.links
    out = N.new("ShaderNodeOutputMaterial"); b = N.new("ShaderNodeBsdfPrincipled"); tc = N.new("ShaderNodeTexCoord")
    b.inputs["Metallic"].default_value = 0.0
    big = N.new("ShaderNodeTexNoise"); big.inputs["Scale"].default_value = 45.0; big.inputs["Detail"].default_value = 3.0
    L.new(tc.outputs["Object"], big.inputs["Vector"])
    rr = N.new("ShaderNodeMapRange"); rr.inputs["To Min"].default_value = rough - 0.05; rr.inputs["To Max"].default_value = rough + 0.06
    L.new(big.outputs["Fac"], rr.inputs["Value"]); L.new(rr.outputs["Result"], b.inputs["Roughness"])
    cm = N.new("ShaderNodeMix"); cm.data_type = "RGBA"; cm.inputs["A"].default_value = (*base, 1)
    cm.inputs["B"].default_value = tuple(min(1, c*1.35) for c in base) + (1,)
    L.new(big.outputs["Fac"], cm.inputs["Factor"]); L.new(cm.outputs["Result"], b.inputs["Base Color"])
    fine = N.new("ShaderNodeTexNoise"); fine.inputs["Scale"].default_value = 2600.0; fine.inputs["Detail"].default_value = 2.0
    L.new(tc.outputs["Object"], fine.inputs["Vector"])
    bu = N.new("ShaderNodeBump"); bu.inputs["Strength"].default_value = 0.12*grain; bu.inputs["Distance"].default_value = 0.00004
    L.new(fine.outputs["Fac"], bu.inputs["Height"]); L.new(bu.outputs["Normal"], b.inputs["Normal"])
    L.new(b.outputs["BSDF"], out.inputs["Surface"]); m.diffuse_color = (*base, 1); return m

def stipple(name, base, rough=0.7, pitch=2.25, rake=22.0):
    """Gen-4 style grip texture: raised square bumps on a pitch-mm grid, leaning with the grip on the sides
    (object X/Z) and straight on the front and back straps (object Y/Z), plus the fine polymer grain"""
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    m.use_nodes = True; nt = m.node_tree; nt.nodes.clear(); N = nt.nodes; L = nt.links
    out = N.new("ShaderNodeOutputMaterial"); b = N.new("ShaderNodeBsdfPrincipled"); tc = N.new("ShaderNodeTexCoord")
    b.inputs["Roughness"].default_value = rough
    def squares(vec, ia, ib):
        sep = N.new("ShaderNodeSeparateXYZ"); L.new(vec, sep.inputs["Vector"]); ds = []
        for comp in (ia, ib):
            mu = N.new("ShaderNodeMath"); mu.operation = "MULTIPLY"; mu.inputs[1].default_value = 1.0/(pitch*MM)
            L.new(sep.outputs[comp], mu.inputs[0])
            fr = N.new("ShaderNodeMath"); fr.operation = "FRACT"; L.new(mu.outputs[0], fr.inputs[0])
            sb = N.new("ShaderNodeMath"); sb.operation = "SUBTRACT"; sb.inputs[1].default_value = 0.5; L.new(fr.outputs[0], sb.inputs[0])
            ab = N.new("ShaderNodeMath"); ab.operation = "ABSOLUTE"; L.new(sb.outputs[0], ab.inputs[0]); ds.append(ab)
        mx = N.new("ShaderNodeMath"); mx.operation = "MAXIMUM"; L.new(ds[0].outputs[0], mx.inputs[0]); L.new(ds[1].outputs[0], mx.inputs[1])
        mr = N.new("ShaderNodeMapRange"); mr.inputs["From Min"].default_value = 0.12; mr.inputs["From Max"].default_value = 0.30
        mr.inputs["To Min"].default_value = 1.0; mr.inputs["To Max"].default_value = 0.0; L.new(mx.outputs[0], mr.inputs["Value"])
        return mr.outputs["Result"]
    mp = N.new("ShaderNodeMapping"); mp.inputs["Rotation"].default_value = (0, math.radians(rake), 0)
    L.new(tc.outputs["Object"], mp.inputs["Vector"])
    h_side = squares(mp.outputs["Vector"], "X", "Z")
    h_strap = squares(tc.outputs["Object"], "Y", "Z")
    geo = N.new("ShaderNodeNewGeometry"); sn = N.new("ShaderNodeSeparateXYZ"); L.new(geo.outputs["Normal"], sn.inputs["Vector"])
    ay = N.new("ShaderNodeMath"); ay.operation = "ABSOLUTE"; L.new(sn.outputs["Y"], ay.inputs[0])
    w = N.new("ShaderNodeMapRange"); w.inputs["From Min"].default_value = 0.45; w.inputs["From Max"].default_value = 0.65
    L.new(ay.outputs[0], w.inputs["Value"])
    hm = N.new("ShaderNodeMix"); hm.data_type = "FLOAT"; L.new(w.outputs["Result"], hm.inputs["Factor"])
    L.new(h_strap, hm.inputs["A"]); L.new(h_side, hm.inputs["B"])
    fine = N.new("ShaderNodeTexNoise"); fine.inputs["Scale"].default_value = 2600.0; L.new(tc.outputs["Object"], fine.inputs["Vector"])
    hs = N.new("ShaderNodeMath"); hs.operation = "MULTIPLY_ADD"; hs.inputs[2].default_value = 0.0
    L.new(fine.outputs["Fac"], hs.inputs[0]); hs.inputs[1].default_value = 0.08
    ht = N.new("ShaderNodeMath"); ht.operation = "ADD"; L.new(hm.outputs["Result"], ht.inputs[0]); L.new(hs.outputs[0], ht.inputs[1])
    bu = N.new("ShaderNodeBump"); bu.inputs["Strength"].default_value = 0.9; bu.inputs["Distance"].default_value = 0.00035
    L.new(ht.outputs[0], bu.inputs["Height"]); L.new(bu.outputs["Normal"], b.inputs["Normal"])
    sh = N.new("ShaderNodeMapRange"); sh.inputs["To Min"].default_value = 0.72; sh.inputs["To Max"].default_value = 1.0
    L.new(hm.outputs["Result"], sh.inputs["Value"])
    cm = N.new("ShaderNodeMix"); cm.data_type = "RGBA"; cm.blend_type = "MULTIPLY"; cm.inputs["Factor"].default_value = 1.0
    cm.inputs["A"].default_value = (*base, 1)
    cs = N.new("ShaderNodeCombineColor"); L.new(sh.outputs["Result"], cs.inputs[0]); L.new(sh.outputs["Result"], cs.inputs[1]); L.new(sh.outputs["Result"], cs.inputs[2])
    L.new(cs.outputs["Color"], cm.inputs["B"]); L.new(cm.outputs["Result"], b.inputs["Base Color"])
    rv = N.new("ShaderNodeMapRange"); rv.inputs["To Min"].default_value = rough + 0.06; rv.inputs["To Max"].default_value = rough - 0.08
    L.new(hm.outputs["Result"], rv.inputs["Value"]); L.new(rv.outputs["Result"], b.inputs["Roughness"])
    L.new(b.outputs["BSDF"], out.inputs["Surface"]); m.diffuse_color = (*base, 1); return m

# slide: matte black nitride (metal kept low: dark paint at metal 0.75 bakes mirror-black), wears to a soft gray at edges
M_SLIDE = worn("G17_Slide", (0.050, 0.051, 0.054), 0.22, 0.50, (0.36, 0.36, 0.37), 0.6, 0.36, edge=0.55, scratch=0.45)
M_BARREL = worn("G17_Barrel", (0.055, 0.055, 0.057), 0.28, 0.42, (0.42, 0.42, 0.43), 0.7, 0.30, edge=0.5, scratch=0.5)
M_STEEL = worn("G17_Steel", (0.045, 0.045, 0.047), 0.25, 0.55, (0.38, 0.38, 0.39), 0.6, 0.38, edge=0.45, scratch=0.3)
M_PIN = worn("G17_Pin", (0.30, 0.30, 0.31), 0.6, 0.38, (0.55, 0.55, 0.56), 0.8, 0.28, edge=0.4, scratch=0.3)
M_BORE = plain_mat("G17_Bore", (0.015, 0.015, 0.015), 0.4, 0.5)
M_FRAME = polymer("G17_Frame", (0.026, 0.026, 0.028), 0.62)
M_GRIPTEX = stipple("G17_GripTexture", (0.026, 0.026, 0.028), 0.72)
M_POLY = polymer("G17_PolyParts", (0.024, 0.024, 0.026), 0.55)
M_WHITE = paint_mat("G17_White", (0.85, 0.85, 0.82), 0.45)

# ---------------- slide ----------------
# side profile from the trace, top straightened (the port and hood showed as a dip in the photo outline)
SL = [(-0.4, -9.8), (184.5, -9.8), (184.8, 9.4), (183.6, 10.5), (181.0, ST), (1.4, ST), (0.1, 9.9), (-0.4, 8.0)]
slide = slab("Slide", seg(SL), -W_SL, W_SL, G, M_SLIDE, bev=0.4, smooth=SM)
xs = front("c_slide_xs", [(-W_SL, SB - 3), (W_SL, SB - 3), (W_SL, 8.2), (W_SL - 3.0, ST + 0.05), (-W_SL + 3.0, ST + 0.05), (-W_SL, 8.2)], -10, 200, CUT)
pl = plan("c_slide_pl", [(-10, -W_SL - 1), (181.2, -W_SL - 1), (185.0, -W_SL + 1.6), (185.0, W_SL - 1.6), (181.2, W_SL + 1), (-10, W_SL + 1)], SB - 5, 20, CUT)
boolean(slide, [xs, pl], "INTERSECT")
# recoil-spring lug under the front of the slide (rides inside the frame's dust cover channel)
lug = slab("c_lug", [(126.0, -9.0), (184.2, -9.0), (184.2, -17.8), (183.0, -19.4), (128.0, -19.4), (126.0, -17.4)], -7.4, 7.4, CUT, M_SLIDE, bev=0.5)
boolean(slide, [lug], "UNION")
bore_ch = cyl_axis("c_barrelch", (70.9, 0, 0), (190, 0, 0), 6.95, CUT)
under = hb["box"]("c_under", 70.9, 104.0, -7.85, 7.85, SB - 3, 1.5, CUT)
port = slab("c_port", [(60.0, 16), (60.0, 4.6), (60.7, 2.3), (62.4, 1.0), (64.6, 0.85), (103.2, 0.85), (103.2, 16)], -W_SL - 2, 7.9, CUT)
striker_ch = cyl_axis("c_strikerch", (1.6, 0, 0), (69.5, 0, 0), 2.9, CUT, None, 24)
fp_hole = cyl_axis("c_fphole", (69.0, 0, 0), (72, 0, 0), 1.0, CUT, None, 16)
spring_ch = cyl_axis("c_springch", (120, 0, -14.2), (181.0, 0, -14.2), 3.75, CUT, None, 32)
rod_hole = cyl_axis("c_rodhole", (180, 0, -14.2), (190, 0, -14.2), 2.7, CUT, None, 24)
# rear serrations: 7 per side at 5.27 mm pitch (X 10 to 44.5, measured on the photo). Each is a sawtooth seen from above:
# a square wall at its rear edge, then a 2.5 mm ramp back up to the surface (the light band in the photo)
ser = []
for s in (1, -1):
    teeth = [{"outer": [(x0, s*(W_SL + 2)), (x0, s*(W_SL - 0.9)), (x0 + 2.5, s*(W_SL + 0.02)), (x0 + 2.5, s*(W_SL + 2))][::s], "holes": []}
             for x0 in [10.0 + 5.27*i for i in range(7)]]
    ser.append(plan("c_ser%+d" % s, teeth, SB - 1, 12.5, CUT))
# rear cover plate outline
cover = front("c_cover", [{"outer": rounded_rect_yz(11.6, 13.4, 1.4, 0, -2.0, 4), "holes": [rounded_rect_yz(10.9, 12.7, 1.05, 0, -2.0, 4)]}], -1.0, 0.3, CUT)
boolean(slide, [bore_ch, under, port, striker_ch, fp_hole, spring_ch, rod_hole] + ser + [cover])
# extractor outline on the right side behind the port, then the markings ("9x19" left, a made-up serial right)
ext_cut = slab("c_ext", [(47.0, 1.2), (61.8, 1.2), (61.8, 6.6), (47.0, 6.6)], -W_SL - 1, -W_SL + 0.95, CUT)     # pocket the extractor sits in
t1 = text_cutter("c_txtL", "9x19", 3.3, (103.8, W_SL, -2.6), (-1, 0, 0), (0, 0, 1), 0.25, CUT)
t2 = text_cutter("c_txtR", "HDV417", 2.4, (81.0, -W_SL, -5.6), (1, 0, 0), (0, 0, 1), 0.22, CUT)
boolean(slide, [ext_cut, t1, t2])
bevel_mod(slide, 0.25, 2, 35)

extractor = slab("Extractor", [(47.45, 1.65), (61.35, 1.65), (62.6, 2.6), (62.6, 5.4), (61.35, 6.15), (47.45, 6.15)], -W_SL - 0.2, -W_SL + 0.92, G, M_STEEL, bev=0.2)
lci = cyl_axis("c_lci", (60.0, -W_SL - 0.4, 3.9), (60.0, -W_SL + 0.1, 3.9), 0.9, G, M_STEEL, 20)
extractor = joinp("Extractor", [extractor, lci])

# rear sight: U notch with a white U outline on its (sloped) rear face; front sight with a white dot
RS = [(4.3, 10.6), (15.3, 10.6), (13.0, 15.45), (6.7, 15.45), (6.0, 15.2), (4.4, 11.4)]
rsight = slab("RearSight", RS, -4.75, 4.75, G, M_STEEL, bev=0.3)
boolean(rsight, [hb["box"]("c_notch", 2, 18, -1.75, 1.75, 12.9, 17, CUT)])
FACE_ANG = math.degrees(math.atan2(1.6, 3.8))          # rear face leans forward 22.8 deg (top toward +X)
uo = [(-2.75, 15.2), (-2.75, 12.6), (-2.2, 12.0), (2.2, 12.0), (2.75, 12.6), (2.75, 15.2)]
ui = [(1.75, 15.6), (1.75, 12.9), (-1.75, 12.9), (-1.75, 15.6)]
upoly = _SP(uo).difference(_SP(ui)).buffer(0)
uring = [(y, z) for y, z in list(upoly.exterior.coords)[:-1]]
uplate = front("RS_U", [uring], 5.12, 5.26, G, M_WHITE)
rot(uplate, (0, 1, 0), FACE_ANG, (5.2, 0, 13.3))
rsight = joinp("RearSight", [rsight, uplate])
FS = [(168.6, 10.6), (178.6, 10.6), (177.7, 11.6), (176.8, 13.15), (170.3, 13.35), (169.2, 12.8)]
fsight = slab("FrontSight", FS, -1.65, 1.65, G, M_STEEL, bev=0.25)
fn = Vector((-2.2, 0, 0.6)).normalized(); fp = Vector((168.6 + (11.9 - 10.6)*(0.6/2.2), 0, 11.9))
fdot = cyl_axis("FDot", tuple(fp - fn*0.12), tuple(fp + fn*0.10), 0.8, G, M_WHITE, 24)
fsight = joinp("FrontSight", [fsight, fdot])

# striker (cosmetic, inside the slide)
striker = lathe_axis("Striker", [(0, 0.01), (0, 2.5), (9, 2.5), (9.6, 2.1), (48, 2.1), (48.5, 1.6), (63.0, 1.6), (63.0, 0.9), (68.0, 0.8), (68.6, 0.01)],
                     (2.2, 0, 0), (1, 0, 0), G, M_STEEL, 20)

# ---------------- barrel ----------------
BR, BL = 71.5, 114.0                   # breech face X, barrel length (muzzle at 185.5)
barrel = lathe_axis("Barrel_t", [(0, 0.01), (0, 6.75), (BL - 0.6, 6.75), (BL, 6.3), (BL, 0.01)], (BR, 0, 0), (1, 0, 0), G, M_BARREL, 48)
hood = slab("Barrel_h", [(BR, -6.0), (103.0, -6.0), (103.0, 10.75), (BR, 10.75)], -7.5, 7.5, G, M_BARREL, bev=0.6)
blug = slab("Barrel_l", [(91.6, -5.0), (103.0, -5.0), (103.0, -13.4), (99.0, -13.6), (93.4, -10.0)], -5.0, 5.0, G, M_BARREL, bev=0.5)
barrel = boolean(barrel, [hood, blug], "UNION")
bore = cyl_axis("c_bore", (BR - 2, 0, 0), (BR + BL + 3, 0, 0), 4.5, CUT, None, 32)
chamber = cyl_axis("c_chamber", (BR - 2, 0, 0), (BR + 19, 0, 0), 4.95, CUT, None, 32)
crown = lathe_axis("c_crown", [(0, 4.5), (0.7, 5.4), (1.5, 5.4), (1.5, 0.01), (0, 0.01)], (BR + BL - 0.7, 0, 0), (1, 0, 0), CUT, None, 32)
boolean(barrel, [bore, chamber, crown], transfer=True)
barrel.name = "Barrel"; barrel.data.name = "Barrel"
bm = bmesh.new(); bm.from_mesh(barrel.data)
barrel.data.materials.append(M_BORE); bi = len(barrel.data.materials) - 1
for f in bm.faces:
    c = f.calc_center_median(); r = math.hypot(c.y*1000, c.z*1000)
    if r < 5.05 and abs(f.normal.x) < 0.5 and BR*MM + 0.001 < c.x: f.material_index = bi
bm.to_mesh(barrel.data); bm.free()

# ---------------- frame ----------------
upper = slab("F_upper", seg(FR["upper_s"]), -W_FR, W_FR, G, M_FRAME, bev=0.8, smooth=SM)
guard = slab("F_guard", seg(FR["guard_s"]), -W_GD, W_GD, G, M_FRAME, bev=1.8, res=3, smooth=SM)
grip = slab("F_grip", seg(FR["grip_s"]), -W_GR, W_GR, G, M_FRAME, bev=3.6, res=3, smooth=SM)
# the grip widens from the frame width under the slide to 32 mm, instead of a shelf
TAPER = hb["chaikin"](seg([(-W_FR, -16), (W_FR, -16), (W_FR, -23.5), (W_GR - 0.5, -36.5), (W_GR, -42), (W_GR, -135), (-W_GR, -135),
                          (-W_GR, -42), (-W_GR + 0.5, -36.5), (-W_FR, -23.5)], 1.0), 2, closed=True)
boolean(grip, [front("c_taper", TAPER, -40, 80, CUT)], "INTERSECT")
# above the trigger guard the grip block stops; a narrower web (guard rear post to grip front) fills in, so there is no
# square shoulder over the guard
GF = hb["chaikin"](seg([(-30, -140), (90, -140), (90, -47.5), (66, -41.5), (56, -32), (50, -18), (-30, -18)], 1.0), 2, closed=True)
boolean(grip, [slab("c_gripfront", GF, -30, 30, CUT)], "INTERSECT")
WEB = _SP(FR["frame_s"][0]["outer"], FR["frame_s"][0]["holes"]).intersection(_BX(56, -52, 76, -25.5))
WEB = max(getattr(WEB, "geoms", [WEB]), key=lambda q: q.area)
web = slab("F_web", seg(list(WEB.exterior.coords)[:-1]),
           -W_FR + 0.4, W_FR - 0.4, G, M_FRAME, bev=2.6, res=3, smooth=SM)
frame = boolean(upper, [guard, grip, web], "UNION")
# magazine well, raked 22 degrees like the grip
RAKE = 22.0
MT = Vector((50.0, 0, -19.0))                                  # top centre of the magazine
AX = Vector((math.sin(math.radians(RAKE)), 0, math.cos(math.radians(RAKE))))
FWD = Vector((math.cos(math.radians(RAKE)), 0, -math.sin(math.radians(RAKE))))
def mag_section(d_back, d_front, half_w, r):
    return rounded_rect_yz(2*half_w, d_front - d_back, r, 0, (d_front + d_back)/2, 6)
def along_mag(name, z_top, z_bot, sec, c, mat=None):
    rings = []
    for zz in (z_top, z_bot):
        rings.append([tuple((MT + AX*zz + FWD*v + Vector((0, u, 0)))) for u, v in sec])
    return loft(name, rings, c, mat)
well = along_mag("c_well", 4, -118, mag_section(-16.9, 16.7, 11.35, 3.0), CUT)
flare = along_mag("c_flare", -101.5, -118, mag_section(-18.4, 18.2, 12.6, 3.4), CUT)
# channel for the slide's spring lug, the locking block and the barrel lug; rail side grooves; takedown scallops
chan = hb["box"]("c_chan", 80.0, 192.0, -7.8, 7.8, -20.6, SB + 0.8, CUT)
railg = [slab("c_railg%+d" % s, [(134.5, -13.0), (192, -13.0), (192, -19.2), (134.5, -19.2), (133.0, -17.8), (133.0, -14.4)],
              (W_FR - 1.5) if s > 0 else (-W_FR - 2), (W_FR + 2) if s > 0 else (-W_FR + 1.5), CUT) for s in (1, -1)]
SCAL = [(96.0, -11.2), (107.6, -11.2), (109.6, -13.0), (110.2, -17.5), (109.0, -22.4), (106.5, -24.4), (98.5, -24.4), (95.6, -21.5), (95.0, -16.5)]
scal = [slab("c_scal%+d" % s, SCAL, (W_FR - 1.0) if s > 0 else (-W_FR - 2), (W_FR + 2) if s > 0 else (-W_FR + 1.0), CUT, smooth=3) for s in (1, -1)]
# slide-stop groove and thumb relief (left), mag-release holes (both sides)
SS_TAB = [(52.6, -10.3), (61.4, -10.3), (62.2, -11.2), (62.2, -14.6), (61.2, -15.5), (53.4, -15.5), (52.6, -14.4)]
ss_groove = slab("c_ssg", _SP(SS_TAB).buffer(0.25, join_style=1).exterior.coords[:-1], W_FR - 0.9, W_FR + 2, CUT)
ss_relief = slab("c_ssr", [(50.8, -15.9), (66.2, -15.9), (66.2, -20.0), (65.0, -21.2), (52.0, -21.2), (50.8, -20.0)], W_FR - 0.6, W_FR + 2, CUT)
MR = [(51.6, -38.8), (61.4, -38.8), (57.2, -49.2), (47.4, -49.2)]
MR_BAR = [(56.0, -41.0), (61.5, -41.0), (59.6, -46.6), (54.1, -46.6)]
mr_thru = slab("c_mrt", _SP(MR_BAR).buffer(0.2, join_style=2).exterior.coords[:-1], -W_GR + 1.5, W_GR - 1.5, CUT)
t_slot = hb["box"]("c_tslotf", 79.4, 87.6, -3.6, 3.6, -40, -26.5, CUT)
mr_hole = [slab("c_mrh%+d" % s, _SP(MR).buffer(0.3, join_style=2).exterior.coords[:-1],
                (W_GR - 4.8) if s > 0 else (-W_GR - 3), (W_GR + 3) if s > 0 else (-W_GR + 4.8), CUT) for s in (1, -1)]
t3 = text_cutter("c_txtF", "HDV417", 2.0, (150.0, -W_FR, -24.0), (1, 0, 0), (0, 0, 1), 0.2, CUT)
# clear the frame wherever the trigger sweeps (rest to 12 degrees back about its pin): a slot in the guard's top
from shapely import affinity as _AF
from shapely.ops import unary_union as _UU
sweep = _UU([_AF.rotate(_SP(FR["trigger_s"][0]["outer"]), a, origin=(83.5, -19.8)) for a in range(0, -13, -2)]).buffer(0.35, join_style=1)
tsweep = slab("c_tsweep", seg(list(sweep.exterior.coords)[:-1]), -3.8, 3.8, CUT)
boolean(frame, [well, flare, chan, tsweep, ss_groove, ss_relief, t3, mr_thru, t_slot] + railg + scal + mr_hole)
frame.name = "Frame"; frame.data.name = "Frame"
# grip texture: side fields (read off the photo) plus the front and back straps
FIELD = [(19.0, -45.2), (52.6, -45.2), (53.2, -50.0), (50.4, -60.0), (47.6, -70.0), (45.2, -80.0), (41.6, -90.0), (38.4, -98.0), (34.0, -104.6),
         (-0.8, -104.6), (-1.2, -100.0), (2.8, -90.0), (6.2, -80.0), (9.6, -70.0), (12.6, -60.0), (15.8, -50.0)]
fpoly = _SP(FIELD)
from shapely.geometry import Point as _PT
frame.data.materials.append(M_GRIPTEX); gi = len(frame.data.materials) - 1
for p in frame.data.polygons:
    c = p.center*1000; n = p.normal
    if c.z > -43.5 or c.z < -106.5 or c.x > 66: continue
    if abs(n.y) > 0.6:
        if abs(c.y) > W_GR - 0.6 and fpoly.contains(_PT(c.x, c.z)): p.material_index = gi
    elif abs(c.y) < W_GR - 3.0 and abs(n.z) < 0.7:
        p.material_index = gi
bevel_mod(frame, 0.3, 2, 35)

# ---------------- small parts on Root ----------------
root_bits = []
for s in (1, -1):
    for (px_, pz_) in ((82.0, -13.8), (83.5, -19.8)):
        root_bits.append(lathe_axis("Pin%+d_%d" % (s, int(pz_)), [(0, 1.55), (0.25, 1.5), (0.35, 0.01)], (px_, s*(W_FR - 0.1), pz_), (0, s, 0), G, M_PIN, 20))
    root_bits.append(lathe_axis("HPin%+d" % s, [(0, 1.5), (1.5, 1.5), (1.65, 1.35), (1.7, 0.01)], (19.6, s*(W_GR - 1.6), -38.5), (0, s, 0), G, M_PIN, 20))
lblock = slab("LockBlock", [(82.2, -10.0), (91.3, -10.0), (91.3, -12.0), (89.0, -15.6), (82.2, -15.6)], -7.55, 7.55, G, M_STEEL, bev=0.3)
root_bits.append(lblock)
root_bits.append(lathe_axis("GuideRod", [(0, 0.01), (0, 4.4), (1.3, 4.4), (1.5, 2.4), (79.0, 2.4), (79.6, 1.9), (79.8, 0.01)], (104.2, 0, -14.2), (1, 0, 0), G, M_STEEL, 24))
coil = []
for i in range(47):                                         # recoil spring: rings of a coil, read as a spring through the gaps
    a = 107.0 + i*1.55
    coil += [(a - 107.0, 2.6), (a - 107.0 + 0.4, 3.45), (a - 107.0 + 0.75, 2.6)]
root_bits.append(lathe_axis("Spring", [(0, 0.01)] + coil + [(coil[-1][0], 0.01)], (107.0, 0, -14.2), (1, 0, 0), G, M_STEEL, 20))
rootparts = joinp("FrameParts", root_bits)

# ---------------- trigger with its safety blade ----------------
trigger = slab("Trigger", seg(FR["trigger_s"], 0.8), -3.35, 3.35, G, M_POLY, bev=0.9, res=3, smooth=1)
boolean(trigger, [hb["box"]("c_tslot", 78.2, 92, -1.05, 1.05, -60, -37.6, CUT)])
BLADE = [(78.6, -38.0), (80.9, -38.0), (81.0, -40.0), (80.95, -44.0), (81.85, -48.5), (83.1, -51.6), (82.5, -52.4), (81.0, -51.2), (79.6, -48.4), (78.7, -44.0)]
tsafety = slab("TriggerSafety", seg(BLADE, 0.8), -0.9, 0.9, G, M_POLY, bev=0.3, smooth=1)

# ---------------- slide stop (left), slide lock tabs (both sides), mag release ----------------
ss_tab = slab("SS_tab", SS_TAB, W_FR - 0.6, W_FR + 1.5, G, M_STEEL, bev=0.25)
boolean(ss_tab, [hb["box"]("c_ssr%d" % i, 51, 64, W_FR + 1.15, W_FR + 2.5, -11.6 - 1.2*i, -11.05 - 1.2*i, CUT) for i in range(3)])
# the lever arm runs inside the frame to its pivot on the trigger pin; only the tab shows
slidestop = ss_tab; slidestop.name = "SlideStop"; slidestop.data.name = "SlideStop"
TAB = [(100.3, -12.6), (102.7, -12.6), (101.4, -22.4), (99.0, -22.4)]
tabs = []
for s in (1, -1):
    t = slab("SL_tab%+d" % s, TAB, (W_FR - 0.95) if s > 0 else (-W_FR + 0.15), (W_FR - 0.15) if s > 0 else (-W_FR + 0.95), G, M_STEEL, bev=0.3)
    gr = [hb["box"]("c_slg%+d_%d" % (s, i), 98, 104, (W_FR - 0.5) if s > 0 else (-W_FR - 1), (W_FR + 1) if s > 0 else (-W_FR + 0.5), -14.6 - 2.4*i, -14.1 - 2.4*i, CUT) for i in range(3)]
    for g_ in gr: rot(g_, (0, 1, 0), -7.5, (101, 0, -17.5))
    boolean(t, gr); tabs.append(t)
tabs.append(hb["box"]("SL_bar", 99.4, 101.8, -7.5, 7.5, -20.4, -14.6, G, M_STEEL))
slidelock = joinp("SlideLock", tabs)
mr_l = slab("MR_l", MR, W_GR - 2.0, W_GR + 2.0, G, M_POLY, bev=0.6)
boolean(mr_l, [slab("c_mrg", [{"outer": [(50.4 + 2.0*i, -37), (51.0 + 2.0*i, -37), (46.8 + 2.0*i, -51), (46.2 + 2.0*i, -51)], "holes": []} for i in range(5)],
                    W_GR + 1.6, W_GR + 3, CUT)])
mr_r = slab("MR_r", MR, -W_GR - 0.25, -W_GR + 2.0, G, M_POLY, bev=0.4)
mr_bar = slab("MR_bar", MR_BAR, -W_GR + 1.9, W_GR - 1.9, G, M_POLY)
magrel = joinp("MagRelease", [mr_l, mr_r, mr_bar])

# ---------------- magazine ----------------
mag_body = along_mag("Mag_body", -1.5, -108.2, mag_section(-16.3, 16.1, 11.0, 2.8), G, M_POLY)
lips = along_mag("c_lips", 4, -6.0, mag_section(-22, 22, 30, 1), CUT)
lipsin = along_mag("c_lipsin", 4, -6.0, mag_section(-15.2, 14.0, 5.0, 1.5), CUT)
boolean(lips, [lipsin])
pocket = along_mag("c_pocket", 6, -7.2, mag_section(-14.9, 14.6, 9.4, 2.2), CUT)
boolean(mag_body, [lips, pocket])
holes = [cyl_axis("c_wh%d" % i, tuple(MT + AX*(-32 - 13*i) + FWD*(-19)), tuple(MT + AX*(-32 - 13*i) + FWD*(-13)), 1.4, CUT, None, 16) for i in range(5)]
notch = slab("c_magnotch", _SP(MR_BAR).buffer(0.35, join_style=2).exterior.coords[:-1], -20, 20, CUT)
boolean(mag_body, holes + [notch])
MB = _SP(FR["magbase_s"][0]["outer"]).intersection(_BX(-50, -140, 60, -119.75))
base = slab("Mag_base", seg(list(MB.exterior.coords)[:-1]), -12.6, 12.6, G, M_POLY, bev=1.0, smooth=SM)
magazine = joinp("Magazine", [mag_body, base])
follower = along_mag("MagFollower", -2.2, -6.9, mag_section(-14.6, 14.3, 9.1, 2.0), G, M_POLY)

# ---------------- bones (gun space already) ----------------
def P(x, y, z): return (round(x*MM, 6), round(y*MM, 6), round(z*MM, 6))
mt = MT
BONES = [
    ("Root", P(0, 0, 0), None, (1, 0, 0)),
    ("Slide", P(0, 0, 0), "Root", (1, 0, 0)),
    ("Striker", P(2.2, 0, 0), "Slide", (1, 0, 0)),
    ("Barrel", P(176.0, 0, 0), "Root", (0, 1, 0)),
    ("Trigger", P(83.5, 0, -19.8), "Root", (0, 1, 0)),
    ("TriggerSafety", P(79.8, 0, -38.2), "Trigger", (0, 1, 0)),
    ("SlideStop", P(83.5, W_FR - 0.35, -19.8), "Root", (0, 1, 0)),
    ("Takedown", P(100.6, 0, -17.5), "Root", (0, 0, -1)),
    ("MagRelease", P(54.4, W_GR + 1.0, -44.0), "Root", (0, 1, 0)),
    ("Magazine", tuple(v*MM for v in mt), "Root", tuple(AX)),
    ("MagFollower", tuple(v*MM for v in (mt + AX*(-2.2))), "Magazine", tuple(AX)),
    ("Muzzle", P(BR + BL, 0, 0), "Barrel", (1, 0, 0)),
    ("Chamber", P(BR + 9.5, 0, 0), "Barrel", (1, 0, 0)),
    ("EjectionPort", P(82.0, -9.0, 4.0), "Slide", (0, -1, 0)),
    ("SightRear", P(6.6, 0, 12.9), "Slide", (1, 0, 0)),
    ("SightFront", P(172.5, 0, 13.35), "Slide", (1, 0, 0)),
    ("MagWell", tuple(v*MM for v in mt), "Root", tuple(AX)),
    ("GripHand", P(22.5, 0, -78.0), "Root", (1, 0, 0)),
]
PART_BONE = {"Slide": "Slide", "RearSight": "Slide", "FrontSight": "Slide", "Extractor": "Slide", "Striker": "Striker",
             "Barrel": "Barrel", "Frame": "Root", "FrameParts": "Root", "Trigger": "Trigger", "TriggerSafety": "TriggerSafety",
             "SlideStop": "SlideStop", "SlideLock": "Takedown", "MagRelease": "MagRelease", "Magazine": "Magazine", "MagFollower": "MagFollower"}
for n in PART_BONE:
    o = bpy.data.objects[n]; finish(o, 35)
bpy.data.collections["_cutters"].hide_render = True
bpy.context.view_layer.layer_collection.children["_cutters"].hide_viewport = True
for o in bpy.data.collections["_cutters"].objects: o.hide_render = True
mref = bpy.data.objects.get("MagRef") or bpy.data.objects.new("MagRef", None)
if mref.name not in G.objects: G.objects.link(mref)
q = Vector((0, 0, 1)).rotation_difference(AX)
mref.matrix_world = Matrix.Translation(mt*MM) @ q.to_matrix().to_4x4()
RESULT = {n: len(bpy.data.objects[n].data.polygons) for n in PART_BONE}
bpy.app.driver_namespace["rig_Pistol_G17"] = {"bones": BONES, "part_bone": PART_BONE}
