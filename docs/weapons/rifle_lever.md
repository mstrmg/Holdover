# Lever-action rifle (Rifle_Lever)

.30-30 lever-action rifle in the style of the Winchester 1894 (added from the brainstorm on 2026-12-09; built 2026-12-15). Traced at true size from a right-side photo used only as a shape guide (see `docs/ASSETS.md`); the widths are estimates, as there was no top or front photo. No stamps, logos or lettering. Six-round tube magazine under the barrel, loaded one round at a time through the loading gate on the right of the receiver; the lever opens and closes the action (R opens it and it stays open, R again closes it).

- Blender files and export: `D:\Claude area\Holdover\art\weapons\rifle_lever\` (`export\`, `renders\`).
- Export: `SK_Rifle_Lever.fbx` with one material and 2K textures; a loose .30-30 round (64.8 mm, 768 triangles) and an empty casing (51.8 mm, 576 triangles). No clip.
- Size as built: 962.6 mm long, 39.8 mm wide, 183 mm tall, 508 mm barrel. 34,293 triangles. The outline matches the photo at 95.1 % (right side).
- Checked on the PC: all 15 renders looked over (fixed a shading crease on the receiver, streaks round the loading gate, nicks on the butt plate, a hairline behind the side panel); parts posed open, cocked, loading and trigger pulled with nothing going through anything; the exported file re-imported with its 19 bones, size and material.
- Scripts (`tools/blender/`): `trace_lever.py`, `build_lever_v2.py`, `lever_frame.json`.

## Bones and how each part moves

Millimetres, gun space: X forward from the bolt face, Y left, Z up from the bore axis. Every bone's parent is `Root`.

| Bone | Pivot (mm) | Motion |
|---|---|---|
| `Root` | 0, 0, 0 | Receiver, barrel, tube, stock, fore-end, sights. |
| `Bolt` | 0, 0, 0 | Slides 75 mm back. |
| `Lever` | -76, 0, -37 (Y axis) | Turns -55 degrees: the loop swings down and forward. |
| `LeverLink` | -7, 0, -29 (Y axis) | Turns -10 degrees with the lever (rear end drops). |
| `LockingBolt` | -99.5, 0, -5 | Drops 13 mm (12 still touches the bolt), before the bolt moves. |
| `Hammer` | -108.5, 0, -26 (Y axis) | Cocks to -45 degrees (-50 hits the receiver), pushed back as the bolt passes over it. Modelled down. |
| `Trigger` | -111, 0, -43.5 (Y axis) | Turns +10 degrees when pulled. |
| `Carrier` | -62, 0, -24 (Y axis) | The lifter: turns -13 degrees, front end up, to lift the next round. |
| `LoadingGate` | -18.4, -13.4, -16.4 (Z axis) | Turns -18 degrees: the rear swings in as a round is pushed past it. |
| `MagFollower` | 22, 0, -17.2 | Moves 65 mm forward for each round in the tube (back toward the receiver as it empties). Modelled empty. |

Sockets: `Muzzle` (508, 0, 0), `Chamber` (26, 0, 0), `EjectionPort` (-30, 0, 10, on top, pointing up), `SightRear` (56, 0, 18.2), `SightFront` (487, 0, 19), `MagWell` (-36, -14.6, -16.4, the loading gate), `GripHand` (-165, 0, -44), `SupportHand` (120, 0, -14), `Shoulder` (-450, 0, -102, pointing back).

## In the game

- Settings: `UHoldoverGunData::ApplyPresetLever` (slot 0). The bolt waits for the locking bolt (`SlideMotionDelay` 0.15 of the travel), so the locking bolt is clear before the bolt moves; the lever follows the whole travel.
- Moves (`Holdover/Data/GunAnims/Rifle_Lever.json`, from `tools/anim/gen_gun_anims.py`, style "lever"): Fire, DryFire, LeverOpen (the fingers in the loop push it down; the carrier lifts at the end), LeverClose (ActionClose as the hand starts pulling the loop up), RoundLoad (the rifle rolls so the gate faces up, the right thumb pushes a round in and the gate swings in and back), Draw, Holster, Inspect. Not yet checked against the arms.

## Hold pose

`Holdover/Data/HoldPoses/Rifle_Lever.json`, fitted in the cloud on the realistic arms skin with `tools/hands/sim/rifle_fit.py`
(2026-12-15, `GUARD=Lever FORE=ForeEnd`, NEW = the sockets above plus `{"hand_turn": 0, "amax_r": 15, "knuckle_mid": 1}`):
the butt in the same shoulder pocket as the AK, the eye on the sight line, the right hand round the stock wrist and the
top of the lever loop with the knuckles along the bottom of the wrist, middle, ring and little fingers through the loop,
index on the trigger, thumb over the top; the left hand under the fore-end. Right elbow 7 cm below the shoulder, wrists
15/1 deg (right) and 31/7 deg (left) at aim. Without `knuckle_mid` the fingers wrapped up over the top of the deep wrist
and the index pointed up, unable to reach the trigger.
Refit the same day after the first in-game look (support fingers rising beside the rear sight when aiming, the
fore-end is only 3 cm wide): `"lsearch": 0.5` tries the support hand lower, further right and rolled up to 20 deg and
keeps the placement whose closed fingers stay lowest while still touching (chosen: 2 cm right, 1.2 cm lower, rolled 20;
finger tops 1.4 cm above the bore instead of 1.9, left wrist 34/8 deg). Rolling further hid the fingers but lifted the
left forearm across the view.
