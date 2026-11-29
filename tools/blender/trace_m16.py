import numpy as np, cv2, json, sys
sys.path.insert(0, '/tmp/work')
from sil import to_list, overlay
from PIL import Image
from shapely.geometry import Polygon, box
from shapely.ops import unary_union
# M16A2 right side, top rifle of photo m16_00 (white background with a soft gray drop shadow):
# 0.5365 mm/px (1006 mm overall), bolt face x=881.4 px (508 mm barrel ends where the flash hider starts), bore y=180.5 px
S = 0.5365; OX, OZ = 881.4, 180.5
im = np.array(Image.open('/tmp/ref/m16_00.png').convert('RGB')).astype(int)[:600]
r, g, b = im[..., 0], im[..., 1], im[..., 2]
mx = im.max(-1); neutral = (np.abs(r - b) <= 5) & (np.abs(r - g) <= 4)
gun = (mx < 100) | ((r - b) > 6) & (mx < 235)
m = cv2.morphologyEx(gun.astype(np.uint8), cv2.MORPH_CLOSE, np.ones((7, 7), np.uint8))
m = cv2.morphologyEx(m, cv2.MORPH_OPEN, np.ones((3, 3), np.uint8))
# keep only the top rifle
m[590:] = 0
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
ALL = geom(m, 0.1, hole_min=30.0)
def B(x0, z0, x1, z1): return box(x0, z0, x1, z1)
outer = Polygon(max(ALL.geoms, key=lambda q: q.area).exterior) if ALL.geom_type != "Polygon" else Polygon(ALL.exterior)
holes = [Polygon(h) for q in (ALL.geoms if ALL.geom_type != "Polygon" else [ALL]) for h in q.interiors]
win = [h for h in holes if h.area > 300 and h.centroid.y > 20]          # carry handle window
tg = [h for h in holes if h.area > 150 and -80 < h.centroid.y < -45 and -160 < h.centroid.x < -100]   # trigger guard opening
print("holes", [(round(h.area), [round(v, 1) for v in h.bounds]) for h in win + tg])
FULL = outer
for h in win + tg: FULL = FULL.difference(h)
def B(x0, z0, x1, z1): return box(x0, z0, x1, z1)
parts = {
 "all": FULL,
 "stock": FULL.intersection(B(-460, -130, -194, 30)),
 "grip": FULL.intersection(B(-230, -160, -150, -48)),
 "lower": FULL.intersection(B(-210, -90, 12, -8)),
 "upper": FULL.intersection(B(-215, -12, 12, 30)),
 "handle": FULL.intersection(B(-175, 20, 8, 70)),
 "mag": FULL.intersection(B(-70, -200, 30, -60)),
 "hg": FULL.intersection(B(34, -35, 324, 35)),
 "fsb": FULL.intersection(B(322, -60, 396, 70)),
 "fh": FULL.intersection(B(506, -15, 560, 15)),
}

for k, v in parts.items(): print(k, v.geom_type, round(v.area), [round(c, 1) for c in v.bounds])
show = {k: v for k, v in parts.items() if k != 'all'}
json.dump({k: to_list(v) for k, v in parts.items()}, open('/tmp/work/m16_frame.json', 'w'))
overlay('/tmp/ref/m16_00.png', S, OX, OZ, False, show, '/tmp/work/m16_ov.jpg')
