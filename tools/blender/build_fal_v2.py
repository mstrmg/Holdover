# FN FAL (metric pattern) built 2026-11-28 from a real right-side photo at true size (1090 mm long).
# Gray parkerized steel, black synthetic stock, grip and handguard, 20-round steel magazine, folding carry handle (folded
# down on the left), slotted flash hider. No maker markings.
# Run after holdover_lib.py and holdover_lib2.py; FRAME_JSON = outlines traced from the photo (tools/blender/trace_fal.py).
# Gun space directly: X forward from the bolt face, Y left, Z up from the bore axis, millimetres.
# PX(): photo pixel -> gun mm (photo fal_04: 0.5876 mm/px, bolt face at x=945 px, bore at y=149 px).
import bpy, json, math, bmesh
from mathutils import Vector, Matrix
globals().update(bpy.app.driver_namespace["hb"]); globals().update(bpy.app.driver_namespace["hb2"]); hb = bpy.app.driver_namespace["hb"]
from shapely.geometry import Polygon, Point, LineString, box as sbox
from shapely.ops import unary_union
FR = json.load(open(FRAME_JSON))
S = 0.5876
def PX(pts): return [((x - 945)*S, (149 - y)*S) for x, y in pts]
def poly(key): return Polygon(FR[key][0]["outer"], FR[key][0].get("holes", []))
def big(P):
    if P.geom_type == "Polygon": return P
    return max([q for q in getattr(P, "geoms", []) if q.geom_type == "Polygon"], key=lambda q: q.area)
def outl(P):
    P = big(P)
    return {"outer": list(P.exterior.coords)[:-1], "holes": [list(h.coords)[:-1] for h in P.interiors]}
def zbox(x0, x1, z0, z1): return sbox(x0, z0, x1, z1)
def ring_pts(cy, cz, r, a0=0, a1=360, step=10):
    return [(cy + math.cos(math.radians(a))*r, cz + math.sin(math.radians(a))*r) for a in range(a0, a1 + (1 if a1 - a0 < 360 else 0), step)]
G = coll("FAL")
CUT = coll("_cutters")

M_PARK = worn("FAL_Park", (0.072, 0.075, 0.073), 0.35, 0.68, (0.42, 0.43, 0.43), 1.0, 0.3, edge=1.0, scratch=0.8)
M_STEEL = worn("FAL_Steel", (0.05, 0.052, 0.054), 0.6, 0.5, (0.5, 0.5, 0.52), 1.0, 0.25, edge=0.9, scratch=0.6)
M_BLUE = worn("FAL_Blued", (0.03, 0.032, 0.036), 0.8, 0.35, (0.55, 0.55, 0.57), 1.0, 0.22, edge=0.7, scratch=0.5)
M_POLY = worn("FAL_Poly", (0.022, 0.022, 0.024), 0.0, 0.46, (0.11, 0.11, 0.115), 0.0, 0.34, edge=0.7, scratch=0.5)
M_POLY_G = checker_mat("FAL_GripTex", (0.022, 0.022, 0.024), 0.62, 0.9, 0.45)
M_RUB = plain_mat("FAL_Rubber", (0.018, 0.018, 0.019), 0.0, 0.8)
M_MAG = worn("FAL_Mag", (0.04, 0.042, 0.045), 0.7, 0.42, (0.55, 0.56, 0.58), 1.0, 0.22, edge=1.0, scratch=0.9)
M_BORE = plain_mat("FAL_Bore", (0.012, 0.012, 0.012), 0.9, 0.5)

W_UR = 16.0          # receiver half width
Z_UL = -13.0         # upper / lower receiver joint
Z_TOP = 25.5         # receiver top

# ---------------- upper receiver ----------------
REC = poly("recv_s")
upper = slab("UpperReceiver", outl(REC.intersection(zbox(-268, 8.5, Z_UL - 0.3, 30))), -W_UR, W_UR, G, M_PARK, bev=0.8)
boolean(upper, [front("c_urx", [(-W_UR - 1, Z_UL - 2), (W_UR + 1, Z_UL - 2), (W_UR + 1, 20.5), (W_UR - 4.0, Z_TOP + 1),
                                (-W_UR + 4.0, Z_TOP + 1), (-W_UR - 1, 20.5)], -280, 20, CUT)], "INTERSECT")
chan = hb["box"]("c_chan", -262.0, -0.5, -10.6, 10.6, Z_UL - 3, 17.5, CUT)                 # carrier channel
topo = hb["box"]("c_topo", -238.0, -15.0, -12.8, 12.8, 14.5, 40.0, CUT)                   # opening under the top cover
eport = slab("c_eport", outl(zbox(-122, -10, 7.5, 20.5).buffer(-3.5, join_style=1).buffer(3.5, join_style=1)), -W_UR - 3, -8.0, CUT)
light = [slab("c_light%+d" % s, outl(zbox(-238, -128, -9.5, 1.5).buffer(-4.0, join_style=1).buffer(4.0, join_style=1)),
              *((W_UR - 1.3, W_UR + 3) if s > 0 else (-W_UR - 3, -W_UR + 1.3)), CUT) for s in (1, -1)]
chslot = hb["box"]("c_chslot", -128.0, 9.0, 8.0, W_UR + 3, -0.5, 7.5, CUT)               # charging handle slot (left)
ser = text_cutter("c_serial", "NO. 1958042", 2.6, (-222.0, -W_UR, 6.0), (1, 0, 0), (0, 0, 1), 0.25, CUT)
boolean(upper, [chan, topo, eport, chslot, ser] + light)
bevel_mod(upper, 0.3, 2, 35)

# top cover: sheet steel U with a rounded crown, rides in the receiver and slides back for takedown
tc = front("TopCover", [(-12.6, 15.0), (12.6, 15.0), (12.6, 21.5), (10.0, Z_TOP), (-10.0, Z_TOP), (-12.6, 21.5)], -237.5, -15.5, G, M_PARK, bev=0.6)
boolean(tc, [front("c_tci", [(-11.4, 10.0), (11.4, 10.0), (11.4, 21.0), (9.2, 24.1), (-9.2, 24.1), (-11.4, 21.0)], -236.0, -10.0, CUT)])
tc_tab = slab("TC_tab", [(-241.0, 20.5), (-237.0, 20.5), (-237.0, 24.5), (-241.0, 24.5)], -7.0, 7.0, G, M_PARK, bev=0.5)
tc = joinp("TopCover", [tc, tc_tab])

# rear sight: base on the receiver, protective ears, aperture leaf, windage drum on the right
rs_base = hb["box"]("RS_base", -272.0, -232.0, -9.0, 9.0, 21.5, 27.0, G, M_STEEL)
bevel_mod(rs_base, 0.6, 2, 35, apply=True)
rs_ears = [slab("RS_ear%+d" % s, outl(Polygon([(-266, 26.5), (-243, 26.5), (-244.5, 33.0), (-250.0, 37.5), (-258.0, 38.0), (-264.0, 33.0)])),
                *((6.0, 8.6) if s > 0 else (-8.6, -6.0)), G, M_STEEL, bev=0.5) for s in (1, -1)]
drum = lathe_axis("RS_drum", [(0, 0.01), (0, 6.2), (3.2, 6.2), (3.6, 5.4), (3.8, 0.01)], (-259.5, -8.6, 31.0), (0, -1, 0), G, M_STEEL, 28)
rsight = joinp("RS_base", [rs_base] + rs_ears + [drum])
ap = slab("RearSightAperture", [(-251.5, 26.5), (-247.0, 26.5), (-247.2, 45.5), (-248.0, 47.2), (-250.6, 47.2), (-251.5, 45.5)], -4.6, 4.6, G, M_STEEL, bev=0.35)
boolean(ap, [cyl_axis("c_aph", (-256, 0, 42.0), (-242, 0, 42.0), 0.9, CUT, None, 16)])
SR = (-249.3, 42.0)

# ---------------- lower receiver ----------------
low = slab("LowerReceiver", outl(REC.simplify(0.7, preserve_topology=True).intersection(zbox(-268, 8.5, -60, Z_UL + 0.3))), -W_UR + 0.4, W_UR - 0.4, G, M_PARK, bev=0.8)
mwell = hb["box"]("c_mwell", -77.0, 2.5, -13.4, 13.4, -50.0, Z_UL - 2.0, CUT)
twell = hb["box"]("c_twell", -156.0, -137.0, -4.2, 4.2, -50.0, -30.0, CUT)
boolean(low, [mwell, twell])
bevel_mod(low, 0.3, 2, 35)
pins = []
for s in (1, -1):
    for (x, z) in ((-161.0, -32.6), (-134.0, -31.5), (-115.0, -28.6), (-200.0, -25.0)):
        if s > 0 and x == -200.0: continue   # left side: the selector sits there (a pin head peeped out under its washer)
        pins.append(lathe_axis("Pin%+d_%d" % (s, int(-x)), [(0, 3.1), (0.5, 3.0), (0.8, 2.2), (0.9, 0.01)], (x, s*(W_UR - 0.5), z), (0, s, 0), G, M_STEEL, 20))
knob = lathe_axis("R_knob", [(0, 6.6), (2.4, 6.6), (2.9, 5.8), (3.0, 2.2), (1.6, 2.0), (1.6, 0.01)], (-95.3, -W_UR + 0.3, -28.0), (0, -1, 0), G, M_STEEL, 32)
# hinge lug under the receiver front, with its pivot pin
hinge = slab("Hinge", [(2.0, -13.0), (30.0, -13.0), (30.0, -17.0), (25.0, -26.0), (9.0, -26.0), (2.0, -20.0)], -8.0, 8.0, G, M_PARK, bev=1.0)
hpin = lathe_axis("HingePin", [(0, 0.01), (0, 3.8), (18.6, 3.8), (19.0, 0.01)], (17.0, -9.3, -21.0), (0, 1, 0), G, M_STEEL, 24)
# takedown lever, left rear
tdl = slab("Takedown", [(-262.0, -20.0), (-252.0, -24.0), (-228.0, -22.0), (-226.0, -18.5), (-252.0, -16.0), (-262.0, -15.0)], W_UR - 0.2, W_UR + 2.2, G, M_STEEL, bev=0.6)
tdb = lathe_axis("TD_boss", [(0, 5.0), (2.6, 5.0), (3.0, 4.2), (3.1, 0.01)], (-257.0, W_UR - 0.2, -18.5), (0, 1, 0), G, M_STEEL, 24)
lower_parts = joinp("LowerParts", pins + [knob, hinge, hpin, tdl, tdb])

# ---------------- barrel, front ring, gas block, front sight, flash hider ----------------
barrel = lathe_axis("Barrel", [(0, 0.01), (0, 13.8), (44, 13.8), (46, 12.0), (100, 11.6), (284, 10.0), (330, 8.6), (348, 8.3), (470, 7.8), (471, 7.2),
                               (480, 7.2), (481, 0.01)], (0.2, 0, 0), (1, 0, 0), G, M_BLUE, 40)
boolean(barrel, [cyl_axis("c_bore", (380, 0, 0), (500, 0, 0), 3.9, CUT, None, 24)])
fring = lathe_axis("FrontRing", [(0, 0.01), (0, 19.6), (10, 19.6), (10.5, 17.0), (26.0, 17.0), (26.5, 19.2), (38.0, 19.2), (38.6, 16.4), (39.2, 0.01)],
                   (6.5, 0, 0), (1, 0, 0), G, M_PARK, 48)
hmount = slab("HandleMount", [(17.0, 15.0), (29.0, 15.0), (29.0, 24.0), (26.0, 26.0), (20.0, 26.0), (17.0, 24.0)], -7.0, 11.0, G, M_PARK, bev=0.8)
# gas block: clamp round the barrel and the gas cylinder above it, cut to the photo's side outline
FSP = poly("fs_s")
gsec = unary_union([Point(0, 0).buffer(12.0, 32), Point(0, 24.0).buffer(9.8, 32), sbox(-9.8, 0, 9.8, 24)])
gb = slab("GasBlock", outl(FSP.intersection(zbox(282, 323, -20, 34.5))), -12.5, 12.5, G, M_PARK, bev=1.0)
boolean(gb, [front("c_gbx", [tuple(v) for v in gsec.exterior.coords][:-1], 270, 330, CUT)], "INTERSECT")
fsbase = hb["box"]("FS_base", 291.0, 320.0, -8.4, 8.4, 30.0, 35.5, G, M_PARK)
bevel_mod(fsbase, 0.6, 2, 35, apply=True)
EARS = FSP.intersection(zbox(291, 320, 34.0, 60))
ears = [slab("FS_ear%+d" % s, outl(EARS), *((4.4, 7.4) if s > 0 else (-7.4, -4.4)), G, M_PARK, bev=0.5) for s in (1, -1)]
post_x = 305.0; post_top = 42.2
post = slab("FS_post", [(post_x - 2.0, 34.0), (post_x + 2.0, 34.0), (post_x + 1.2, post_top), (post_x - 1.2, post_top)], -1.1, 1.1, G, M_STEEL, bev=0.2)
gpin = lathe_axis("GB_pin", [(0, 0.01), (0, 4.8), (1.4, 4.8), (2.0, 3.8), (2.1, 0.01)], (304.5, -12.3, 14.0), (0, -1, 0), G, M_STEEL, 24)
band = lathe_axis("Band", [(0, 0.01), (0, 10.6), (12.0, 10.6), (12.5, 0.01)], (334.0, 0, 0), (1, 0, 0), G, M_PARK, 36)
swl = torus_x("SwivelLoop", 6.4, 1.5, G, M_STEEL, 24, 8)
swl.data.transform(Matrix.Translation(Vector((341.0, 0, -19.0))*MM) @ Matrix.Rotation(math.radians(90), 4, "Z"))
swb = slab("SwivelLug", [(337.0, -9.0), (345.0, -9.0), (344.0, -13.0), (338.0, -13.0)], -3.0, 3.0, G, M_PARK, bev=0.5)
front_parts = joinp("FrontParts", [fring, hmount, gb, fsbase] + ears + [post, gpin, band, swl, swb])
# gas regulator sleeve and plug at the front of the gas cylinder
reg = lathe_axis("GasRegulator", [(0, 0.01), (0, 8.4), (5.5, 8.4), (5.5, 6.2), (11.5, 6.2), (12.0, 5.4), (12.4, 0.01)], (319.0, 0, 24.0), (1, 0, 0), G, M_STEEL, 32)
notches = [hb["box"]("c_rn%d" % i, 319.0 + 1.2, 324.5 + 0.5, -1.2, 1.2, 24.0 + 7.4, 24.0 + 10, CUT) for i in range(1)]
nslot = hb["box"]("c_rslot", 330.0, 332.0, -0.8, 0.8, 18.5, 29.5, CUT)
boolean(reg, notches + [nslot])
for i, a in enumerate((60, 120, 240, 300)):
    nb = hb["box"]("c_rn_%d" % i, 319.0 + 1.2, 324.5 + 0.5, -1.2, 1.2, 24.0 + 7.4, 24.0 + 10, CUT)
    nb.data.transform(Matrix.Translation(Vector((0, 0, 24.0))*MM) @ Matrix.Rotation(math.radians(a), 4, "X") @ Matrix.Translation(Vector((0, 0, -24.0))*MM))
    boolean(reg, [nb])
# slotted flash hider (six closed slots)
fh = lathe_axis("FlashHider", [(0, 0.01), (0, 11.2), (9.0, 11.2), (9.5, 10.8), (80.5, 10.8), (82.0, 10.2), (82.0, 0.01)], (475.0, 0, 0), (1, 0, 0), G, M_BLUE, 48)
boolean(fh, [cyl_axis("c_fhb", (470, 0, 0), (560, 0, 0), 8.0, CUT, None, 36)])
slots = []
for i in range(6):
    sl = hb["box"]("c_fhs%d" % i, 490.0, 548.0, -1.7, 1.7, 5.0, 14.0, CUT)
    bevel_mod(sl, 1.6, 3, 35, apply=True)
    sl.data.transform(Matrix.Rotation(math.radians(30 + 60*i), 4, "X"))
    slots.append(sl)
boolean(fh, slots)
barrel.data.materials.append(M_BORE)
for o in (barrel,):
    for p in o.data.polygons:
        c = p.center*1000
        if c.x > 380 and math.hypot(c.y, c.z) < 4.2 and abs(p.normal.x) < 0.5: p.material_index = 1

# ---------------- carry handle (folded down on the left side; built upright, then turned on its hinge) ----------------
HP = (23.0, 0, 21.0)
hparts = [cyl_axis("CH_rod_v", (23.0, 0, 21.0), (23.0, 0, 59.0), 2.3, G, M_STEEL, 16),
          cyl_axis("CH_rod_t", (23.0, 0, 59.0), (17.0, 0, 64.5), 2.3, G, M_STEEL, 16),
          cyl_axis("CH_rod_h", (17.0, 0, 64.5), (-96.0, 0, 64.5), 2.0, G, M_STEEL, 16),
          lathe_axis("CH_eye", [(0, 0.01), (0, 4.6), (9.5, 4.6), (10.0, 0.01)], (18.0, -4.75, 21.0), (0, 1, 0), G, M_STEEL, 24)]
GRIPH = poly("handle_s").intersection(zbox(-96, -3, 56.5, 75)).buffer(-0.3)
hgrip = slab("CH_grip", outl(GRIPH), -6.2, 6.2, G, M_RUB, bev=4.0)
handle = joinp("CarryHandle", hparts + [hgrip])
FOLD = -118.0
handle.data.transform(Matrix.Translation(Vector(HP)*MM) @ Matrix.Rotation(math.radians(FOLD), 4, "X") @ Matrix.Translation(-Vector(HP)*MM))

# ---------------- handguard ----------------
HG = poly("hg_s").buffer(-1.0, join_style=1).buffer(1.0, join_style=1)
hg = slab("Handguard", outl(HG), -24.0, 24.0, G, M_POLY, bev=5.0)
hsec = superq(24.0, -25.0, 24.5, 2.8, 2.4, 48)
boolean(hg, [front("c_hgx", hsec, 30, 300, CUT)], "INTERSECT")
boolean(hg, [cyl_axis("c_hgb", (30, 0, 0), (300, 0, 0), 13.0, CUT, None, 32)])
vents, flutes, holes = [], [], []
for s in (1, -1):
    for x0, x1 in ((131.0, 162.0), (168.0, 199.0), (205.0, 236.0)):
        v = slab("c_v%+d%d" % (s, int(x0)), outl(LineString([(x0 + 2.2, 14.6), (x1 - 2.2, 14.6)]).buffer(2.2, 16)), *((14.0, 30.0) if s > 0 else (-30.0, -14.0)), CUT, M_BORE)
        vents.append(v)
    flutes.append(slab("c_fl%+d" % s, outl(LineString([(58.0, -1.5), (282.0, -1.5)]).buffer(1.6, 12)), *((22.6, 30.0) if s > 0 else (-30.0, -22.6)), CUT))
    for x in (190.0, 227.0, 263.0):
        holes.append(cyl_axis("c_hh%+d%d" % (s, int(x)), (x, s*12.0, -27.0), (x, s*21.0, -15.0), 2.5, CUT, M_BORE, 16))
for v in vents + holes: boolean(hg, [v], transfer=True)
boolean(hg, flutes)
hgcap = lathe_axis("HG_cap", [(0, 0.01), (0, 15.2), (3.0, 15.2), (3.0, 0.01)], (288.0, 0, 0), (1, 0, 0), G, M_PARK, 32)
hgring = lathe_axis("HG_ring", [(0, 0.01), (0, 21.0), (3.4, 21.0), (3.4, 0.01)], (44.5, 0, 0.0), (1, 0, 0), G, M_PARK, 48)
hg = joinp("Handguard", [hg, hgcap, hgring])

# ---------------- stock ----------------
STK = poly("stock_s")
# drop the rear sling swivel from the traced outline: cut just under the stock's lower edge line
a_, b_ = Vector((-505.0, -124.6)), Vector((-300.0, -43.0))
d_ = (b_ - a_).normalized(); n_ = Vector((-d_.y, d_.x))
under = Polygon([tuple(a_ - d_*30 - n_*0.8), tuple(b_ + d_*30 - n_*0.8), tuple(b_ + d_*30 - n_*60), tuple(a_ - d_*30 - n_*60)])
STK = STK.difference(under.intersection(zbox(-506, -280, -200, 0)))
STK = STK.union(poly("grip_s").intersection(zbox(-300, -267.6, -60, -36.5)).buffer(0.3)).union(zbox(-292, -267.6, -42.0, -30.0).intersection(STK.buffer(6.0)))
stock = slab("Stock", outl(STK.intersection(zbox(-521.0, -267.6, -200, 40))), -22.0, 22.0, G, M_POLY, bev=8.5)
taper = plan("c_stp", [(-267.0, -14.8), (-300.0, -16.5), (-380.0, -19.5), (-470.0, -21.6), (-525.0, -22.0), (-525.0, 22.0), (-470.0, 21.6),
                       (-380.0, 19.5), (-300.0, 16.5), (-267.0, 14.8)], -160, 60, CUT)
boolean(stock, [taper], "INTERSECT")
BUT = STK.intersection(zbox(-540, -520.6, -200, 40))
butt = slab("ButtPlate", outl(BUT), -21.6, 21.6, G, M_STEEL, bev=2.6)
boolean(butt, [plan("c_btp", [(-540.0, -21.8), (-515.0, -21.8), (-515.0, 21.8), (-540.0, 21.8)], -160, 60, CUT)], "INTERSECT")
seams = [hb["box"]("c_bseam", -540.0, -527.0, -22.5, 22.5, -96.0, -95.2, CUT)]
bgrv = [hb["box"]("c_bg%d" % i, -536.0, -529.5, -22.5, 22.5, -88.0 + 6.0*i, -86.6 + 6.0*i, CUT) for i in range(13)]
boolean(butt, seams + bgrv)
swiv = torus_x("StockSwivel", 7.0, 1.5, G, M_STEEL, 24, 8)
swiv.data.transform(Matrix.Translation(Vector((-456.0, 0, -122.0))*MM) @ Matrix.Rotation(math.radians(90), 4, "Z") @ Matrix.Rotation(math.radians(-22), 4, "X"))
sbase = slab("SwivelBase", outl(Polygon([(-474.0, -116.0), (-440.0, -103.0), (-441.5, -107.5), (-473.0, -120.0)])), -6.0, 6.0, G, M_STEEL, bev=0.8)
stock_parts = joinp("StockParts", [butt, swiv, sbase])

# pistol grip: rounded, finely textured sides, hollow bottom
# the traced outline keeps the photo's pixel steps (a jagged lip at the top front, faceted straps): straighten them
# and round the corners again
GRP = poly("grip_s").simplify(0.9, preserve_topology=True).buffer(-2.0, join_style=1).buffer(2.0, join_style=1)
GRP = GRP.intersection(zbox(-267.6, -160, -200, -36.5))
grip = slab("Grip", outl(GRP), -14.0, 14.0, G, M_POLY, bev=4.6)
boolean(grip, [front("c_grx", superq(14.0, -200, -36.0, 3.2, 3.2, 40), -320, -150, CUT)], "INTERSECT")
gfield = outl(GRP.intersection(zbox(-300, 0, -200, -48)).buffer(-5.5, join_style=1))
for s in (1, -1):
    boolean(grip, [slab("c_gf%+d" % s, gfield, *((13.3, 20) if s > 0 else (-20, -13.3)), CUT, M_POLY_G)], transfer=True)
ga, gb_ = Vector((-262.0, -113.0)), Vector((-209.0, -142.0))
gd = (gb_ - ga).normalized(); gn = Vector((-gd.y, gd.x))
if gn.y < 0: gn = -gn
strip = Polygon([tuple(ga - gd*20 - gn*3), tuple(gb_ + gd*20 - gn*3), tuple(gb_ + gd*20 + gn*13), tuple(ga - gd*20 + gn*13)])
hollow = GRP.buffer(-3.2, join_style=1).intersection(strip)
boolean(grip, [slab("c_ghol", outl(hollow), -10.2, 10.2, CUT, M_BORE)], transfer=True)

# ---------------- trigger group ----------------
# guard drawn from the photo: a round loop open into the receiver (the traced one is broken up by the shiny finish)
def ell(cx, cz, a, b, n=48): return Polygon([(cx + a*math.cos(2*math.pi*i/n), cz + b*math.sin(2*math.pi*i/n)) for i in range(n)])
GRD = ell(-134.0, -61.0, 21.5, 18.6).union(zbox(-155.5, -112.5, -61.0, -40.5)).difference(
      ell(-134.0, -61.5, 17.6, 15.0).union(zbox(-151.6, -116.4, -61.5, -30.0)))
trig_poly = Polygon([(-153.5, -41.0), (-146.0, -41.0), (-145.6, -50.0), (-143.2, -58.0), (-140.6, -65.5), (-140.2, -71.0), (-143.0, -72.4),
                     (-146.4, -68.0), (-149.8, -60.0), (-152.6, -51.0)])
guard = slab("TriggerGuard", outl(GRD.difference(trig_poly.buffer(1.2)).intersection(zbox(-170, -92, -100, -40.5))), -4.6, 4.6, G, M_PARK, bev=0.8)
trig = slab("Trigger", outl(trig_poly), -3.2, 3.2, G, M_STEEL, bev=0.6)

# magazine release paddle behind the magazine
MAG0 = poly("mag_s")
paddle_P = MAG0.intersection(zbox(-93, -76.4, -70, -42.5))
mrel = slab("MagRelease", outl(paddle_P), -7.5, 7.5, G, M_STEEL, bev=0.8)
mrg = [hb["box"]("c_mrg%d" % i, -95.0, -91.0, -9.0, 9.0, -64.0 + 3.0*i, -63.0 + 3.0*i, CUT) for i in range(5)]
boolean(mrel, mrg)

# left-side controls: selector, bolt catch, charging handle
SEL_P = (-206.0, -22.0)
sel_P = LineString([SEL_P, (-232.0, -20.0)]).buffer(3.0, cap_style=1).union(Point(SEL_P).buffer(6.4, 32)).union(
    Polygon([(-236.0, -17.0), (-229.0, -16.5), (-229.0, -23.5), (-236.0, -23.0)]).buffer(1.0))
sel = slab("Sel_lever", outl(sel_P), W_UR - 0.2, W_UR + 2.4, G, M_STEEL, bev=0.5)
sgr = [hb["box"]("c_sg%d" % i, -235.5 + 1.6*i, -234.9 + 1.6*i, W_UR + 1.6, W_UR + 4, -25.0, -15.0, CUT) for i in range(4)]
boolean(sel, sgr)
sboss = lathe_axis("Sel_boss", [(0, 4.2), (1.2, 4.2), (1.6, 3.2), (1.7, 0.01)], (SEL_P[0], W_UR + 2.2, SEL_P[1]), (0, 1, 0), G, M_STEEL, 24)
selector = joinp("Selector", [sel, sboss])
mk = [text_cutter("c_mk_S", "S", 3.2, (-256.5, W_UR - 0.4 + 0.15, -32.0), (-1, 0, 0), (0, 0, 1), 0.3, CUT),
      text_cutter("c_mk_R", "R", 3.2, (-206.0 + 1.6, W_UR - 0.4 + 0.15, -36.5), (-1, 0, 0), (0, 0, 1), 0.3, CUT)]
boolean(low, mk)
BC_P = (-38.0, -26.0)
bcatch = slab("BoltCatch", outl(Polygon([(-44.0, -23.0), (-20.0, -24.0), (-17.0, -27.0), (-20.0, -30.5), (-40.0, -30.5), (-44.0, -28.5)])), W_UR - 0.2, W_UR + 1.6, G, M_STEEL, bev=0.4)
boolean(bcatch, [hb["box"]("c_bcg%d" % i, -23.0 + 1.5*i, -22.4 + 1.5*i, W_UR + 0.9, W_UR + 3, -31, -23, CUT) for i in range(3)])
CHK = (11.0, 26.0, 3.0)
ch_body = hb["box"]("CH_body", -6.0, 12.0, 8.2, 17.6, 0.0, 7.0, G, M_STEEL)
bevel_mod(ch_body, 0.5, 2, 35, apply=True)
ch_arm = slab("CH_arm", outl(Polygon([(4.0, 0.6), (12.0, 0.6), (12.0, 6.4), (4.0, 6.4)])), 16.0, 26.0, G, M_STEEL, bev=0.6)
ch_knob = lathe_axis("CH_knob", [(0, 0.01), (0, 4.6), (7.0, 5.0), (8.6, 4.4), (9.2, 0.01)], (9.0, 23.0, 3.5), (0, 1, 0), G, M_STEEL, 28)
chandle = joinp("ChargingHandle", [ch_body, ch_arm, ch_knob])

# ---------------- bolt carrier group (moves) ----------------
carrier = slab("BC_body", [(-215.0, -10.0), (-82.0, -10.0), (-82.0, 9.8), (-8.0, 9.8), (-8.0, 16.6), (-215.0, 16.6)], -10.0, 10.0, G, M_STEEL, bev=1.0)
crail = [hb["box"]("BC_rail%+d" % s, -200.0, -20.0, *((9.4, 10.4) if s > 0 else (-10.4, -9.4)), 12.0, 14.5, G, M_STEEL) for s in (1, -1)]
cgr = [hb["box"]("c_cg%d" % i, -70.0 + 12.0*i, -66.0 + 12.0*i, -11, 11, 15.6, 18, CUT) for i in range(4)]
boolean(carrier, cgr)
bcg = joinp("BoltCarrier", [carrier] + crail)
bolt = slab("Bolt_body", [(-80.0, -9.2), (-12.0, -9.2), (-12.0, 9.2), (-80.0, 9.2)], -9.2, 9.2, G, M_STEEL, bev=1.2)
head = lathe_axis("Bolt_head", [(0, 0.01), (0, 9.0), (11.2, 9.0), (12.0, 8.4), (12.0, 0.01)], (-12.0, 0, 0), (1, 0, 0), G, M_STEEL, 32)
extr = hb["box"]("Bolt_extr", -26.0, 0.4, -10.2, -8.6, -2.0, 2.0, G, M_STEEL)
bolt = joinp("Bolt", [bolt, head, extr])

# ---------------- magazine ----------------
MAG = MAG0.intersection(zbox(-76.4, 3, -200, -37.5)).union(zbox(-74.8, 2.0, -38.0, -24.0))
fa, fb = Vector((-60.0, -160.4)), Vector((-20.0, -153.4))
fdir = (fb - fa).normalized(); fn = Vector((fdir.y, -fdir.x))
def side_of_floor(off):
    a = fa - fn*off; b = fb - fn*off
    return Polygon([tuple(a - fdir*80), tuple(b + fdir*80), tuple(b + fdir*80 + fn*200), tuple(a - fdir*80 + fn*200)])
body_P = MAG.difference(side_of_floor(4.0))
mag_body = slab("Mag_body", outl(body_P), -12.8, 12.8, G, M_MAG, bev=1.6)
lip_P = zbox(-80, 6, -32.0, -20).union(zbox(-80, -64, -40, -20))
boolean(mag_body, [slab("c_ml%+d" % s, outl(lip_P), *((9.4, 20) if s > 0 else (-20, -9.4)), CUT) for s in (1, -1)])
boolean(mag_body, [hb["box"]("c_mtop", -71.0, -3.0, -9.4, 9.4, -30.0, -18.0, CUT)])
ribs = []
for s in (1, -1):
    for x in (-57.0, -26.0):
        r = slab("Mag_rib%+d%d" % (s, int(-x)), [(x - 2.2, -146.0), (x + 2.2, -146.0), (x + 2.2, -48.0), (x - 2.2, -48.0)],
                 *((12.0, 13.6) if s > 0 else (-13.6, -12.0)), G, M_MAG, bev=0.75)
        ribs.append(r)
floor = slab("Mag_floor", outl(MAG.intersection(side_of_floor(4.0).buffer(0.01)).buffer(0.8)), -14.2, 14.2, G, M_MAG, bev=1.1)
spine = slab("Mag_spine", [(0.6, -146.0), (3.0, -146.0), (3.0, -42.0), (0.6, -42.0)], -4.0, 4.0, G, M_MAG, bev=0.6)
magazine = joinp("Magazine", [mag_body, floor, spine] + ribs)
follower = slab("MagFollower", [(-70.0, -28.0), (-4.0, -25.0), (-4.0, -22.5), (-70.0, -25.5)], -8.6, 8.6, G, M_STEEL, bev=0.5)

# ---------------- ammo ----------------
brass = plain_mat("FAL_Brass", (0.80, 0.58, 0.28), 1.0, 0.28)
prof = [(0, 0.01), (0, 6.0), (1.3, 6.0), (1.4, 5.1), (2.7, 5.1), (3.6, 5.97), (39.0, 5.7), (43.5, 4.4), (51.2, 4.35)]
r762 = hb["lathe"]("Round_762x51", prof + [(51.2, 3.9), (60.0, 3.7), (66.0, 2.6), (71.0, 0.8), (71.1, 0.01)], G, brass, 32)
c762 = hb["lathe"]("Casing_762x51", prof + [(51.2, 3.95), (47.0, 3.95), (47.0, 0.01)], G, brass, 32)
for o in (r762, c762): o.hide_render = True

# ---------------- bones ----------------
def M3(x, y, z): return (round(x*MM, 6), round(y*MM, 6), round(z*MM, 6))
MAGPIV = (0.0, -36.0)
gbx = GRP.intersection(zbox(-400, 0, -86, -82)).bounds
GH = (round(0.5*(gbx[0] + gbx[2]), 1), -84.0)
bb = BUT.bounds
SHOULDER = (bb[0], round(0.5*(bb[1] + bb[3]), 1))
MUZ = 557.0
BONES = [
    ("Root", (0, 0, 0), None, (1, 0, 0)),
    ("TopCover", M3(-80.0, 0, 20.0), "Root", (1, 0, 0)),
    ("BoltCarrier", M3(0, 0, 2.0), "Root", (1, 0, 0)),
    ("Bolt", M3(-40.0, 0, 0), "BoltCarrier", (1, 0, 0)),
    ("ChargingHandle", M3(11.0, 20.0, 2.0), "Root", (1, 0, 0)),
    ("Trigger", M3(-149.0, 0, -42.0), "Root", (0, 1, 0)),
    ("Selector", M3(SEL_P[0], W_UR + 1.0, SEL_P[1]), "Root", (0, 1, 0)),
    ("BoltCatch", M3(BC_P[0], W_UR, BC_P[1]), "Root", (0, 1, 0)),
    ("MagRelease", M3(-88.0, 0, -44.0), "Root", (0, 1, 0)),
    ("Magazine", M3(MAGPIV[0], 0, MAGPIV[1]), "Root", (0, 1, 0)),
    ("MagFollower", M3(-40.0, 0, -25.0), "Magazine", (0, 0, 1)),
    ("RearSightAperture", M3(-249.3, 0, 28.0), "Root", (1, 0, 0)),
    ("GasRegulator", M3(319.0, 0, 24.0), "Root", (1, 0, 0)),
    ("CarryHandle", M3(*HP), "Root", (1, 0, 0)),
    ("Muzzle", M3(MUZ, 0, 0), "Root", (1, 0, 0)),
    ("Chamber", M3(25.0, 0, 0), "Root", (1, 0, 0)),
    ("EjectionPort", M3(-60.0, -W_UR, 13.0), "Root", (0, -1, 0)),
    ("SightRear", M3(SR[0], 0, SR[1]), "Root", (1, 0, 0)),
    ("SightFront", M3(post_x, 0, post_top), "Root", (1, 0, 0)),
    ("MagWell", M3(-40.0, 0, -38.0), "Root", (0, 0, -1)),
    ("ChargingHandleKnob", M3(*CHK), "ChargingHandle", (0, 1, 0)),
    ("GripHand", M3(GH[0], 0, GH[1]), "Root", (1, 0, 0)),
    ("SupportHand", M3(190.0, 0, -10.0), "Root", (1, 0, 0)),
    ("Shoulder", M3(SHOULDER[0], 0, SHOULDER[1]), "Root", (-1, 0, 0)),
]
PART_BONE = {"UpperReceiver": "Root", "LowerReceiver": "Root", "LowerParts": "Root", "RS_base": "Root", "Barrel": "Root", "FrontParts": "Root",
             "FlashHider": "Root", "Handguard": "Root", "Stock": "Root", "StockParts": "Root", "Grip": "Root", "TriggerGuard": "Root",
             "TopCover": "TopCover", "BoltCarrier": "BoltCarrier", "Bolt": "Bolt", "ChargingHandle": "ChargingHandle", "Trigger": "Trigger",
             "Selector": "Selector", "BoltCatch": "BoltCatch", "MagRelease": "MagRelease", "Magazine": "Magazine", "MagFollower": "MagFollower",
             "RearSightAperture": "RearSightAperture", "GasRegulator": "GasRegulator", "CarryHandle": "CarryHandle"}
for n in PART_BONE: finish(bpy.data.objects[n], 35)
mref = bpy.data.objects.get("MagRef") or bpy.data.objects.new("MagRef", None)
if mref.name not in G.objects: G.objects.link(mref)
mref.matrix_world = Matrix.Translation(Vector(M3(MAGPIV[0], 0, MAGPIV[1])))
bpy.data.collections["_cutters"].hide_render = True
bpy.context.view_layer.layer_collection.children["_cutters"].hide_viewport = True
RESULT = {n: len(bpy.data.objects[n].data.polygons) for n in PART_BONE}
RESULT["_sockets"] = {"SightRear": SR, "SightFront": (post_x, post_top), "GripHand": GH, "Shoulder": SHOULDER, "Muzzle": MUZ}
bpy.app.driver_namespace["rig_Rifle_FAL"] = {"bones": BONES, "part_bone": PART_BONE}
