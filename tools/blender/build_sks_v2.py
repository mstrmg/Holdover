# SKS-style semi-automatic carbine (GunId Rifle_SKS), built 2026-12-10 from a public-domain Armémuseum right-side photo
# at true size (1020 mm long, 520 mm barrel, 7.62x39, fixed 10-round magazine that hinges open at the front, tilting
# bolt in a bolt carrier, folding blade bayonet). Red-brown lacquered stock, blued steel, bright carrier and bolt.
# No stamps or markings from real rifles. Run after holdover_lib.py and holdover_lib2.py with FRAME_JSON = sks_frame.json
# (trace_sks.py). Gun space: X forward from the bolt face, Y left, Z up from the bore axis, millimetres.
# The stock, trigger guard, magazine and bayonet outlines are drawn from the photo on a 10 mm grid (the photo's dark
# lacquer and shadows make their traced edges ragged); the traced sights and the photo compare check them.
import bpy, json, math
from mathutils import Vector, Matrix
globals().update(bpy.app.driver_namespace["hb"]); globals().update(bpy.app.driver_namespace["hb2"]); hb = bpy.app.driver_namespace["hb"]
from shapely.geometry import Polygon as SP, Point as SPt, LinearRing as SLR, box as sbox
from shapely.ops import unary_union
FR = json.load(open(FRAME_JSON))
G = coll("SKS")
CUT = coll("_cutters")
SM = 2
def poly(key, holes=True):
    p = FR[key][0]; return SP(p["outer"], p["holes"] if holes else [])
def big_(P): return P if P.geom_type == "Polygon" else max([q for q in P.geoms if q.geom_type == "Polygon"], key=lambda q: q.area)
def outl(P, keep_holes=True):
    P = big_(P); return {"outer": list(P.exterior.coords)[:-1], "holes": [list(h.coords)[:-1] for h in P.interiors] if keep_holes else []}
def seg(polys, L=1.5):
    def ring(r):
        rr = SLR([tuple(v) for v in r]).segmentize(L); return [tuple(v) for v in list(rr.coords)[:-1]]
    if isinstance(polys, dict): polys = [polys]
    if polys and not isinstance(polys[0], dict): return ring(polys)
    return [{"outer": ring(p["outer"]), "holes": [ring(h) for h in p.get("holes", [])]} for p in polys]
def zbox(x0, x1, z0, z1): return sbox(x0, z0, x1, z1)
def smooth_poly(P, step=1.5, win=9):
    import numpy as np
    P = big_(P); a = np.array(SLR(P.exterior.coords).segmentize(step).coords)[:-1]
    k = np.ones(win)/win; h = win//2
    pad = np.concatenate([a[-h:], a, a[:h]])
    sm = np.stack([np.convolve(pad[:, i], k, "valid") for i in range(2)], 1)
    return big_(SP(sm).buffer(0)).simplify(0.08)
def ring_yz(hw, z0, z1, r, n=6): return rounded_rect_yz(2*hw, z1 - z0, r, 0, (z0 + z1)/2, n)
def circ(cy, cz, r, n=40): return [(cy + r*math.cos(2*math.pi*i/n), cz + r*math.sin(2*math.pi*i/n)) for i in range(n)]

# ---------------- materials ----------------
M_WOOD = wood2("SKS_Wood", (0.36, 0.10, 0.025), (0.27, 0.07, 0.016), (0.16, 0.04, 0.009), 0.36, along="X", ring_mm=6.0)
M_BLUE = worn("SKS_Blued", (0.032, 0.034, 0.04), 0.3, 0.42, (0.40, 0.40, 0.42), 0.8, 0.30, edge=0.6, scratch=0.5)
M_BRIGHT = worn("SKS_Bright", (0.42, 0.41, 0.38), 0.85, 0.30, (0.62, 0.62, 0.60), 0.9, 0.24, edge=0.3, scratch=0.6)   # carrier, bolt
M_CHROME = worn("SKS_BladeChrome", (0.62, 0.62, 0.63), 0.9, 0.22, (0.75, 0.75, 0.76), 1.0, 0.18, edge=0.2, scratch=0.5)
M_BORE = plain_mat("SKS_Bore", (0.012, 0.012, 0.012), 0.9, 0.5)

# ---------------- barrel, gas system, front sight, cleaning rod ----------------
BARREL_PROF = [(0.5, 14.5), (22, 14.5), (23, 12.0), (60, 10.0), (240, 8.6), (318, 8.2), (340, 7.2), (455, 7.0), (505, 7.0), (505.1, 7.9), (519.5, 7.9)]
barrel = lathe_axis("Barrel", [(0.5, 0.01)] + BARREL_PROF + [(520, 7.5), (520, 0.01)], (0, 0, 0), (1, 0, 0), G, M_BLUE, 40)
def barrel_cutter(name, extra):
    return lathe_axis(name, [(-1, 0.01), (-1, 14.5 + extra)] + [(x, r + extra) for x, r in BARREL_PROF] + [(521, 7.9 + extra), (521, 0.01)], (0, 0, 0), (1, 0, 0), CUT, None, 40)
bore = cyl_axis("c_bore", (-2, 0, 0), (525, 0, 0), 3.95, CUT, None, 24)
chamber = lathe_axis("c_chamber", [(0, 0.01), (0, 5.7), (30, 5.0), (32, 4.4), (39, 4.3), (39, 0.01)], (-1, 0, 0), (1, 0, 0), CUT, None, 24)
crown = lathe_axis("c_crown", [(0, 3.95), (0.8, 4.9), (2, 4.9), (2, 0.01), (0, 0.01)], (519.2, 0, 0), (1, 0, 0), CUT, None, 24)
boolean(barrel, [bore, chamber, crown], transfer=True)
barrel.data.materials.append(M_BORE); bi = len(barrel.data.materials) - 1
for p in barrel.data.polygons:
    c = p.center*1000
    if c.x > 60 and math.hypot(c.y, c.z) < 4.2 and abs(p.normal.x) < 0.5: p.material_index = bi
GZ = 15.5                                                    # gas cylinder axis height (top at 21.5 as in the photo)
gtube = lathe_axis("GasTube", [(0, 0.01), (0, 6.0), (166, 6.0), (168, 6.8), (170, 0.01)], (150.0, 0, GZ), (1, 0, 0), G, M_BLUE, 32)
gblock_P = unary_union([SP(circ(0, 0, 10.0)), SP(circ(0, GZ, 8.6)), sbox(-8.0, 0, 8.0, GZ)])
gblock = front("GasBlock", seg(list(gblock_P.exterior.coords)[:-1], 1.0), 318.0, 338.0, G, M_BLUE)
boolean(gblock, [barrel_cutter("c_gbb", 0.05), cyl_axis("c_gbt", (300, 0, GZ), (330, 0, GZ), 6.05, CUT, None, 32)])
bevel_mod(gblock, 0.6, 2, 35, apply=True)
# front sight: base ring on the barrel, a tower, and a round hood (a short tube along the bore with side holes) around
# the post, as on the photo; the traced outline only guides the sizes
fring = lathe_axis("FS_ring", [(0, 9.5), (50, 9.5)], (455.0, 0, 0), (1, 0, 0), G, M_BLUE, 40)
ftower = slab("FS_tower", [(484.5, 6.0), (503.5, 6.0), (503.5, 24.5), (484.5, 24.5)], -4.5, 4.5, G, M_BLUE, bev=1.0)
fhood = lathe_axis("FS_hood", [(0, 6.3), (0, 7.6), (18, 7.6), (18, 6.3), (0, 6.3)], (485.0, 0, 30.0), (1, 0, 0), G, M_BLUE, 40)
fring = boolean(fring, [ftower, fhood], "UNION")
boolean(fring, [barrel_cutter("c_fsb", 0.05), cyl_axis("c_fshole", (494, -12, 30.0), (494, 12, 30.0), 3.8, CUT, None, 32),
                cyl_axis("c_fshin", (480, 0, 30.0), (510, 0, 30.0), 6.2, CUT, None, 40),
                hb["box"]("c_fspost", 491.6, 496.4, -1.2, 1.2, 20, 25.5, CUT),
                cyl_axis("c_rodfs", (440, 0, -10.5), (520, 0, -10.5), 2.5, CUT, None, 16)])
fpost = slab("FS_post", [(492.0, 20.5), (496.0, 20.5), (495.4, 25.0), (492.6, 25.0)], -1.0, 1.0, G, M_BLUE, bev=0.2)
rod = lathe_axis("CleaningRod", [(0, 0.01), (0, 2.3), (262, 2.3), (262.5, 3.0), (268, 3.0), (268.5, 0.01)], (240, 0, -10.5), (1, 0, 0), G, M_BLUE, 16)

# ---------------- receiver, cover, rear sight ----------------
recv = hb["box"]("Receiver", -219, 23, -12.5, 12.5, -17.0, 1.0, G, M_BLUE)
boolean(recv, [hb["box"]("c_port", -63, 3, -20, -6.0, -9.0, 3.0, CUT),                 # ejection port (right)
               hb["box"]("c_carr", -112, 3, -9.6, 9.6, -6.0, 5.0, CUT),                 # carrier / bolt way
               hb["box"]("c_well", -62, 19, -10.0, 10.0, -30, -5.0, CUT),               # magazine opening
               barrel_cutter("c_rcb", 0.05)])
bevel_mod(recv, 0.5, 2, 35, apply=True)
cover = front("Cover", [ring_yz(12.2, 0.6, 13.1, 5.5)], -219.0, -108.0, G, M_BLUE)
boolean(cover, [front("c_covin", [ring_yz(10.8, -1, 11.6, 4.5)], -230, -100, CUT)])
bevel_mod(cover, 0.5, 2, 35, apply=True)
latch = hb["box"]("TakedownLatch", -226, -217, -6, 6, -14, -4, G, M_BLUE)
RS = poly("rsight_s", False)
rbase = slab("RS_base", outl(RS.intersection(zbox(15, 95, 0, 15.5)), False), -10.0, 10.0, G, M_BLUE, bev=0.6)
boolean(rbase, [barrel_cutter("c_rsb", 0.05)])
rleaf = slab("RS_leaf", outl(RS.intersection(zbox(15, 95, 15.2, 30)).buffer(0.01), False), -6.0, 6.0, G, M_BLUE, bev=0.3)
boolean(rleaf, [hb["box"]("c_rnotch", 15, 32, -0.85, 0.85, 20.8, 30, CUT)])
recv = joinp("Receiver", [recv, cover, latch])
sights = joinp("Sights", [rbase, rleaf, fring, fpost])
front_parts = joinp("FrontParts", [gtube, gblock, rod])

# ---------------- bolt carrier (with charging handle) and bolt ----------------
carrier = front("BoltCarrier", [ring_yz(9.0, 1.5, 13.8, 4.0)], -107.5, -2.0, G, M_BRIGHT)
bevel_mod(carrier, 0.5, 2, 35, apply=True)
c_arm = cyl_axis("Carr_arm", (-5.0, -8.5, 10.0), (-5.0, -17.5, 10.0), 3.0, G, M_BRIGHT, 20)
c_knob = lathe_axis("Carr_knob", [(0, 3.0), (0.6, 6.2), (7.0, 6.4), (8.0, 5.4), (8.4, 0.01)], (-5.0, -17.0, 10.0), (0, -1, 0), G, M_BRIGHT, 28)
carrier = joinp("BoltCarrier", [carrier, c_arm, c_knob])
bolt = hb["box"]("Bolt", -60.0, -0.5, -7.5, 7.5, -8.6, 1.2, G, M_BRIGHT)
bevel_mod(bolt, 0.6, 2, 35, apply=True)

# ---------------- stock, upper handguard, band ----------------
STK = [(-500, -47), (-460, -43), (-400, -40), (-330, -36.5), (-315, -38), (-300, -43.5), (-280, -45), (-262, -42), (-245, -35), (-230, -26),
       (-219, -19), (-219, -10), (-110, -10), (-62, -12), (18, -12), (22, -3), (80, -1.5), (232, 1.0), (236, -2), (236, -36), (232, -39),
       (200, -41.5), (150, -43.5), (118, -44.8), (76, -46), (10, -50.3), (-64, -59), (-131, -60.2), (-170, -62), (-200, -65), (-217, -69), (-229, -73), (-258, -88),
       (-281, -110), (-300, -117), (-350, -130), (-400, -142), (-460, -155), (-487, -160), (-491, -157), (-496, -100)]
STOCK = smooth_poly(SP(STK), 1.2, 5)
BP_P = STOCK.difference(SP([(x + 5.0, z) for x, z in STOCK.exterior.coords])).intersection(zbox(-999, -470, -999, 999))   # steel butt plate
wood_P = STOCK.difference(BP_P.buffer(0.05))
stock = slab("Stock", seg(outl(wood_P, False)), -20.0, 20.0, G, M_WOOD, bev=4.5, smooth=SM)
TAPER = [(-520, 19.5), (-330, 18.5), (-270, 14.5), (-210, 16.5), (-100, 17.0), (20, 17.0), (100, 16.0), (240, 15.0)]
boolean(stock, [plan("c_stp", [(x, -w) for x, w in TAPER] + [(x, w) for x, w in reversed(TAPER)], -200, 60, CUT)], "INTERSECT")
# guard loop and trigger-group bottom plate (read off the photo: X = -230 + px*0.21875 on the action grid)
G_OUT = [(-192, -56), (-62, -56), (-62, -61.5), (-130, -62), (-131, -73), (-134, -88), (-140, -92), (-171, -94.5), (-184, -91), (-188, -85), (-190, -70)]
G_IN = [(-184, -66.5), (-138, -66.5), (-137.5, -80), (-140.5, -86.5), (-147, -88.5), (-176, -89), (-181, -84.5), (-183.5, -76)]
GUARD_P = smooth_poly(SP(G_OUT), 0.8, 3).difference(smooth_poly(SP(G_IN), 0.8, 5))
MAGP = smooth_poly(SP([(-61, -52), (12, -52), (12, -59), (2, -62.5), (-33, -88), (-57, -88.5), (-61, -85)]), 0.8, 3)
MAG_EXT = MAGP.union(zbox(-59, 10, -56, -17.5))
scuts = [barrel_cutter("c_bch", 0.4), hb["box"]("c_rinl", -221, 24, -12.9, 12.9, -17.4, 30, CUT),
         slab("c_ginl", outl(SP(G_OUT).buffer(0.3), False), -5.4, 5.4, CUT),
         slab("c_minl", outl(MAG_EXT.buffer(0.3), False), -12.0, 12.0, CUT),
         hb["box"]("c_hamcav", -160, -126, -5.0, 5.0, -58, -17, CUT),
         hb["box"]("c_trinl", -176, -158, -3.4, 3.4, -66, -40, CUT), hb["box"]("c_sfinl", -196, -184, -2.9, 2.9, -66, -40, CUT),
         cyl_axis("c_rodch", (230, 0, -10.5), (245, 0, -10.5), 2.6, CUT, None, 16),
         slab("c_blslot", [(236, -18), (250, -18), (250, -46), (236, -46)], -2.4, 2.4, CUT)]
for s in (1, -1):
    scuts.append(slab("c_fg%+d" % s, [(50, -14.5), (118, -14.5), (118, -23.0), (50, -23.0)], *((14.5, 30) if s > 0 else (-30, -14.5)), CUT, smooth=3))
boolean(stock, scuts)
UHG = [(91.5, 3), (93, 17), (99, 20.5), (226, 21.5), (231, 19), (231, 3)]
uhg = slab("UpperHG", seg(UHG), -12.0, 12.0, G, M_WOOD, bev=1.5, smooth=SM)
boolean(uhg, [front("c_uhx", [(math.cos(math.radians(a))*11.6, 10.0 + math.sin(math.radians(a))*11.6) for a in range(0, 181, 10)] +
                   [(-11.6, 0), (11.6, 0)], 60, 260, CUT)], "INTERSECT")
boolean(uhg, [cyl_axis("c_uhgt", (60, 0, GZ), (260, 0, GZ), 6.4, CUT, None, 32), barrel_cutter("c_uhb", 0.4)] +
             [hb["box"]("c_vent%d" % i, 120 + 26*i, 134 + 26*i, -20, 20, 0, 6.5, CUT) for i in range(4)])
band = front("Band", [{"outer": ring_yz(16.0, -40.0, 22.5, 5.0), "holes": [ring_yz(15.05, -39.05, 21.6, 4.2)]}], 228.0, 237.0, G, M_BLUE)
for o_, c_name in ((stock, "c_bandS"), (uhg, "c_bandU")):
    boolean(o_, [front(c_name, [{"outer": ring_yz(16.05, -40.05, 22.55, 5.0), "holes": [ring_yz(15.0, -39.0, 21.55, 4.2)]}], 227.95, 237.05, CUT)])
bp = slab("ButtPlate", seg(outl(BP_P, False)), -19.6, 19.6, G, M_BLUE, bev=1.2, smooth=SM)
front_parts = joinp("FrontParts", [front_parts, band])

# ---------------- trigger guard, trigger, safety, hammer, magazine, follower ----------------
guard = slab("TriggerGuard", seg(outl(GUARD_P)), -5.0, 5.0, G, M_BLUE, bev=1.0, smooth=SM)
boolean(guard, [hb["box"]("c_gtr", -176, -158, -3.4, 3.4, -66.6, -45, CUT), hb["box"]("c_gsf", -196, -184, -2.9, 2.9, -66, -45, CUT)])
TRIG = [(-160, -52), (-166, -52), (-170, -66), (-173, -75), (-173.5, -84), (-171, -90.5), (-168, -91), (-169, -84), (-168.5, -75), (-166, -67), (-161, -60)]
trigger = slab("Trigger", seg(TRIG, 0.8), -3.0, 3.0, G, M_BLUE, bev=0.6, smooth=1)
safety = slab("Safety", seg([(-194, -50), (-187, -50), (-186, -60), (-189, -66), (-193.5, -64)], 0.8), -2.5, 2.5, G, M_BLUE, bev=0.5, smooth=1)
hammer = slab("Hammer", [(-157, -54), (-141, -54), (-132, -38), (-130, -24), (-136, -22), (-142, -34), (-155, -46)], -3.5, 3.5, G, M_BLUE, bev=0.5)
mag = slab("FloorPlate", seg(outl(MAG_EXT, False)), -11.5, 11.5, G, M_BLUE, bev=1.2, smooth=SM)
boolean(mag, [slab("c_magin", outl(MAG_EXT.buffer(-2.5), False), -9.0, 9.0, CUT)])
follower = hb["box"]("MagFollower", -50, 0, -7.0, 7.0, -25.0, -21.0, G, M_BLUE)

# ---------------- folded bayonet (fixed to the barrel) ----------------
BLADE = [(238, -36), (250, -25), (262, -19.5), (371, -19), (373, -24), (373, -40), (360, -42.5), (300, -44.5), (255, -43), (244, -40)]
blade = slab("Bayo_blade", seg(BLADE, 1.0), -1.8, 1.8, G, M_CHROME, bev=0.6, smooth=SM)
BH = [(372, -19), (445, -19), (450, -23), (450, -34), (440, -37), (412, -38), (412, -58), (408, -62), (388, -62), (385, -57), (385, -40), (372, -38)]
bhandle = slab("Bayo_handle", seg(BH, 1.0), -6.0, 6.0, G, M_BLUE, bev=2.0, smooth=SM)
boolean(bhandle, [cyl_axis("c_bring", (398, -10, -52), (398, 10, -52), 5.0, CUT, None, 24)])
bayonet = joinp("Bayonet", [blade, bhandle])

# ---------------- 10-round stripper clip (loose mesh; rounds are the AK's SM_Round_762x39) ----------------
clip = plan("Clip", [(-1.1, -7.2), (2.9, -7.2), (2.9, -5.6), (2.2, -5.6), (2.2, -6.4), (0.0, -6.4), (0.0, 6.4), (2.2, 6.4), (2.2, 5.6),
                     (2.9, 5.6), (2.9, 7.2), (-1.1, 7.2)], 0.0, 66.0, G, plain_mat("SKS_ClipSteel", (0.05, 0.05, 0.055), 0.3, 0.45))
clip.hide_render = True

# ---------------- bones ----------------
def P(x, y, z): return (round(x*MM, 6), round(y*MM, 6), round(z*MM, 6))
SR_Z = 20.8; FS_Z = 25.0
BONES = [
    ("Root", P(0, 0, 0), None, (1, 0, 0)),
    ("BoltCarrier", P(0, 0, 0), "Root", (1, 0, 0)),
    ("Bolt", P(-1.0, 0, -4.0), "BoltCarrier", (0, 1, 0)),
    ("Hammer", P(-148.0, 0, -50.0), "Root", (0, 1, 0)),
    ("Trigger", P(-163.0, 0, -54.0), "Root", (0, 1, 0)),
    ("Safety", P(-190.5, 0, -52.0), "Root", (0, 1, 0)),
    ("FloorPlate", P(8.0, 0, -56.0), "Root", (0, 1, 0)),
    ("MagFollower", P(-25.0, 0, -23.0), "FloorPlate", (0, 0, 1)),
    ("Muzzle", P(520.0, 0, 0), "Root", (1, 0, 0)),
    ("Chamber", P(20.0, 0, 0), "Root", (1, 0, 0)),
    ("EjectionPort", P(-30.0, -12.5, -4.0), "Root", (0, -1, 0)),
    ("SightRear", P(25.0, 0, SR_Z), "Root", (1, 0, 0)),
    ("SightFront", P(494.0, 0, FS_Z), "Root", (1, 0, 0)),
    ("MagWell", P(-30.0, 0, 6.0), "Root", (0, 0, -1)),
    ("GripHand", P(-228.0, 0, -50.0), "Root", (1, 0, 0)),
    ("SupportHand", P(130.0, 0, -20.0), "Root", (1, 0, 0)),
    ("Shoulder", P(STOCK.bounds[0], 0, -100.0), "Root", (-1, 0, 0)),
]
PART_BONE = {"Barrel": "Root", "Receiver": "Root", "Stock": "Root", "UpperHG": "Root", "ButtPlate": "Root", "Sights": "Root",
             "FrontParts": "Root", "TriggerGuard": "Root", "Bayonet": "Root", "BoltCarrier": "BoltCarrier", "Bolt": "Bolt",
             "Hammer": "Hammer", "Trigger": "Trigger", "Safety": "Safety", "FloorPlate": "FloorPlate", "MagFollower": "MagFollower"}
for n in list(PART_BONE) + ["Clip"]: finish(bpy.data.objects[n], 35)
bpy.data.collections["_cutters"].hide_render = True
bpy.context.view_layer.layer_collection.children["_cutters"].hide_viewport = True
for o in bpy.data.collections["_cutters"].objects: o.hide_render = True
RESULT = {n: len(bpy.data.objects[n].data.polygons) for n in PART_BONE}
bpy.app.driver_namespace["rig_Rifle_SKS"] = {"bones": BONES, "part_bone": PART_BONE}
