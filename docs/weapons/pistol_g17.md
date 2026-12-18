# Glock-17-style pistol (Pistol_G17)

Polymer-frame striker pistol modelled on the Gen 4 Glock 17 (Miles approved it on 2026-12-09). There are no maker names or logos. The only markings are "9x19" on the left of the slide and a made-up serial, "HDV417", on the right of the slide and on the right of the dust cover. It has no hammer and no manual safety: the blade in the trigger face is the only safety. Magazine: 17-round double-stack 9x19. Rounds and casings reuse `SM_Round_9mm` / `SM_Casing_9mm` from the M9.

- Blender file: `D:\Claude area\Holdover\art\weapons\pistol_g17\pistol_g17.blend` (collection `G17`, game copies in `EXPORT_Pistol_G17`). `pistol_g17_build.blend` is the same model before the bake.
- Export: `...\pistol_g17\export\` holds `SK_Pistol_G17.fbx`, `SM_Pistol_G17_Mag.fbx` and `T_Pistol_G17_BaseColor/ORM/Normal.png` (2048 px).
- Size as built (traced from a photo at 0.0645 mm per pixel, within about 1 % of the real pistol's published sizes):
  - 200.9 mm long overall; the slide is 185.2 x 25.5 mm.
  - 140.4 mm tall from the slide top to the magazine floor, 144.8 mm including the rear sight.
  - Grip 31.8 mm wide; barrel 114 mm; grip and magazine rake 22 degrees.
  - About 26,100 triangles and one 2K texture set. The hidden recoil-spring coil is a large share of the triangles and could be cut if needed.
- Reference photos: `art\reference\new_guns\` on Miles's PC (sources in `sources.txt` there; see `docs/ASSETS.md`).
- Scripts (`tools/blender/`, copies run from `art\tools\v2` on the PC):
  - `trace_g17.py`: photo outline to `g17_frame.json`.
  - `build_g17_v2.py`: the model.
  - `run_g17_headless.py`: runs build, bake and render as background Blender processes (no Blender window needed).
  - `compare_g17.py`: compares the model's outline with the photos. The right side matches 98.4 %.

## Bones and how each part moves

Positions in millimetres in gun space (X forward, Y left, Z up, bore axis at Z = 0, rear of slide at X = 0). The game's settings (`ApplyPresetG17` in `HoldoverGunData.cpp`) and the move generator (`tools/anim/gen_gun_anims.py`) use these numbers.

| Bone | Pivot (mm) | Motion |
|---|---|---|
| `Root` | 0, 0, 0 | Polymer frame (rail, finger grooves, Gen-4-style grip texture), pins, locking block, guide rod and spring. |
| `Slide` | 0, 0, 0 | Slides straight back along -X. Full travel about 62 mm; held open by the slide stop at about 58 mm. |
| `Striker` | 2.2, 0, 0 | Child of `Slide`, inside it (not visible). Moves forward about 5 mm when it falls. |
| `Barrel` | 176, 0, 0 (axis Y) | Rides back with the slide for about 3 mm, then turns about 2.5 degrees about this pivot near the muzzle (the rear drops about 4.5 mm) and stops. |
| `Trigger` | 83.5, 0, -19.8 | Turns rearward about the trigger pin (left-right axis), about 10 degrees for a full pull. |
| `TriggerSafety` | 79.8, 0, -38.2 | Child of `Trigger`. The blade in the trigger face turns back about 8 degrees as the finger presses it, before the trigger moves. |
| `SlideStop` | 83.5, 12.1, -19.8 | Left side only; it pivots on the trigger pin. Turns up about 5 degrees to catch the slide on an empty magazine (the tab rises about 2 mm). |
| `Takedown` | 100.6, 0, -17.5 | The slide-lock tabs on both sides. Pulled down about 2 mm (-Z) for field stripping. |
| `MagRelease` | 54.4, 16.9, -44 | Button on the left, flush end on the right. Pushes in about 2 mm (toward -Y). |
| `Magazine` | 50, 0, -19 | Drops out along its own axis, raked 22 degrees (down and back). About 120 mm to clear the grip. |
| `MagFollower` | 49.2, 0, -21.0 | Child of `Magazine`. At the top when the mag is empty; drops about 3.4 mm per round along the mag axis. |

Socket bones:

- On the barrel: `Muzzle` (185.5, 0, 0) and `Chamber` (81, 0, 0).
- On the slide: `EjectionPort` (82, -9, 4), `SightRear` (6.6, 0, 12.9, bottom of the U notch) and `SightFront` (172.5, 0, 13.35, top of the front blade).
- On the root: `MagWell` (50, 0, -19) and `GripHand` (22.5, 0, -78).

Rounds eject to the right (-Y). Sight picture: the white dot sits inside the white U when the front blade's top is level with the top of the rear sight (15.45 mm), as on the real pistol; see `renders\sight_picture.png`.

`GripHand` was placed to match the M9's hand position relative to the backstrap and the trigger guard, not the M9's numbers. Check the hold pose on this gun before relying on it.

## Hold pose

`Holdover/Data/HoldPoses/Pistol_G17.json` (2026-12-10) was fitted in the cloud with `tools/hands/sim/grip_fit.py` (PR #74's branch) on a cloud build of this model, starting from the refitted 1911 hold. Thumbs-forward grip: index pad on the trigger, right thumb high on the left of the frame, support thumb forward along the frame under the slide. Wrists at aim: right 33° bend / 9° sideways, left 2° / 13°. The fit used three small options added to `grip_fit.py` (copy with them: `/mnt/project-files/holdover_hands/grips/g17/grip_fit_with_g17_options.py`): `THUMB_TARGET=Frame` (the G17 has no thumb safety), `LHEIGHT=["index_metacarpal_l",-1.5,3.0]` and `LTHUMB_ZMIN=-1.8` (keep the support hand high). Pictures: `/mnt/project-files/holdover_hands/grips/g17/`.

Refit 2026-12-15 after the first in-game look (right middle finger lying straight along the trigger guard, support
fingers not wrapping): `grip_fit.py`'s grasp step froze a finger whose segment already touched the gun, so it never
closed. With the fix from `rifle_fit.py` (only a new touch stops a joint), the hand 0.8 cm lower under the guard
(`MDROP=0.8`) and the right hand's turn kept within 9 deg (`RAMAX=9`), all fingers wrap and the index pad is on the
trigger (0.07 cm). Wrists at aim: right 33/10 deg, left 6/25 deg. Script copy: `grips/g17/grip_fit_g17_v2.py`,
picture `grips/g17/g17_hold_v2_sheet.jpg`.
