# Trace the Mosin-Nagant M1891-style rifle's side outlines from a reference photo into mosin_frame.json (mm, gun space).
# Run with Blender's own Python (numpy; OpenCV, Pillow and shapely from art\tools\pylibs):
#   "C:\Program Files\Blender Foundation\Blender 5.3\5.3\python\bin\python.exe" -I trace_mosin.py
# Photo: Armémuseum "Mosin-Nagant M1891 - Ryssland - AM.032971.jpg" (Wikimedia Commons, public domain), top rifle =
# right side, saved as art\reference\new_guns\mosin_m1891_AM032971.jpg.
# Scale 0.5481 mm/px (1287 mm overall). Origin: bolt face X = 0 (muzzle at X = 800, 800 mm barrel), bore axis Z = 0.
# The rifle lies about 0.34 degrees muzzle-up in the photo (bolt body centre 5 mm below the muzzle centre line), so the
# photo is levelled about the bore before tracing.
import os, sys, json, math
HERE = os.path.dirname(os.path.abspath(__file__))
_REL = os.path.normpath(os.path.join(HERE, "..", ".."))
ART = os.environ.get("HOLDOVER_ART") or (_REL if os.path.normcase(HERE).endswith(os.path.normcase(os.path.join("art", "tools", "v2")))
                                         else r"D:\Claude area\Holdover\art")
sys.path.insert(0, os.path.join(ART, "tools", "pylibs"))
import numpy as np, cv2
from PIL import Image, ImageDraw
from shapely.geometry import Polygon, box
from shapely.ops import unary_union
from shapely import affinity

REF = os.path.join(ART, "reference", "new_guns", "mosin_m1891_AM032971.jpg")
OUT = os.path.join(HERE, "mosin_frame.json")
OVL = os.path.join(ART, "weapons", "rifle_mosin", "renders", "trace_overlay.jpg")
S = 0.5481; OX, OZ = 927.0, 103.5
TILT = math.degrees(math.atan2(5.0, 840.0))        # photo bore line: Z -5 at X -40 up to Z 0 at X 800
PIV = (800.0, 0.0)                                 # level about the muzzle centre

im = np.array(Image.open(REF).convert("RGB")).astype(int)[:460]      # top rifle only
r, g, b = im[..., 0], im[..., 1], im[..., 2]
bg = np.array([203, 207, 206])
diff = np.abs(im - bg).max(-1)
sil = (diff > 38).astype(np.uint8)
sil = cv2.morphologyEx(sil, cv2.MORPH_CLOSE, np.ones((5, 5), np.uint8))
sil = cv2.morphologyEx(sil, cv2.MORPH_OPEN, np.ones((5, 5), np.uint8))
wood = ((r - b > 55) & (r > 95) & (sil > 0)).astype(np.uint8)
wood = cv2.morphologyEx(wood, cv2.MORPH_CLOSE, np.ones((7, 7), np.uint8))
wood = cv2.morphologyEx(wood, cv2.MORPH_OPEN, np.ones((5, 5), np.uint8))
metal = ((sil > 0) & (wood == 0)).astype(np.uint8)
metal = cv2.morphologyEx(metal, cv2.MORPH_OPEN, np.ones((3, 3), np.uint8))

def geom(mask, min_area=4.0, hole_min=8.0):
    cs, hier = cv2.findContours(mask.astype(np.uint8), cv2.RETR_CCOMP, cv2.CHAIN_APPROX_NONE)
    if hier is None: return Polygon()
    hier = hier[0]; polys = []
    conv = lambda cc: [((p[0][0] - OX)*S, (OZ - p[0][1])*S) for p in cc]
    for i, c in enumerate(cs):
        if hier[i][3] != -1 or len(c) < 3: continue
        holes = []; j = hier[i][2]
        while j != -1:
            if len(cs[j]) >= 3 and Polygon(conv(cs[j])).area > hole_min: holes.append(conv(cs[j]))
            j = hier[j][0]
        p = Polygon(conv(c), holes).buffer(0)
        if p.area > min_area: polys.append(p)
    return affinity.rotate(unary_union(polys), -TILT, origin=PIV)

def biggest(gm):
    if gm.geom_type == "Polygon": return gm
    return max([q for q in getattr(gm, "geoms", []) if q.geom_type == "Polygon"], key=lambda q: q.area)

def clean(gm, rr=0.6, simp=0.35, keep_holes=False):
    q = biggest(gm)
    if not keep_holes: q = Polygon(q.exterior)
    q = q.buffer(rr, join_style=1).buffer(-2*rr, join_style=1).buffer(rr, join_style=1)
    return biggest(q).simplify(simp)

def to_list(gm):
    if gm.is_empty: return []
    out = []
    for p in (list(gm.geoms) if hasattr(gm, "geoms") else [gm]):
        if p.geom_type != "Polygon" or p.area < 0.5: continue
        out.append({"outer": [[round(x, 2), round(z, 2)] for x, z in list(p.exterior.coords)[:-1]],
                    "holes": [[[round(x, 2), round(z, 2)] for x, z in list(h.coords)[:-1]] for h in p.interiors]})
    return out

ALL = geom(sil); WOOD = geom(wood); METAL = geom(metal)
B = box
d = {}
d["all_s"] = to_list(clean(ALL, 0.8))
# stock: all wood behind the nose cap except the upper handguard (separate piece above the bore, X 226..655)
UHG_BOX = B(224, 0.6, 662, 30)
d["uhg_s"] = to_list(clean(WOOD.intersection(UHG_BOX), 0.8))
# the barrel bands hide the wood under them: bridge the stock across them before keeping the biggest piece
SW = unary_union([WOOD, ALL.intersection(B(214, -40, 232, 0.5)), ALL.intersection(B(652, -40, 670, 0.5))])
d["stock_s"] = to_list(clean(SW.difference(UHG_BOX).intersection(B(-520, -200, 684, 30)), 1.2))
d["guard_s"] = to_list(clean(ALL.intersection(B(-160, -110, 32, -44)).difference(WOOD.buffer(0.6)), 0.5, keep_holes=True))
d["rsight_s"] = to_list(clean(METAL.intersection(B(104, 1.5, 182, 22)), 0.3, 0.2))
d["fsight_s"] = to_list(clean(METAL.intersection(B(754, 6.5, 780, 22)), 0.25, 0.15))
d["butt_s"] = to_list(clean(ALL.intersection(B(-495, -170, -478, -50)), 0.3))
d["_scale"] = {"mm_per_px": S, "origin_px": [OX, OZ], "tilt_deg": round(TILT, 3), "photo": os.path.basename(REF)}
for k, v in d.items():
    if k.startswith("_") or not v: print(k, v); continue
    P = Polygon(v[0]["outer"]); print(k, round(P.area), [round(c, 1) for c in P.bounds], len(v[0]["outer"]))
json.dump({k: v for k, v in d.items() if k not in ("all_s", "butt_s")}, open(OUT, "w"), separators=(",", ":"))   # the builder does not read all_s / butt_s
print("wrote", OUT)

os.makedirs(os.path.dirname(OVL), exist_ok=True)
pic = Image.open(REF).convert("RGB").crop((0, 0, 2450, 460)); dr = ImageDraw.Draw(pic)
cols = {"all_s": (255, 255, 255), "stock_s": (255, 0, 0), "uhg_s": (0, 160, 255), "guard_s": (0, 255, 0), "rsight_s": (255, 0, 255),
        "fsight_s": (255, 0, 255), "butt_s": (255, 255, 0)}
def px(x, z):
    x, z = affinity.rotate(Polygon([(x, z), (x + 0.001, z), (x, z + 0.001)]), TILT, origin=PIV).exterior.coords[0]
    return (OX + x/S, OZ - z/S)
for k, c in cols.items():
    for p in d[k]:
        for ring in [p["outer"]] + p["holes"]:
            dr.line([px(*v) for v in ring + ring[:1]], fill=c, width=2)
pic.save(OVL, quality=90)
print("overlay", OVL)
