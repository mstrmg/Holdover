import bpy, sys, os, json, glob
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import scene as SC, solver as SV
bpy.ops.wm.read_factory_settings(use_empty=True)
arm = SC.load_skin()
READY = {"Pistol": dict(grip=(32, 6, -18), yaw=-2, pitch=-5), "Rifle": dict(grip=(24, 10, -24), yaw=-3, pitch=-5)}
opt = json.loads(os.environ.get("CROSSOPT", "{}"))
for f in sorted(glob.glob(SC.REPO + "/Holdover/Data/HoldPoses/*.json")):
    name = os.path.basename(f)[:-5]
    d, CS0, G0, eye = SC.hold_pose(arm, name)
    rd = READY["Pistol" if name.startswith("Pistol") else "Rifle"]
    for mode, pitch, lean in (("aim", 0, 0), ("ready", 0, 0), ("aim", -45, 1), ("ready", -70, 1), ("aim", -45, 0), ("ready", -45, 0)):
        res = []
        for on in (False, True):
            SV.CROSS.update(dict(on=False, margin=4.0, weight=20.0, clear=(9.0, 7.5), up=40.0, span=36))
            if on: SV.CROSS.update(opt); SV.CROSS["on"] = True
            CS, G, info = SV.solve(arm, CS0, G0, eye, pitch, mode, lean, rd)
            res.append(info)
        a, b = res
        moved = max((a["elbow_" + s] - b["elbow_" + s]).length for s in "lr")
        print("%-24s %-5s p%-4d l%d  gaps old fa %.1f up %.1f | new fa %.1f up %.1f | elbow moved %.1f  new elbows r %s l %s" % (
            name, mode, pitch, lean, a["forearm_gap"], a["upper_gap"], b["forearm_gap"], b["upper_gap"], moved,
            tuple(round(x, 1) for x in b["elbow_r"]), tuple(round(x, 1) for x in b["elbow_l"])))
