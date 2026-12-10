# SKS-style semi-automatic carbine (Rifle_SKS)

Clip-fed semi-automatic carbine (Miles picked an SKS on 2026-12-09; built 2026-12-10). Traced from the public-domain Armémuseum right-side photo at true size. No stamps or markings. 7.62x39 (the same round as the AK), fixed 10-round magazine loaded from a stripper clip or one round at a time; the whole magazine hinges open at the front to empty it. Tilting bolt in a bolt carrier with a charging handle on the right, folding blade bayonet.

- Blender file: `D:\Claude area\Holdover\art\weapons\rifle_sks\rifle_sks.blend` (`rifle_sks_build.blend` is the model before the bake).
- Export (`...\rifle_sks\export\`):
  - `SK_Rifle_SKS.fbx`, `T_Rifle_SKS_BaseColor/ORM/Normal.png` (2048 px).
  - `SM_Rifle_SKS_Clip.fbx`: the empty 10-round stripper clip, the piece the hand carries when loading.
  - Rounds and casings: the AK's `SM_Round_762x39` / `SM_Casing_762x39`.
- Size as built: 1019.8 mm long, 520 mm barrel. About 18,620 triangles, one 2K texture set. The outline matches the photo at 81 % overlap (the photo's dark lacquer and shadows make the stock edges hard to trace, so the stock, trigger guard, magazine and bayonet are drawn on a 10 mm grid from the photo).
- Look: red-brown lacquered stock, blued steel, bright bolt carrier and bolt.
- Scripts (`tools/blender/`): `trace_sks.py` (photo outline to `sks_frame.json`), `build_sks_v2.py` (the model). The rifles share one headless runner on the PC (`run_gun_headless.py` with `guns_headless.json`). The model also builds in the cloud with bpy in under a second.

## Bones and how each part moves

Millimetres, gun space: X forward from the bolt face, Y left, Z up from the bore axis.

| Bone | Pivot (mm) | Motion |
|---|---|---|
| `Root` | 0, 0, 0 | Stock, barrel, receiver, sights, gas tube, bayonet, trigger guard. |
| `BoltCarrier` | 0, 0, 0 | Slides about 90 mm back; carries the charging handle. |
| `Bolt` | -1, 0, -4 (Y axis) | Child of `BoltCarrier`. Its rear tilts down about 5 degrees to lock and lifts as the carrier starts back. |
| `Hammer` | -148, 0, -50 (Y axis) | Cocks back about 50 degrees. |
| `Trigger` | -163, 0, -54 (Y axis) | Turns back about 10 degrees. |
| `Safety` | -190.5, 0, -52 (Y axis) | Behind the trigger, turns about 20 degrees to block it. |
| `FloorPlate` | 8, 0, -56 (Y axis) | The whole magazine. Front hinge: the rear swings down about 60 degrees to empty it. |
| `MagFollower` | -25, 0, -23 | Child of `FloorPlate`. Moves along Z, about 5 mm per round. |

Sockets: `Muzzle` (520, 0, 0), `Chamber` (20, 0, 0), `EjectionPort` (-30, -12.5, -4, right side), `SightRear` (25, 0, 20.8), `SightFront` (494, 0, 25), `MagWell` (-30, 0, 6, top of the open action where the clip goes), `GripHand` (-228, 0, -50), `SupportHand` (130, 0, -20), `Shoulder` (-499.8, 0, -100).
