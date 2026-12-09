import bpy, sys, os
G = os.environ["GUN"]; H = "/mnt/project-files/holdover_guns/"
bpy.ops.wm.read_factory_settings(use_empty=True)
for f in ["holdover_lib.py", "holdover_lib2.py"]:
    exec(compile(open(H + f).read(), f, "exec"), {"__name__": "x"})
g = {"__name__": "x", "FRAME_JSON": H + os.environ["FRAME"]}
exec(compile(open(H + "build_%s_v2.py" % G).read(), G, "exec"), g)
bpy.ops.wm.save_as_mainfile(filepath="/tmp/work/gun/%s.blend" % G)
print("OBJS", [o.name for o in bpy.data.objects][:80])
