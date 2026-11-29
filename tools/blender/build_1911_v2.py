# M1911A1 built 2026-11-28 from a real left-side photo at true size (216 mm long). Parkerized finish, brown checkered grips.
# Run after holdover_lib.py and holdover_lib2.py; FRAME_JSON = outlines traced from the photo.
# Authored in the photo frame "R" (rear-most point x=0, bore at z=-1.3, slide rear at x=24.5); shifted at the end so
# gun space has the slide rear at X=0 and the bore on Z=0.
import bpy, json, math, bmesh
from mathutils import Vector, Matrix
globals().update(bpy.app.driver_namespace["hb"]); globals().update(bpy.app.driver_namespace["hb2"]); hb = bpy.app.driver_namespace["hb"]
FR = json.load(open(FRAME_JSON))
DX, DZ = -24.5, 1.3
BZ = -1.3
G = coll("M1911")
CUT = coll("_cutters")

PARK = (0.085, 0.09, 0.088)
M_SLIDE = worn("G11_Slide", PARK, 0.3, 0.72, (0.52, 0.52, 0.5), 1.0, 0.3, edge=1.0, scratch=0.8)
M_FRAME = worn("G11_Frame", (0.075, 0.08, 0.078), 0.3, 0.74, (0.52, 0.52, 0.5), 1.0, 0.3, edge=1.0, scratch=0.8)
M_STEEL = worn("G11_Steel", (0.06, 0.062, 0.064), 0.7, 0.5, (0.6, 0.6, 0.6), 1.0, 0.22, edge=0.9, scratch=0.5)
M_BARREL = worn("G11_Barrel", (0.11, 0.11, 0.11), 0.85, 0.35, (0.62, 0.62, 0.63), 1.0, 0.18, edge=0.6, scratch=0.6)
M_BORE = plain_mat("G11_Bore", (0.012, 0.012, 0.012), 0.9, 0.5)
M_GRIP = plain_mat("G11_Grip", (0.13, 0.05, 0.03), 0.0, 0.32)
M_CHECK = checker_mat("G11_GripChecker", (0.12, 0.045, 0.028), 0.34, 1.55, 2.2, aspect=1.45)   # 2.2 x 3.2 mm diamonds as on the photo
M_KNURL = checker_mat("G11_Knurl", (0.06, 0.062, 0.064), 0.5, 0.6, 1.0, 0.7)
M_MAG = worn("G11_MagSteel", (0.05, 0.05, 0.055), 0.85, 0.35, (0.6, 0.6, 0.62), 1.0, 0.2, edge=0.7, scratch=0.7)

W_SL = 11.6
W_FR = 10.6

# ---------------- slide ----------------
SA = [(24.5, -14.8), (24.5, -6.0), (27.8, 6.8), (30.3, 10.0), (211.0, 10.0), (211.5, 9.3), (211.5, -9.6), (182.0, -9.6), (176.0, -11.3),
      (171.5, -13.6), (169.8, -14.8)]
slide = slab("Slide", SA, -W_SL, W_SL, G, M_SLIDE, bev=0.35)
xs = front("c_sxs", [(-W_SL - 1, -30), (W_SL + 1, -30), (W_SL + 1, 3.0)] + [(math.cos(math.radians(i*15))*W_SL, 4.2 + (math.sin(math.radians(i*15))**0.8)*5.9) for i in range(13)] + [(-W_SL - 1, 3.0)], 0, 230, CUT)   # wider than the slide below the crown: no coplanar sides
boolean(slide, [xs], "INTERSECT")
tunnel = lathe_axis("S_tunnel", [(0, 9.7), (42.2, 9.7), (42.55, 9.25)], (168.8, 0, -16.4), (1, 0, 0), G, M_SLIDE, 48)
slide = boolean(slide, [tunnel], "UNION")
bch = cyl_axis("c_bch", (60, 0, BZ), (213, 0, BZ), 7.6, CUT)
sp_in = cyl_axis("c_spin", (140, 0, -16.4), (213, 0, -16.4), 5.0, CUT)
bush_seat = cyl_axis("c_bush", (209.6, 0, -6.0), (213, 0, -6.0), 1.0, CUT)
port = slab("c_port", [(88.0, -3.6), (118.0, -3.6), (118.0, 12), (88.0, 12)], -20, -1.5, CUT)
underc = hb["box"]("c_under", 26, 170.5, -9.0, 9.0, -16, -7.0, CUT)
stopn = slab("c_stopn", [(115.8, -15.5), (115.8, -12.4), (121.0, -12.4), (123.2, -15.5)], W_SL - 2.4, W_SL + 1, CUT)
ser = []
for i in range(16):
    x = 40.6 + i*1.82
    ser.append({"outer": [(x, -14.0), (x + 0.95, -14.0), (x + 0.95, 4.6), (x, 4.6)], "holes": []})
serL = slab("c_serL", ser, W_SL - 0.7, W_SL + 3, CUT); serR = slab("c_serR", ser, -W_SL - 3, -W_SL + 0.7, CUT)
t1 = text_cutter("c_t1", "M1911 A1 U.S. ARMY", 2.4, (162.0, W_SL, -4.2), (-1, 0, 0), (0, 0, 1), 0.22, CUT)
t2 = text_cutter("c_t2", "CAL .45 AUTO", 2.0, (140.0, W_SL, -8.6), (-1, 0, 0), (0, 0, 1), 0.2, CUT)
fps = slab("c_fps", [{"outer": [(23.6, -5.4), (26.8, 6.0), (27.6, 6.0), (24.4, -5.4)], "holes": []}], -5.0, 5.0, CUT)
boolean(slide, [bch, sp_in, port, underc, stopn, serL, serR, t1, t2, fps])
bevel_mod(slide, 0.25, 2, 35)
rs = slab("RearSight", [(37.8, 9.4), (39.4, 12.8), (41.6, 13.9), (44.6, 13.1), (46.6, 9.4)], -4.0, 4.0, G, M_SLIDE, bev=0.35)
boolean(rs, [hb["box"]("c_rnotch", 36, 48, -0.9, 0.9, 12.3, 15, CUT)])
fs = slab("FrontSight", [(199.0, 9.4), (200.8, 11.6), (203.6, 12.6), (206.6, 11.8), (208.6, 9.4)], -1.3, 1.3, G, M_SLIDE, bev=0.3)
bush = lathe_axis("Bushing", [(0, 7.45), (0, 9.4), (1.8, 9.4), (2.2, 9.0), (2.2, 7.45)], (211.4, 0, BZ), (1, 0, 0), G, M_STEEL, 48)
bushlug = slab("BushingLug", [(211.4, -10.5), (213.4, -10.5), (213.4, -12.4), (211.4, -12.4)], -3.5, 3.5, G, M_STEEL, bev=0.3)
plug = lathe_axis("Plug", [(0, 4.6), (7.6, 4.6), (8.1, 4.3), (8.4, 3.0), (8.5, 0.01)], (205.0, 0, -16.4), (1, 0, 0), G, M_STEEL, 32)
plugdim = cyl_axis("c_plugdim", (213.2, 0, -16.4), (216, 0, -16.4), 1.6, CUT)
boolean(plug, [plugdim])
fpin = cyl_axis("FiringPin", (25.0, 0, BZ + 0.2), (26.5, 0, BZ + 0.2), 1.3, G, M_STEEL, 16)
rot(fpin, (0, 1, 0), -14, (25.5, 0, BZ))
ext = slab("Extractor", [(25.4, 2.4), (27.0, 2.4), (27.9, 5.8), (26.3, 5.8)], -6.2, -3.6, G, M_STEEL, bev=0.2)

# ---------------- barrel ----------------
barrel = lathe_axis("Barrel", [(0, 0.01), (0, 8.6), (26, 8.6), (27.5, 7.3), (127.0, 7.3), (127.6, 6.6), (127.6, 0.01)], (88.0, 0, BZ), (1, 0, 0), G, M_BARREL, 48)
bbore = cyl_axis("c_bbore", (110, 0, BZ), (218, 0, BZ), 5.75, CUT)
crown = lathe_axis("c_bcrown", [(0, 5.75), (0.6, 6.5), (1.2, 6.5), (1.2, 0.01), (0, 0.01)], (215.0, 0, BZ), (1, 0, 0), CUT)
lugs = [slab("c_lug%d" % i, [(98 + 5.2*i, 6.0), (100.6 + 5.2*i, 6.0), (100.6 + 5.2*i, 10), (98 + 5.2*i, 10)], -20, 20, CUT) for i in range(2)]
boolean(barrel, [bbore, crown])
link = slab("BarrelLink", [(89.5, -6.5), (95.5, -6.5), (97.0, -11.0), (94.5, -17.5), (91.5, -17.5), (89.0, -11.0)], -2.4, 2.4, G, M_STEEL, bev=0.3)
barrel = joinp("Barrel", [barrel, link])
barrel.data.materials.append(M_BORE)
bm = bmesh.new(); bm.from_mesh(barrel.data)
for f in bm.faces:
    c = f.calc_center_median()
    if c.x*1000 > 109 and math.hypot(c.y*1000, c.z*1000 - BZ) < 5.85 and abs(f.normal.x) < 0.5: f.material_index = len(barrel.data.materials) - 1
bm.to_mesh(barrel.data); bm.free()

# ---------------- frame ----------------
upper = slab("F_upper", FR["upper_s"], -W_FR, W_FR, G, M_FRAME, bev=0.5)
guard = slab("F_guard", FR["guard_s"], -4.8, 4.8, G, M_FRAME, bev=1.6, res=3)
grip = slab("F_grip", FR["grip_s"], -W_FR, W_FR, G, M_FRAME, bev=1.8, res=3)
frame = boolean(upper, [guard, grip], "UNION")
RAKE = 16.0
MT = Vector((62.9, 0, -19.0))
AX = Vector((math.sin(math.radians(RAKE)), 0, math.cos(math.radians(RAKE))))
FWD = Vector((math.cos(math.radians(RAKE)), 0, -math.sin(math.radians(RAKE))))
def mag_section(d_back, d_front, half_w, r):
    return rounded_rect_yz(2*half_w, d_front - d_back, r, 0, (d_front + d_back)/2, 6)
def along_mag(name, z_top, z_bot, sec, c, mat=None):
    return loft(name, [[tuple(MT + AX*zz + FWD*v + Vector((0, u, 0))) for u, v in sec] for zz in (z_top, z_bot)], c, mat)
well = along_mag("c_well", 4, -112, mag_section(-17.2, 16.9, 7.0, 2.0), CUT)
relief = [slab("c_relief%+d" % s, [(77.5, -28.0), (85.6, -28.0), (85.6, -47.0), (80.5, -47.0), (77.0, -40.0)],
               *((W_FR - 1.1, W_FR + 2) if s > 0 else (-W_FR - 2, -W_FR + 1.1)), CUT) for s in (1, -1)]
for c_ in relief: c_.modifiers.new("b", "BEVEL").width = 0.0015
t3 = text_cutter("c_t3", "NO. 1214587", 2.0, (125.0, -W_FR, -24.6), (1, 0, 0), (0, 0, 1), 0.2, CUT)
t4 = text_cutter("c_t4", "UNITED STATES PROPERTY", 1.7, (112.0, -W_FR, -20.6), (1, 0, 0), (0, 0, 1), 0.2, CUT)
fband = [slab("c_fb%d" % i, FR["front_band"], y - 0.4, y + 0.4, CUT) for i, y in enumerate([-7.5, -5.5, -3.5, -1.5, 0.5, 2.5, 4.5, 6.5])]
boolean(frame, [well] + relief + [t3, t4])
frame.name = "Frame"; frame.data.name = "Frame"
bevel_mod(frame, 0.25, 2, 35)

# grip safety (tang + strip), mainspring housing (arched, grooved), lanyard loop
gs = slab("GripSafety", FR["gripsafety_s"], -W_FR + 0.6, W_FR - 0.6, G, M_STEEL, bev=1.6, res=3)
hs = slab("Housing", FR["housing_s"], -W_FR + 0.3, W_FR - 0.3, G, M_STEEL, bev=1.6, res=3)
hgr = [slab("c_hg%d" % i, FR["housing_band"], y - 0.35, y + 0.35, CUT) for i, y in enumerate([-7.0, -5.0, -3.0, -1.0, 1.0, 3.0, 5.0, 7.0])]
boolean(hs, hgr)
loop = torus_x("Lanyard", 2.3, 0.85, G, M_STEEL, 24, 10)
loop.data.transform(Matrix.Translation(Vector((4.9, 0, -119.4))*MM) @ Matrix.Rotation(math.radians(90), 4, "Z"))
hs = joinp("Housing", [hs, loop])

# grip panels: rim plus recessed checkered field
# outline read off the reference photo; the checkered field covers the panel up to a smooth 2 mm border, with smooth
# rings around the two screws like the plastic A1 panels
from shapely.geometry import Polygon, Point
GP = [(72.7, -23.3), (72.0, -21.5), (66.4, -20.5), (46.6, -20.1), (43.1, -21.2), (41.7, -23.3), (40.2, -28.2), (37.4, -35.3), (33.9, -42.4),
      (29.7, -52.2), (25.4, -62.1), (21.2, -70.6), (16.9, -77.7), (12.7, -84.7), (10.6, -91.8), (9.6, -98.8), (9.6, -104.5), (10.6, -108.7),
      (12.7, -111.5), (32.5, -113.7), (50.8, -114.1), (52.2, -112.3), (55.1, -98.8), (57.9, -84.7), (60.7, -70.6), (63.5, -56.5), (66.4, -46.6),
      (69.2, -39.5), (72.0, -32.5), (73.0, -26.8)]
SCREWS = ((53.9, -32.5), (28.2, -104.5))
_f = Polygon(GP).buffer(-2.4, join_style=1)
for sx, sz in SCREWS: _f = _f.difference(Point(sx, sz).buffer(5.8, 24))
FIELD = {"outer": list(_f.exterior.coords)[:-1], "holes": [list(h.coords)[:-1] for h in _f.interiors]}
panels = []
for s in (1, -1):
    ya, yb = (W_FR - 0.2, W_FR + 5.4) if s > 0 else (-W_FR - 5.4, -W_FR + 0.2)
    pnl = slab("Panel%+d" % s, GP, ya, yb, G, M_GRIP, bev=2.0, res=3)
    ra, rb = (W_FR + 4.9, W_FR + 9) if s > 0 else (-W_FR - 9, -W_FR - 4.9)
    rec = slab("c_rec%+d" % s, FIELD, ra, rb, CUT, M_CHECK)
    boolean(pnl, [rec], transfer=True); panels.append(pnl)
    for (sx, sz) in SCREWS:
        esc = cyl_axis("c_esc%+d%d" % (s, sz), (sx, s*(W_FR + 4.6), sz), (sx, s*(W_FR + 8), sz), 4.6, CUT, None, 32)
        boolean(pnl, [esc])
        hd = lathe_axis("Screw%+d_%d" % (s, sz), [(0, 3.7), (0.5, 3.6), (1.0, 3.0), (1.2, 1.8), (1.3, 0.01)], (sx, s*(W_FR + 4.5), sz), (0, s, 0), G, M_STEEL, 32)
        slot = hb["box"]("c_sl%+d%d" % (s, sz), sx - 0.45, sx + 0.45, *((W_FR + 5.2, W_FR + 8) if s > 0 else (-W_FR - 8, -W_FR - 5.2)), sz - 5, sz + 5, CUT)
        rot(slot, (0, 1, 0), 35 if sz > -50 else -60, (sx, 0, sz))
        boolean(hd, [slot]); panels.append(hd)
grips = joinp("GripPanels", panels)

# hammer (spur with grooves, pivot boss inside the frame)
ham = slab("Hammer", FR["hammer_s"], -3.4, 3.4, G, M_STEEL, bev=0.3)
hboss = cyl_axis("Hammer_boss", (21.6, -3.3, -18.6), (21.6, 3.3, -18.6), 5.2, G, M_STEEL, 32)
ham = boolean(ham, [hboss], "UNION")
hg = [hb["box"]("c_hamg%d" % i, 11.0 + 1.25*i, 11.6 + 1.25*i, -5, 5, 3.8, 9, CUT) for i in range(6)]
for i, c_ in enumerate(hg): rot(c_, (0, 1, 0), -8 - 3*i, (12 + 1.25*i, 0, 5))
boolean(ham, hg)
ham.name = "Hammer"
# hammer pin, sear pin heads and the mainspring housing pin on the right side; safety shaft
pins = []
for (px, pz, r) in ((21.6, -18.6, 2.0), (35.4, -24.8, 1.6), (6.4, -110.0, 1.5)):
    for s in (1, -1):
        if s > 0 and px < 40 and pz > -30: continue
        pins.append(lathe_axis("Pin%+d_%d" % (s, int(px)), [(0, r), (0.35, r*0.9), (0.45, 0.01)], (px, s*(W_FR - 0.05), pz), (0, s, 0), G, M_STEEL, 20))
pins.append(cyl_axis("PlungerTube", (49.0, W_FR + 1.6, -17.7), (73.0, W_FR + 1.6, -17.7), 2.0, G, M_STEEL, 24))
pins.append(slab("PlungerTubeBase", [(49.5, -16.2), (72.5, -16.2), (72.5, -19.2), (49.5, -19.2)], W_FR - 0.2, W_FR + 1.2, G, M_STEEL, bev=0.3))
mrbody = cyl_axis("MagCatchRing", (75.0, W_FR - 0.4, -47.6), (75.0, W_FR + 0.5, -47.6), 4.4, G, M_FRAME, 32)
pins.append(mrbody)
fparts = joinp("FrameParts", pins)

# trigger (slides straight back), with face serrations
trig = slab("Trigger", [(84.3, -29.6), (90.2, -29.6), (90.6, -32.0), (89.6, -40.0), (88.8, -48.0), (89.0, -52.8), (86.4, -53.2), (84.8, -49.0), (84.3, -40.0)],
            -3.6, 3.6, G, M_STEEL, bev=0.7)
tbow = hb["box"]("Trigger_bow", 60, 85, -4.2, 4.2, -26.5, -24.8, G, M_STEEL)
# vertical serrations on the curved face: a 0.4 mm band along the front edge, cut in thin slices across the width
from shapely.geometry import Polygon as _P
from shapely.affinity import translate as _tr
_tp = _P([(84.3, -29.6), (90.2, -29.6), (90.6, -32.0), (89.6, -40.0), (88.8, -48.0), (89.0, -52.8), (86.4, -53.2), (84.8, -49.0), (84.3, -40.0)])
_band = _tp.difference(_tr(_tp, xoff=-0.45)).intersection(_P([(80, -31.5), (95, -31.5), (95, -51.5), (80, -51.5)])).buffer(0.05)
_band = _band if _band.geom_type == "Polygon" else max(_band.geoms, key=lambda q: q.area)
_bandpts = [(x + 0.1, z) for x, z in list(_band.exterior.coords)[:-1]]
tser = [slab("c_ts%d" % i, _bandpts, -3.3 + 0.95*i, -3.3 + 0.95*i + 0.45, CUT) for i in range(7)]
boolean(trig, tser)
trig = joinp("Trigger", [trig, tbow])

# thumb safety (left) and its shaft end (right)
ts = slab("Safety_l", [(25.8, -21.8), (27.0, -18.6), (32.6, -17.3), (38.8, -17.4), (40.4, -19.2), (39.6, -21.6), (33.0, -23.4), (29.6, -25.2), (26.8, -24.6)],
          W_FR - 0.2, W_FR + 1.7, G, M_STEEL, bev=0.4)
shelf = slab("Safety_s", [(32.0, -17.2), (40.6, -17.2), (40.6, -19.6), (32.0, -19.6)], W_FR + 1.0, W_FR + 4.2, G, M_STEEL, bev=0.5)
shg = slab("c_shg", [{"outer": [(33 + 1.2*i, -17.6), (33.5 + 1.2*i, -17.6), (33.5 + 1.2*i, -16), (33 + 1.2*i, -16)], "holes": []} for i in range(7)], W_FR + 1, W_FR + 5, CUT)
boolean(shelf, [shg])
tsr = lathe_axis("Safety_r", [(0, 2.2), (0.4, 2.0), (0.5, 0.01)], (27.6, -W_FR, -21.4), (0, -1, 0), G, M_STEEL, 20)
thumb = joinp("ThumbSafety", [ts, shelf, tsr])

# slide stop (left) with serrated tab, and its pin end on the right
ssb = slab("SS_b", [(79.0, -16.0), (100.0, -16.0), (103.0, -18.4), (103.6, -21.8), (101.0, -25.0), (96.2, -25.6), (87.0, -23.2), (80.0, -21.6)],
           W_FR - 0.2, W_FR + 1.6, G, M_STEEL, bev=0.4)
sst = slab("SS_t", [(73.6, -16.2), (87.0, -16.2), (87.0, -21.9), (76.0, -22.2), (73.8, -20.0)], W_FR - 0.2, W_FR + 2.6, G, M_STEEL, bev=0.45)
boolean(sst, [slab("c_sstg", [{"outer": [(75.0 + 1.25*i, -23), (75.6 + 1.25*i, -23), (75.6 + 1.25*i, -15), (75.0 + 1.25*i, -15)], "holes": []} for i in range(9)], W_FR + 2.1, W_FR + 4, CUT)])
ssr = lathe_axis("SS_r", [(0, 2.1), (0.5, 1.9), (0.6, 0.01)], (99.6, -W_FR, -20.2), (0, -1, 0), G, M_STEEL, 20)
slidestop = joinp("SlideStop", [ssb, sst, ssr])

# magazine catch button (checkered)
mc = lathe_axis("MagRelease", [(0, 3.5), (1.9, 3.5), (2.2, 3.2), (2.3, 0.01)], (75.0, W_FR + 0.3, -47.6), (0, 1, 0), G, M_STEEL, 32)
mc.data.materials.append(M_KNURL)
for p in mc.data.polygons:
    if p.normal.y > 0.9: p.material_index = 1

# ---------------- magazine ----------------
mag_body = along_mag("Mag_body", -1.0, -102.0, mag_section(-16.6, 16.3, 6.5, 1.6), G, M_MAG)
lips = along_mag("c_lips", 4, -6.0, mag_section(-22, 22, 20, 1), CUT)
lipsin = along_mag("c_lipsin", 4, -6.0, mag_section(-15.6, 15.0, 3.6, 1.2), CUT)
boolean(lips, [lipsin]); boolean(mag_body, [lips])
holes = [cyl_axis("c_mh%d" % i, tuple(MT + AX*(-30 - 13*i) + Vector((0, 8, 0)) + FWD*(-6)), tuple(MT + AX*(-30 - 13*i) + Vector((0, -8, 0)) + FWD*(-6)), 1.4, CUT, None, 16) for i in range(5)]
boolean(mag_body, holes)
bp = MT + AX*(-102.0)
base = loft("Mag_base", [[tuple(bp + AX*h + FWD*v + Vector((0, u, 0))) for u, v in rounded_rect_yz(14.8, 37.0, 2.2, 0, 1.6, 6)] for h in (0.0, -2.4)], G, M_MAG)
magazine = joinp("Magazine", [mag_body, base])
follower = along_mag("MagFollower", -2.0, -6.0, mag_section(-15.6, 15.0, 5.8, 1.4), G, M_STEEL)

# ---------------- ammo ----------------
brass = plain_mat("Brass", (0.80, 0.58, 0.28), 1.0, 0.28)
r45 = hb["lathe"]("Round_45ACP", [(0, 0.01), (0, 6.0), (0.4, 6.0), (0.5, 5.3), (1.3, 5.3), (1.4, 6.0), (22.8, 5.95), (23.0, 5.7), (26.0, 5.65), (29.0, 5.0), (31.2, 3.5), (32.3, 0.01)], G, brass, 32)
c45 = hb["lathe"]("Casing_45ACP", [(0, 0.01), (0, 6.0), (0.4, 6.0), (0.5, 5.3), (1.3, 5.3), (1.4, 6.0), (22.8, 5.95), (22.8, 5.6), (20.0, 5.5), (20.0, 0.01)], G, brass, 32)
for o in (r45, c45): o.hide_render = True

# ---------------- shift, bones ----------------
shift_all(G, DX, DZ)
def P(x, y, z): return (round((x + DX)*MM, 6), round(y*MM, 6), round((z + DZ)*MM, 6))
mt = MT + Vector((DX, 0, DZ))
BONES = [
    ("Root", (0, 0, 0), None, (1, 0, 0)),
    ("Slide", (0, 0, 0), "Root", (1, 0, 0)),
    ("Barrel", P(92.5, 0, -14.2), "Root", (0, 1, 0)),
    ("Hammer", P(21.6, 0, -18.6), "Root", (0, 1, 0)),
    ("Trigger", P(87.0, 0, -31.0), "Root", (1, 0, 0)),
    ("GripSafety", P(24.0, 0, -18.6), "Root", (0, 1, 0)),
    ("ThumbSafety", P(27.6, W_FR + 1.0, -21.4), "Root", (0, 1, 0)),
    ("SlideStop", P(99.6, W_FR + 1.0, -20.2), "Root", (0, 1, 0)),
    ("MagRelease", P(75.0, W_FR + 1.0, -47.6), "Root", (0, 1, 0)),
    ("Magazine", tuple(v*MM for v in mt), "Root", tuple(AX)),
    ("MagFollower", tuple(v*MM for v in (mt + AX*(-3.0))), "Magazine", tuple(AX)),
    ("Muzzle", P(215.6, 0, BZ), "Barrel", (1, 0, 0)),
    ("Chamber", P(94.0, 0, BZ), "Barrel", (1, 0, 0)),
    ("EjectionPort", P(103.0, -9.0, 4.0), "Slide", (0, -1, 0)),
    ("SightRear", P(42.2, 0, 12.3), "Slide", (1, 0, 0)),
    ("SightFront", P(203.6, 0, 12.6), "Slide", (1, 0, 0)),
    ("MagWell", tuple(v*MM for v in mt), "Root", tuple(AX)),
    ("GripHand", (0.0165, 0, -0.080), "Root", (1, 0, 0)),
]
PART_BONE = {"Slide": "Slide", "RearSight": "Slide", "FrontSight": "Slide", "Bushing": "Slide", "BushingLug": "Slide", "Plug": "Slide",
             "FiringPin": "Slide", "Extractor": "Slide", "Barrel": "Barrel", "Frame": "Root", "GripPanels": "Root", "FrameParts": "Root",
             "GripSafety": "GripSafety", "Housing": "Root", "Hammer": "Hammer", "Trigger": "Trigger", "ThumbSafety": "ThumbSafety",
             "SlideStop": "SlideStop", "MagRelease": "MagRelease", "Magazine": "Magazine", "MagFollower": "MagFollower"}
for n in PART_BONE: finish(bpy.data.objects[n], 35)
mref = bpy.data.objects.get("MagRef") or bpy.data.objects.new("MagRef", None)
if mref.name not in G.objects: G.objects.link(mref)
mref.matrix_world = Matrix.Translation(mt*MM) @ Vector((0, 0, 1)).rotation_difference(AX).to_matrix().to_4x4()
bpy.data.collections["_cutters"].hide_render = True
bpy.context.view_layer.layer_collection.children["_cutters"].hide_viewport = True
RESULT = {n: len(bpy.data.objects[n].data.polygons) for n in PART_BONE}
bpy.app.driver_namespace["rig_Pistol_1911"] = {"bones": BONES, "part_bone": PART_BONE}
