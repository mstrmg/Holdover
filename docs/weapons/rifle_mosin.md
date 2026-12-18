# Mosin-Nagant-style bolt-action rifle (Rifle_Mosin)

M1891-style infantry rifle (Miles picked a Mosin-style bolt-action on 2026-12-09; built 2026-12-10). Traced from the public-domain Armémuseum side photo, which shows an M1891, so it has the M1891's long barrel and straight bolt handle rather than the later 91/30's. No stamps or markings. 7.62x54R, fixed 5-round magazine loaded from a stripper clip or one round at a time, hinged floor plate to empty it.

- Blender file: `D:\Claude area\Holdover\art\weapons\rifle_mosin\rifle_mosin.blend` (`rifle_mosin_build.blend` is the model before the bake).
- Export (`...\rifle_mosin\export\`):
  - `SK_Rifle_Mosin.fbx`, `T_Rifle_Mosin_BaseColor/ORM/Normal.png` (2048 px).
  - `SM_Rifle_Mosin_Clip.fbx`: the empty 5-round stripper clip, 62 mm long along Z, rims at X 0. The game uses it as the piece the hand carries when loading.
  - `SM_Round_762x54R.fbx`, `SM_Casing_762x54R.fbx`: plain brass, origin at the case head, pointing +X.
- Size as built: 1269.7 mm long (published 1287 mm, about 1.3 % short), 800 mm barrel, 174 mm from the sight to the bottom of the butt, 74 mm wide at the bolt handle. About 16,950 triangles, one 2K texture set. The outline matches the photo at 87 % overlap (most of the rest is the photo's shadow under the stock).
- Parts: straight bolt handle, hinged floor plate, birch stock with finger grooves, separate upper handguard, two barrel bands with sling swivels, nose cap, cleaning rod, tangent rear sight with a notch, front sight blade, steel butt plate.
- Scripts (`tools/blender/`): `trace_mosin.py` (photo outline to `mosin_frame.json`), `build_mosin_v2.py` (the model). The rifles share one headless runner on the PC (`run_gun_headless.py` with `guns_headless.json`, same stages as `run_g17_headless.py`).
- The sight picture is mostly blocked by the big cocking knob, as on the real rifle: the eye has to sit a little above it.

## Bones and how each part moves

Millimetres, gun space: X forward from the bolt face, Y left, Z up from the bore axis.

| Bone | Pivot (mm) | Motion |
|---|---|---|
| `Root` | 0, 0, 0 | Stock, barrel, receiver, bands, sights, trigger guard and magazine box. |
| `Bolt` | 0, 0, 0 | Turns -90 degrees about X to unlock (the handle swings from the right side to straight up), then slides about 95 mm back. |
| `Trigger` | -125, 0, -50.4 (Y axis) | Turns back about 12 degrees. |
| `FloorPlate` | 26.4, 0, -71 (Y axis) | Front hinge: the rear swings down about 70 degrees to empty the magazine. |
| `MagFollower` | -51, 0, -22 | Child of `FloorPlate`. Moves along Z, about 11 mm per round. |

Sockets: `Muzzle` (800, 0, 0), `Chamber` (28, 0, 0), `EjectionPort` (-47, -10, 8, right side), `SightRear` (110.5, 0, 18.4, bottom of the notch), `SightFront` (763, 0, 17.4, top of the blade), `MagWell` (-47, 0, 12: top of the open action where the clip goes, pointing down), `GripHand` (-185, 0, -40, the wrist of the stock), `SupportHand` (170, 0, -20, fore-end), `Shoulder` (-469.7, 0, -105, butt plate).

## Hold pose

`Holdover/Data/HoldPoses/Rifle_Mosin.json`, fitted in the cloud on the realistic arms skin with `tools/hands/sim/rifle_fit.py`
(2026-12-15): the butt in the same shoulder pocket as the AK, the eye on this gun's sight line, the right hand wrapped
round the stock wrist with the index on the trigger and the thumb along the wrist, the left hand under the fore-end;
elbow 6 cm below the shoulder, wrists 14/9 deg (right) and 22/11 deg (left) at aim. Not yet seen in the game.
