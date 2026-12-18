# Trace the SKS-style carbine's side outlines from a reference photo into sks_frame.json (mm, gun space).
# Run with Blender's own Python (numpy; OpenCV, Pillow and shapely from art\tools\pylibs):
#   "C:\Program Files\Blender Foundation\Blender 5.3\5.3\python\bin\python.exe" -I trace_sks.py
# Photo: Armémuseum "SKS - Ryssland - AM.045810.jpg" (Wikimedia Commons, public domain), top carbine = right side,
# saved as art\reference\new_guns\sks_AM045810.jpg. Scale 0.5274 mm/px (1020 mm overall). Origin: bolt face X = 0
# (muzzle at X = 520, 520 mm barrel), bore axis Z = 0 (muzzle centre, y = 106 px). The carbine lies level in the photo.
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

REF = os.path.join(ART, "reference", "new_guns", "sks_AM045810.jpg")
OUT = os.path.join(HERE, "sks_frame.json")
OVL = os.path.join(ART, "weapons", "rifle_sks", "renders", "trace_overlay.jpg")
S = 0.5274; OX, OZ = 1006.0, 106.0
TILT = 0.0; PIV = (520.0, 0.0)

im = np.array(Image.open(REF).convert("RGB")).astype(int)[:440]      # top carbine only
r, g, b = im[..., 0], im[..., 1], im[..., 2]
bg = np.array([197, 195, 184])
diff = np.abs(im - bg).max(-1)
sil = (diff > 40).astype(np.uint8)
sil = cv2.morphologyEx(sil, cv2.MORPH_CLOSE, np.ones((5, 5), np.uint8))
sil = cv2.morphologyEx(sil, cv2.MORPH_OPEN, np.ones((5, 5), np.uint8))
wood = ((r - b > 45) & (r > 1.3*g) & (r > 70) & (sil > 0)).astype(np.uint8)          # red-brown lacquered wood, not the bright bolt carrier
wood = cv2.morphologyEx(wood, cv2.MORPH_CLOSE, np.ones((9, 9), np.uint8))
wood = cv2.morphologyEx(wood, cv2.MORPH_OPEN, np.ones((5, 5), np.uint8))
white = ((im.min(-1) > 175) & (im.max(-1) - im.min(-1) < 40) & (sil > 0)).astype(np.uint8)   # chromed bayonet blade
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

ALL = geom(sil); WOOD = geom(wood); METAL = geom(metal); WHITE = geom(white)
B = box
d = {}
d["all_s"] = to_list(clean(ALL, 0.8))
UHG_BOX = B(80, 1.0, 242, 30)
d["uhg_s"] = to_list(clean(WOOD.intersection(UHG_BOX), 0.8))
d["stock_s"] = to_list(clean(WOOD.difference(UHG_BOX).intersection(B(-520, -200, 242, 30)), 1.2))
d["rsight_s"] = to_list(clean(METAL.intersection(B(18, 4, 90, 32)), 0.3, 0.2))
d["fsight_s"] = to_list(clean(METAL.intersection(B(470, 8.5, 508, 45)), 0.3, 0.2, keep_holes=True))
d["blade_s"] = to_list(clean(ALL.intersection(B(236, -46, 372, -18)), 0.4))
d["bayo_s"] = to_list(clean(METAL.intersection(B(362, -62, 450, -16)), 0.5))
d["_scale"] = {"mm_per_px": S, "origin_px": [OX, OZ], "tilt_deg": round(TILT, 3), "photo": os.path.basename(REF)}
for k, v in d.items():
    if k.startswith("_") or not v: print(k, v); continue
    P = Polygon(v[0]["outer"]); print(k, round(P.area), [round(c, 1) for c in P.bounds], len(v[0]["outer"]))
json.dump({k: d[k] for k in ("rsight_s", "_scale")}, open(OUT, "w"), separators=(",", ":"))   # build_sks_v2.py only reads the rear sight; the other outlines are drawn there
print("wrote", OUT)

os.makedirs(os.path.dirname(OVL), exist_ok=True)
pic = Image.open(REF).convert("RGB").crop((0, 0, 2050, 440)); dr = ImageDraw.Draw(pic)
cols = {"all_s": (255, 255, 255), "stock_s": (255, 0, 0), "uhg_s": (0, 160, 255), "rsight_s": (255, 0, 255), "fsight_s": (255, 0, 255),
        "blade_s": (255, 255, 0), "bayo_s": (0, 255, 0)}
def px(x, z):
    x, z = affinity.rotate(Polygon([(x, z), (x + 0.001, z), (x, z + 0.001)]), TILT, origin=PIV).exterior.coords[0]
    return (OX + x/S, OZ - z/S)
for k, c in cols.items():
    for p in d[k]:
        for ring in [p["outer"]] + p["holes"]:
            dr.line([px(*v) for v in ring + ring[:1]], fill=c, width=2)
pic.save(OVL, quality=90)
print("overlay", OVL)
