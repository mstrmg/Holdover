# Winchester-1894-style lever-action carbine (GunId Rifle_Lever), built 2026-12-15 from a clean right-side photo at true
# size (959 mm long, 508 mm barrel, .30-30, tube magazine under the barrel, loading gate in the right side of the
# receiver, hooded front sight). Walnut, blued steel. No maker names, stamps or markings.
# Run after holdover_lib.py and holdover_lib2.py with FRAME_JSON = lever_frame.json (trace_lever.py: butt stock and
# finger loop). The other outlines were read off the same levelled photo on a 10 mm grid (trace_lever.py grid ...).
# Gun space: X forward from the bolt face, Y left, Z up from the bore axis, millimetres.
import bpy, json, math
import numpy as np
from mathutils import Vector, Matrix
globals().update(bpy.app.driver_namespace["hb"]); globals().update(bpy.app.driver_namespace["hb2"]); hb = bpy.app.driver_namespace["hb"]
from shapely.geometry import Polygon as SP, Point as SPt, LinearRing as SLR, box as sbox
from shapely.ops import unary_union
from shapely.affinity import translate as stranslate, scale as sscale
FR = json.load(open(FRAME_JSON))
G = coll("Lever")
CUT = coll("_cutters")
SM = 2
def poly(key): return SP(FR[key][0]["outer"])
def big_(P): return P if P.geom_type == "Polygon" else max([q for q in P.geoms if q.geom_type == "Polygon"], key=lambda q: q.area)
def outl(P):
    P = big_(P); return {"outer": list(P.exterior.coords)[:-1], "holes": [list(h.coords)[:-1] for h in P.interiors]}
def seg(polys, L=1.5):
    """split long edges before slab()'s Chaikin smoothing, which otherwise chamfers a quarter of each long edge"""
    def ring(r): return [tuple(v) for v in list(SLR([tuple(v) for v in r]).segmentize(L).coords)[:-1]]
    if isinstance(polys, dict): return {"outer": ring(polys["outer"]), "holes": [ring(h) for h in polys.get("holes", [])]}
    return ring(polys)
def smooth_poly(P, step=1.0, win=5):
    P = big_(P); a = np.array(SLR(P.exterior.coords).segmentize(step).coords)[:-1]
    k = np.ones(win)/win; h = win//2; pad = np.concatenate([a[-h:], a, a[:h]])
    return big_(SP(np.stack([np.convolve(pad[:, i], k, "valid") for i in range(2)], 1)).buffer(0)).simplify(0.06)
def curve(pts, L=0.7):
    """closed outline through hand-placed points: a Catmull-Rom curve, sharp where a point carries a third value"""
    P_ = [np.array(q[:2], float) for q in pts]; C_ = [len(q) > 2 for q in pts]; n = len(pts); out_ = []
    for i in range(n):
        p0, p1, p2, p3 = P_[i - 1], P_[i], P_[(i + 1) % n], P_[(i + 2) % n]
        d = np.linalg.norm(p2 - p1); k = max(1, int(d/L))
        m1 = (p2 - p1) if C_[i] else (p2 - p0)*d/(np.linalg.norm(p2 - p1) + np.linalg.norm(p1 - p0))
        m2 = (p2 - p1) if C_[(i + 1) % n] else (p3 - p1)*d/(np.linalg.norm(p3 - p2) + np.linalg.norm(p2 - p1))
        for j in range(k):
            t = j/k; out_.append(tuple((2*t**3 - 3*t*t + 1)*p1 + (t**3 - 2*t*t + t)*m1 + (3*t*t - 2*t**3)*p2 + (t**3 - t*t)*m2))
    return big_(SP(out_).buffer(0))
def zbox(x0, x1, z0, z1): return sbox(x0, z0, x1, z1)
def bx(name, *a): return hb["box"](name, *a, CUT)
def ring(P): return outl(P)

# ---------------- materials ----------------
M_WOOD = wood2("Lever_Walnut", (0.235, 0.078, 0.028), (0.205, 0.064, 0.022), (0.155, 0.047, 0.016), 0.40, along="X", ring_mm=5.5)
M_BLUE = worn("Lever_Blued", (0.034, 0.036, 0.042), 0.3, 0.40, (0.40, 0.40, 0.42), 0.8, 0.30, edge=0.6, scratch=0.45)
M_RECV = worn("Lever_Receiver", (0.075, 0.080, 0.092), 0.3, 0.42, (0.38, 0.38, 0.40), 0.8, 0.32, edge=0.6, scratch=0.5)
M_BRIGHT = worn("Lever_Bolt", (0.13, 0.13, 0.14), 0.5, 0.36, (0.55, 0.55, 0.56), 0.9, 0.26, edge=0.4, scratch=0.6)
M_BORE = plain_mat("Lever_Bore", (0.012, 0.012, 0.012), 0.9, 0.5)
M_BEAD = plain_mat("Lever_Bead", (0.80, 0.62, 0.30), 0.6, 0.35)

# ---------------- barrel and magazine tube ----------------
BARREL_PROF = [(0.4, 11.4), (30, 11.4), (80, 10.7), (120, 9.7), (180, 8.7), (235, 7.9), (330, 7.2), (507.2, 6.7)]
def barrel_cutter(name, extra):
    return lathe_axis(name, [(-1, 0.01), (-1, 11.4 + extra)] + [(x, r + extra) for x, r in BARREL_PROF] + [(512, 6.7 + extra), (512, 0.01)],
                      (0, 0, 0), (1, 0, 0), CUT, None, 48)
def bar_r(x): return lerp_tab(BARREL_PROF, x)
barrel = lathe_axis("Barrel", [(0.4, 0.01)] + BARREL_PROF + [(508, 6.0), (508, 0.01)], (0, 0, 0), (1, 0, 0), G, M_BLUE, 48)
boolean(barrel, [cyl_axis("c_bore", (-2, 0, 0), (515, 0, 0), 3.92, CUT, None, 24),
                 lathe_axis("c_chamber", [(0, 0.01), (0, 6.6), (2.6, 6.6), (2.7, 5.5), (37, 5.2), (41, 4.3), (52.5, 4.25), (52.5, 0.01)], (-0.5, 0, 0), (1, 0, 0), CUT, None, 24),
                 lathe_axis("c_crown", [(0, 3.9), (0.8, 4.8), (3, 4.8), (3, 0.01), (0, 0.01)], (507.4, 0, 0), (1, 0, 0), CUT, None, 24)], transfer=True)
barrel.data.materials.append(M_BORE); bi = len(barrel.data.materials) - 1
for p in barrel.data.polygons:
    c = p.center*1000
    if c.x > 60 and math.hypot(c.y, c.z) < 4.2 and abs(p.normal.x) < 0.5: p.material_index = bi
TZ, TR = -17.2, 7.0                                            # magazine tube axis and radius (inside radius 6.55 clears the .30-30 rim)
boolean(barrel, [cyl_axis("c_btr", (-5, 0, TZ), (140, 0, TZ), TR + 0.06, CUT, None, 40)])          # relief under the thick breech end for the tube
tube = lathe_axis("MagTube", [(0, 6.55), (0, TR), (486, TR), (487.5, 6.2), (487.5, 0.01), (482, 0.01), (482, 6.55), (0, 6.55)], (19.0, 0, TZ), (1, 0, 0), G, M_BLUE, 40)
boolean(tube, [bx("c_capslot", 505.8, 508, -4.5, 4.5, TZ - 0.7, TZ + 0.7)])

# ---------------- receiver ----------------
BASE = SP([(-110, 8.4), (-95, 9.4), (0, 10.0), (3, 13.4), (16, 13.4), (19, 10.6), (19, -32.3), (1, -32.5), (0, -35.4), (-27, -36.4), (-58, -38),
           (-66, -40.4), (-100, -42.8), (-107, -44.6), (-113, -47.6), (-118.6, -48.6), (-120, -42), (-122, -35), (-125.5, -20), (-129, -15),
           (-131.5, -11), (-120, -3.4), (-113.5, 3)])
_sk = poly("stock_s"); _tz = lambda x: _sk.intersection(sbox(x - 0.01, -90, x + 0.01, 60)).bounds[3]
TANG_U = SP([(-118, -4), (-133, -11.6)] + [(x, _tz(x) + 0.15) for x in range(-138, -187, -8)] + [(x, _tz(x) - 3) for x in range(-186, -137, 8)] + [(-126, -13)])     # upper tang, let flush into the wrist
TANG_L = SP([(-112, -44), (-119, -48.7), (-150, -59.4), (-192, -73.8), (-192, -70.6), (-150, -56.2), (-119, -44.5)])
recv = slab("Receiver", outl(BASE), -13.6, 13.6, G, M_RECV)
PANEL = curve([(-113, 14, 1), (12.8, 14, 1), (12.8, -15, 1), (11.6, -22.0), (7.5, -26.6), (3, -30), (-0.6, -34.4, 1),
               (-27, -35.4, 1), (-58, -36.8, 1), (-95, -38.6, 1), (-107.5, -38.4, 1), (-111.8, -36.8), (-113, -32.5, 1)])
panel = slab("R_panel", outl(PANEL), -14.6, 14.6, G, M_RECV, bev=0.7)                    # the flat milled sides stand 1 mm proud
boolean(panel, [slab("c_pbase", outl(BASE), -20, 20, CUT)], "INTERSECT")       # trimmed to the receiver outline along the top
boolean(recv, [panel], "UNION")
boolean(recv, [front("c_rxs", [(-15, -70), (15, -70), (15, 2.5), (14.3, 5.0), (12.6, 7.4), (10.6, 9.2), (7.5, 12.2), (4.0, 13.6), (-4.0, 13.6), (-7.5, 12.2),
                               (-10.6, 9.2), (-12.6, 7.4), (-14.3, 5.0), (-15, 2.5)], -220, 60, CUT)], "INTERSECT")
tangs = [slab("R_tangU", outl(TANG_U), -5.2, 5.2, G, M_RECV, bev=0.5), slab("R_tangL", outl(TANG_L), -6.0, 6.0, G, M_RECV, bev=0.5)]
boolean(recv, tangs, "UNION")
HPIV = (-108.5, -26.0)                                         # hammer screw, as in the photo
HSLOT = SPt(HPIV).buffer(32.0, 48).intersection(zbox(-150, -103.9, -41, 40))
GATE = SPt(-46.4, -16.4).buffer(6.6, 24).union(zbox(-46.4, -18, -23.0, -9.8))             # opening: round rear end, square front
boolean(recv, [barrel_cutter("c_rb", 0.1), cyl_axis("c_rt", (-3, 0, TZ), (25, 0, TZ), TR + 0.1, CUT, None, 40),
               bx("c_boltway", -145, 0.2, -7.7, 7.7, -4.7, 30), bx("c_well", -103.9, 0.2, -7.7, 7.7, -30.5, 0),
               bx("c_under", -84, -1.5, -6.9, 6.9, -60, -28), bx("c_under2", -91, -83, -3.3, 3.3, -60, -28), bx("c_locks", -104.2, -94.9, -10.2, 10.2, -32, 30),
               slab("c_hslot", outl(HSLOT), -4.3, 4.3, CUT), bx("c_tslot", -119, -103.9, -3.2, 3.2, -60, -38),
               slab("c_gate", outl(GATE), -20, -5, CUT), bx("c_gatein", -20.5, -16.2, -12.5, -5, -23.4, -9.4)])      # the second cut lets the gate's hinge end turn
import bmesh                                                   # drop stray points the booleans leave along straight edges: they fan needle triangles over the flats
_bm = bmesh.new(); _bm.from_mesh(recv.data); bmesh.ops.dissolve_limit(_bm, angle_limit=math.radians(0.05), verts=_bm.verts[:], edges=_bm.edges[:]); _bm.to_mesh(recv.data); _bm.free()
bevel_mod(recv, 0.3, 2, 35)
bits = []
for s in (1, -1):                                              # screw and pin heads
    for x, z, r, slot in ((HPIV[0], HPIV[1], 3.0, 35), (-84, -16.6, 3.2, -30), (-84, -25.2, 2.1, None), (-22, 0.0, 1.9, None), (-39, -6.6, 1.7, None), (-7, -29, 3.0, 60)):
        h = lathe_axis("Scr%+d_%d_%d" % (s, x, z), [(0, 0.01), (0, r), (0.5, r*0.94), (0.75, r*0.6), (0.8, 0.01)], (x, s*14.55, z), (0, s, 0), G, M_BLUE, 24)
        if slot is not None:
            sl = bx("c_ss", x - 0.4, x + 0.4, s*15.15 - 0.35, s*15.15 + 0.35, z - 5, z + 5); rot(sl, (0, 1, 0), slot, (x, 0, z)); boolean(h, [sl])
        bits.append(h)
screws = joinp("Screws", bits)

# ---------------- bolt, locking bolt, hammer, trigger, carrier, loading gate, follower ----------------
bolt = slab("Bolt", [(-94.7, -4.2), (-20, -4.2), (-19, -7.8), (0.0, -7.8), (0.0, 9.3), (-94.7, 9.3)], -7.4, 7.4, G, M_BRIGHT)
boolean(bolt, [front("c_bxs", [(-8, -20), (8, -20), (8, 5.5), (6.2, 8.2), (3.0, 9.35), (-3.0, 9.35), (-6.2, 8.2), (-8, 5.5)], -120, 20, CUT)], "INTERSECT")
boolean(bolt, [bx("c_bex", -62, -2.0, -2.2, 2.2, 8.5, 12), bx("c_bface", -1.4, 1, -6.5, 6.5, -6.5, 6.5), bx("c_bham", -96, -20.5, -4.4, 4.4, -6, 0.6)])      # extractor slot on top, recessed face, channel over the cocked hammer
extr = slab("B_extr", [(-61.5, 7.6), (-2.4, 7.6), (-2.4, 8.9), (-5, 9.5), (-61.5, 9.5)], -1.9, 1.9, G, M_BLUE, bev=0.2)
hb["triangulate"]([bolt]); bevel_mod(bolt, 0.35, 2, 35, apply=True)                     # real triangles first: the slotted underside is a concave face
bolt = joinp("Bolt", [bolt, extr])
lockb = slab("LockingBolt", [(-104.0, -18), (-95.1, -18), (-95.1, 8.0), (-104.0, 8.0)], -9.9, 9.9, G, M_BRIGHT, bev=0.4)
fpin = lathe_axis("L_pin", [(0, 0.01), (0, 2.2), (0.35, 2.0), (0.4, 0.01)], (-103.95, 0, 1.0), (-1, 0, 0), G, M_BLUE, 20)
lockb = joinp("LockingBolt", [lockb, fpin])
HAM = curve([(-104.6, 5.6, 1), (-104.6, -8, 1), (-106, -16), (-104.5, -24), (-105.2, -29), (-109, -30.5), (-112.6, -28.5), (-114.5, -22.5), (-121, -18), (-129, -14.5),
             (-133.2, -11.6), (-133.6, -8.6), (-130.8, -4.4), (-126.5, -0.4), (-122, 2.6), (-118.2, 4.2), (-117.6, 7), (-119.4, 11.4), (-121.7, 15.6), (-120.9, 17.1), (-118.6, 16.2), (-113.6, 10.4), (-108.5, 7.2)])
hammer = slab("Hammer", outl(HAM), -3.9, 3.9, G, M_BLUE, bev=0.6)
kn = []
for i in range(5):
    k_ = bx("c_kn%d" % i, -121.5 + 1.5*i, -121.0 + 1.5*i, -5, 5, 17.4 - 1.75*i - 1.2, 17.4 - 1.75*i + 1.6); rot(k_, (0, 1, 0), 48, (-121.2 + 1.5*i, 0, 17.4 - 1.75*i)); kn.append(k_)
boolean(hammer, kn)
TRIG = curve([(-116, -41, 1), (-106, -41, 1), (-107.2, -47), (-109.8, -53.5), (-110.5, -61), (-109.3, -68), (-105.9, -74.2), (-106.3, -76.2), (-108.4, -75.6),
              (-111.8, -71.5), (-113.9, -66), (-114.7, -60), (-114.4, -54.5), (-117, -49)])
trigger = slab("Trigger", outl(TRIG), -2.9, 2.9, G, M_BLUE, bev=0.8, res=3)
cs = [(-7.4, -15)] + [(-7.4, -24.5), (-6.0, -26), (6.0, -26), (7.4, -24.5), (7.4, -15), (6.7, -15)] + \
     [(6.7*math.cos(math.radians(a)), TZ + 6.7*math.sin(math.radians(a))) for a in range(0, -181, -15)] + [(-6.7, -15)]
carrier = front("Carrier", cs, -64.0, -3.0, G, M_BRIGHT)
boolean(carrier, [bx("c_cgate", -57, -14, -9, -2.4, -23.4, -5)])                              # open on the right, where the loading gate swings in
GP = big_(GATE.buffer(-0.3))
gate = slab("LoadingGate", outl(GP), -14.3, -11.2, G, M_BLUE, bev=0.3)
boolean(gate, [loft("c_gdish", [[(x, -17.6 + ry*math.cos(math.radians(a)), -16.4 + ry*0.98*math.sin(math.radians(a))) for a in range(0, 360, 12)]
                                for x, ry in [(-45.5 + 5.2*(1 - math.cos(math.radians(t))), max(0.05, 5.2*math.sin(math.radians(t)))) for t in range(0, 91, 9)] + [(-14, 5.2)]], CUT)])   # scooped where the cartridge slides in
follower = lathe_axis("MagFollower", [(0, 0.01), (0, 5.0), (1.2, 6.2), (22, 6.2), (22, 0.01)], (22.0, 0, TZ), (1, 0, 0), G, M_BRIGHT, 28)

# ---------------- lever (trigger bow + finger loop) and its link ----------------
LOOP = smooth_poly(poly("loop_hole_s").convex_hull.buffer(-12.5, 32).buffer(12.2, 32), 1.0, 11)      # straight sides and round ends from the traced loop
BOW = curve([(-82.0, -40, 1), (-69.8, -40, 1), (-69.6, -56), (-70.9, -65), (-74.0, -72.0), (-80, -78.9), (-88, -83.8), (-97, -86.4), (-106, -87), (-115, -86.9), (-122, -87.2), (-127, -90),
             (-131.5, -94, 1), (-128.0, -82, 1), (-130.5, -72, 1), (-141.5, -67.5, 1), (-138, -62.6), (-134.2, -59.8), (-130.8, -60.0), (-129.6, -64), (-127.2, -70), (-122.6, -76.6),
             (-117, -80.6), (-110, -82.2), (-99, -82.2), (-91, -79.6), (-85, -74), (-81.5, -67), (-80.2, -58), (-80.0, -49)])
LEV = big_(unary_union([LOOP.buffer(3.4, 24), BOW]).buffer(2.5, 16).buffer(-2.5, 16))
lever = slab("Lever", outl(SP(LEV.exterior).difference(LOOP)), -4.6, 4.6, G, M_RECV, bev=1.5, res=3)
larm = slab("L_arm", [(-82, -47), (-70, -47), (-70.4, -32), (-72.5, -25.5), (-76, -24), (-79.5, -25.5), (-81, -32)], -2.9, 2.9, G, M_RECV, bev=0.5)
boolean(lever, [larm], "UNION")
link = slab("LeverLink", [(-67.2, -40.2), (-58, -37.8), (-27, -36.2), (-3.6, -35.3), (-3.6, -31.3), (-58, -33.4), (-67.2, -35.0)], -6.6, 6.6, G, M_RECV, bev=0.3)
boolean(link, [bx("c_lfork", -70, -47.5, -4.9, 4.9, -60, -20)])                                # forked: the lever works between the prongs

# ---------------- wood ----------------
STOCK = smooth_poly(poly("stock_s"), 1.0, 9)
BUTT = curve([(-449.5, -48.3, 1), (-452.9, -51.6), (-454.5, -59), (-453.9, -70), (-451.4, -84), (-448.6, -98), (-446.4, -111), (-445.2, -125), (-445.0, -139), (-445.1, -149),
              (-443.8, -155.5), (-440.6, -160.2), (-436.0, -161.2, 1), (-430, -220, 1), (0, -220, 1), (0, 60, 1), (-449, 60, 1)])      # the butt's hollow rear edge, drawn clean
STOCK = big_(STOCK.union(STOCK.intersection(zbox(-999, -440, -999, 999)).buffer(0.8)).intersection(BUTT))
def edge_z(x, top):
    """stock outline height at x; straight on past the butt and into the receiver"""
    for lo, hi, a, b in ((-999, -440, -440, -385), (-136, 999, -158, -136)):
        if lo < x < hi:
            za, zb_ = edge_z(a, top), edge_z(b, top); return za + (zb_ - za)*(x - a)/(b - a)
    z_ = STOCK.intersection(zbox(x - 0.01, x + 0.01, -200, 60)).bounds; return z_[3] if top else z_[1]
SX = [-466 + 4*i for i in range(91)]                                                         # -466 .. -106
RX = [i for i, x in enumerate(SX) if i == 0 or x > -424]                                     # no rings across the butt, so the plate edge cuts clean
def even(v, w_): pad = np.concatenate([2*v[0] - v[1:w_//2 + 1][::-1], v, 2*v[-1] - v[-w_//2:-1][::-1]]); return np.convolve(pad, np.ones(w_)/w_, "valid")
ZT, ZB = even(np.array([edge_z(x, True) for x in SX]), 3), even(np.array([edge_z(x, False) for x in SX]), 9)
HALF = [(-470, 20.0), (-400, 19.6), (-330, 18.6), (-270, 16.4), (-230, 14.8), (-190, 14.2), (-150, 14.2), (-106, 14.5)]
NEXP = [(-470, 3.0), (-300, 2.7), (-230, 2.35), (-165, 2.4), (-128, 3.6), (-106, 4.0)]
def stock_ring(x, zt, zb, g=0.0):
    e_ = lerp_tab(NEXP, x); return [(x, y, z) for y, z in superq(lerp_tab(HALF, x) + g, zb - g, zt + g, e_, e_ + 0.2, 56)]
def stock_loft(name, c, mat): return loft(name, [stock_ring(SX[i], ZT[i], ZB[i]) for i in RX], c, mat)
stock = stock_loft("Stock", G, M_WOOD)
boolean(stock, [slab("c_sout", outl(stranslate(BUTT, 4.55, 0)), -40, 40, CUT)], "INTERSECT")
boolean(stock, [slab("c_sbase", outl(BASE.buffer(0.08)), -30, 30, CUT), bx("c_sfr", -118.6, -80, -30, 30, -80, 40),
                slab("c_stu", outl(unary_union([stranslate(TANG_U, 0, d_) for d_ in range(7)]).buffer(0.1)), -5.3, 5.3, CUT),
                slab("c_stl", outl(unary_union([stranslate(TANG_L, 0, -d_) for d_ in range(6)]).buffer(0.1)), -6.1, 6.1, CUT), slab("c_shs", outl(HSLOT), -4.4, 4.4, CUT)])
bevel_mod(stock, 0.4, 2, 50)
butt = stock_loft("ButtPlate", G, M_BLUE)
boolean(butt, [slab("c_bpo", outl(BUTT.difference(stranslate(BUTT, 4.5, 0))), -40, 40, CUT)], "INTERSECT"); bevel_mod(butt, 0.5, 2, 40)
FORE = SP([(19.3, 4.8), (185, 4.4), (203, 2.4), (217, 0.2), (221, -4), (221, -22), (217.5, -28.0), (200, -29.8), (175, -31.2), (110, -32.1), (19.3, -32.4)])
fore = slab("ForeEnd", seg(outl(FORE)), -16, 16, G, M_WOOD, bev=1.5, smooth=SM)
def fsec(hw, zt, zb):
    """fore-end cross-section (y,z): flat-ish sides, full round belly, narrower at the barrel"""
    n = 24; zm = -13.0
    low = [(hw*math.copysign(abs(math.cos(a))**0.85, math.cos(a)), zm - (zm - zb)*abs(math.sin(a))**0.85) for a in [math.pi*i/n for i in range(n + 1)]]
    return [(hw - 2.6, zt), (hw - 0.6, zm + 8)] + low + [(-hw + 0.6, zm + 8), (-hw + 2.6, zt)]
boolean(fore, [loft("c_fsec", [[(x, y, z) for y, z in fsec(hw, 6.0, zb)] for x, hw, zb in ((10, 15.4, -32.5), (120, 15.0, -32.1), (200, 13.4, -29.8), (230, 12.8, -28.8))], CUT)], "INTERSECT")
boolean(fore, [barrel_cutter("c_fb", 0.25), cyl_axis("c_ft", (10, 0, TZ), (240, 0, TZ), TR + 0.2, CUT, None, 40)])

# ---------------- bands and sights ----------------
SEC = unary_union([SP(fsec(13.8, 4.2, -30.3)), SPt(0, 0).buffer(bar_r(193), 24)]).buffer(1.2).buffer(-1.2)
band1 = front("Band_rear", [ring(SEC.buffer(1.5, 16).difference(SEC.buffer(0.1, 16)))], 191.5, 200.5, G, M_BLUE, bev=0.35)
F1, F2 = SPt(0, 0).buffer(bar_r(450) + 1.6, 24), SPt(0, TZ).buffer(TR + 1.6, 24)
band2 = front("Band_front", [ring(unary_union([F1, F2, sbox(-3.6, TZ, 3.6, 0)]).buffer(1.0).buffer(-1.0))], 445.0, 457.5, G, M_BLUE, bev=0.8)
boolean(band2, [barrel_cutter("c_b2b", 0.04), cyl_axis("c_b2t", (430, 0, TZ), (470, 0, TZ), TR + 0.04, CUT, None, 40)])
bscr = cyl_axis("Band_screw", (451, -5.2, -8.8), (451, 5.2, -8.8), 1.9, G, M_BLUE, 20)
ramp = slab("FS_ramp", [(457.6, 3), (457.6, 7.6), (470, 10.3), (499.6, 10.3), (501.5, 6.5), (501.5, 3)], -3.6, 3.6, G, M_BLUE, bev=0.3)
boolean(ramp, [barrel_cutter("c_frb", 0.03)])
arc = lambda r, n=16: [(r*math.cos(math.pi*i/n), 16.3 + r*math.sin(math.pi*i/n)) for i in range(n + 1)]
hood = front("FS_hood", [arc(6.0) + [(-6.0, 9.4), (-3.6, 9.4), (-3.6, 10.35), (-4.9, 10.35)] + arc(4.9)[::-1] + [(4.9, 10.35), (3.6, 10.35), (3.6, 9.4), (6.0, 9.4)]],
             472.0, 499.0, G, M_BLUE)
FSZ = 19.0
blade = slab("FS_blade", [(481, 10.2), (492, 10.2), (491, FSZ - 0.4), (487, FSZ - 0.4)], -0.8, 0.8, G, M_BLUE)
bead = lathe_axis("FS_bead", [(0, 0.01), (0.3, 0.7), (0.9, 1.0), (2.2, 1.0), (2.2, 0.01)], (486.0, 0, FSZ - 1.0), (1, 0, 0), G, M_BEAD, 16)
RSZ = 18.2
horn = SP([(-8.5, 9.5), (8.5, 9.5), (8.5, 13.5), (8.0, 19.6), (6.6, 21.3), (5.2, 21.1), (3.9, 19.9), (2.2, 19.2), (0.75, 19.2), (0.75, RSZ), (-0.75, RSZ), (-0.75, 19.2),
           (-2.2, 19.2), (-3.9, 19.9), (-5.2, 21.1), (-6.6, 21.3), (-8.0, 19.6), (-8.5, 13.5)])
rs1 = front("RS_horn", [outl(horn)], 54.6, 57.4, G, M_BLUE)
rs2 = slab("RS_leaf", [(57.3, 9), (57.3, 15.6), (64, 14.2), (79.5, 12.2), (79.5, 9)], -4.6, 4.6, G, M_BLUE, bev=0.3)
rs3 = slab("RS_elev", [(65, 12), (65, 15.2), (69, 16.2), (76, 16.2), (76, 12)], -1.4, 1.4, G, M_BLUE, bev=0.2)
for o_ in (rs1, rs2): boolean(o_, [barrel_cutter("c_" + o_.name, 0.03)])
front_parts = joinp("FrontParts", [tube, band1, band2, bscr])
sights = joinp("Sights", [ramp, hood, blade, bead, rs1, rs2, rs3])

# ---------------- .30-30 round and casing (loose meshes) ----------------
brass = plain_mat("Lever_Brass", (0.80, 0.58, 0.28), 1.0, 0.28); copper = plain_mat("Lever_Copper", (0.72, 0.36, 0.20), 1.0, 0.32)
CASE = [(0, 0.01), (0, 6.2), (0.25, 6.43), (1.5, 6.43), (1.6, 5.35), (36.6, 5.1), (40.3, 4.2), (51.8, 4.19)]
rnd = joinp("Round_3030", [hb["lathe"]("Round_3030", CASE + [(51.8, 0.01)], G, brass, 32),
                           hb["lathe"]("R_bullet", [(51.7, 0.01), (51.7, 3.91), (56.5, 3.85), (61.0, 3.1), (63.6, 2.1), (64.6, 1.2), (64.8, 0.01)], G, copper, 32)])
cas = hb["lathe"]("Casing_3030", CASE + [(51.8, 3.92), (40.0, 3.92), (40.0, 0.01)], G, brass, 32)
for o in (rnd, cas): o.hide_render = True

# ---------------- bones ----------------
def P(x, y, z): return (round(x*MM, 6), round(y*MM, 6), round(z*MM, 6))
BONES = [
    ("Root", P(0, 0, 0), None, (1, 0, 0)),
    ("Bolt", P(0, 0, 0), "Root", (1, 0, 0)),
    ("Lever", P(-76, 0, -37), "Root", (0, 1, 0)),
    ("LeverLink", P(-7, 0, -29), "Root", (0, 1, 0)),
    ("LockingBolt", P(-99.5, 0, -5), "Root", (0, 0, 1)),
    ("Hammer", P(HPIV[0], 0, HPIV[1]), "Root", (0, 1, 0)),
    ("Trigger", P(-111, 0, -43.5), "Root", (0, 1, 0)),
    ("Carrier", P(-62, 0, -24), "Root", (0, 1, 0)),
    ("LoadingGate", P(-18.4, -13.4, -16.4), "Root", (0, 0, 1)),
    ("MagFollower", P(22, 0, TZ), "Root", (1, 0, 0)),
    ("Muzzle", P(508, 0, 0), "Root", (1, 0, 0)),
    ("Chamber", P(26, 0, 0), "Root", (1, 0, 0)),
    ("EjectionPort", P(-30, 0, 10), "Root", (0, 0, 1)),
    ("SightRear", P(56, 0, RSZ), "Root", (1, 0, 0)),
    ("SightFront", P(487, 0, FSZ), "Root", (1, 0, 0)),
    ("MagWell", P(-36, -14.6, -16.4), "Root", (1, 0, 0)),
    ("GripHand", P(-165, 0, -44), "Root", (1, 0, 0)),
    ("SupportHand", P(120, 0, -14), "Root", (1, 0, 0)),
    ("Shoulder", P(-450, 0, -102), "Root", (-1, 0, 0)),
]
PART_BONE = {"Barrel": "Root", "Receiver": "Root", "Screws": "Root", "Stock": "Root", "ForeEnd": "Root", "ButtPlate": "Root", "FrontParts": "Root", "Sights": "Root",
             "Bolt": "Bolt", "Lever": "Lever", "LeverLink": "LeverLink", "LockingBolt": "LockingBolt", "Hammer": "Hammer", "Trigger": "Trigger",
             "Carrier": "Carrier", "LoadingGate": "LoadingGate", "MagFollower": "MagFollower"}
for n in list(PART_BONE) + ["Round_3030", "Casing_3030"]:         # parts with big flat faces get crisp edges, or thin triangles smear the shading
    finish(bpy.data.objects[n], 18 if n in ("Receiver", "LoadingGate", "Bolt", "LeverLink", "LockingBolt") else 35)
bpy.data.collections["_cutters"].hide_render = True
bpy.context.view_layer.layer_collection.children["_cutters"].hide_viewport = True
for o in bpy.data.collections["_cutters"].objects: o.hide_render = True
RESULT = {n: len(bpy.data.objects[n].data.polygons) for n in PART_BONE}
bpy.app.driver_namespace["rig_Rifle_Lever"] = {"bones": BONES, "part_bone": PART_BONE}
