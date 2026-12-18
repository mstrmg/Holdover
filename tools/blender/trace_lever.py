# Trace the lever-action carbine's side outlines from a reference photo into lever_frame.json (mm, gun space).
# Run with Blender's own Python (numpy; OpenCV, Pillow and shapely from art/tools/pylibs):
#   "C:/Program Files/Blender Foundation/Blender 5.3/5.3/python/bin/python.exe" -I trace_lever.py
# Photo: "Winchester-94-32spl noBG.png" (Wikimedia Commons, user Waltherppx, CC BY-SA 4.0), right side, background
# already removed, saved as art/reference/new_guns/win94_32spl_noBG.png. It is only used as a guide for size and shape.
# (The CC0 photo win1894_cc0.jpg shows the same model, but overexposed and lying crooked.)
# Scale 0.8774 mm/px (959 mm overall, the published carbine length). Origin: bolt face X = 0, muzzle X = 508 (20 inch
# barrel), bore axis Z = 0. The barrel runs 0.3 degrees muzzle-down in the photo, levelled about the muzzle.
import os, sys, json
HERE = os.path.dirname(os.path.abspath(__file__))
_REL = os.path.normpath(os.path.join(HERE, "..", ".."))
ART = os.environ.get("HOLDOVER_ART") or (_REL if os.path.normcase(HERE).endswith(os.path.normcase(os.path.join("art", "tools", "v2")))
                                         else "D:/Claude area/Holdover/art")
sys.path.insert(0, os.path.join(ART, "tools", "pylibs"))
import numpy as np, cv2
from PIL import Image, ImageDraw
from shapely.geometry import Polygon, LinearRing, box
from shapely.ops import unary_union
from shapely import affinity

REF = os.path.join(ART, "reference", "new_guns", "win94_32spl_noBG.png")
OUT = os.path.join(HERE, "lever_frame.json")
OVL = os.path.join(ART, "weapons", "rifle_lever", "renders", "trace_overlay.jpg")
S = 0.8774; OX, OZ = 554.1, 72.5
TILT = -0.3; PIV = (508.0, 0.0)
K = 4                                            # the photo is small: contour a 4x enlarged mask for sub-pixel edges

im = np.array(Image.open(REF).convert("RGBA"))
h, w = im.shape[:2]
solid = (im[..., 3] >= 250).astype(np.float32)   # the soft drop shadow is half transparent and drops out here
big = cv2.GaussianBlur(cv2.resize(solid, (w*K, h*K), interpolation=cv2.INTER_CUBIC), (0, 0), 0.55*K)
mask = (big > 0.5).astype(np.uint8)

def mm(p): return (((p[0] + 0.5)/K - 0.5 - OX)*S, (OZ - (p[1] + 0.5)/K + 0.5)*S)
cs, hier = cv2.findContours(mask, cv2.RETR_CCOMP, cv2.CHAIN_APPROX_NONE)
polys = []
for i, c in enumerate(cs):
    if hier[0][i][3] != -1 or len(c) < 8: continue
    holes = []; j = hier[0][i][2]
    while j != -1:
        if len(cs[j]) >= 8: holes.append([mm(p[0]) for p in cs[j]])
        j = hier[0][j][0]
    polys.append(Polygon([mm(p[0]) for p in c], holes).buffer(0))
ALL = affinity.rotate(unary_union([p for p in polys if p.area > 20]), -TILT, origin=PIV)
GUNP = max(getattr(ALL, "geoms", [ALL]), key=lambda q: q.area)

def smooth(P, step=1.0, win=7):
    P = max(getattr(P, "geoms", [P]), key=lambda q: q.area)
    a = np.array(LinearRing(P.exterior.coords).segmentize(step).coords)[:-1]
    n = win//2; pad = np.concatenate([a[-n:], a, a[:n]]); k = np.ones(win)/win
    return Polygon(np.stack([np.convolve(pad[:, i], k, "valid") for i in range(2)], 1)).buffer(0).simplify(0.12)
def to_list(P): return [{"outer": [[round(x, 2), round(z, 2)] for x, z in list(P.exterior.coords)[:-1]], "holes": []}]

B = box
solidP = Polygon(GUNP.exterior)
holes = [Polygon(r) for r in GUNP.interiors]
d = {}
# butt stock: everything behind the receiver and above the lever (the lever's loop hangs free under it)
STK_REGION = Polygon([(-470, 20), (-139, 20), (-134, -11.5), (-128, -15), (-118, -41), (-118, -49.5), (-128, -54.5), (-200, -79.5), (-470, -175)])
d["stock_s"] = to_list(smooth(GUNP.intersection(STK_REGION), 1.0, 7))
loop = max([q for q in holes if q.centroid.x < -110 and q.centroid.y < -50], key=lambda q: q.area, default=None)
if loop is not None: d["loop_hole_s"] = to_list(smooth(loop, 1.0, 5))
d["_scale"] = {"mm_per_px": S, "origin_px": [OX, OZ], "tilt_deg": TILT, "photo": os.path.basename(REF)}
for q in holes: print("hole", round(q.area), [round(v, 1) for v in q.bounds])
for k, v in d.items():
    if not k.startswith("_"): P = Polygon(v[0]["outer"]); print(k, round(P.area), [round(c, 1) for c in P.bounds], len(v[0]["outer"]))
print("whole gun", [round(v, 1) for v in GUNP.bounds])
json.dump(d, open(OUT, "w"), separators=(",", ":"))
print("wrote", OUT)

# overlay on the enlarged photo, with an optional 10 mm grid for reading shapes off: trace_lever.py grid x0 x1 z0 z1 out
def px(x, z):
    q = affinity.rotate(LinearRing([(x, z), (x + 1, z), (x, z + 1)]), TILT, origin=PIV).coords[0]
    return ((OX + q[0]/S + 0.5), (OZ - q[1]/S + 0.5))
white = Image.new("RGBA", (w, h), (255, 255, 255, 255)); cut = im.copy(); cut[..., 3] = np.where(im[..., 3] >= 250, 255, 0)
white.alpha_composite(Image.fromarray(cut)); flat = white.convert("RGB")
if len(sys.argv) > 2 and sys.argv[1] == "grid":
    x0, x1, z0, z1 = map(float, sys.argv[2:6]); k = 1700.0/((x1 - x0)/S)
    a, b = px(x0, z1), px(x1, z0); cr = (int(a[0]) - 2, int(a[1]) - 4, int(b[0]) + 2, int(b[1]) + 4)
    pic = flat.crop(cr); pic = pic.resize((int(pic.width*k), int(pic.height*k)), Image.LANCZOS); dr = ImageDraw.Draw(pic)
    tp = lambda x, z: ((px(x, z)[0] - cr[0])*k, (px(x, z)[1] - cr[1])*k)
    for x in range(int(x0//10*10), int(x1) + 1, 10):
        dr.line([tp(x, z0), tp(x, z1)], fill=(255, 0, 0) if x % 50 == 0 else (255, 160, 160)); dr.text((tp(x, z1)[0] + 2, 2), str(x), fill=(0, 0, 255))
    for z in range(int(z0//10*10), int(z1) + 1, 10):
        dr.line([tp(x0, z), tp(x1, z)], fill=(255, 0, 0) if z % 50 == 0 else (255, 160, 160)); dr.text((2, tp(x0, z)[1] + 1), str(z), fill=(0, 0, 255))
    pic.save(sys.argv[6], quality=92)
else:
    pic = flat.resize((w*2, h*2), Image.LANCZOS); dr = ImageDraw.Draw(pic)
    for k_, c in (("stock_s", (0, 90, 255)), ("loop_hole_s", (0, 170, 0))):
        if k_ in d: r = [tuple(2*v for v in px(*p)) for p in d[k_][0]["outer"]]; dr.line(r + r[:1], fill=c, width=2)
    os.makedirs(os.path.dirname(OVL), exist_ok=True); pic.save(OVL, quality=92)
