# 1911-style pistol

Modeled on the classic full-size 1911 Government model with a 5 inch barrel (Miles's queue, 2026-11-19: "wood grip 1911"), without any manufacturer markings. Single action with an exposed hammer, frame-mounted thumb safety, grip safety, slide stop on the left, barrel bushing and recoil spring plug at the muzzle, 7-round single-stack magazine, .45 ACP ammunition. Blued steel with checkered walnut double-diamond grips.

Built to real proportions: about 216 mm long and 140 mm tall, 127 mm barrel, grip raked 18 degrees. Build script: `art\tools\build_1911_v2.py` (after loading `holdover_lib.py`).

- Blender file: `D:\Claude area\Holdover\art\weapons\pistol_1911\pistol_1911.blend`
- Export: `...\pistol_1911\export\` (`SK_Pistol_1911.fbx`, `SM_Pistol_1911_Mag.fbx`, `SM_Round_45ACP.fbx`, `SM_Casing_45ACP.fbx`, `T_Pistol_1911_BaseColor/ORM/Normal.png`, 2K)

## Bones and how each part moves

Millimetres in gun space (X forward, Y left, Z up, bore axis at Z = 0, rear of the slide at X = 0, breech face at X = 79). Starting values; tune in Unreal.

| Bone | Pivot (mm) | Motion |
|---|---|---|
| `Root` | 0, 0, 0 | Frame, grip panels and grip screws. |
| `Slide` | 0, 0, 0 | Slides straight back along -X, about 62 mm. Locks back on the slide stop after the last round. The barrel bushing and recoil spring plug ride on this bone. |
| `Barrel` | 68, 0, -12.9 (link pin) | Rides back with the slide for about 3 mm, then the rear swings down about 2 mm on the link to unlock. |
| `Hammer` | -2.9, 0, -17.3 | Rotates about the left-right axis: down = 0, cocked = about 55 degrees rearward. |
| `Trigger` | 62.5, 0, -29.7 | Slides straight back along -X, about 3 mm (a 1911 trigger slides, it does not pivot). |
| `GripSafety` | -0.5, 0, -17.3 | Rotates forward about 6 degrees when the hand squeezes the grip. Gun only fires while it is pressed. |
| `ThumbSafety` | 3.1, 11.6, -20.1 | Left side lever. Up = safe, rotate about 20 degrees down = fire. Only goes on safe with the hammer cocked. |
| `SlideStop` | 75.1, 11.6, -18.9 | Left side lever. Rotates up about 6 degrees to hold the slide open on an empty magazine; push down to release. |
| `MagRelease` | 50.5, 11.6, -46.3 | Left side button. Pushes in about 2.5 mm (toward -Y) to drop the magazine. |
| `Magazine` | 38.4, 0, -17.7 | Slides out along its own axis, raked 18 degrees (down and back). About 120 mm to clear the grip. |
| `MagFollower` | 37.6, 0, -20.6 (child of `Magazine`) | Drops about 4.5 mm per round along the magazine axis. |

Socket bones: `Muzzle` (191.1, 0, 0), `Chamber` (69.5, 0, 0), `EjectionPort` (78.5, -9, 5.3), `SightRear` (17.7, 0, 13.6, bottom of the notch), `SightFront` (179.1, 0, 13.9, top of the blade), `MagWell` (38.4, 0, -17.7), `GripHand` (16.5, 0, -80). Casings eject to the right (-Y) and up.

## Unreal import

Same steps as every gun (see [README.md](README.md)).
