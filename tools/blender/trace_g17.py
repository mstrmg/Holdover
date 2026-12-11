# Trace the Glock-17-style pistol's side outlines from a reference photo into g17_frame.json (mm, gun space).
# Run with Blender's own Python (needs numpy; OpenCV, Pillow and shapely come from art\tools\pylibs):
#   "C:\Program Files\Blender Foundation\Blender 5.3\5.3\python\bin\python.exe" -I trace_g17.py
# Photo: GLOCK 17 Gen 4, right side, white background (Wikimedia Commons "GLOCK 17 Gen 4 Pistol MOD 45160304.jpg",
# UK MOD, OGL v1.0), saved as art\reference\new_guns\g17_gen4_mod45160304.jpg.
# Scale 0.0645 mm/px: slide rear (x=548 px) to slide front is 186 mm, and grip heel to muzzle 202 mm (both match the
# real pistol within 1 %). Slide top to magazine floor measures 140.5 mm against the 138-139 mm spec (1.8 %), so the
# scale is kept the same on both axes. Origin: slide rear X = 0, bore axis Z = 0 (muzzle crown centre, y=515 px).
import os, sys, json
HERE = os.path.dirname(os.path.abspath(__file__))
_REL = os.path.normpath(os.path.join(HERE, "..", ".."))
# art folder: HOLDOVER_ART if set, this file's grandparent when it runs from art\tools\v2, else Miles's PC path
ART = os.environ.get("HOLDOVER_ART") or (_REL if os.path.normcase(HERE).endswith(os.path.normcase(os.path.join("art", "tools", "v2")))
                                         else r"D:\Claude area\Holdover\art")
sys.path.insert(0, os.path.join(ART, "tools", "pylibs"))
import numpy as np, cv2
from PIL import Image, ImageDraw
from shapely.geometry import Polygon, MultiPolygon, box
from shapely.ops import unary_union

REF = os.path.join(ART, "reference", "new_guns", "g17_gen4_mod45160304.jpg")
OUT = os.path.join(HERE, "g17_frame.json")
OVL = os.path.join(ART, "weapons", "pistol_g17", "renders", "trace_overlay.jpg")
S = 0.0645; OX, OZ = 548.0, 515.0
SB = -9.8          # slide bottom / frame top (mm)
ST = 11.0          # slide top (mm)
BASE_TOP = -119.6  # top of the magazine floor plate

im = np.array(Image.open(REF).convert("RGB")).astype(int)
nonwhite = (im.min(-1) < 215) | (im.max(-1) - im.min(-1) > 30)
m = cv2.morphologyEx(nonwhite.astype(np.uint8), cv2.MORPH_CLOSE, np.ones((7, 7), np.uint8))
m = cv2.morphologyEx(m, cv2.MORPH_OPEN, np.ones((5, 5), np.uint8))

def to_list(g):
    """shapely geometry -> [{"outer": [[x,z],...], "holes": [[...]]}]"""
    if g.is_empty: return []
    gs = list(g.geoms) if hasattr(g, "geoms") else [g]
    out = []
    for p in gs:
        if p.geom_type != "Polygon" or p.area < 0.5: continue
        out.append({"outer": [[round(x, 3), round(z, 3)] for x, z in list(p.exterior.coords)[:-1]],
                    "holes": [[[round(x, 3), round(z, 3)] for x, z in list(h.coords)[:-1]] for h in p.interiors]})
    return out

def geom(mask, min_area=6.0, hole_min=6.0):
    cs, hier = cv2.findContours(mask.astype(np.uint8), cv2.RETR_CCOMP, cv2.CHAIN_APPROX_NONE)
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
    return unary_union(polys)

def biggest(g):
    if g.geom_type == "Polygon": return g
    return max([q for q in getattr(g, "geoms", []) if q.geom_type == "Polygon"], key=lambda q: q.area)

def clean(g, r=0.4, simp=0.35, keep_holes=True):
    """close small notches and open slivers, then simplify (stair-steps and slivers bake to light flecks)"""
    q = biggest(g)
    if not keep_holes: q = Polygon(q.exterior)
    q = q.buffer(r, join_style=1).buffer(-2*r, join_style=1).buffer(r, join_style=1)
    return biggest(q).simplify(simp)

ALL = geom(m, hole_min=20.0)
B = box
outer = biggest(ALL)
holes = [Polygon(h) for h in outer.interiors]
gh = [h for h in holes if h.area > 20 and 60 < h.centroid.x < 115 and -55 < h.centroid.y < -25]
print("holes", [(round(h.area), [round(v, 1) for v in h.bounds]) for h in holes])
assert gh, "trigger guard opening not found"
# the trigger sits inside the guard opening: the opening is the white hole plus the trigger, which is drawn by hand from
# the same photo (front face, safety blade and rear face read off a 5 mm grid)
TRIGGER = [(86.6, -29.6), (84.2, -31.4), (81.4, -34.6), (80.1, -39.0), (80.2, -44.0), (81.1, -48.6), (82.4, -52.0), (81.6, -53.1),
           (80.0, -52.7), (77.4, -49.6), (75.0, -45.6), (73.2, -41.6), (72.4, -38.2), (72.9, -36.4), (74.6, -35.2), (77.6, -33.4),
           (80.4, -31.0), (81.6, -29.6)]
trig = Polygon(TRIGGER)
opening = unary_union(gh + [trig.intersection(B(60, -60, 120, -30.6))])
opening = opening.buffer(0.6, join_style=1).buffer(-0.6, join_style=1)
FULL = Polygon(outer.exterior).difference(opening)

parts = {
    "all": FULL,
    "slide": FULL.intersection(B(-1.0, SB, 184.8, ST)),
    "rsight": FULL.intersection(B(3.0, ST - 0.4, 18.0, 17.0)),
    "fsight": FULL.intersection(B(166.0, ST - 0.4, 179.0, 16.0)),
    "frame": FULL.intersection(B(-25.0, BASE_TOP, 186.0, SB)),
    "magbase": FULL.intersection(B(-12.0, -132.0, 42.0, BASE_TOP + 0.2)),
    "guardhole": opening,
    "trigger": trig,
}
for k, v in parts.items(): print(k, v.geom_type, round(v.area), [round(c, 1) for c in v.bounds])

d = {k: to_list(v) for k, v in parts.items()}
fr = clean(parts["frame"], 0.4)
d["frame_s"] = to_list(fr)
# frame pieces for the builder (different widths): upper frame + dust cover, trigger guard, grip
d["upper_s"] = to_list(clean(fr.intersection(B(-25, -29.0, 186, SB + 0.4)), 0.3))
d["guard_s"] = to_list(clean(fr.intersection(B(66, -60, 126, -25.0)), 0.3))
d["grip_s"] = to_list(clean(fr.intersection(B(-25, BASE_TOP, 72, -24.0)), 0.3))
d["slide_s"] = to_list(clean(parts["slide"], 0.3, keep_holes=False))
d["rsight_s"] = to_list(clean(parts["rsight"], 0.2, 0.2))
d["fsight_s"] = to_list(clean(parts["fsight"], 0.2, 0.2))
d["magbase_s"] = to_list(clean(parts["magbase"], 0.3))
d["trigger_s"] = to_list(trig.simplify(0.1))
d["_scale"] = {"mm_per_px": S, "origin_px": [OX, OZ], "photo": os.path.basename(REF), "slide_bottom": SB, "slide_top": ST,
               "mag_floor_top": BASE_TOP}

# measured lines for the builder: rear serration grooves (brightness dips along the slide at Z = 0) and grip rake
row = im[int(OZ), int(OX):int(OX + 50/S)].mean(-1)
ks = np.convolve(row, np.ones(5)/5, "same")
dips = [i for i in range(3, len(ks)-3) if ks[i] == ks[i-3:i+4].min() and ks[i] < np.median(ks) - 18]
d["_serration_dips_mm"] = [round(i*S, 2) for i in dips]
print("serration dips (mm):", d["_serration_dips_mm"])
def edge_x(zmm, side):
    y = int(round(OZ - zmm/S)); r = np.nonzero(m[y, :int(OX + 80/S)])[0]
    return ((r.min() if side < 0 else r.max()) - OX)*S
bs = [(z, edge_x(z, -1)) for z in (-50, -60, -70, -80, -90, -100)]
k = np.polyfit([b[0] for b in bs], [b[1] for b in bs], 1)[0]
d["_backstrap_rake_deg"] = round(float(np.degrees(np.arctan(k))), 2)
print("backstrap rake (deg):", d["_backstrap_rake_deg"])
KEEP = ("upper_s", "guard_s", "grip_s", "frame_s", "trigger_s", "magbase_s", "_scale", "_serration_dips_mm", "_backstrap_rake_deg")
json.dump({k: d[k] for k in KEEP}, open(OUT, "w"), separators=(",", ":"))    # only what build_g17_v2.py reads
print("wrote", OUT)

# overlay for checking
os.makedirs(os.path.dirname(OVL), exist_ok=True)
pic = Image.open(REF).convert("RGB"); dr = ImageDraw.Draw(pic)
cols = {"slide_s": (255, 0, 0), "upper_s": (0, 160, 255), "guard_s": (0, 255, 0), "grip_s": (255, 140, 0), "rsight_s": (255, 0, 255),
        "fsight_s": (255, 0, 255), "magbase_s": (255, 255, 0), "trigger_s": (0, 255, 255)}
px = lambda x, z: (OX + x/S, OZ - z/S)
for k, c in cols.items():
    for p in d[k]:
        for ring in [p["outer"]] + p["holes"]:
            dr.line([px(*v) for v in ring + ring[:1]], fill=c, width=3)
pic.thumbnail((1920, 1920)); pic.save(OVL, quality=90)
print("overlay", OVL)
