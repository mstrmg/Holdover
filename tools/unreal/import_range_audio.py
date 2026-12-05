"""Imports the steel targets' motion sounds (tools/audio/gen_steel_audio.py) into /Game/Audio/Range.

Run headless (Unreal Editor closed):
  UnrealEditor-Cmd.exe <Holdover.uproject> -run=pythonscript -script="<path>/import_range_audio.py" -unattended -nop4 -nosplash -NullRHI

Source: <art>/audio/Range/SW_Steel_*.wav. The game finds them by name (Range/HoldoverSteelTarget.cpp via
HoldoverAudio::LoadSet("Range", "Steel_Chain") etc.); missing files are simply silent.
"""
import glob
import os

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
ART = os.environ.get("HOLDOVER_ART_ROOT", os.path.normpath(os.path.join(HERE, "..", "..", "..", "art")))
if not os.path.isdir(ART):
    ART = r"D:\Claude area\Holdover\art"

DEST = "/Game/Audio/Range"


def main():
    files = sorted(glob.glob(os.path.join(ART, "audio", "Range", "*.wav")))
    tasks = []
    for f in files:
        task = unreal.AssetImportTask()
        task.filename = f
        task.destination_path = DEST
        task.automated = True
        task.replace_existing = True
        task.save = False
        tasks.append(task)
    if tasks:
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    unreal.EditorAssetLibrary.save_directory(DEST, only_if_is_dirty=False, recursive=True)
    unreal.log("[import_range_audio] imported %d sounds into %s" % (len(tasks), DEST))


main()
