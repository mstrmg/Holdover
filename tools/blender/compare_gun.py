# Compare a gun's orthographic renders (checks\ortho_<side>.png from run_gun_headless.py) with its reference photos:
# the level render is turned by the photo's tilt about the pivot, then diffed against the photo silhouette.
# Writes checks\diff_<side>.png (red = photo only, green = model only, gray = both) and prints IoU.
#   python -I compare_gun.py <GunId>
import os, sys, json, math
HERE = os.path.dirname(os.path.abspath(__file__)); _REL = os.path.normpath(os.path.join(HERE, "..", ".."))
ART = os.environ.get("HOLDOVER_ART") or (_REL if os.path.normcase(HERE).endswith(os.path.normcase(os.path.join("art", "tools", "v2")))
                                         else r"D:\Claude area\Holdover\art")
sys.path.insert(0, os.path.join(ART, "tools", "pylibs"))
import numpy as np, cv2
from PIL import Image
GUN = sys.argv[1]
CFG = json.load(open(os.path.join(HERE, "guns_headless.json"), encoding="utf-8"))[GUN]
CH = os.path.join(ART, "weapons", CFG["folder"], "checks")
for ph in CFG["photos"]:
    rp = os.path.join(CH, "ortho_%s.png" % ph["side"])
    if not os.path.exists(rp): continue
    r = np.array(Image.open(rp).convert("RGBA")); h, w = r.shape[:2]
    k = w / ph["W"]                                               # render px per photo px
    px, pz = ph.get("pivot", [0, 0])
    cx = (ph["OX"] + px/ph["S"])*k if ph["side"] == "right" else (ph["OX"] - px/ph["S"])*k
    cy = (ph["OZ"] - pz/ph["S"])*k
    ang = ph.get("tilt", 0.0)*(1 if ph["side"] == "right" else -1)
    M = cv2.getRotationMatrix2D((cx, cy), ang, 1.0)
    alpha = cv2.warpAffine(r[..., 3], M, (w, h)); rgb = cv2.warpAffine(r[..., :3], M, (w, h))
    model = alpha > 128
    im = np.array(Image.open(os.path.join(ART, "reference", "new_guns", ph["file"])).convert("RGB").resize((w, h), Image.LANCZOS)).astype(int)
    bg = np.array(ph.get("bg", [int(v) for v in np.median(np.concatenate([im[:4].reshape(-1, 3), im[-4:].reshape(-1, 3)]), 0)]))
    pm = np.abs(im - bg).max(-1) > ph.get("thresh", 38)
    pic = Image.open(os.path.join(ART, "reference", "new_guns", ph["file"]))
    if pic.mode == "RGBA":                                        # background already removed: the alpha is the silhouette
        pm = np.array(pic.resize((w, h), Image.BICUBIC))[..., 3] > 200
    pm = cv2.morphologyEx(pm.astype(np.uint8), cv2.MORPH_OPEN, np.ones((3, 3), np.uint8)).astype(bool)
    r0, r1 = [int(v*k) for v in ph.get("rows", [0, ph["H"]])]
    keep = np.zeros_like(pm); keep[r0:r1] = True; pm &= keep; model &= keep
    out = np.full(model.shape + (3,), 255, np.uint8)
    out[pm & model] = (150, 150, 150); out[pm & ~model] = (230, 30, 30); out[~pm & model] = (30, 180, 30)
    Image.fromarray(out[r0:r1]).save(os.path.join(CH, "diff_%s.png" % ph["side"]))
    blend = (im*0.5 + rgb*0.5*model[..., None] + im*0.5*(~model[..., None])).clip(0, 255).astype(np.uint8)
    Image.fromarray(blend[r0:r1]).save(os.path.join(CH, "blend_%s.jpg" % ph["side"]), quality=88)
    iou = (pm & model).sum() / max(1, (pm | model).sum())
    print(ph["side"], "IoU %.3f" % iou, "photo-only px", int((pm & ~model).sum()), "model-only px", int((~pm & model).sum()))
