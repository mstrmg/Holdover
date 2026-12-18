# Mosin-Nagant M1891-style bolt-action rifle (GunId Rifle_Mosin), built 2026-12-10 from a public-domain Armémuseum
# right-side photo at true size (about 1270 mm long, 800 mm barrel, 7.62x54R, 5-round fixed magazine with a hinged floor
# plate, straight bolt handle). Birch stock, blued steel, bright bolt. No stamps or markings from real rifles.
# Run after holdover_lib.py and holdover_lib2.py with FRAME_JSON = mosin_frame.json (trace_mosin.py).
# Gun space: X forward from the bolt face, Y left, Z up from the bore axis, millimetres.
import bpy, json, math
from mathutils import Vector, Matrix
globals().update(bpy.app.driver_namespace["hb"]); globals().update(bpy.app.driver_namespace["hb2"]); hb = bpy.app.driver_namespace["hb"]
from shapely.geometry import Polygon as SP, LinearRing as SLR, box as sbox
from shapely.affinity import translate as stranslate
FR = json.load(open(FRAME_JSON))
G = coll("Mosin")
CUT = coll("_cutters")
SM = 2
def poly(key, holes=True):
    p = FR[key][0]; return SP(p["outer"], p["holes"] if holes else [])
def big_(P): return P if P.geom_type == "Polygon" else max([q for q in P.geoms if q.geom_type == "Polygon"], key=lambda q: q.area)
def outl(P, keep_holes=True):
    P = big_(P); return {"outer": list(P.exterior.coords)[:-1], "holes": [list(h.coords)[:-1] for h in P.interiors] if keep_holes else []}
def seg(polys, L=1.5):
    """split long edges before slab()'s Chaikin smoothing, which otherwise chamfers a quarter of each long edge"""
    def ring(r):
        rr = SLR([tuple(v) for v in r]).segmentize(L); return [tuple(v) for v in list(rr.coords)[:-1]]
    if isinstance(polys, dict): polys = [polys]
    if polys and not isinstance(polys[0], dict): return ring(polys)
    return [{"outer": ring(p["outer"]), "holes": [ring(h) for h in p.get("holes", [])]} for p in polys]
def zbox(x0, x1, z0, z1): return sbox(x0, z0, x1, z1)
def smooth_poly(P, step=1.5, win=9):
    """low-pass the traced outline: resample every step mm and average win neighbours (photo shadows and JPEG noise
    left a wavy edge that the bevel showed as lumps); corners round to roughly step*win/2"""
    import numpy as np
    P = big_(P); a = np.array(SLR(P.exterior.coords).segmentize(step).coords)[:-1]
    k = np.ones(win)/win; h = win//2
    pad = np.concatenate([a[-h:], a, a[:h]])
    sm = np.stack([np.convolve(pad[:, i], k, "valid") for i in range(2)], 1)
    return big_(SP(sm).buffer(0)).simplify(0.08)
def ring_yz(hw, z0, z1, r, n=6):
    return rounded_rect_yz(2*hw, z1 - z0, r, 0, (z0 + z1)/2, n)

# ---------------- materials ----------------
M_WOOD = wood2("Mosin_Wood", (0.62, 0.25, 0.05), (0.55, 0.21, 0.04), (0.42, 0.15, 0.03), 0.42, along="X", ring_mm=7.0)   # honey-orange birch
M_BLUE = worn("Mosin_Blued", (0.035, 0.037, 0.042), 0.3, 0.45, (0.40, 0.40, 0.42), 0.8, 0.30, edge=0.6, scratch=0.5)
M_BRIGHT = worn("Mosin_Bright", (0.45, 0.45, 0.46), 0.85, 0.32, (0.62, 0.62, 0.63), 0.9, 0.24, edge=0.3, scratch=0.6)   # bolt, trigger, rod
M_BORE = plain_mat("Mosin_Bore", (0.012, 0.012, 0.012), 0.9, 0.5)

# ---------------- barrel ----------------
BARREL_PROF = [(0.5, 13.5), (62, 13.5), (62.5, 12.0), (100, 11.3), (185, 10.4), (230, 10.0), (450, 9.0), (660, 8.0), (799.4, 7.3)]
barrel = lathe_axis("Barrel", [(0.5, 0.01)] + BARREL_PROF + [(800, 6.9), (800, 0.01)], (0, 0, 0), (1, 0, 0), G, M_BLUE, 40)
def barrel_cutter(name, extra):
    return lathe_axis(name, [(-1, 0.01), (-1, 13.5 + extra)] + [(x, r + extra) for x, r in BARREL_PROF] + [(801, 7.3 + extra), (801, 0.01)], (0, 0, 0), (1, 0, 0), CUT, None, 40)
bore = cyl_axis("c_bore", (-2, 0, 0), (805, 0, 0), 3.95, CUT, None, 24)
chamber = lathe_axis("c_chamber", [(0, 0.01), (0, 6.3), (42, 5.9), (46, 4.4), (54, 4.3), (54, 0.01)], (-1, 0, 0), (1, 0, 0), CUT, None, 24)
crown = lathe_axis("c_crown", [(0, 3.95), (0.8, 4.9), (2, 4.9), (2, 0.01), (0, 0.01)], (799.2, 0, 0), (1, 0, 0), CUT, None, 24)
boolean(barrel, [bore, chamber, crown], transfer=True)
barrel.data.materials.append(M_BORE); bi = len(barrel.data.materials) - 1
for p in barrel.data.polygons:
    c = p.center*1000
    if c.x > 100 and math.hypot(c.y, c.z) < 4.2 and abs(p.normal.x) < 0.5: p.material_index = bi

# ---------------- receiver (round, open between the bridge and the ring), tang ----------------
recv = lathe_axis("Receiver", [(0, 0.01), (0, 14.6), (118, 14.6), (118, 15.6), (194, 15.6), (194, 0.01)], (-132, 0, 0), (1, 0, 0), G, M_BLUE, 48)
open_top = hb["box"]("c_open", -82, -16, -30, 6.0, 0.5, 30, CUT)          # loading/ejection opening, left wall kept
open_bot = hb["box"]("c_obot", -86, -12, -11.5, 11.5, -30, -6, CUT)        # into the magazine
bolt_ch = cyl_axis("c_boltch", (-140, 0, 0), (1, 0, 0), 9.4, CUT, None, 32)
ring_ch = cyl_axis("c_ringch", (0, 0, 0), (70, 0, 0), 13.6, CUT, None, 40)
rib = hb["box"]("c_rib", -140, 1, -2.2, 2.2, 8.5, 11.0, CUT)               # guide slot for the bolt's rib
hnotch = hb["box"]("c_hnotch", -83, -67, -30, -5, -5.0, 1.0, CUT)          # where the bolt handle root locks down
boolean(recv, [open_top, open_bot, bolt_ch, ring_ch, rib, hnotch])
tang = slab("Tang", [(-170, -14.5), (-131, -14.5), (-131, -9.8), (-150, -9.9), (-166, -11.5)], -7.0, 7.0, G, M_BLUE, bev=0.8)   # under the cocking piece
recv = joinp("Receiver", [recv, tang])
bevel_mod(recv, 0.3, 2, 35)

# ---------------- bolt (rotates about the bore to unlock, then slides back) ----------------
bbody = cyl_axis("Bolt_body", (-140, 0, 0), (0, 0, 0), 9.0, G, M_BRIGHT, 32)
brib = hb["box"]("Bolt_rib", -120, -18, -2.0, 2.0, 8.0, 10.6, G, M_BRIGHT)
arm = cyl_axis("Bolt_arm", (-76, -7.5, 0), (-76, -41, 0), 3.3, G, M_BRIGHT, 20)
knob = lathe_axis("Bolt_knob", [(0, 3.3), (1.5, 6.0), (4.5, 7.6), (8.5, 7.4), (11.5, 5.2), (13.2, 0.01)], (-76, -39.5, 0), (0, -1, 0), G, M_BRIGHT, 28)
cock = lathe_axis("Bolt_cock", [(0, 0.01), (0, 6.5), (4.0, 6.5), (6.0, 9.2), (11.0, 9.2), (13.0, 7.5), (13.6, 0.01)], (-140, 0, 0), (-1, 0, 0), G, M_BRIGHT, 32)
bolt = joinp("Bolt", [bbody, brib, arm, knob, cock])

# ---------------- stock, upper handguard ----------------
STOCK = smooth_poly(poly("stock_s", False).buffer(-2.5, join_style=1).buffer(2.5, join_style=1), 1.5, 9)
# beside the action the traced top edge follows the bolt's shadow: the stock top there is a straight line at the bore
STOCK = STOCK.difference(zbox(-138, 215, 1.0, 60)).union(zbox(-138, 215, -12, 1.0)).simplify(0.35)
BUTT_X = STOCK.bounds[0]
BP_P = STOCK.difference(stranslate(STOCK, 4.0, 0)).intersection(zbox(-999, BUTT_X + 30, -999, 999))     # 4 mm steel plate on the rear face
wood_P = STOCK.difference(BP_P.buffer(0.05))
stock = slab("Stock", seg(outl(wood_P, False)), -21.5, 21.5, G, M_WOOD, bev=5.0, smooth=SM)
TAPER = [(-520, 21.5), (-330, 20.0), (-225, 15.5), (-155, 16.5), (-100, 17.5), (100, 17.0), (230, 16.0), (650, 13.6), (700, 12.5)]
taper = plan("c_stp", [(x, -w) for x, w in TAPER] + [(x, w) for x, w in reversed(TAPER)], -200, 60, CUT)
boolean(stock, [taper], "INTERSECT")
GUARD = poly("guard_s")
TRIG = [(-125, -50.4), (-128, -50.4), (-133, -56.4), (-137, -64.4), (-139, -72.4), (-138, -78.4), (-135, -80.4), (-134, -74.4), (-133, -66.4),
        (-130, -59.4), (-125, -54.4)]
# the trigger splits the guard opening in two in the photo: the opening is both holes plus the trigger
from shapely.ops import unary_union as _UU
OPEN = _UU([SP(h) for h in GUARD.interiors if SP(h).bounds[2] < -104] + [SP(TRIG).intersection(zbox(-999, 999, -999, -58))]).convex_hull
# the traced guard edge is wavy from the shadow under the rifle: the guard and magazine outline is drawn instead, read
# off the same photo on a 10 mm grid (photo heights, then levelled like the trace)
def lev(pts): return [(x, z + 5.0 - (x + 40.0)*5.0/840.0) for x, z in pts]
G_OUT = lev([(-161, -48), (-158, -58), (-157, -73), (-153, -83), (-145, -90), (-131, -93.5), (-112, -94), (-98, -92.5), (-60, -88.5), (-20, -83.5),
             (8, -79.5), (21, -77), (27, -72.5), (29.5, -63), (28.5, -48)])
G_OPEN = lev([(-148, -61), (-112, -61), (-105.5, -66), (-104, -73), (-105.5, -81), (-111, -87), (-139, -88), (-148, -83), (-151.5, -74), (-151, -66)])
GD = smooth_poly(SP(G_OUT), 0.8, 5).difference(smooth_poly(SP(G_OPEN), 0.8, 5))
cuts = [barrel_cutter("c_bch", 0.4), cyl_axis("c_rinl", (-133, 0, 0), (63, 0, 0), 16.0, CUT, None, 48),
        hb["box"]("c_tinl", -172, -130, -7.4, 7.4, -15.0, 20, CUT), cyl_axis("c_ckinl", (-172, 0, 0), (-128, 0, 0), 9.6, CUT, None, 32),
        hb["box"]("c_hrel", -85, -65, -45, -8, -5.0, 6.0, CUT), hb["box"]("c_tip", 679.5, 720, -40, 40, -60, 40, CUT),
        hb["box"]("c_trinl", -141, -122, -3.8, 3.8, -62, -15, CUT),
        slab("c_ginl", outl(SP(GD.exterior).union(zbox(-96, 18, -52, -17.3)).buffer(0.3), False), -12.4, 12.4, CUT),
        cyl_axis("c_rodch", (80, 0, -20.4), (700, 0, -20.4), 2.0, CUT, None, 16),
        hb["box"]("c_bolt_clear", -160, -10, -30, 30, 0.6, 40, CUT)]
for s in (1, -1):                                  # the long finger grooves on both sides of the fore-end
    cuts.append(slab("c_fg%+d" % s, [(8, -7.6), (131, -7.6), (131, -19.6), (8, -19.6)], *((13.5, 30) if s > 0 else (-30, -13.5)), CUT, smooth=3))
boolean(stock, cuts)
UHG = poly("uhg_s", False).buffer(-0.8, join_style=1).buffer(0.8, join_style=1).simplify(0.35)
uhg = slab("UpperHG", seg(outl(UHG, False)), -13.0, 13.0, G, M_WOOD, bev=2.0, smooth=SM)
boolean(uhg, [front("c_uhx", [(math.cos(math.radians(a))*13.0, 0.6 + math.sin(math.radians(a))*12.9) for a in range(0, 181, 10)] +
                   [(-13.0, -3), (13.0, -3)], 200, 700, CUT)], "INTERSECT")
boolean(uhg, [barrel_cutter("c_uhb", 0.4)])
bp = slab("ButtPlate", seg(outl(BP_P, False)), -21.3, 21.3, G, M_BLUE, bev=1.2, smooth=SM)

# ---------------- bands, nose cap, cleaning rod, sights ----------------
def band(name, x0, x1, hw, z0, z1):
    o = front(name, [{"outer": ring_yz(hw + 1.0, z0 - 1.0, z1 + 1.0, 4.5), "holes": [ring_yz(hw + 0.05, z0, z1, 3.6)]}], x0, x1, G, M_BLUE)
    c = front(name + "_c", [{"outer": ring_yz(hw + 1.05, z0 - 1.05, z1 + 1.05, 4.5), "holes": [ring_yz(hw, z0 + 0.05, z1 - 0.05, 3.6)]}], x0 - 0.05, x1 + 0.05, CUT)
    return o, c
b1, b1c = band("Band_rear", 216, 230, 16.0, -33.0, 13.6)
b2, b2c = band("Band_front", 655, 667, 13.6, -28.0, 12.0)
boolean(stock, [b1c, b2c])
uh_c = [front("c_uhband%d" % i, [{"outer": ring_yz(hw + 1.05, z0 - 1.05, z1 + 1.05, 4.5), "holes": [ring_yz(hw, z0 + 0.05, z1 - 0.05, 3.6)]}], x0 - 0.05, x1 + 0.05, CUT)
        for i, (x0, x1, hw, z0, z1) in enumerate(((216, 230, 16.0, -33.0, 13.6), (655, 667, 13.6, -28.0, 12.0)))]
boolean(uhg, uh_c)
swivels = []
for i, (x, z) in enumerate(((223.0, -39.5), (661.0, -34.0))):
    t = torus_x("Swivel%d" % i, 5.2, 1.3, G, M_BLUE, 24, 8)
    t.data.transform(Matrix.Translation(Vector((x, 0, z))*MM) @ Matrix.Rotation(math.radians(90), 4, "Z")); swivels.append(t)
    swivels.append(hb["box"]("SwivelLug%d" % i, x - 2.5, x + 2.5, -2.0, 2.0, z + 3.5, z + 6.5, G, M_BLUE))
nose = front("NoseCap", [ring_yz(11.0, -18.0, -1.0, 4.0)], 680.0, 703.0, G, M_BLUE)
boolean(nose, [barrel_cutter("c_ncb", 0.3), cyl_axis("c_ncr", (670, 0, -20.4), (710, 0, -20.4), 1.9, CUT, None, 16)])
bevel_mod(nose, 0.4, 2, 35, apply=True)
rod = lathe_axis("CleaningRod", [(0, 0.01), (0, 1.6), (671, 1.6), (671.5, 2.6), (679, 2.6), (679.5, 1.4), (680, 0.01)], (90, 0, -20.4), (1, 0, 0), G, M_BRIGHT, 16)
RS = poly("rsight_s", False)
rbase = slab("RS_base", outl(RS.intersection(zbox(100, 190, 0, 16.6)), False), -8.5, 8.5, G, M_BLUE, bev=0.6)
boolean(rbase, [barrel_cutter("c_rsb", 0.05)])
rleaf = slab("RS_leaf", outl(RS.intersection(zbox(100, 190, 16.3, 30)).buffer(0.01), False), -4.5, 4.5, G, M_BLUE, bev=0.3)
boolean(rleaf, [hb["box"]("c_rnotch", 98, 117, -0.85, 0.85, 18.4, 25, CUT)])
FS = poly("fsight_s", False)
fblade = slab("FS_blade", outl(FS.intersection(zbox(758, 768, 12.5, 30)), False), -1.0, 1.0, G, M_BLUE, bev=0.2)
fbase = lathe_axis("FS_ring", [(0, 9.0), (26, 9.0)], (754.0, 0, 0), (1, 0, 0), G, M_BLUE, 40)
fbblock = slab("FS_block", outl(FS.intersection(zbox(754, 780, 5, 13.2)), False), -4.0, 4.0, G, M_BLUE, bev=0.4)
fbase = boolean(fbase, [fbblock], "UNION")
boolean(fbase, [barrel_cutter("c_fsb", 0.05)])
sights = joinp("Sights", [rbase, rleaf, fbase, fblade])
front_parts = joinp("FrontParts", [b1, b2, nose, rod] + swivels)

# ---------------- trigger guard + magazine box, floor plate, follower, trigger ----------------
MAGR = GD.intersection(zbox(-100, 40, -130, -38))
FLOOR = MAGR.difference(stranslate(MAGR, 0, 3.4))
BOXP = MAGR.union(zbox(-96, 18, -52, -17.3)).difference(FLOOR.buffer(0.15))     # the box reaches up to the receiver inside the stock
LOOP = GD.difference(zbox(-100, 40, -130, -38))
gloop = slab("G_loop", seg(outl(LOOP)), -5.5, 5.5, G, M_BLUE, bev=1.2, smooth=SM)
gbox = slab("G_box", seg(outl(BOXP, False)), -11.5, 11.5, G, M_BLUE, bev=1.2, smooth=SM)
guard = boolean(gloop, [gbox], "UNION"); guard.name = "TriggerGuard"; guard.data.name = "TriggerGuard"
boolean(guard, [slab("c_gin", outl(BOXP.buffer(-3.0), False), -8.4, 8.4, CUT)])                       # hollow box for the rounds
boolean(guard, [hb["box"]("c_gslot", -140, -118, -3.9, 3.9, -60, -38, CUT)])                       # trigger slot
floor = slab("FloorPlate", seg(outl(FLOOR, False)), -12.0, 12.0, G, M_BLUE, bev=0.9, smooth=SM)
fx1 = FLOOR.bounds[2]
follower = hb["box"]("MagFollower", -80, -22, -6.0, 6.0, -24.0, -20.5, G, M_BLUE)
trigger = slab("Trigger", seg(TRIG, 0.8), -3.2, 3.2, G, M_BRIGHT, bev=0.6, smooth=1)

# ---------------- ammunition and the 5-round stripper clip (loose meshes) ----------------
brass = plain_mat("Mosin_Brass", (0.80, 0.58, 0.28), 1.0, 0.28)
CASE = [(0, 0.01), (0, 7.2), (1.6, 7.2), (1.7, 6.25), (42.0, 5.85), (45.6, 4.3), (53.6, 4.25)]
rnd = hb["lathe"]("Round_762x54R", CASE + [(53.6, 3.96), (60.0, 3.9), (68.0, 3.2), (74.0, 1.8), (77.0, 0.01)], G, brass, 32)
cas = hb["lathe"]("Casing_762x54R", CASE + [(53.6, 3.95), (50.0, 3.95), (50.0, 0.01)], G, brass, 32)
CLIP_L = 62.0
clip = plan("Clip", [(-1.2, -8.4), (3.2, -8.4), (3.2, -6.6), (2.4, -6.6), (2.4, -7.6), (0.0, -7.6), (0.0, 7.6), (2.4, 7.6), (2.4, 6.6),
                     (3.2, 6.6), (3.2, 8.4), (-1.2, 8.4)], 0.0, CLIP_L, G, plain_mat("Mosin_ClipSteel", (0.05, 0.05, 0.055), 0.3, 0.45))
for o in (rnd, cas, clip): o.hide_render = True

# ---------------- bones ----------------
def P(x, y, z): return (round(x*MM, 6), round(y*MM, 6), round(z*MM, 6))
BONES = [
    ("Root", P(0, 0, 0), None, (1, 0, 0)),
    ("Bolt", P(0, 0, 0), "Root", (1, 0, 0)),
    ("Trigger", P(-125.0, 0, -50.4), "Root", (0, 1, 0)),
    ("FloorPlate", P(fx1 - 3.0, 0, -71.0), "Root", (0, 1, 0)),
    ("MagFollower", P(-51.0, 0, -22.0), "FloorPlate", (0, 0, 1)),
    ("Muzzle", P(800.0, 0, 0), "Root", (1, 0, 0)),
    ("Chamber", P(28.0, 0, 0), "Root", (1, 0, 0)),
    ("EjectionPort", P(-47.0, -10.0, 8.0), "Root", (0, -1, 0)),
    ("SightRear", P(110.5, 0, 18.4), "Root", (1, 0, 0)),
    ("SightFront", P(763.0, 0, 17.4), "Root", (1, 0, 0)),
    ("MagWell", P(-47.0, 0, 12.0), "Root", (0, 0, -1)),
    ("GripHand", P(-185.0, 0, -40.0), "Root", (1, 0, 0)),
    ("SupportHand", P(170.0, 0, -20.0), "Root", (1, 0, 0)),
    ("Shoulder", P(STOCK.bounds[0], 0, -105.0), "Root", (-1, 0, 0)),
]
PART_BONE = {"Barrel": "Root", "Receiver": "Root", "Stock": "Root", "UpperHG": "Root", "ButtPlate": "Root", "Sights": "Root",
             "FrontParts": "Root", "TriggerGuard": "Root", "Bolt": "Bolt", "Trigger": "Trigger", "FloorPlate": "FloorPlate",
             "MagFollower": "MagFollower"}
for n in list(PART_BONE) + ["Round_762x54R", "Casing_762x54R", "Clip"]: finish(bpy.data.objects[n], 35)
bpy.data.collections["_cutters"].hide_render = True
bpy.context.view_layer.layer_collection.children["_cutters"].hide_viewport = True
for o in bpy.data.collections["_cutters"].objects: o.hide_render = True
RESULT = {n: len(bpy.data.objects[n].data.polygons) for n in PART_BONE}
bpy.app.driver_namespace["rig_Rifle_Mosin"] = {"bones": BONES, "part_bone": PART_BONE}
