# Compare orthographic model renders (checks\<prefix>_right/left.png, framed like the photos) with the reference photo
# silhouettes: writes checks\<prefix>_diff_<side>.png (red = photo only, green = model only, gray = both) and prints IoU.
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); _REL = os.path.normpath(os.path.join(HERE, "..", ".."))
# art folder: HOLDOVER_ART if set, this file's grandparent when it runs from art\tools\v2, else Miles's PC path
ART = os.environ.get("HOLDOVER_ART") or (_REL if os.path.normcase(HERE).endswith(os.path.normcase(os.path.join("art", "tools", "v2")))
                                         else r"D:\Claude area\Holdover\art")
sys.path.insert(0, os.path.join(ART, "tools", "pylibs"))
import numpy as np, cv2
from PIL import Image
prefix = sys.argv[1] if len(sys.argv) > 1 else "ortho"
CH = os.path.join(ART, "weapons", "pistol_g17", "checks")
for side, photo in (("right", "g17_gen4_mod45160304.jpg"), ("left", "g17_gen4_mod45160305.jpg")):
    rp = os.path.join(CH, "%s_%s.png" % (prefix, side))
    if not os.path.exists(rp): continue
    r = np.array(Image.open(rp).convert("RGBA")); model = r[..., 3] > 128
    im = np.array(Image.open(os.path.join(ART, "reference", "new_guns", photo)).convert("RGB").resize((model.shape[1], model.shape[0]), Image.LANCZOS)).astype(int)
    pm = (im.min(-1) < 215) | (im.max(-1) - im.min(-1) > 30)
    pm = cv2.morphologyEx(pm.astype(np.uint8), cv2.MORPH_OPEN, np.ones((3, 3), np.uint8)).astype(bool)
    out = np.full(model.shape + (3,), 255, np.uint8)
    out[pm & model] = (150, 150, 150); out[pm & ~model] = (230, 30, 30); out[~pm & model] = (30, 180, 30)
    Image.fromarray(out).save(os.path.join(CH, "%s_diff_%s.png" % (prefix, side)))
    blend = (im*0.55 + r[..., :3]*0.45*model[..., None] + im*0.45*(~model[..., None])).clip(0, 255).astype(np.uint8)
    Image.fromarray(blend).save(os.path.join(CH, "%s_blend_%s.jpg" % (prefix, side)), quality=88)
    iou = (pm & model).sum() / max(1, (pm | model).sum())
    print(side, "IoU %.3f" % iou, "photo-only px", int((pm & ~model).sum()), "model-only px", int((~pm & model).sum()))
