# Beretta M9 (92FS pattern) rebuilt 2026-11-28 from real side/top photos at true size (217 mm long).
# Run after holdover_lib.py and holdover_lib2.py. FRAME_JSON: outlines traced from the reference photo.
# Authored in the photo frame "R" (bore at z=-1, slide rear at x=-6); everything is shifted by (+6, +1) at the end
# so gun space has the slide rear at X=0 and the bore on Z=0 like before.
import bpy, json, math, os
from mathutils import Vector, Matrix
globals().update(bpy.app.driver_namespace["hb"]); globals().update(bpy.app.driver_namespace["hb2"]); hb = bpy.app.driver_namespace["hb"]
FR = json.load(open(FRAME_JSON))
DX, DZ = 6.0, 1.0
BZ = -1.0                      # bore height in R
G = coll("M9")
CUT = coll("_cutters")

# ---------------- materials ----------------
M_SLIDE = worn("M9_Slide", (0.034, 0.035, 0.037), 0.75, 0.40, (0.56, 0.56, 0.57), 1.0, 0.22, edge=0.9, scratch=0.8)
M_FRAME = worn("M9_Frame", (0.030, 0.031, 0.034), 0.55, 0.36, (0.70, 0.71, 0.73), 1.0, 0.28, edge=1.1, scratch=0.9)
M_STEEL = worn("M9_Steel", (0.042, 0.043, 0.046), 0.85, 0.33, (0.60, 0.60, 0.61), 1.0, 0.20, edge=0.8, scratch=0.5)
M_BARREL = worn("M9_Barrel", (0.05, 0.05, 0.053), 0.9, 0.28, (0.62, 0.62, 0.63), 1.0, 0.18, edge=0.6, scratch=0.6)
M_BORE = plain_mat("M9_Bore", (0.012, 0.012, 0.012), 0.9, 0.5)
M_GRIP = plain_mat("M9_GripPlastic", (0.030, 0.030, 0.032), 0.0, 0.52)
M_CHECK = checker_mat("M9_GripChecker", (0.028, 0.028, 0.030), 0.58, 1.25, 1.2)
M_MAG = worn("M9_MagSteel", (0.035, 0.037, 0.045), 0.85, 0.30, (0.6, 0.6, 0.62), 1.0, 0.2, edge=0.7, scratch=0.7)
M_MAGBASE = plain_mat("M9_MagBase", (0.03, 0.03, 0.032), 0.0, 0.5)
M_WHITE = paint_mat("M9_WhiteDot", (0.82, 0.82, 0.78), 0.45)
M_RED = paint_mat("M9_RedDot", (0.65, 0.03, 0.02), 0.4)

W_SL = 11.7     # slide half width
W_FR = 11.2     # frame half width under the slide
W_GR = 11.6     # grip frame half width (under the panels)

# ---------------- slide ----------------
SL = [(-5.5, -16.5), (-4.6, -4.5), (-3.2, -0.5), (-1.0, 3.5), (1.5, 6.2), (4.5, 7.35), (6.5, 7.6), (183.0, 7.6), (184.5, 6.2),
      (184.5, -26.3), (183.4, -27.5), (169.4, -27.5), (169.4, -16.5)]
slide = slab("Slide", SL, -W_SL, W_SL, G, M_SLIDE, bev=0.35)
xs = front("c_slide_xs", [(-W_SL, -30), (W_SL, -30), (W_SL, 3.4), (8.0, 7.7), (-8.0, 7.7), (-W_SL, 3.4)], -20, 200, CUT)
pl = plan("c_slide_pl", [(-20, -W_SL-1), (176.5, -W_SL-1), (184.8, -9.2), (184.8, 9.2), (176.5, W_SL+1), (-20, W_SL+1)], -40, 20, CUT)
boolean(slide, [xs, pl], "INTERSECT")
opentop = slab("c_open", [(70.0, -3.2), (163.8, -3.2), (166.6, -1.6), (168.3, 1.6), (169.2, 5.5), (169.4, 12), (70.0, 12)], -20, 20, CUT)
bore_ch = cyl_axis("c_barrelch", (60, 0, BZ), (186, 0, BZ), 7.15, CUT)
bore_out = cyl_axis("c_muzzlehole", (180, 0, BZ), (190, 0, BZ), 7.15, CUT)
spring = cyl_axis("c_spring", (120, 0, -21.6), (190, 0, -21.6), 3.1, CUT)
under = hb["box"]("c_under", 0, 169.0, -9.8, 9.8, -18, -8.5, CUT)
hamslot = slab("c_hamslot", [(-12, -18), (4.2, -18), (4.2, 3.5), (2.6, 8.5), (-12, 8.5)], -3.9, 3.9, CUT)
breech = slab("c_breech", [(56, -9.0), (70.5, -9.0), (70.5, 4.6), (56, 4.6)], -7.4, 7.4, CUT)
ser = grooves("c_ser", 38.8, 2.15, 14, 1.05, -16.0, -3.6, 2.4, W_SL, 0.75, CUT)
boolean(slide, [opentop, bore_ch, bore_out, spring, under, hamslot, breech] + ser)
# extractor outline (right side, top rear of the opening) and its part
ext_cut = slab("c_ext", [{"outer": [(42.5, 1.4), (69.2, 1.4), (69.2, 5.6), (42.5, 5.6)], "holes": [[(42.9, 1.8), (68.8, 1.8), (68.8, 5.2), (42.9, 5.2)]]}], -W_SL-1, -W_SL+0.35, CUT)
# markings (no maker names)
t1 = text_cutter("c_txtL", "CAL. 9 PARABELLUM", 2.6, (153.0, W_SL, -10.8), (-1, 0, 0), (0, 0, 1), 0.25, CUT)
t2 = text_cutter("c_txtR", "U.S. 9MM M9", 2.6, (98.0, -W_SL, -10.8), (1, 0, 0), (0, 0, 1), 0.25, CUT)
boolean(slide, [ext_cut, t1, t2])
bevel_mod(slide, 0.25, 2, 35)

rsight = slab("RearSight", [(12.8, 7.3), (14.3, 11.8), (19.0, 11.8), (20.5, 7.3)], -4.6, 4.6, G, M_STEEL, bev=0.3)
boolean(rsight, [hb["box"]("c_notch", 11, 22, -1.55, 1.55, 9.9, 13, CUT)])
dots = []
for y in (-3.0, 3.0):
    dots.append(cyl_axis("RDot%+d" % y, (13.55, y, 10.35), (14.15, y, 10.35), 0.85, G, M_WHITE, 20))
fsight = slab("FrontSight", [(170.0, 7.3), (170.0, 11.0), (171.4, 11.6), (175.8, 11.55), (179.0, 9.9), (180.6, 7.3)], -1.6, 1.6, G, M_STEEL, bev=0.3)
dots.append(cyl_axis("FDot", (169.7, 0, 9.85), (170.15, 0, 9.85), 0.85, G, M_WHITE, 20))
extractor = slab("Extractor", [(43.0, 1.9), (68.7, 1.9), (68.7, 5.1), (43.0, 5.1)], -W_SL-0.15, -W_SL+0.9, G, M_STEEL, bev=0.25)
reddots = [cyl_axis("RedDot%+d" % s, (16.2, s*(W_SL-0.2), -10.8), (16.2, s*(W_SL+0.06), -10.8), 0.95, G, M_RED, 20) for s in (1, -1)]
fpin = cyl_axis("FiringPinCap", (-3.0, 0, 0.0), (-2.2, 0, 0.0), 1.6, G, M_STEEL, 16)

# safety / decocker levers (both sides), child of the slide
saf = []
for s in (1, -1):
    ya, yb = (W_SL, W_SL + 3.4) if s > 0 else (-W_SL - 3.4, -W_SL)
    drum = cyl_axis("SafDrum%+d" % s, (12.2, s*W_SL, -1.8), (12.2, s*(W_SL+2.3), -1.8), 5.6, G, M_STEEL, 40)
    lev = slab("SafLever%+d" % s, [(10.8, 1.3), (25.8, 1.5), (27.6, 0.5), (27.8, -2.2), (26.2, -3.5), (14.0, -3.7)], ya, yb, G, M_STEEL, bev=0.6)
    ga, gb = (W_SL + 2.9, W_SL + 5) if s > 0 else (-W_SL - 5, -W_SL - 2.9)
    gr = slab("c_safgr%+d" % s, [{"outer": [(17 + 1.6*i, -4), (17.7 + 1.6*i, -4), (17.7 + 1.6*i, 2), (17 + 1.6*i, 2)], "holes": []} for i in range(5)], ga, gb, CUT)
    boolean(lev, [gr])
    saf += [drum, lev]
safety = joinp("Safety", saf)

# ---------------- barrel ----------------
barrel = lathe_axis("Barrel", [(0, 0.01), (0, 7.0), (24, 7.0), (26.5, 6.7), (124.6, 6.7), (125.5, 6.1), (125.5, 0.01)], (64.0, 0, BZ), (1, 0, 0), G, M_BARREL, 48)
bore = cyl_axis("c_bore", (100, 0, BZ), (192, 0, BZ), 4.5, CUT, None, 32)
crown = lathe_axis("c_crown", [(0, 4.5), (0.8, 5.4), (1.5, 5.4), (1.5, 0.01), (0, 0.01)], (188.8, 0, BZ), (1, 0, 0), CUT, None, 32)
hood = hb["box"]("c_hood", 60, 89, -20, 20, 5.6, 12, CUT)
boolean(barrel, [bore, crown, hood], transfer=True)
lblock = slab("LockingBlock", [(66, -6.5), (86, -6.5), (84, -12.5), (68, -12.5)], -7.5, 7.5, G, M_STEEL, bev=0.4)
barrel = joinp("Barrel", [barrel, lblock])
# bore inside: give inner faces the bore material
import bmesh
bm = bmesh.new(); bm.from_mesh(barrel.data)
barrel.data.materials.append(M_BORE)
for f in bm.faces:
    c = f.calc_center_median(); r = math.hypot(c.y*1000, c.z*1000 - BZ)
    if c.x*1000 > 99 and r < 4.6 and abs(f.normal.x) < 0.5: f.material_index = len(barrel.data.materials)-1
bm.to_mesh(barrel.data); bm.free()

# ---------------- frame ----------------
upper = slab("F_upper", FR["upper_s"], -W_FR, W_FR, G, M_FRAME, bev=0.5)
guard = slab("F_guard", FR["guard_s"], -5.3, 5.3, G, M_FRAME, bev=1.8, res=3)
grip = slab("F_grip", FR["grip_s"], -W_GR, W_GR, G, M_FRAME, bev=2.0, res=3)
frame = boolean(upper, [guard, grip], "UNION")
# magazine well (raked 12 deg) and its bottom flare
RAKE = 12.0
MT = Vector((36.1, 0, -19.0))                                  # top centre of the magazine (R)
AX = Vector((math.sin(math.radians(RAKE)), 0, math.cos(math.radians(RAKE))))   # mag axis, pointing up/forward
FWD = Vector((math.cos(math.radians(RAKE)), 0, -math.sin(math.radians(RAKE))))
def mag_section(d_back, d_front, half_w, r):
    return rounded_rect_yz(2*half_w, d_front - d_back, r, 0, (d_front + d_back)/2, 6)
def along_mag(name, z_top, z_bot, sec, c, mat=None):
    rings = []
    for zz in (z_top, z_bot):
        rings.append([tuple((MT + AX*zz + FWD*v + Vector((0, u, 0)))) for u, v in sec])
    return loft(name, rings, c, mat)
well = along_mag("c_well", 4, -122, mag_section(-16.4, 15.6, 10.15, 2.5), CUT)
flare_w = along_mag("c_flare2", -112, -125, mag_section(-17.6, 17.0, 11.0, 3.0), CUT)
boolean(frame, [well, flare_w])
# frontstrap / backstrap grooves and trigger guard serrations
fs_cut = []
for i, y in enumerate([-7.5, -5.0, -2.5, 0.0, 2.5, 5.0, 7.5]):
    fs_cut.append(slab("c_fs%d" % i, FR["frontstrap"], y-0.45, y+0.45, CUT))
    fs_cut.append(slab("c_bs%d" % i, FR["backstrap"], y-0.45, y+0.45, CUT))
gser = [hb["box"]("c_gs%d" % i, 100.2, 106, -6, 6, -59.0 + 1.6*i, -58.25 + 1.6*i, CUT) for i in range(8)]
gfront = slab("c_gfront", FR["guardfront"], -7, 7, CUT)
gs_obj = joinp("c_gserr", gser)
boolean(gs_obj, [gfront], "INTERSECT")
t3 = text_cutter("c_txtS", "M9-1047382", 2.2, (160.0, W_FR, -23.2), (-1, 0, 0), (0, 0, 1), 0.22, CUT)
boolean(frame, fs_cut + [gs_obj, t3])
bevel_mod(frame, 0.25, 2, 35)
frame.name = "Frame"; frame.data.name = "Frame"

# grip panels (checkered field recessed into a smooth rim), screws
GP = [(10.5, -31.6), (38.0, -31.6), (38.7, -33.3), (35.6, -42), (32.2, -52), (30.6, -62), (29.7, -80), (28.7, -100), (27.9, -119.4),
      (26.6, -121.0), (-16.6, -121.0), (-17.4, -118.8), (-16.6, -108), (-14.9, -96), (-12.1, -84), (-8.5, -72), (-4.9, -61),
      (-1.5, -51), (2.1, -42.5), (6.1, -35.5)]
FIELD = [(12.5, -33.8), (35.2, -33.8), (33.2, -42.6), (29.9, -52.2), (28.3, -62.2), (27.4, -80), (26.4, -100), (25.6, -118.6),
         (-14.6, -118.6), (-14.6, -108.2), (-12.8, -96.4), (-10.0, -84.5), (-6.4, -72.4), (-2.8, -61.4), (0.6, -51.6), (4.0, -43.3), (7.8, -36.4)]
panels = []
for s in (1, -1):
    y0, y1 = (W_GR - 0.2, W_GR + 4.4) if s > 0 else (-W_GR - 4.4, -W_GR + 0.2)
    pnl = slab("GripPanel%+d" % s, GP, y0, y1, G, M_GRIP, bev=1.6, res=3)
    rec = slab("c_rec%+d" % s, FIELD, (W_GR + 3.85) if s > 0 else (-W_GR - 7), (W_GR + 7) if s > 0 else (-W_GR - 3.85), CUT, M_CHECK)
    boolean(pnl, [rec], transfer=True)
    panels.append(pnl)
    for (sx, sz) in ((24.0, -35.0), (6.0, -107.0)):
        hd = lathe_axis("Screw%+d_%d" % (s, sz), [(0, 3.9), (0.6, 3.8), (1.1, 3.2), (1.4, 2.0), (1.5, 0.01)], (sx, s*(W_GR + 3.95), sz), (0, s, 0), G, M_STEEL, 32)
        slot = hb["box"]("c_slot%+d_%d" % (s, sz), sx-0.45, sx+0.45, s*(W_GR+4.9)-2 if s > 0 else -W_GR-6.9, s*(W_GR+4.9)+2 if s > 0 else -W_GR-4.9, sz-5, sz+5, CUT)
        rot(slot, (0, 1, 0), 25, (sx, 0, sz))
        boolean(hd, [slot]); panels.append(hd)
grips = joinp("GripPanels", panels)

# small frame parts on Root: trigger pin, takedown latch button, slide-stop pin end, mag-release ring, lanyard loop, guide rod
root_bits = []
for s in (1, -1):
    root_bits.append(lathe_axis("TrigPin%+d" % s, [(0, 1.7), (0.5, 1.6), (0.7, 0.01)], (68.6, s*W_FR, -31.2), (0, s, 0), G, M_STEEL, 20))
root_bits.append(slab("TDButton", [(77.4, -18.3), (87.6, -18.3), (88.2, -19.6), (87.6, -20.9), (77.4, -20.9), (76.8, -19.6)], W_FR - 0.5, W_FR + 1.3, G, M_STEEL, bev=0.5))
root_bits.append(lathe_axis("SSPinR", [(0, 1.4), (0.5, 1.3), (0.6, 0.01)], (69.2, -W_FR, -23.0), (0, -1, 0), G, M_STEEL, 16))
root_bits.append(lathe_axis("MRRing", [(0, 5.3), (1.4, 5.2), (1.6, 4.4), (1.6, 0.01)], (37.6, W_GR - 0.4, -58.6), (0, 1, 0), G, M_FRAME, 40))
root_bits.append(slab("LanyardBoss", [(-20.2, -120.6), (-10.8, -120.6), (-11.2, -125.0), (-12.8, -126.2), (-17.6, -126.2), (-19.9, -124.0)], -4.2, 4.2, G, M_FRAME, bev=0.8))
loop = torus_x("Lanyard", 2.6, 0.95, G, M_STEEL, 24, 10)
loop.data.transform(Matrix.Translation(Vector((-15.2, 0, -127.6))*MM) @ Matrix.Rotation(math.radians(90), 4, "Z"))
root_bits.append(loop)
root_bits.append(lathe_axis("GuideRod", [(0, 2.6), (63.5, 2.6), (64.5, 2.2), (64.8, 0.01)], (120.0, 0, -21.6), (1, 0, 0), G, M_STEEL, 24))
rootparts = joinp("FrameParts", root_bits)

# hammer
HP = [(-2.3, -17.4), (-0.9, -10), (0.5, -3.5), (1.7, 2.0), (2.1, 5.5), (1.2, 6.7), (-1.5, 6.6), (-5.5, 5.7), (-9.2, 4.7), (-10.8, 3.2),
      (-11.0, 0.8), (-9.8, -0.9), (-7.6, -1.7), (-6.3, -4.2), (-5.9, -10), (-6.5, -17.4)]
hammer = slab("Hammer", HP, -3.5, 3.5, G, M_STEEL, bev=0.6)
hgr = [hb["box"]("c_hg%d" % i, -10.0 + 1.5*i, -9.4 + 1.5*i, -5, 5, 4.5, 8, CUT) for i in range(5)]
for c_ in hgr: rot(c_, (0, 1, 0), -12 + 4*0, (-6, 0, 5))
boolean(hammer, [cyl_axis("c_hhole", (-6.6, -6, 2.0), (-6.6, 6, 2.0), 2.0, CUT)] + hgr)

# trigger
TP = [(61.5, -31.4), (68.0, -31.4), (71.8, -33.5), (72.6, -38), (72.6, -44), (74.0, -50), (77.0, -54.5), (80.5, -58.0), (82.7, -60.4),
      (81.2, -61.1), (77.5, -59.3), (73.4, -56.6), (70.0, -53.0), (66.5, -48.6), (64.3, -44.0), (62.2, -39.5), (61.0, -35.0)]
trigger = slab("Trigger", TP, -3.3, 3.3, G, M_STEEL, bev=1.0, res=3, smooth=1)

# slide stop (left)
ss = slab("SlideStop_b", [(45.4, -17.5), (66.0, -17.5), (70.6, -19.0), (72.5, -22.4), (71.0, -26.0), (67.0, -27.0), (52.0, -27.0), (49.4, -24.4), (47.4, -21.0), (45.4, -20.6)],
          W_FR - 0.3, W_FR + 1.5, G, M_STEEL, bev=0.4)
tab = slab("SlideStop_t", [(34.6, -16.7), (47.2, -16.7), (47.6, -20.6), (34.6, -20.6)], W_FR - 0.3, W_FR + 2.3, G, M_STEEL, bev=0.45)
boolean(tab, [slab("c_tabgr", [{"outer": [(36.0 + 1.3*i, -21), (36.6 + 1.3*i, -21), (36.6 + 1.3*i, -16), (36.0 + 1.3*i, -16)], "holes": []} for i in range(8)], W_FR + 1.9, W_FR + 3, CUT)])
slidestop = joinp("SlideStop", [ss, tab])

# takedown lever (left) with its knob, and the shaft end on the right
td = slab("Takedown_l", [(86.0, -17.6), (99.0, -17.6), (102.5, -19.0), (104.0, -22.0), (104.0, -26.0), (101.5, -29.2), (96.0, -29.6), (90.0, -28.0), (87.0, -25.0), (86.0, -21.0)],
          W_FR - 0.3, W_FR + 1.6, G, M_STEEL, bev=0.45)
knob = lathe_axis("Takedown_k", [(0, 2.2), (2.6, 2.2), (3.0, 1.6), (3.1, 0.01)], (98.6, W_FR + 1.0, -30.0), (0, 1, 0), G, M_STEEL, 24)
tdr = lathe_axis("Takedown_r", [(0, 3.1), (0.9, 3.0), (1.2, 2.2), (1.3, 0.01)], (93.6, -W_FR, -22.6), (0, -1, 0), G, M_STEEL, 32)
takedown = joinp("Takedown", [td, knob, tdr])

# magazine release button
magrel = lathe_axis("MagRelease", [(0, 3.7), (2.2, 3.6), (2.6, 3.1), (2.75, 0.01)], (37.6, W_GR - 0.4, -58.6), (0, 1, 0), G, M_STEEL, 32)

# ---------------- magazine ----------------
mag_body = along_mag("Mag_body", -1.5, -110.0, mag_section(-15.8, 15.2, 9.75, 2.2), G, M_MAG)
lips = along_mag("c_lips", 4, -6.0, mag_section(-20, 20, 30, 1), CUT)
lipsin = along_mag("c_lipsin", 4, -6.0, mag_section(-14.5, 13.6, 4.2, 1.5), CUT)
boolean(lips, [lipsin])
boolean(mag_body, [lips])
holes = [cyl_axis("c_wh%d" % i, tuple(MT + AX*(-28 - 14*i) + FWD*(-18)), tuple(MT + AX*(-28 - 14*i) + FWD*(-12)), 1.3, CUT, None, 16) for i in range(5)]
boolean(mag_body, holes)
base = slab("Mag_base", [(-9.0, -122.4), (33.4, -122.4), (35.0, -124.6), (34.5, -129.6), (33.0, -130.4), (-8.0, -130.4), (-9.6, -128.4)], -12.3, 12.3, G, M_MAGBASE, bev=0.9)
magazine = joinp("Magazine", [mag_body, base])
follower = along_mag("MagFollower", -2.0, -6.5, mag_section(-14.8, 14.2, 9.0, 2.0), G, M_STEEL)

# ---------------- ammo (same sizes as before) ----------------
def round9(name, live):
    prof = [(0, 0.01), (0, 4.95), (0.35, 4.95), (0.45, 4.3), (1.25, 4.3), (1.35, 4.9), (19.15, 4.82)]
    if live: prof += [(19.2, 4.52), (22.5, 4.5), (25.5, 3.9), (27.8, 2.7), (29.3, 1.2), (29.7, 0.01)]
    else: prof += [(19.15, 4.5), (17.0, 4.4), (17.0, 0.01)]
    return hb["lathe"](name, prof, G, plain_mat("Brass", (0.80, 0.58, 0.28), 1.0, 0.28), 32)
r9 = round9("Round_9mm", True); c9 = round9("Casing_9mm", False)
for o in (r9, c9): o.hide_render = True

# ---------------- shift to gun space, bones ----------------
shift_all(G, DX, DZ)
def P(x, y, z): return (round((x + DX)*MM, 6), round(y*MM, 6), round((z + DZ)*MM, 6))
mt = MT + Vector((DX, 0, DZ))
BONES = [
    ("Root", P(-DX, 0, -DZ), None, (1, 0, 0)),
    ("Slide", P(-DX, 0, -DZ), "Root", (1, 0, 0)),
    ("Barrel", P(64.0, 0, BZ), "Root", (1, 0, 0)),
    ("Hammer", P(-4.2, 0, -14.6), "Root", (0, 1, 0)),
    ("Trigger", P(68.6, 0, -31.2), "Root", (0, 1, 0)),
    ("Safety", P(12.2, 0, -1.8), "Slide", (0, 1, 0)),
    ("SlideStop", P(46.0, W_FR + 0.6, -19.0), "Root", (0, 1, 0)),
    ("Takedown", P(93.6, W_FR + 0.6, -22.6), "Root", (0, 1, 0)),
    ("MagRelease", P(37.6, W_GR + 1.0, -58.6), "Root", (0, 1, 0)),
    ("Magazine", tuple(v*MM for v in mt), "Root", tuple(AX)),
    ("MagFollower", tuple(v*MM for v in (mt + AX*(-3.0))), "Magazine", tuple(AX)),
    ("Muzzle", P(189.5, 0, BZ), "Barrel", (1, 0, 0)),
    ("Chamber", P(73.0, 0, BZ), "Barrel", (1, 0, 0)),
    ("EjectionPort", P(80.0, -9.0, 3.0), "Slide", (0, -1, 0)),
    ("SightRear", P(16.65, 0, 9.9), "Slide", (1, 0, 0)),
    ("SightFront", P(175.0, 0, 11.55), "Slide", (1, 0, 0)),
    ("MagWell", tuple(v*MM for v in mt), "Root", tuple(AX)),
    ("GripHand", (0.018, 0, -0.080), "Root", (1, 0, 0)),
]
PART_BONE = {"Slide": "Slide", "RearSight": "Slide", "FrontSight": "Slide", "Extractor": "Slide", "FiringPinCap": "Slide",
             "RDot+3": "Slide", "RDot-3": "Slide", "FDot": "Slide", "RedDot+1": "Slide", "RedDot-1": "Slide", "Safety": "Safety",
             "Barrel": "Barrel", "Frame": "Root", "GripPanels": "Root", "FrameParts": "Root", "Hammer": "Hammer", "Trigger": "Trigger",
             "SlideStop": "SlideStop", "Takedown": "Takedown", "MagRelease": "MagRelease", "Magazine": "Magazine", "MagFollower": "MagFollower"}
for n in PART_BONE:
    o = bpy.data.objects[n]; finish(o, 35)
bpy.data.collections["_cutters"].hide_render = True
bpy.context.view_layer.layer_collection.children["_cutters"].hide_viewport = True
mref = bpy.data.objects.get("MagRef") or bpy.data.objects.new("MagRef", None)
if mref.name not in G.objects: G.objects.link(mref)
q = Vector((0, 0, 1)).rotation_difference(AX)
mref.matrix_world = Matrix.Translation(mt*MM) @ q.to_matrix().to_4x4()
RESULT = {n: len(bpy.data.objects[n].data.polygons) for n in PART_BONE}
bpy.app.driver_namespace["rig_Pistol_M9"] = {"bones": BONES, "part_bone": PART_BONE}
