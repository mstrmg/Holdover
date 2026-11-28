# AKM (the common AK-47 pattern) built 2026-11-28 from a real right-side photo at true size (880 mm long, 415 mm barrel).
# Classic varnished wood, black stamped receiver, ribbed steel magazine, slant brake. No maker markings.
# Run after holdover_lib.py and holdover_lib2.py; FRAME_JSON = outlines traced from the photo (tools/blender/trace_ak.py).
# Gun space directly: X forward from the bolt face, Y left, Z up from the bore axis, millimetres.
# PX(): photo pixel -> gun mm (photo ak_00: 0.4541 mm/px, bolt face at x=1051 px, bore at y=188 px).
import bpy, json, math, bmesh
from mathutils import Vector, Matrix
globals().update(bpy.app.driver_namespace["hb"]); globals().update(bpy.app.driver_namespace["hb2"]); hb = bpy.app.driver_namespace["hb"]
from shapely.geometry import Polygon, Point, LineString, box as sbox
from shapely.affinity import translate as stranslate
FR = json.load(open(FRAME_JSON))
S = 0.4541
def PX(pts): return [((x - 1051)*S, (188 - y)*S) for x, y in pts]
def poly(key): return Polygon(FR[key][0]["outer"], FR[key][0].get("holes", []))
def outl(P):
    P = P if P.geom_type == "Polygon" else max(P.geoms, key=lambda q: q.area)
    return {"outer": list(P.exterior.coords)[:-1], "holes": [list(h.coords)[:-1] for h in P.interiors]}
def zbox(x0, x1, z0, z1): return sbox(x0, z0, x1, z1)
def big_(P): return P if P.geom_type == "Polygon" else max([q for q in P.geoms if q.geom_type == "Polygon"], key=lambda q: q.area)
G = coll("AKM")
CUT = coll("_cutters")

M_RECV = worn("AK_Receiver", (0.016, 0.016, 0.018), 0.25, 0.5, (0.22, 0.22, 0.23), 1.0, 0.3, edge=0.55, scratch=0.5)   # black satin finish (photos)
M_STEEL = worn("AK_Steel", (0.04, 0.04, 0.045), 0.7, 0.42, (0.55, 0.55, 0.57), 1.0, 0.22, edge=0.8, scratch=0.6)
M_BLUE = worn("AK_Blued", (0.035, 0.038, 0.045), 0.8, 0.32, (0.6, 0.6, 0.62), 1.0, 0.2, edge=0.7, scratch=0.5)
M_MAG = worn("AK_Mag", (0.055, 0.06, 0.07), 0.45, 0.45, (0.35, 0.36, 0.38), 1.0, 0.25, edge=0.7, scratch=0.6)   # blue-grey steel mag (photos)
M_WOOD = wood2("AK_Wood", (0.15, 0.04, 0.016), (0.105, 0.027, 0.01), (0.045, 0.011, 0.004), 0.4, along="X")   # red-brown lacquered birch
M_WOOD_G = paint_mat("AK_WoodGrip", (0.085, 0.02, 0.007), 0.42)   # the grip is moulded bakelite, not wood
M_CHECK = checker_mat("AK_GripChecker", (0.085, 0.02, 0.007), 0.5, 1.25, 1.2)
M_BORE = plain_mat("AK_Bore", (0.012, 0.012, 0.012), 0.9, 0.5)

W_RC = 12.6          # receiver half width (stamped 1 mm sheet)
Z_DC = 14.2          # dust cover / receiver joint line

# ---------------- receiver ----------------
REC = poly("recv_s")
rbody = REC.intersection(zbox(-225, 41, -40, Z_DC + 0.3))
recv = slab("Receiver", outl(rbody), -W_RC, W_RC, G, M_RECV, bev=0.9)
# magazine well opening, trigger well, ejection port (right side), dimple above the mag well
mwell = slab("c_mwell", PX([(893, 240), (1046, 240), (1046, 262), (893, 262)]), -11.0, 11.0, CUT)
twell = hb["box"]("c_twell", -133.8, -113.5, -4.6, 4.6, -40.0, -25.0, CUT)       # slot just wide enough for the trigger
eport = hb["box"]("c_eport", -80.0, -24.0, -W_RC - 2, -W_RC + 1.2, 6.8, Z_DC + 1, CUT)
dimples = []
for s in (1, -1):
    d = slab("c_dim%+d" % s, PX([(944, 214), (982, 214), (987, 220), (982, 227), (944, 227), (939, 220)]),
             *((W_RC - 0.6, W_RC + 2) if s > 0 else (-W_RC - 2, -W_RC + 0.6)), CUT)
    dimples.append(d)
ser = text_cutter("c_serial", "1974  NO 286513", 2.6, (-108.0, W_RC, -17.0), (-1, 0, 0), (0, 0, 1), 0.3, CUT)   # left side, clear of every rivet and pin
boolean(recv, [mwell, twell, eport, ser] + dimples)
bevel_mod(recv, 0.3, 2, 35)
# rivets and pin heads, both sides
heads = []
RIV = [(612, 182), (667, 207), (1080, 180), (1115, 180), (1010, 217), (940, 193), (972, 193), (612, 232), (1080, 232)]
PINS = [(840, 207), (882, 212)]
for s in (1, -1):
    for (px, py) in RIV + PINS:
        x, z = PX([(px, py)])[0]
        r = 2.4 if (px, py) in RIV else 2.0
        heads.append(lathe_axis("Rivet%+d_%d" % (s, px), [(0, r), (0.5, r*0.85), (0.8, r*0.5), (0.95, 0.01)], (x, s*(W_RC - 0.1), z), (0, s, 0), G, M_RECV, 20))
rivets = joinp("ReceiverParts", heads)

# dust cover: U section with a round top, transverse stiffening ribs, rear latch button
DC = REC.intersection(zbox(-208, -4.5, Z_DC - 0.4, 45))
dc = slab("DustCover", outl(DC), -W_RC - 0.4, W_RC + 0.4, G, M_RECV, bev=0.6)
dcx = front("c_dcx", [(-W_RC - 2, Z_DC - 2), (W_RC + 2, Z_DC - 2), (W_RC + 2, 20.0)] +
            [(math.cos(math.radians(a))*(W_RC + 0.4), 20.2 + math.sin(math.radians(a))*13.2) for a in range(0, 181, 10)] +
            [(-W_RC - 2, 20.0)], -230, 10, CUT)
boolean(dc, [dcx], "INTERSECT")
ribs = []
for i, x in enumerate([-180, -158, -136, -114, -92, -70, -48]):
    ribs.append(front("DC_rib%d" % i, [(math.cos(math.radians(a))*(W_RC + 1.0), 20.2 + math.sin(math.radians(a))*13.75) for a in range(0, 181, 10)] +
                      [(-W_RC - 1.0, Z_DC + 4), (W_RC + 1.0, Z_DC + 4)], x, x + 3.2, G, M_RECV))
for r in ribs:
    boolean(r, [front("c_rin%d" % ribs.index(r), [(math.cos(math.radians(a))*(W_RC + 0.2), 20.2 + math.sin(math.radians(a))*12.9) for a in range(0, 181, 10)] +
                       [(-W_RC - 3, Z_DC - 5), (W_RC + 3, Z_DC - 5)], -300, 300, CUT)])
btn = lathe_axis("DC_button", [(0, 0.01), (0, 4.0), (2.6, 4.0), (3.2, 3.2), (3.4, 0.01)], (-210.6, 0, 9.0), (-1, 0, 0), G, M_STEEL, 24)
dc = joinp("DustCover", [dc] + ribs + [btn])

# rear sight block on the front trunnion, sight leaf with notch, slider
RSB = poly("rsb_s")
rbase = slab("RS_base", outl(RSB.intersection(zbox(-6, 92, 8, 38.5))), -12.0, 12.0, G, M_STEEL, bev=0.6)
boolean(rbase, [front("c_rsx", [(-12.8, 6), (12.8, 6), (12.8, 14), (9.0, 39), (-9.0, 39), (-12.8, 14)], -20, 100, CUT)], "INTERSECT")
leaf = slab("RearSightLeaf", outl(RSB.intersection(zbox(-6, 92, 38.0, 60))), -5.2, 5.2, G, M_STEEL, bev=0.35)
_rt = RSB.intersection(zbox(-6, 40, RSB.bounds[3] - 1.5, 80)).bounds          # the raised rear end of the leaf
notch = front("c_notch", [(-0.9, RSB.bounds[3] - 1.6), (0.9, RSB.bounds[3] - 1.6), (1.5, 60), (-1.5, 60)], _rt[0] - 3, _rt[2] + 3, CUT)
boolean(leaf, [notch])
slider = hb["box"]("RearSightSlider", 26.0, 37.0, -6.6, 6.6, 37.0, 42.6, G, M_STEEL)
bevel_mod(slider, 0.4, 2, 35, apply=True)
lr = slab("c_slg", [{"outer": [(27.5 + 1.6*i, 41.0), (28.3 + 1.6*i, 41.0), (28.3 + 1.6*i, 44.0), (27.5 + 1.6*i, 44.0)], "holes": []} for i in range(6)], -8, 8, CUT)
boolean(slider, [lr])

# ---------------- barrel, gas system, front sight, brake, cleaning rod ----------------
barrel = lathe_axis("Barrel", [(0, 0.01), (0, 12.0), (52, 12.0), (56, 10.0), (150, 9.4), (190, 9.2), (300, 8.0), (368, 7.6), (410, 7.2), (412, 0.01)],
                    (30.0, 0, 0), (1, 0, 0), G, M_BLUE, 40)
bore = cyl_axis("c_bore", (300, 0, 0), (450, 0, 0), 3.9, CUT, None, 24)
boolean(barrel, [bore])
barrel.data.materials.append(M_BORE)
for p in barrel.data.polygons:
    c = p.center*1000
    if c.x > 300 and math.hypot(c.y, c.z) < 4.2 and abs(p.normal.x) < 0.5: p.material_index = 1
gtube = lathe_axis("GasTube", [(0, 0.01), (0, 5.8), (175, 5.8), (178, 5.0), (178.5, 0.01)], (78.0, 0, 27.0), (1, 0, 0), G, M_STEEL, 32)
vents = [hb["box"]("c_vent%d" % i, 210 + 9*i, 216 + 9*i, -8, 8, 25.5, 28.5, CUT) for i in range(3)]
boolean(gtube, vents)
gblk = slab("GasBlock", PX([(1600, 112), (1655, 112), (1672, 126), (1690, 150), (1712, 166), (1721, 176), (1721, 214), (1600, 214)]),
            -9.5, 9.5, G, M_STEEL, bev=1.2)
boolean(gblk, [front("c_gbx", [(-9.6, -16), (9.6, -16), (9.6, 26), (math.cos(math.radians(30))*9.6, 31), (0, 34), (-math.cos(math.radians(30))*9.6, 31), (-9.6, 26)], 200, 320, CUT)], "INTERSECT")
gbore = cyl_axis("c_gbb", (240, 0, 0), (330, 0, 0), 7.9, CUT, None, 32)
boolean(gblk, [gbore])
FSB = poly("fsb_s")
fbase = slab("FS_base", outl(FSB.intersection(zbox(360, 405, -12, 15.0))), -10.5, 10.5, G, M_STEEL, bev=1.0)
boolean(fbase, [front("c_fbx", [(math.cos(math.radians(a))*10.6, 1.0 + math.sin(math.radians(a))*10.6) for a in range(180, 361, 15)] +
                     [(10.6, 16), (-10.6, 16)], 340, 420, CUT)], "INTERSECT")
boolean(fbase, [cyl_axis("c_fbb", (340, 0, 0), (420, 0, 0), 7.4, CUT, None, 32)])
EARS = FSB.intersection(zbox(360, 405, 13.5, 60))
ears = [slab("FS_ear%+d" % s, outl(EARS), *((4.6, 7.4) if s > 0 else (-7.4, -4.6)), G, M_STEEL, bev=0.4) for s in (1, -1)]
post_x = 0.5*(EARS.bounds[0] + EARS.bounds[2])
post_top = EARS.bounds[3] - 1.2
post = slab("FS_post", [(post_x - 1.6, 13.0), (post_x + 1.6, 13.0), (post_x + 1.2, post_top), (post_x - 1.2, post_top)], -1.1, 1.1, G, M_STEEL, bev=0.2)
fsb = joinp("FrontSight", [fbase] + ears + [post])
BR = poly("brake_s")
brk = slab("Brake", outl(BR.intersection(zbox(396.5, 440, -30, 30))), -9.6, 9.6, G, M_BLUE, bev=0.5)
boolean(brk, [cyl_axis("c_brx", (390, 0, -2.0), (440, 0, -2.0), 9.6, CUT, None, 40)], "INTERSECT")
boolean(brk, [cyl_axis("c_brb", (390, 0, 0), (440, 0, 0), 4.6, CUT, None, 24)])
rod = lathe_axis("CleaningRod", [(0, 0.01), (0, 2.9), (330, 2.9), (331, 3.6), (338, 3.6), (339, 0.01)], (55.0, 0, -12.2), (1, 0, 0), G, M_BLUE, 16)
ret = front("HG_retainer", [(math.cos(math.radians(a))*17.2, 1.5 + math.sin(math.radians(a))*25.5) for a in range(0, 360, 12)], 187.0, 195.5, G, M_STEEL)
boolean(ret, [cyl_axis("c_retb", (180, 0, 0), (200, 0, 0), 9.3, CUT, None, 32)])
lever = slab("HG_lever", [(176.0, 18.0), (187.5, 18.0), (187.5, 21.5), (178.0, 21.5)], -18.2, -17.0, G, M_STEEL, bev=0.3)
muzzle_parts = joinp("FrontParts", [gtube, gblk, fsb, rod, ret, lever])

# ---------------- wood ----------------
UHG = poly("uhg_s").buffer(-1.0, join_style=1).buffer(1.0, join_style=1).simplify(0.35)   # traced: drop the pixel steps
uhg = slab("UpperHG", outl(UHG), -16.5, 16.5, G, M_WOOD, bev=2.0, smooth=2)
boolean(uhg, [front("c_uhx", [(math.cos(math.radians(a))*16.0, 23.0 + math.sin(math.radians(a))*16.0) for a in range(0, 181, 10)] +
                    [(-16.0, 15), (16.0, 15)], 60, 220, CUT)], "INTERSECT")
LHG = poly("lhg_s").buffer(-3.0, join_style=1).buffer(3.0, join_style=1).simplify(0.35)
lhg = slab("LowerHG", outl(LHG), -21.5, 21.5, G, M_WOOD, bev=3.0, smooth=2)
lsec = [(21.5, 22.4), (-21.5, 22.4)] + [(math.cos(math.radians(a))*21.5, -6.0 + math.copysign(abs(math.sin(math.radians(a)))**0.55, math.sin(math.radians(a)))*24.0)
                                        for a in range(180, 361, 5)]
boolean(lhg, [front("c_lhx", lsec, 20, 220, CUT)], "INTERSECT")
# stock outline drawn over the photo (its traced lower edge is broken up by the shadow and the sling swivel)
STK = Polygon(PX([(82, 197), (395, 198), (420, 201), (445, 207), (470, 203), (520, 190), (581, 177), (582, 275), (520, 290), (400, 315),
                  (300, 340), (200, 365), (120, 388), (84, 400)]))
stock = slab("Stock", outl(STK), -21.5, 21.5, G, M_WOOD, bev=5.5)
taper = plan("c_stp", [(-212.0, -13.5), (-300.0, -17.2), (-438.0, -21.5), (-460.0, -21.5), (-460.0, 21.5), (-438.0, 21.5), (-300.0, 17.2), (-212.0, 13.5)], -150, 60, CUT)
boolean(stock, [taper], "INTERSECT")
BUT = poly("butt_s")
butt = slab("ButtPlate", outl(BUT), -21.0, 21.0, G, M_STEEL, bev=2.5)
boolean(butt, [plan("c_btp", [(-470.0, -20.5), (-430.0, -20.5), (-430.0, 20.5), (-470.0, 20.5)], -150, 60, CUT)], "INTERSECT")
trap = slab("c_trap", [(-452, -30.0), (-448.0, -30.0), (-448.0, -12.0), (-452, -12.0)], -9.0, 9.0, CUT)
boolean(butt, [trap])
swiv = torus_x("Swivel", 6.0, 1.4, G, M_STEEL, 24, 8)
swiv.data.transform(Matrix.Translation(Vector((-392.0, 0, -88.0))*MM) @ Matrix.Rotation(math.radians(90), 4, "Z"))
sbase = slab("SwivelBase", [(-404.0, -79.0), (-380.0, -79.0), (-384.0, -84.5), (-400.0, -84.5)], -5.5, 5.5, G, M_STEEL, bev=0.6)
tang = slab("StockTang", [(-224.0, 3.0), (-202.0, 3.0), (-202.0, 6.0), (-224.0, 6.0)], -8.0, 8.0, G, M_RECV, bev=0.5)
stock_parts = joinp("StockParts", [butt, swiv, sbase, tang])

# pistol grip: rounded slab with checkered sides and a steel bolt cap on the bottom
GRP = poly("grip_s").buffer(-1.5, join_style=1).buffer(1.5, join_style=1).simplify(0.35)   # smooth sides, no traced steps
grip = slab("Grip", outl(GRP), -14.0, 14.0, G, M_WOOD_G, bev=5.0, smooth=2)
gfield = outl(GRP.intersection(zbox(-300, 0, -200, -36)).buffer(-6.0, join_style=1))
for s in (1, -1):
    rec = slab("c_gfield%+d" % s, gfield, *((13.5, 20) if s > 0 else (-20, -13.5)), CUT, M_CHECK)
    boolean(grip, [rec], transfer=True)

# ---------------- trigger group ----------------
GRD = poly("guard_s")
trig_poly = Polygon(PX([(760, 256), (772, 256), (776, 275), (784, 292), (794, 306), (797, 316), (789, 318), (778, 304), (768, 288), (762, 272)]))
mrel_poly = Polygon(PX([(858, 298), (881, 298), (879, 330), (873, 349), (865, 349), (868, 330)]))
# opening + simplify + smoothing: drops the sliver left beside the trigger and the photo's pixel steps
_tb = trig_poly.bounds
GRD_c = GRD.difference(trig_poly.buffer(1.2)).difference(trig_poly.buffer(4.2).intersection(zbox(-999, 999, _tb[1] + 0.3, -33.5)))
GRD_c = GRD_c.difference(mrel_poly.buffer(0.8)).buffer(-0.6, join_style=1).buffer(0.6, join_style=1)
guard = slab("TriggerGuard", outl(big_(GRD_c).simplify(0.35)), -5.0, 5.0, G, M_STEEL, bev=0.8, smooth=2)
trig = slab("Trigger", outl(trig_poly), -3.4, 3.4, G, M_STEEL, bev=0.6)
mrel = slab("MagRelease", outl(mrel_poly), -6.5, 6.5, G, M_STEEL, bev=0.6)
mgr = slab("c_mrg", [{"outer": [(mrel_poly.bounds[0] - 2, -61.0 + 2.2*i), (mrel_poly.bounds[2] + 2, -61.0 + 2.2*i), (mrel_poly.bounds[2] + 2, -60.0 + 2.2*i),
                                (mrel_poly.bounds[0] - 2, -60.0 + 2.2*i)], "holes": []} for i in range(4)], -8, 8, CUT)
boolean(mrel, [mgr])
# selector lever (right side): round pivot boss, long blade rising forward, finger tab at the front
sel_blade = LineString(PX([(712, 194), (906, 163)])).buffer(2.8, cap_style=1)
sel = sel_blade.union(Point(PX([(711, 195)])[0]).buffer(4.6, 24)).union(Polygon(PX([(890, 158), (925, 152), (928, 168), (900, 172)])))
selector = slab("Selector", outl(sel), -W_RC - 1.8, -W_RC - 0.1, G, M_STEEL, bev=0.35)
sboss = lathe_axis("Sel_boss", [(0, 3.2), (1.6, 3.2), (2.0, 2.4), (2.1, 0.01)], (PX([(711, 195)])[0][0], -W_RC - 1.6, PX([(711, 195)])[0][1]), (0, -1, 0), G, M_STEEL, 24)
selector = joinp("Selector", [selector, sboss])

# ---------------- bolt carrier group (moves) ----------------
carrier = slab("BC_body", [(-96.0, 4.0), (24.0, 4.0), (24.0, 14.0), (36.0, 22.0), (36.0, 31.5), (24.0, 31.5), (-20.0, 18.0), (-96.0, 18.0)], -8.0, 8.0, G, M_STEEL, bev=1.0)
piston = lathe_axis("BC_piston", [(0, 4.6), (215, 4.6), (216, 5.2), (228, 5.2), (229, 0.01)], (30.0, 0, 27.0), (1, 0, 0), G, M_STEEL, 24)
ch_stem = hb["box"]("BC_stem", -56.0, -40.0, -W_RC - 3.0, -7.5, 15.5, 21.0, G, M_STEEL)
ch_knob = lathe_axis("BC_knob", [(0, 0.01), (0, 5.4), (6.5, 5.6), (9.0, 5.0), (9.6, 0.01)], (-48.0, -W_RC - 2.5, 21.5), (0, -1, 0), G, M_STEEL, 28)
bcg = joinp("BoltCarrier", [carrier, piston, ch_stem, ch_knob])
bolt = lathe_axis("Bolt", [(0, 0.01), (0, 7.0), (48.0, 7.0), (48.5, 6.5), (50.0, 6.5), (50.0, 0.01)], (-50.0, 0, 0), (1, 0, 0), G, M_STEEL, 24)
lugs = [hb["box"]("Bolt_lug%+d" % s, -4.0, 0.0, *((5.5, 9.0) if s > 0 else (-9.0, -5.5)), -2.0, 2.0, G, M_STEEL) for s in (1, -1)]
bolt = joinp("Bolt", [bolt] + lugs)

# ---------------- magazine ----------------
MAG = poly("mag_s")
floor_a = Vector(PX([(1105, 580)])[0] + (0,)); floor_b = Vector(PX([(1200, 510)])[0] + (0,))
fdir = (floor_b - floor_a).normalized(); fn = Vector((fdir.y, -fdir.x, 0))      # points out of the mag (down/back)
def side_of_floor(off):
    a = floor_a - fn*off; b = floor_b - fn*off
    return Polygon([tuple(a - fdir*80)[:2], tuple(b + fdir*80)[:2], tuple(b + fdir*80 + fn*200)[:2], tuple(a - fdir*80 + fn*200)[:2]])
body_P = MAG.difference(side_of_floor(3.0))
mag_body = slab("Mag_body", outl(body_P), -13.2, 13.2, G, M_MAG, bev=2.4)
lips = slab("c_mlips", outl(MAG.intersection(zbox(-200, 200, -40.0, 0)).buffer(4)), 9.6, 20, CUT)
lips2 = slab("c_mlips2", outl(MAG.intersection(zbox(-200, 200, -40.0, 0)).buffer(4)), -20, -9.6, CUT)
boolean(mag_body, [lips, lips2])
mid = MAG.difference(side_of_floor(22.0)).intersection(zbox(-200, 200, -300, -44.0))
rib_cuts = []
for a in (4.5, 10.5, 16.5):
    band = MAG.buffer(-a).difference(MAG.buffer(-a - 1.7)).intersection(mid)
    if band.is_empty: continue
    geoms = [band] if band.geom_type == "Polygon" else [g_ for g_ in band.geoms if g_.geom_type == "Polygon" and g_.area > 4]
    for s in (1, -1):
        rib_cuts.append(slab("c_mrib%d%+d" % (int(a*10), s), [outl(g_) for g_ in geoms], *((12.65, 20) if s > 0 else (-20, -12.65)), CUT))
boolean(mag_body, rib_cuts)
floor = slab("Mag_floor", outl(MAG.intersection(side_of_floor(3.0).buffer(0.01)).buffer(0.6)), -14.0, 14.0, G, M_MAG, bev=1.0)
magazine = joinp("Magazine", [mag_body, floor])
follower = slab("MagFollower", outl(MAG.intersection(zbox(-200, 200, -33.5, -29.0)).buffer(-1.2)), -6.0, 6.0, G, M_STEEL, bev=0.4)

# ---------------- ammo ----------------
brass = plain_mat("AK_Brass", (0.80, 0.58, 0.28), 1.0, 0.28)
steelc = plain_mat("AK_Lacquer", (0.28, 0.24, 0.14), 0.8, 0.4)
r762 = hb["lathe"]("Round_762x39", [(0, 0.01), (0, 5.6), (1.5, 5.6), (1.6, 4.6), (2.6, 4.6), (2.7, 5.6), (30.0, 5.0), (31.5, 4.6), (35.0, 4.35), (38.6, 4.0),
                                     (44.0, 3.9), (52.0, 3.0), (56.0, 0.01)], G, steelc, 32)
c762 = hb["lathe"]("Casing_762x39", [(0, 0.01), (0, 5.6), (1.5, 5.6), (1.6, 4.6), (2.6, 4.6), (2.7, 5.6), (30.0, 5.0), (31.5, 4.6), (38.6, 4.4), (38.6, 4.0),
                                      (36.0, 4.0), (36.0, 0.01)], G, steelc, 32)
for o in (r762, c762): o.hide_render = True

# ---------------- bones ----------------
def M3(x, y, z): return (round(x*MM, 6), round(y*MM, 6), round(z*MM, 6))
def p1(px, py): return PX([(px, py)])[0]
MAGPIV = p1(1045, 252)
FOLL = p1(965, 256)
SR = (round(0.5*(_rt[0] + _rt[2]), 2), RSB.bounds[3] - 1.6)
FS = (post_x, post_top)
gb = GRP.intersection(zbox(-400, 0, -86, -82)).bounds
GH = (round(0.5*(gb[0] + gb[2]), 1), -84.0)
bb = BUT.bounds
BONES = [
    ("Root", (0, 0, 0), None, (1, 0, 0)),
    ("DustCover", M3(-6.0, 0, Z_DC), "Root", (0, 1, 0)),
    ("BoltCarrier", M3(0, 0, 10.0), "Root", (1, 0, 0)),
    ("Bolt", M3(-50.0, 0, 0), "BoltCarrier", (1, 0, 0)),
    ("Trigger", M3(-125.0, 0, -24.0), "Root", (0, 1, 0)),
    ("Selector", M3(p1(711, 195)[0], -W_RC - 1.0, p1(711, 195)[1]), "Root", (0, 1, 0)),
    ("MagRelease", M3(p1(869, 298)[0], 0, p1(869, 298)[1]), "Root", (0, 1, 0)),
    ("Magazine", M3(MAGPIV[0], 0, MAGPIV[1]), "Root", (0, 1, 0)),
    ("MagFollower", M3(FOLL[0], 0, FOLL[1] - 1.0), "Magazine", (0, 0, 1)),
    ("RearSightLeaf", M3(65.4, 0, 41.0), "Root", (0, 1, 0)),
    ("RearSightSlider", M3(31.5, 0, 42.6), "RearSightLeaf", (1, 0, 0)),
    ("Muzzle", M3(BR.bounds[2], 0, 0), "Root", (1, 0, 0)),
    ("Chamber", M3(20.0, 0, 0), "Root", (1, 0, 0)),
    ("EjectionPort", M3(-52.0, -W_RC, 10.0), "Root", (0, -1, 0)),
    ("SightRear", M3(SR[0], 0, SR[1]), "Root", (1, 0, 0)),
    ("SightFront", M3(FS[0], 0, FS[1]), "Root", (1, 0, 0)),
    ("MagWell", M3(-40.0, 0, -29.0), "Root", (0, 0, -1)),
    ("ChargingHandle", M3(-48.0, -W_RC - 11.0, 21.5), "BoltCarrier", (0, -1, 0)),
    ("GripHand", M3(GH[0], 0, GH[1]), "Root", (1, 0, 0)),
    ("SupportHand", M3(130.0, 0, -12.0), "Root", (1, 0, 0)),
    ("Shoulder", M3(bb[0], 0, 0.5*(bb[1] + bb[3])), "Root", (-1, 0, 0)),
]
PART_BONE = {"Receiver": "Root", "ReceiverParts": "Root", "RS_base": "Root", "Barrel": "Root", "FrontParts": "Root", "Brake": "Root",
             "UpperHG": "Root", "LowerHG": "Root", "Stock": "Root", "StockParts": "Root", "Grip": "Root", "TriggerGuard": "Root",
             "DustCover": "DustCover", "BoltCarrier": "BoltCarrier", "Bolt": "Bolt", "Trigger": "Trigger", "Selector": "Selector",
             "MagRelease": "MagRelease", "Magazine": "Magazine", "MagFollower": "MagFollower", "RearSightLeaf": "RearSightLeaf",
             "RearSightSlider": "RearSightSlider"}
for n in PART_BONE: finish(bpy.data.objects[n], 35)
mref = bpy.data.objects.get("MagRef") or bpy.data.objects.new("MagRef", None)
if mref.name not in G.objects: G.objects.link(mref)
mref.matrix_world = Matrix.Translation(Vector(M3(MAGPIV[0], 0, MAGPIV[1])))
bpy.data.collections["_cutters"].hide_render = True
bpy.context.view_layer.layer_collection.children["_cutters"].hide_viewport = True
RESULT = {n: len(bpy.data.objects[n].data.polygons) for n in PART_BONE}
RESULT["_sockets"] = {"SightRear": SR, "SightFront": FS, "GripHand": GH, "Shoulder": (bb[0], 0.5*(bb[1] + bb[3])), "Muzzle": BR.bounds[2]}
bpy.app.driver_namespace["rig_Rifle_AK"] = {"bones": BONES, "part_bone": PART_BONE}
