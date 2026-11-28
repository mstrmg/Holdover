# M16A2 built 2026-11-28 from a real right-side photo at true size (1006 mm long, 508 mm barrel) with the fixed carry
# handle and its A2 rear sight. Black anodized receivers, black polymer stock, grip and ribbed round handguard,
# phosphated barrel and front sight tower, A2 flash hider, gray 30-round magazine. No maker markings.
# Run after holdover_lib.py and holdover_lib2.py; FRAME_JSON = outlines traced from the photo (tools/blender/trace_m16.py).
# Gun space directly: X forward from the bolt face, Y left, Z up from the bore axis, millimetres.
# Photo m16_00 (top rifle): 0.5365 mm/px, bolt face at x=881.4 px, bore at y=180.5 px.
import bpy, json, math, bmesh
from mathutils import Vector, Matrix
globals().update(bpy.app.driver_namespace["hb"]); globals().update(bpy.app.driver_namespace["hb2"]); hb = bpy.app.driver_namespace["hb"]
from shapely.geometry import Polygon, Point, LineString, box as sbox
from shapely.ops import unary_union
FR = json.load(open(FRAME_JSON))
def big(P):
    if P.geom_type == "Polygon": return P
    return max([q for q in getattr(P, "geoms", []) if q.geom_type == "Polygon"], key=lambda q: q.area)
def poly(key):
    return big(unary_union([Polygon(g["outer"], g.get("holes", [])) for g in FR[key]]))
def outl(P):
    P = big(P)
    return {"outer": list(P.exterior.coords)[:-1], "holes": [list(h.coords)[:-1] for h in P.interiors]}
def zbox(x0, x1, z0, z1): return sbox(x0, z0, x1, z1)
def rbox(x0, x1, z0, z1, r): return zbox(x0, x1, z0, z1).buffer(-r, join_style=1).buffer(r, join_style=1)
G = coll("M16A2")
CUT = coll("_cutters")

M_ANOD = worn("M16_Anod", (0.035, 0.037, 0.04), 0.3, 0.55, (0.5, 0.5, 0.52), 1.0, 0.3, edge=1.0, scratch=0.8)
M_PHOS = worn("M16_Phos", (0.04, 0.042, 0.04), 0.35, 0.62, (0.45, 0.45, 0.46), 1.0, 0.3, edge=0.8, scratch=0.6)
M_STEEL = worn("M16_Steel", (0.05, 0.052, 0.054), 0.6, 0.48, (0.55, 0.55, 0.57), 1.0, 0.25, edge=0.9, scratch=0.6)
M_POLY = worn("M16_Poly", (0.02, 0.02, 0.022), 0.0, 0.5, (0.1, 0.1, 0.105), 0.0, 0.36, edge=0.6, scratch=0.4)
M_GRIPC = checker_mat("M16_GripChecker", (0.02, 0.02, 0.022), 0.6, 1.1, 0.7)
M_MAG = worn("M16_Mag", (0.13, 0.135, 0.14), 0.45, 0.5, (0.6, 0.61, 0.63), 1.0, 0.28, edge=1.0, scratch=0.9)
M_FLW = plain_mat("M16_Follower", (0.05, 0.05, 0.052), 0.0, 0.55)
M_BORE = plain_mat("M16_Bore", (0.012, 0.012, 0.012), 0.9, 0.5)

W_UP = 15.5          # upper receiver half width
W_LO = 14.6          # lower receiver half width
Z_J = -8.0           # upper / lower joint

# ---------------- upper receiver ----------------
UP = Polygon([(-181.0, Z_J), (12.0, Z_J), (12.0, 18.5), (-172.0, 18.5), (-181.0, 10.0)])
upper = slab("UpperReceiver", outl(UP), -W_UP, W_UP, G, M_ANOD, bev=0.8)
boolean(upper, [front("c_upx", [(-W_UP - 1, Z_J - 2), (W_UP + 1, Z_J - 2), (W_UP + 1, 8.0), (11.0, 15.5), (9.5, 19.5),
                                (-9.5, 19.5), (-11.0, 15.5), (-W_UP - 1, 8.0)], -200, 30, CUT)], "INTERSECT")
chan = cyl_axis("c_chan", (-200, 0, 0), (-2.0, 0, 0), 12.9, CUT, None, 40)                        # bolt carrier bore
chs = hb["box"]("c_chs", -200.0, -60.0, -4.6, 4.6, 8.0, 30.0, CUT)                              # charging handle channel
eport = slab("c_eport", outl(rbox(-84.0, 4.0, -1.0, 13.0, 1.5)), -W_UP - 3, -6.0, CUT)
# (no number on the upper: on an A2 the serial is on the lower, left mag-well wall)
boolean(upper, [chan, chs, eport])
bevel_mod(upper, 0.3, 2, 35)
# brass deflector behind the port, forward assist housing and knob (right side)
defl = slab("Deflector", outl(Polygon([(-104.0, 4.0), (-84.0, 4.0), (-84.0, 15.0), (-92.0, 17.5), (-104.0, 10.0)])), -W_UP - 4.5, -W_UP + 2.0, G, M_ANOD, bev=1.4)
fa_h = lathe_axis("FA_house", [(0, 0.01), (0, 7.4), (24.0, 7.4), (25.0, 0.01)], (-152.0, -11.0, 5.0), (-0.92, -0.33, 0.2), G, M_ANOD, 32)
fa_k = lathe_axis("FA_knob", [(0, 0.01), (0, 6.2), (2.0, 8.4)] + [p for k in range(4) for p in ((2.6 + 2.2*k, 8.4), (3.2 + 2.2*k, 7.7), (4.2 + 2.2*k, 7.7), (4.8 + 2.2*k, 8.4))] + [(11.0, 8.4), (12.0, 7.2), (12.4, 0.01)], (-174.0, -19.0, 9.6), (-0.92, -0.33, 0.2), G, M_STEEL, 32)
dch = cyl_axis("DC_hinge", (-86.0, -W_UP - 1.2, -3.0), (6.0, -W_UP - 1.2, -3.0), 1.4, G, M_STEEL, 12)
upper_parts = joinp("UpperParts", [defl, fa_h, fa_k, dch])

# ---------------- carry handle and A2 rear sight ----------------
HND = poly("all").intersection(zbox(-176, 20, 18.0, 80)).intersection(Polygon(poly("handle").exterior).union(zbox(-20, 20, 18, 80))).difference(zbox(-152, -116, 46.5, 80))
HND = HND.union(rbox(-176.0, -110.0, 18.0, 48.0, 4.0).intersection(poly("handle").buffer(0.5)))
# the traced outline keeps the photo's pixel stair-steps along the top and the rear slope (they rendered as ribs):
# straighten them, then round the corners again
# (only above the thin base rail, 1.7 mm thick, which an opening would erase)
TOP = HND.simplify(0.9, preserve_topology=True).buffer(-1.0, join_style=1).buffer(1.0, join_style=1).intersection(zbox(-200, 40, 23.0, 90))
HND = unary_union([TOP, HND.buffer(-0.4, join_style=1).buffer(0.4, join_style=1).intersection(zbox(-200, 40, 0, 23.0))]).buffer(0.01).buffer(-0.01)
handle = slab("CarryHandle", outl(HND), -9.6, 9.6, G, M_ANOD, bev=1.6)
boolean(handle, [front("c_hdx", [(-9.7, 17), (9.7, 17), (9.7, 50), (7.0, 66), (-7.0, 66), (-9.7, 50)], -200, 30, CUT)], "INTERSECT")
boolean(handle, [hb["box"]("c_hrs", -151.0, -117.0, -7.0, 7.0, 44.0, 80.0, CUT)])                # sight well
holes = []
for s in (1, -1):
    holes.append(cyl_axis("c_hh%+d" % s, (-60.0, s*7.0, 19.0), (-60.0, s*7.0, 30.0), 2.6, CUT, None, 16))
boolean(handle, holes)
# rear sight: elevation drum, windage knob (right), flip aperture with two holes, protective ears
drum = lathe_axis("RS_drum", [(0, 0.01), (0, 9.6), (13.0, 9.6), (13.0, 0.01)], (-120.0, -6.5, 41.0), (0, 1, 0), G, M_ANOD, 40)
dk = [hb["box"]("c_dk%d" % i, -121.0, -119.0, -7.0, 7.0, 49.0, 53.0, CUT) for i in range(1)]
for i in range(24):
    b_ = hb["box"]("c_dkn%d" % i, -120.6, -119.4, -7.0, 7.0, 49.6, 52.0, CUT)
    b_.data.transform(Matrix.Translation(Vector((-120.0, 0, 41.0))*MM) @ Matrix.Rotation(math.radians(15*i), 4, "Y") @ Matrix.Translation(-Vector((-120.0, 0, 41.0))*MM))
    dk.append(b_)
boolean(drum, dk)
ears = [slab("RS_ear%+d" % s, outl(Point(-136.0, 52.0).buffer(11.0, 32).intersection(zbox(-160, -110, 44.0, 70)).union(zbox(-147, -125, 44.0, 52))),
             *((6.6, 9.4) if s > 0 else (-9.4, -6.6)), G, M_ANOD, bev=0.6) for s in (1, -1)]
wk = lathe_axis("RS_windage", [(0, 0.01), (0, 5.6), (4.6, 5.6), (5.2, 4.8), (5.4, 0.01)], (-134.0, -9.3, 53.0), (0, -1, 0), G, M_STEEL, 32)
wkn = [hb["box"]("c_wk%d" % i, -134.4, -133.6, -16.0, -11.0, 57.8, 60.0, CUT) for i in range(1)]
for i in range(20):
    b_ = hb["box"]("c_wkn%d" % i, -134.4, -133.6, -16.0, -10.0, 58.0, 60.0, CUT)
    b_.data.transform(Matrix.Translation(Vector((-134.0, 0, 53.0))*MM) @ Matrix.Rotation(math.radians(18*i), 4, "Y") @ Matrix.Translation(-Vector((-134.0, 0, 53.0))*MM))
    wkn.append(b_)
boolean(wk, wkn)
rsight = joinp("RS_base", [drum] + ears + [wk])
AP_Z = 56.0
ap = slab("RearSight", outl(rbox(-140.0, -134.0, 45.0, 62.5, 1.0)), -6.2, 6.2, G, M_STEEL, bev=0.3)
boolean(ap, [cyl_axis("c_ap1", (-145, 0, AP_Z), (-129, 0, AP_Z), 0.95, CUT, None, 16)])
SR = (-137.0, AP_Z)

# ---------------- lower receiver ----------------
LOW = Polygon([(-181.5, Z_J), (12.0, Z_J), (12.0, -36.0), (8.0, -42.0), (8.0, -66.0), (-62.0, -76.0), (-63.0, -58.0), (-122.0, -55.0),
               (-124.0, -60.0), (-134.0, -60.0), (-134.0, -52.0), (-160.0, -51.0), (-176.0, -51.0), (-181.5, -47.0)])
lower = slab("LowerReceiver", outl(LOW), -W_LO, W_LO, G, M_ANOD, bev=1.0)
mwell = slab("c_mwell", outl(Polygon([(-62.6, -90), (2.2, -90), (2.2, -14), (-62.6, -14)])), -11.8, 11.8, CUT)
twell = hb["box"]("c_twell", -110.0, -92.0, -4.2, 4.2, -62.0, -40.0, CUT)
MR_C = (-67.0, -37.0)
mrfence = slab("c_mrf", outl(Point(MR_C).buffer(7.6, 48)), -W_LO - 2, -W_LO + 1.0, CUT)          # round recess the release button sits in
pockets = []
# selector marks round the lever (A2 left side): SAFE ahead of the lever tip, SEMI below the pivot, BURST behind it
marks = [text_cutter("c_mk_safe", "SAFE", 2.2, (-92.0, W_LO + 0.05, -38.3), (-1, 0, 0), (0, 0, 1), 0.3, CUT),
         text_cutter("c_mk_semi", "SEMI", 2.2, (-127.5, W_LO + 0.05, -49.0), (-1, 0, 0), (0, 0, 1), 0.3, CUT),
         text_cutter("c_mk_burst", "BURST", 2.2, (-140.0, W_LO + 0.05, -38.3), (-1, 0, 0), (0, 0, 1), 0.3, CUT)]
boolean(lower, [mwell, twell, mrfence] + pockets + marks)
bevel_mod(lower, 0.3, 2, 35)
boss = lathe_axis("BufferBoss", [(0, 0.01), (0, 15.0), (8.0, 15.0), (8.5, 0.01)], (-189.0, 0, 0.0), (1, 0, 0), G, M_ANOD, 40)
pins = []
for s in (1, -1):
    for (x, z, r) in ((-152.4, -28.0, 3.4), (8.0, -26.0, 3.4), (-131.0, -23.0, 2.0), (-102.0, -43.0, 2.0), (-81.0, -34.5, 2.0)):
        # the head's rim must not sit exactly on the receiver face (the old 0.5 ring did, and its silhouette came out jagged)
        pins.append(lathe_axis("Pin%+d_%d" % (s, int(-x)), [(0, r), (0.62, r*0.96), (0.85, r*0.8), (1.02, r*0.5), (1.12, 0.01)], (x, s*(W_LO - 0.5 + (1.2 if (-77 < x < 14 and z < (-32 if s > 0 else -20)) else 0)), z), (0, s, 0), G, M_STEEL, 32))
sel_r = lathe_axis("Sel_end", [(0, 4.0), (0.8, 4.0), (1.2, 3.4), (1.3, 0.01)], (-131.0, -W_LO + 0.2, -37.2), (0, -1, 0), G, M_STEEL, 24)
# raised fence round the release button (right side): keeps the button from being bumped
# the mag-well walls stand proud of the receiver body (photo: step at X -77, shelf at Z -20 on the right)
FEN = rbox(-77.0, 14.0, -90.0, -20.0, 3.0).difference(Point(MR_C).buffer(7.6, 48)).intersection(LOW.buffer(-0.6))
fence = slab("MR_fence", outl(FEN), -W_LO - 1.2, -W_LO + 0.6, G, M_ANOD, bev=0.6, smooth=2)
FENL = rbox(-77.0, 14.0, -90.0, -32.0, 3.0).intersection(LOW.buffer(-0.6))
fence_l = slab("MW_wall_l", outl(FENL), W_LO - 0.6, W_LO + 1.2, G, M_ANOD, bev=0.6, smooth=2)
# serial on the left mag-well wall (cut into the raised wall itself, clear of every pin)
boolean(fence_l, [text_cutter("c_lserial", "No 4072618", 2.4, (-28.0, W_LO + 1.25, -47.0), (-1, 0, 0), (0, 0, 1), 0.3, CUT)])
lower_parts = joinp("LowerParts", [boss, sel_r, fence, fence_l] + pins)

# trigger guard: a loop under the trigger, open into the receiver
TG = rbox(-134.0, -63.0, -86.0, -56.0, 5.0).difference(rbox(-122.0, -70.5, -80.5, -40.0, 4.0))
guard = slab("TriggerGuard", outl(TG), -6.0, 6.0, G, M_ANOD, bev=1.0)
trig_poly = Polygon([(-104.0, -50.0), (-97.0, -50.0), (-97.5, -60.0), (-99.0, -68.0), (-101.5, -75.0), (-104.0, -77.5), (-106.0, -76.0),
                     (-104.5, -68.0), (-103.6, -60.0)])
trig = slab("Trigger", outl(trig_poly), -3.0, 3.0, G, M_STEEL, bev=0.5)
# (the A2 trigger face is smooth: no grooves)

# magazine release button (right) and bolt catch, selector (left)
mrel = lathe_axis("MagRelease", [(0, 0.01), (0, 5.2), (2.6, 5.2), (3.0, 4.6), (3.1, 0.01)], (-67.0, -W_LO + 1.0, -37.0), (0, -1, 0), G, M_STEEL, 36)
boolean(mrel, [hb["box"]("c_mrg%d" % i, -72.0, -62.0, -W_LO - 3, -W_LO - 1.75, -39.4 + 1.6*i, -38.8 + 1.6*i, CUT) for i in range(4)])   # grip lines on the button face
bcatch = slab("BoltCatch", outl(Polygon([(-72.0, -14.0), (-52.0, -16.0), (-48.0, -24.0), (-54.0, -30.0), (-62.0, -28.0), (-72.0, -20.0)])), W_LO - 0.2, W_LO + 2.0, G, M_STEEL, bev=0.5)
boolean(bcatch, [hb["box"]("c_bcg%d" % i, -56.0 + 1.6*i, -55.2 + 1.6*i, W_LO + 1.2, W_LO + 3, -30, -14, CUT) for i in range(4)])
SEL_P = (-131.0, -37.2)
sel_P = LineString([SEL_P, (-110.0, -37.2)]).buffer(3.2, cap_style=1).union(Point(SEL_P).buffer(6.0, 32)).union(rbox(-114.0, -106.0, -42.0, -31.0, 1.5))
sel = slab("Selector", outl(sel_P), W_LO - 0.2, W_LO + 2.6, G, M_STEEL, bev=0.5)
selector = sel

# ---------------- stock and grip ----------------
# stock outline read off the photo (the traced one is broken up by highlights and the sling swivel)
STK = Polygon([(-452.3, 3.6), (-181.0, 8.6), (-181.0, -46.0), (-200.0, -46.6), (-220.0, -51.2), (-440.0, -119.4), (-448.0, -117.6), (-452.3, -112.0)])
STK = STK.buffer(-3.0, join_style=1).buffer(3.0, join_style=1)
stock = slab("Stock", outl(STK.intersection(zbox(-446.5, -181.0, -200, 40))), -21.5, 21.5, G, M_POLY, bev=7.0)
taper = plan("c_stp", [(-180.0, -15.4), (-260.0, -17.2), (-380.0, -20.5), (-450.0, -21.6), (-450.0, 21.6), (-380.0, 20.5), (-260.0, 17.2), (-180.0, 15.4)], -160, 60, CUT)
boolean(stock, [taper], "INTERSECT")
BUT = STK.intersection(zbox(-460, -446.0, -200, 40))
butt = slab("ButtPlate", outl(BUT), -21.4, 21.4, G, M_POLY, bev=2.4)
boolean(butt, [plan("c_btp", [(-460.0, -21.6), (-440.0, -21.6), (-440.0, 21.6), (-460.0, 21.6)], -160, 60, CUT)], "INTERSECT")
bgr = [hb["box"]("c_bg%d" % i, -460.0, -451.6, -22.5, 22.5, -104.0 + 4.6*i, -102.6 + 4.6*i, CUT) for i in range(22)]
door = slab("c_door", outl(rbox(-447.6, -440.0, -95.0, -40.0, 3.0)), 20.6, 23.0, CUT)
boolean(butt, bgr + [door])
swiv = torus_x("StockSwivel", 7.5, 1.6, G, M_STEEL, 24, 8)
swiv.data.transform(Matrix.Translation(Vector((-431.0, 0, -127.5))*MM) @ Matrix.Rotation(math.radians(90), 4, "Z") @ Matrix.Rotation(math.radians(-35), 4, "X"))
sbase = slab("SwivelBase", outl(Polygon([(-444.0, -118.5), (-420.0, -110.0), (-421.0, -114.0), (-443.0, -122.5)])), -5.0, 5.0, G, M_STEEL, bev=0.8)
stock_parts = joinp("StockParts", [butt, swiv, sbase])

GRP = poly("all").intersection(zbox(-260, -127, -200, -50.5)).difference(rbox(-135.5, -60, -90, -40, 1.0)).union(rbox(-178.0, -158.0, -54.0, -49.0, 0.5))
grip = slab("Grip", outl(GRP.buffer(-0.5, join_style=1).buffer(0.5, join_style=1)), -13.0, 13.0, G, M_POLY, bev=4.2)
boolean(grip, [front("c_grx", superq(13.0, -200, -48.0, 3.0, 3.0, 40), -300, -100, CUT)], "INTERSECT")
gfield = outl(GRP.intersection(zbox(-300, 0, -200, -62)).buffer(-5.0, join_style=1))
for s in (1, -1):
    boolean(grip, [slab("c_gf%+d" % s, gfield, *((12.3, 20) if s > 0 else (-20, -12.3)), CUT, M_GRIPC)], transfer=True)
gb = GRP.bounds
ghole = slab("c_ghol", outl(GRP.buffer(-3.5, join_style=1).intersection(zbox(-400, 0, gb[1] - 1, gb[1] + 9.0))), -9.5, 9.5, CUT, M_BORE)
boolean(grip, [ghole], transfer=True)

# ---------------- barrel, delta ring, handguard, front sight, flash hider ----------------
barrel = lathe_axis("Barrel", [(0, 0.01), (0, 12.4), (40, 12.4), (41, 10.0), (330, 9.6), (392, 9.3), (500, 9.3), (502, 7.8), (510, 7.8), (510.5, 0.01)],
                    (0.0, 0, 0), (1, 0, 0), G, M_PHOS, 40)
boolean(barrel, [cyl_axis("c_bore", (420, 0, 0), (520, 0, 0), 2.85, CUT, None, 24)])
barrel.data.materials.append(M_BORE)
for p in barrel.data.polygons:
    c = p.center*1000
    if c.x > 420 and math.hypot(c.y, c.z) < 3.1 and abs(p.normal.x) < 0.5: p.material_index = 1
HG_Z = -4.0
dring = lathe_axis("DeltaRing", [(0, 0.01), (0, 17.6), (14.0, 17.6), (14.5, 22.0), (19.5, 31.0), (24.0, 31.0), (24.5, 29.0), (25.0, 0.01)], (12.0, 0, HG_Z*0.0), (1, 0, 0), G, M_PHOS, 48)
teeth = [hb["box"]("c_dt%d" % i, 12.0, 26.5, -1.2, 1.2, 15.5, 19.0, CUT) for i in range(1)]
for i in range(1, 20):
    t = hb["box"]("c_dt%d" % i, 12.0, 26.5, -1.2, 1.2, 15.5, 19.0, CUT)
    t.data.transform(Matrix.Rotation(math.radians(18*i), 4, "X")); teeth.append(t)
boolean(dring, teeth)
hg = lathe_axis("Handguard", [(0, 0.01), (0, 29.8), (2.0, 30.6), (270.0, 30.6), (272.0, 29.6), (272.5, 0.01)], (38.5, 0, HG_Z), (1, 0, 0), G, M_POLY, 64)
boolean(hg, [cyl_axis("c_hgb", (30, 0, 0), (320, 0, 0), 14.0, CUT, None, 32)])
ribs = []
for i in range(26):
    x0 = 46.0 + i*10.0
    ring = front("c_hr%d" % i, {"outer": [(math.cos(2*math.pi*k/48)*34.0, HG_Z + math.sin(2*math.pi*k/48)*34.0) for k in range(48)],
                                "holes": [[(math.cos(2*math.pi*k/48)*29.6, HG_Z + math.sin(2*math.pi*k/48)*29.6) for k in range(48)]]}, x0, x0 + 3.4, CUT)
    boolean(ring, [hb["box"]("c_hrb%d" % i, x0 - 2, x0 + 6, -40, 40, HG_Z - 6.5, HG_Z + 6.5, CUT)])
    ribs.append(ring)
boolean(hg, ribs)
seam = [hb["box"]("c_hgs%+d" % s, 38.0, 312.0, *((-0.6, 0.6)), HG_Z + s*29.0 - 3, HG_Z + s*29.0 + 3, CUT) for s in (1, -1)]
boolean(hg, seam)
hcap = lathe_axis("HG_cap", [(0, 0.01), (0, 30.4), (3.0, 30.4), (9.0, 24.0), (12.0, 14.0), (12.0, 0.01)], (311.0, 0, HG_Z), (1, 0, 0), G, M_PHOS, 48)
FSP = poly("fsb")
fbase = slab("FS_base", outl(FSP.intersection(zbox(338, 397, -26, 18.5)).union(zbox(338, 386, -13.0, 18.5))), -11.5, 11.5, G, M_PHOS, bev=1.2)
boolean(fbase, [front("c_fbx", [tuple(v) for v in unary_union([Point(0, 0).buffer(12.6, 40), sbox(-8.5, 0, 8.5, 19), sbox(-4.5, -26, 4.5, 0)]).exterior.coords][:-1], 330, 400, CUT)], "INTERSECT")
TOW = FSP.intersection(zbox(343, 384, 18.0, 70))
tower = slab("FS_tower", outl(TOW.intersection(zbox(343, 384, 18.0, 52.0))), -6.0, 6.0, G, M_PHOS, bev=0.9)
EAR = TOW.intersection(zbox(343, 384, 51.5, 70))
fears = [slab("FS_ear%+d" % s, outl(EAR), *((2.0, 5.6) if s > 0 else (-5.6, -2.0)), G, M_PHOS, bev=0.5) for s in (1, -1)]
post_x = 370.5; post_top = AP_Z
post = slab("FS_post", [(post_x - 1.6, 48.0), (post_x + 1.6, 48.0), (post_x + 1.2, post_top), (post_x - 1.2, post_top)], -1.8, 1.8, G, M_STEEL, bev=0.25)
det = lathe_axis("FS_detent", [(0, 0.01), (0, 2.0), (1.0, 2.0), (1.2, 0.01)], (366.0, 0, 51.6), (0, 0, 1), G, M_STEEL, 16)
fpins = [cyl_axis("FS_pin%d" % i, (x, -12.2, -2.0 + 4.0*i), (x, 12.2, -2.0 + 4.0*i), 1.6, G, M_STEEL, 12) for i, x in enumerate((348.0, 384.0))]
lug = slab("BayonetLug", outl(rbox(378.0, 397.0, -25.0, -12.0, 1.5)), -4.2, 4.2, G, M_PHOS, bev=0.6)
fsw = torus_x("FrontSwivel", 8.0, 1.6, G, M_STEEL, 24, 8)
fsw.data.transform(Matrix.Translation(Vector((343.0, 0, -32.0))*MM) @ Matrix.Rotation(math.radians(90), 4, "Z") @ Matrix.Rotation(math.radians(-25), 4, "X"))
fswb = slab("FrontSwivelLug", outl(rbox(339.0, 349.0, -26.0, -12.0, 1.5)), -3.2, 3.2, G, M_PHOS, bev=0.5)
front_parts = joinp("FrontParts", [dring, hcap, fbase, tower] + fears + [post, det] + fpins + [lug, fsw, fswb])
# A2 flash hider: five slots round the top and sides, solid bottom, crush washer behind
fh = lathe_axis("FlashHider", [(0, 0.01), (0, 10.6), (1.6, 10.6), (2.0, 11.0), (9.5, 11.0), (10.0, 10.0), (12.0, 10.0), (12.5, 11.0), (46.5, 11.0), (48.0, 10.2), (48.0, 0.01)],
                (506.0, 0, 0), (1, 0, 0), G, M_PHOS, 48)
boolean(fh, [cyl_axis("c_fhb", (500, 0, 0), (560, 0, 0), 4.6, CUT, None, 32)])
slots = []
for a in (-90, -45, 0, 45, 90):
    sl = hb["box"]("c_fhs%d" % a, 523.0, 549.0, -1.25, 1.25, 4.0, 14.0, CUT)
    bevel_mod(sl, 1.2, 3, 35, apply=True)
    sl.data.transform(Matrix.Rotation(math.radians(a), 4, "X"))
    slots.append(sl)
boolean(fh, slots)
flats = [hb["box"]("c_fhf%+d" % s, 517.0, 523.0, *((10.0, 13) if s > 0 else (-13, -10.0)), -13, 13, CUT) for s in (1, -1)]
boolean(fh, flats)

# ---------------- moving parts: bolt carrier, bolt, charging handle, dust cover ----------------
carrier = lathe_axis("BC_body", [(0, 0.01), (0, 12.4), (160.0, 12.4), (160.5, 0.01)], (-165.0, 0, 0), (1, 0, 0), G, M_STEEL, 40)
boolean(carrier, [cyl_axis("c_bcf", (-60, 0, 0), (2, 0, 0), 9.2, CUT, None, 32),
                  hb["box"]("c_bccut", -78.0, -40.0, -14, -8.0, -6.0, 9.0, CUT)])
key = hb["box"]("BC_key", -138.0, -98.0, -4.0, 4.0, 11.0, 17.0, G, M_STEEL)
bevel_mod(key, 0.6, 2, 35, apply=True)
kscr = [cyl_axis("BC_ks%d" % i, (x, 0, 16.5), (x, 0, 18.5), 2.6, G, M_STEEL, 16) for i, x in enumerate((-128.0, -108.0))]
bcg = joinp("BoltCarrier", [carrier, key] + kscr)
bolt = lathe_axis("Bolt_body", [(0, 0.01), (0, 4.4), (8.0, 4.4), (8.0, 8.6), (52.0, 8.6), (52.0, 0.01)], (-52.0, 0, 0), (1, 0, 0), G, M_STEEL, 32)
lugs = []
for i in range(7):
    l_ = hb["box"]("Bolt_lug%d" % i, -6.0, 0.0, -2.0, 2.0, 7.0, 11.0, G, M_STEEL)
    l_.data.transform(Matrix.Rotation(math.radians(360/7*i + 25), 4, "X")); lugs.append(l_)
bolt = joinp("Bolt", [bolt] + lugs)
CH_X = -176.0
ch_bar = hb["box"]("CH_bar", CH_X + 4.0, -60.0, -4.2, 4.2, 9.5, 17.0, G, M_ANOD)
ch_t = plan("CH_T", [(CH_X - 9.5, -13.0), (CH_X - 8.0, -17.5), (CH_X, -17.5), (CH_X + 2.5, -13.0), (CH_X + 2.5, 13.0), (CH_X, 17.5), (CH_X - 8.0, 17.5),
                     (CH_X - 9.5, 13.0)], 10.5, 17.0, G, M_ANOD, bev=0.8)
latch = plan("CH_latch", [(CH_X - 10.0, 12.5), (CH_X + 6.0, 12.5), (CH_X + 6.0, 21.5), (CH_X - 10.0, 21.5)], 11.0, 16.0, G, M_ANOD, bev=0.6)
chandle = joinp("ChargingHandle", [ch_bar, ch_t, latch])
dcov = slab("DustCover", outl(rbox(-83.0, 3.0, -2.6, 13.6, 1.2)), -W_UP - 1.4, -W_UP - 0.2, G, M_ANOD, bev=0.4)
dbump = slab("DC_bump", outl(rbox(-34.0, -14.0, 3.2, 8.0, 1.0)), -W_UP - 2.4, -W_UP - 1.0, G, M_ANOD, bev=0.5)
dcov = joinp("DustCover", [dcov, dbump])

# ---------------- magazine ----------------
MAG = Polygon([(-62.4, -14.0), (1.0, -14.0), (1.0, -69.0), (4.0, -95.0), (11.3, -126.0), (21.4, -173.0), (21.6, -177.0), (-39.0, -188.5), (-40.6, -183.0),
               (-46.0, -150.0), (-52.6, -126.0), (-58.0, -100.0), (-61.0, -82.0), (-62.4, -74.0)])
fa, fb = Vector((-39.0, -188.5)), Vector((21.6, -177.0))
fdir = (fb - fa).normalized(); fn = Vector((fdir.y, -fdir.x))
def side_of_floor(off):
    a = fa - fn*off; b = fb - fn*off
    return Polygon([tuple(a - fdir*80), tuple(b + fdir*80), tuple(b + fdir*80 + fn*200), tuple(a - fdir*80 + fn*200)])
body = slab("Mag_body", outl(MAG.difference(side_of_floor(5.0))), -11.3, 11.3, G, M_MAG, bev=1.4)
lip_P = zbox(-80, 6, -22.0, -10).union(zbox(-80, -48, -26, -10))
boolean(body, [slab("c_ml%+d" % s, outl(lip_P), *((8.6, 20) if s > 0 else (-20, -8.6)), CUT) for s in (1, -1)])
boolean(body, [hb["box"]("c_mtop", -56.0, -3.0, -8.6, 8.6, -20.0, -8.0, CUT)])
fe = LineString([(1.0, -30.0), (1.0, -69.0), (4.0, -95.0), (11.3, -126.0), (21.4, -173.0)])
mribs = []
for d in (17.0, 31.0):
    ln = fe.parallel_offset(d, "right", join_style=1)
    band = ln.buffer(1.3, cap_style=1).intersection(MAG.buffer(-6.0)).intersection(zbox(-100, 100, -170, -26))
    for s in (1, -1):
        mribs.append(slab("Mag_rib%+d%d" % (s, int(d)), outl(band), *((10.6, 11.9) if s > 0 else (-11.9, -10.6)), G, M_MAG, bev=0.55))
floor = slab("Mag_floor", outl(MAG.intersection(side_of_floor(5.0).buffer(0.01)).buffer(1.0)), -12.6, 12.6, G, M_POLY, bev=1.2)
magazine = joinp("Magazine", [body, floor] + mribs)
follower = slab("MagFollower", [(-56.0, -20.6), (-4.0, -17.0), (-4.0, -14.5), (-56.0, -18.0)], -8.2, 8.2, G, M_FLW, bev=0.5)

# ---------------- ammo ----------------
brass = plain_mat("M16_Brass", (0.80, 0.58, 0.28), 1.0, 0.28)
prof = [(0, 0.01), (0, 4.78), (1.1, 4.78), (1.2, 4.0), (2.4, 4.0), (3.0, 4.75), (36.5, 4.5), (39.5, 3.2), (44.7, 3.2)]
r556 = hb["lathe"]("Round_556x45", prof + [(44.7, 2.85), (50.0, 2.75), (54.0, 1.9), (57.4, 0.5), (57.5, 0.01)], G, brass, 32)
c556 = hb["lathe"]("Casing_556x45", prof + [(44.7, 2.9), (41.0, 2.9), (41.0, 0.01)], G, brass, 32)
for o in (r556, c556): o.hide_render = True

# ---------------- bones ----------------
def M3(x, y, z): return (round(x*MM, 6), round(y*MM, 6), round(z*MM, 6))
MAGREF = (-29.0, -14.0)
gbx = GRP.intersection(zbox(-400, 0, -86, -82)).bounds
GH = (round(0.5*(gbx[0] + gbx[2]), 1), -84.0)
bb = BUT.bounds
SHOULDER = (bb[0], round(0.5*(bb[1] + bb[3]), 1))
MUZ = 554.0
BONES = [
    ("Root", (0, 0, 0), None, (1, 0, 0)),
    ("BoltCarrier", M3(-80.0, 0, 2.0), "Root", (1, 0, 0)),
    ("Bolt", M3(-6.0, 0, 0), "BoltCarrier", (1, 0, 0)),
    ("ChargingHandle", M3(CH_X, 0, 13.0), "Root", (1, 0, 0)),
    ("DustCover", M3(-41.0, -W_UP - 1.2, -3.0), "Root", (1, 0, 0)),
    ("Trigger", M3(-100.0, 0, -46.0), "Root", (0, 1, 0)),
    ("Selector", M3(SEL_P[0], W_LO + 1.0, SEL_P[1]), "Root", (0, 1, 0)),
    ("BoltCatch", M3(-62.0, W_LO + 1.0, -22.0), "Root", (0, 1, 0)),
    ("MagRelease", M3(-67.0, -W_LO, -37.0), "Root", (0, -1, 0)),
    ("Magazine", M3(MAGREF[0], 0, MAGREF[1]), "Root", (0, 0, -1)),
    ("MagFollower", M3(-29.0, 0, -17.5), "Magazine", (0, 0, 1)),
    ("RearSight", M3(-137.0, 0, 46.0), "Root", (0, 1, 0)),
    ("Muzzle", M3(MUZ, 0, 0), "Root", (1, 0, 0)),
    ("Chamber", M3(25.0, 0, 0), "Root", (1, 0, 0)),
    ("EjectionPort", M3(-40.0, -W_UP, 6.0), "Root", (0, -1, 0)),
    ("SightRear", M3(SR[0], 0, SR[1]), "Root", (1, 0, 0)),
    ("SightFront", M3(post_x, 0, post_top), "Root", (1, 0, 0)),
    ("MagWell", M3(-29.0, 0, -14.0), "Root", (0, 0, -1)),
    ("ChargingHandleKnob", M3(CH_X - 2.0, 18.0, 13.5), "ChargingHandle", (0, 1, 0)),
    ("GripHand", M3(GH[0], 0, GH[1]), "Root", (1, 0, 0)),
    ("SupportHand", M3(170.0, 0, -18.0), "Root", (1, 0, 0)),
    ("Shoulder", M3(SHOULDER[0], 0, SHOULDER[1]), "Root", (-1, 0, 0)),
]
PART_BONE = {"UpperReceiver": "Root", "UpperParts": "Root", "CarryHandle": "Root", "RS_base": "Root", "LowerReceiver": "Root", "LowerParts": "Root",
             "TriggerGuard": "Root", "Stock": "Root", "StockParts": "Root", "Grip": "Root", "Barrel": "Root", "Handguard": "Root", "FrontParts": "Root",
             "FlashHider": "Root", "BoltCarrier": "BoltCarrier", "Bolt": "Bolt", "ChargingHandle": "ChargingHandle", "DustCover": "DustCover",
             "Trigger": "Trigger", "Selector": "Selector", "BoltCatch": "BoltCatch", "MagRelease": "MagRelease", "Magazine": "Magazine",
             "MagFollower": "MagFollower", "RearSight": "RearSight"}
for n in PART_BONE: finish(bpy.data.objects[n], 35)
mref = bpy.data.objects.get("MagRef") or bpy.data.objects.new("MagRef", None)
if mref.name not in G.objects: G.objects.link(mref)
mref.matrix_world = Matrix.Translation(Vector(M3(MAGREF[0], 0, MAGREF[1])))
bpy.data.collections["_cutters"].hide_render = True
bpy.context.view_layer.layer_collection.children["_cutters"].hide_viewport = True
RESULT = {n: len(bpy.data.objects[n].data.polygons) for n in PART_BONE}
RESULT["_sockets"] = {"SightRear": SR, "SightFront": (post_x, post_top), "GripHand": GH, "Shoulder": SHOULDER, "Muzzle": MUZ}
bpy.app.driver_namespace["rig_Rifle_M16"] = {"bones": BONES, "part_bone": PART_BONE}
