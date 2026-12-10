import bpy, sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "run.py")).read().split("for mode, pitch, lean in cases:")[0])
for mode in ("aim", "ready"):
    CS, G, info = SV.solve(arm, CS0, G0, eye, 0, mode, 0, READY)
    print("WR", os.environ.get("TAG"), mode, {k: (round(v, 1) if isinstance(v, float) else v) for k, v in info.items() if not isinstance(v, (tuple, list)) or len(v) < 4})
import math
for mode in ("aim", "ready"):
    CS, G, info = SV.solve(arm, CS0, G0, eye, 0, mode, 0, READY)
    for s in "rl":
        h = CS["hand_" + s].translation; e = CS["lowerarm_" + s].translation
        f = (h - e).normalized()
        F = (CS["middle_01_" + s].translation - h).normalized()
        A = CS["index_01_" + s].translation - CS["pinky_01_" + s].translation
        P = F.cross(A).normalized() * (1 if s == "l" else -1)
        S = P.cross(F)
        print("WA", os.environ.get("TAG"), mode, s, "bend %.0f side %.0f" % (math.degrees(math.atan2(f.dot(P), f.dot(F))), math.degrees(math.atan2(f.dot(S), f.dot(F)))))
