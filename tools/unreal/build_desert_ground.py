"""Bake the desert range ground (see Range/HoldoverDesertGround.h). Headless, editor closed:
  UnrealEditor-Cmd.exe <Holdover.uproject> -run=pythonscript -script="<path>/build_desert_ground.py" -unattended -nop4 -nosplash -NullRHI
Run make_desert_materials.py first (the tiles point at MI_DesertGround)."""
import unreal

n = unreal.HoldoverDesertGround.bake_desert_ground()
unreal.log("[desert_ground] python: %d meshes" % n)
