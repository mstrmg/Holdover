"""Run: GUN=Rifle_AK [NAME=Rifle_AK_AltMag] python3 hold_extras.py
Finger extras for a fitted hold: the trigger finger off the trigger, laid along the frame/receiver above the
trigger guard (shown during gun actions and now and then while idle). Loads the fitted pose from out/<NAME>.blend,
fits the index finger and appends "index_off" to out/<NAME>.json (render with hold_render.py, GUN=<NAME>_IndexOff)."""
import bpy, os, json, math, sys
import numpy as np
NAME = os.environ.get("NAME", os.environ["GUN"])
OUT = "/tmp/bt/hp/out"
bpy.ops.wm.open_mainfile(filepath="%s/%s.blend" % (OUT, NAME))
arm = [o for o in bpy.context.scene.objects if o.type == 'ARMATURE' and o.name.startswith("Manny")][0]
SAVED = {b.name: (b.rotation_quaternion.copy(), b.location.copy()) for b in arm.pose.bones}
os.environ["RUN"] = "0"
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "hold_remake.py")).read())
for n, (q, l) in SAVED.items():
    if n in pb: pb[n].rotation_mode = 'QUATERNION'; pb[n].rotation_quaternion = q; pb[n].location = l
upd()
q_on = [pb["index_%02d_r" % j].rotation_quaternion.copy() for j in (1, 2, 3)]
tb = bN["Trigger"]
DX = float(os.environ.get("OFF_DX", "0.028")); DZ = float(os.environ.get("OFF_DZ", "0.010"))
tl = Vector((tb.x + DX, -0.08, tb.z + DZ)); o = gl(tl); d = (gl(Vector((tb.x + DX, 0.08, tb.z + DZ))) - o).normalized()
h = BVH.ray_cast(o, d, 100.0)
T = h[0] - d * 0.85
print("TARGET hit", h[0] is not None, [round(c * 1000) for c in G1.inverted() @ T])
best = None
for sp in range(-24, 25, 6):
    for a in range(-70, 11, 5):
        for b in range(-60, 11, 5):
            for c in (-30, -20, -10, 0):
                flex_from("r", "index", q_on, (a, b, c), sp); pts = finger_pts("r", "index")
                pad = pts[2].lerp(pts[3], 0.5); dd = signed(finger_samples("r", "index"))
                pen = float(np.sum(np.clip(0.5 - dd, 0, None)))
                # lie along the frame: the middle phalanx also near it (not sticking out), straight-ish finger
                mid = pts[1].lerp(pts[2], 0.5); md = signed([mid])[0]
                cost = 400 * (pad - T).length ** 2 + 80 * pen + 20 * max(0.0, md - 1.5) ** 2 + 0.002 * (a * a + b * b + c * c + sp * sp)
                if best is None or cost < best[0]: best = (cost, (a, b, c), sp, round((pad - T).length, 2), round(pen, 2), round(float(dd.min()), 2))
flex_from("r", "index", q_on, best[1], best[2])
print("BEST", best)
rep = pen_report("r")
print("PEN", rep)
res = {"deltas": best[1], "spread": best[2], "pad_miss_cm": best[3], "min_cm": best[5], "pen": rep}
J = json.load(open("%s/%s.json" % (OUT, NAME)))
off = {}
for j in (1, 2, 3):
    name = "index_%02d_r" % j
    P_ = pb[name].matrix.to_3x3().normalized(); R = B[name].matrix_local.to_3x3().normalized()
    Du = S3 @ (P_ @ R.inverted()) @ S3; loc = S3 @ pb[name].head
    off[name] = {"loc": [round(c, 3) for c in loc], "dx": [round(c, 6) for c in Du.col[0]], "dy": [round(c, 6) for c in Du.col[1]], "dz": [round(c, 6) for c in Du.col[2]]}
J["index_off"] = off; J["index_off_fit"] = res
json.dump(J, open("%s/%s.json" % (OUT, NAME), "w"), indent=1)
for o_ in (ob, g):
    if o_.animation_data: o_.animation_data_clear()
bpy.ops.wm.save_as_mainfile(filepath="%s/%s_IndexOff.blend" % (OUT, NAME))
print("RES", json.dumps(res))
