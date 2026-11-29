import numpy as np, cv2, json, sys
sys.path.insert(0, '/tmp/work')
from sil import to_list, overlay
from PIL import Image
from shapely.geometry import Polygon, MultiPolygon, box
from shapely.ops import unary_union
S = 0.4541; OX, OZ = 1051, 188
im = np.array(Image.open('/tmp/ref/ak_00.png').convert('RGBA')).astype(int)
alpha = im[..., 3] > 128
r, g, b = im[..., 0], im[..., 1], im[..., 2]
wood = alpha & (r - b > 55) & (r > 90)
wood = cv2.morphologyEx(wood.astype(np.uint8), cv2.MORPH_CLOSE, np.ones((7, 7), np.uint8))
wood = cv2.morphologyEx(wood, cv2.MORPH_OPEN, np.ones((5, 5), np.uint8)).astype(bool)
metal = alpha & ~wood
def geom(mask, simp=0.15, min_area=6.0):
    m = mask.astype(np.uint8)
    cs, hier = cv2.findContours(m, cv2.RETR_CCOMP, cv2.CHAIN_APPROX_NONE)
    if hier is None: return Polygon()
    hier = hier[0]; polys = []
    conv = lambda cc: [((p[0][0] - OX)*S, (OZ - p[0][1])*S) for p in cc]
    for i, c in enumerate(cs):
        if hier[i][3] != -1 or len(c) < 3: continue
        holes = []; j = hier[i][2]
        while j != -1:
            if len(cs[j]) >= 3 and Polygon(conv(cs[j])).area > min_area: holes.append(conv(cs[j]))
            j = hier[j][0]
        p = Polygon(conv(c), holes).buffer(0)
        if p.area > min_area: polys.append(p)
    return unary_union(polys).simplify(simp)
def P(pts): return Polygon([((x - OX)*S, (OZ - y)*S) for x, y in pts])
def B(x0, y0, x1, y1): return P([(x0, y0), (x1, y0), (x1, y1), (x0, y1)])
WOOD = geom(wood); MET = geom(metal, 0.1); ALL = geom(alpha, 0.1)
parts = {
 "stock": WOOD.intersection(B(55, 150, 581, 420)),
 "grip": WOOD.intersection(B(570, 250, 760, 500)),
 "lhg": WOOD.intersection(B(1130, 137, 1480, 280)),
 "uhg": WOOD.intersection(B(1230, 90, 1480, 139)),
 "mag": ALL.intersection(P([(893, 251), (1050, 251), (1330, 560), (1330, 670), (1050, 670), (878, 330)])),
 "fsb": ALL.intersection(B(1862, 60, 1928, 207)),
 "brake": ALL.intersection(B(1926, 150, 2000, 232)),
 "gas": MET.intersection(B(1466, 90, 1722, 186)),
 "guard": MET.intersection(B(733, 255, 896, 350)),
 "rsb": MET.intersection(B(1040, 60, 1245, 162)),
 "recv": MET.intersection(B(562, 100, 1146, 262)),
 "butt": MET.intersection(B(55, 150, 86, 420)),
 "all": ALL,
}
for k, v in parts.items(): print(k, v.geom_type, round(v.area), [round(c, 1) for c in v.bounds])
json.dump({k: to_list(v) for k, v in parts.items()}, open('ak_frame.json', 'w'))
show = {k: v for k, v in parts.items() if k != "all"}
overlay('/tmp/ref/ak_00.png', S, OX, OZ, False, show, '/tmp/work/ak_ov.jpg')
def biggest(gm):
    if gm.geom_type == "Polygon": return gm
    ps = [q for q in getattr(gm, "geoms", []) if q.geom_type == "Polygon"]
    return max(ps, key=lambda q: q.area)
clean = {}
for k, keep_holes, r in (("stock", False, 3.0), ("grip", False, 1.5), ("lhg", False, 1.5), ("uhg", False, 1.0), ("mag", False, 1.0),
                         ("fsb", True, 0.4), ("guard", True, 0.4), ("rsb", True, 0.4), ("recv", True, 0.3), ("butt", False, 0.5), ("brake", False, 0.4)):
    q = biggest(parts[k])
    if not keep_holes: q = Polygon(q.exterior)
    q = q.buffer(r, join_style=1).buffer(-2*r, join_style=1).buffer(r, join_style=1)
    q = biggest(q).simplify(0.15)
    clean[k + "_s"] = q
    print(k, round(q.area), len(q.exterior.coords), len(q.interiors))
d = {k: to_list(v) for k, v in parts.items()}; d.update({k: to_list(v) for k, v in clean.items()})
json.dump(d, open('ak_frame.json', 'w'))
overlay('/tmp/ref/ak_00.png', S, OX, OZ, False, clean, '/tmp/work/ak_ov2.jpg')
