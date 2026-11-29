import numpy as np, cv2, json, sys
sys.path.insert(0, '/tmp/work')
from sil import to_list, overlay
from PIL import Image
from shapely.geometry import Polygon, box
from shapely.ops import unary_union
# FAL right side photo fal_04 (white background): 0.5876 mm/px, bolt face x=945 px, bore y=149 px
S = 0.5876; OX, OZ = 945, 149
im = np.array(Image.open('/tmp/ref/fal_04.png').convert('RGB')).astype(int)
nonwhite = (im.min(-1) < 228) | (im.max(-1) - im.min(-1) > 28)
m = cv2.morphologyEx(nonwhite.astype(np.uint8), cv2.MORPH_CLOSE, np.ones((5, 5), np.uint8))
m = cv2.morphologyEx(m, cv2.MORPH_OPEN, np.ones((3, 3), np.uint8))
# fill enclosed holes (white glare inside the parts) except real openings, kept by size later
def geom(mask, simp=0.15, min_area=6.0, hole_min=6.0):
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
    return unary_union(polys).simplify(simp)
ALL = geom(m, 0.1, hole_min=20.0)
def B(x0, z0, x1, z1): return box(x0, z0, x1, z1)
parts = {
 "stock": ALL.intersection(B(-540, -140, -262, 22)).difference(B(-292, -150, -150, -37)),
 "grip": ALL.intersection(B(-292, -150, -165, -37)),
 "recv": ALL.intersection(B(-268, -42, 8, 25.5)),
 "rsight": ALL.intersection(B(-272, 22, -232, 48)),
 "guard": ALL.intersection(B(-165, -85, -92, -38)),
 "mag": ALL.intersection(B(-92, -165, 2, -38)),
 "ring": ALL.intersection(B(0, -26, 46, 26)),
 "hg": ALL.intersection(B(44, -32, 292, 24)),
 "fs": ALL.intersection(B(284, -30, 336, 56)),
 "barrel": ALL.intersection(B(330, -12, 478, 12)),
 "dev": ALL.intersection(B(474, -15, 560, 15)),
 "handle": ALL.intersection(B(-105, 25.5, 35, 72)),
 "all": ALL,
}
for k, v in parts.items(): print(k, v.geom_type, round(v.area), [round(c, 1) for c in v.bounds])
def biggest(gm):
    if gm.geom_type == "Polygon": return gm
    ps = [q for q in getattr(gm, "geoms", []) if q.geom_type == "Polygon"]
    return max(ps, key=lambda q: q.area)
clean = {}
for k, keep_holes, r in (("stock", False, 3.0), ("grip", False, 1.5), ("recv", True, 0.4), ("rsight", True, 0.3), ("guard", True, 0.4),
                         ("mag", False, 1.0), ("ring", False, 0.4), ("hg", False, 1.0), ("fs", True, 0.4), ("handle", True, 0.3)):
    q = biggest(parts[k])
    if not keep_holes: q = Polygon(q.exterior)
    q = q.buffer(r, join_style=1).buffer(-2*r, join_style=1).buffer(r, join_style=1)
    q = biggest(q).simplify(0.15)
    clean[k + "_s"] = q
    print(k, round(q.area), len(q.exterior.coords), len(q.interiors), [round(c, 1) for c in q.bounds])
d = {k: to_list(v) for k, v in parts.items()}; d.update({k: to_list(v) for k, v in clean.items()})
json.dump(d, open('/tmp/work/fal_frame.json', 'w'))
overlay('/tmp/ref/fal_04.png', S, OX, OZ, False, clean, '/tmp/work/fal_ov.jpg')
