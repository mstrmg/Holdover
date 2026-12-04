# Gun attachments: optics, suppressors, ammo (2026-12-03)

Every gun can take an optic and a suppressor and fire a choice of ammo. The player picks them in the menu
(Esc or Tab, then **Gunsmith**). The choice is saved per gun and comes back the next time the game starts.

All models are original Blender builds (`tools/blender/build_attachments.py`), sized from published dimensions of
common real parts of each kind, with no maker names, logos or markings. Numbers the game needs are copied from the
build into `Holdover/Source/Holdover/Weapons/HoldoverAttachmentCatalog.cpp`.

## What fits what

| Gun | Optics | Mount | Suppressor |
|---|---|---|---|
| M9-style pistol | Pistol red dot | Slide plate over the rear sight (moves with the slide) | 9 mm pistol can (with booster) |
| 1911-style pistol | Pistol red dot | Slide plate over the rear sight | .45 pistol can (with booster) |
| AK-style rifle | Tube red dot, 4x prism | Side rail plate with a cam-lever side mount, rail bridged over the dust cover | 7.62x39 can over the brake |
| FAL-style rifle | Tube red dot, 4x prism | Rail clamped over the top cover | 7.62x51 can over the flash hider |
| M16A2-style rifle | Tube red dot, 4x prism | Rail bolted to the carry handle | 5.56 can over the flash hider |
| AR-15-style carbine | Tube red dot, 4x prism | Its own top rail (the flip-up rear sight folds down when an optic is on) | 5.56 can |

Ammo: every load in the ammo library for the gun's cartridge (see [../BALLISTICS.md](../BALLISTICS.md)).

## The optics

| Optic | What it is | Key numbers |
|---|---|---|
| Pistol red dot (`Opt_MiniDot`) | Small open reflex sight with a hood | 3 MOA dot, sight line 16.6 mm over the plate, 45 g, zeroed at 25 m |
| Tube red dot (`Opt_TubeDot`) | 30 mm tube dot on a lower-third mount, flip caps open | 2 MOA dot, sight line 39 mm over the rail, 215 g, zeroed at 50 m |
| 4x prism (`Opt_Prism4x`) | 4x32 prism with an etched, lit reticle and thumb-nut mount | 4x, 7 degree field, 65 mm eye relief, 8 mm exit pupil, 400 g, zeroed at 100 m |

How they behave:

- **Red dots** are collimated: the dot is drawn where the optic's axis points, so it stays on the target whatever
  your head does, as long as you can see it through the window. Moving your head does not move the dot.
- **The 4x prism** shows a real magnified picture (a second camera renders the view through the optic). The picture
  goes dark at the edges and a black crescent (scope shadow) creeps in when your eye is off the axis or at the wrong
  distance, like a real prism. The reticle is a lit dot inside a horseshoe for close range and an etched post with
  hold marks below it for distance. When aiming, the gun is pulled a little toward or away from the eye (up to 8 cm)
  so your eye sits at the eye relief.
- Optics sit where a shooter would put them: red dots in the middle of the rail, the prism as far back as its eye
  relief needs, within the rail.
- Every optic is zeroed for the chosen load at its zero distance (bullet drop worked out by the ballistics code).

## The suppressors

Each can locks over the gun's own muzzle device. What changes when one is fitted:

| | 9 mm can | .45 can | 5.56 | 7.62x39 | 7.62x51 |
|---|---|---|---|---|---|
| Length past the muzzle | 19.2 cm | 20.3 cm | 15 cm | 17.5 cm | 16.5 cm |
| Shot | a sharp slap, like a nail gun | a dull thump | a hard crack-slap | louder, rougher | the loudest of the cans |
| Bullet crack downrange | yes (standard 9 mm is just faster than sound) | none (the .45 is slower than sound) | yes | yes | yes |
| Action runs faster, throws brass harder | slightly | slightly | a lot (overgassed) | yes | a lot |
| Gas in your face | some | some | more | the most | more |
| Recoil | 12% softer | 12% softer | 20% softer | 15% softer | 20% softer |
| Point of impact shift (MOA) | 1.5 low | 2 low, 0.5 right | 1 up, 0.5 right | 1.5 up, 1 left | 0.8 up, 0.4 right |
| Heat per shot | 3.5 C | 4 C | 7 C | 8 C | 11 C |

- **First round pop:** the first shot after about 25 seconds of rest burns the air in the can: a louder shot and a
  bigger flash. After that the flash is almost gone.
- **Heat:** every shot heats the can (see the table) and it cools slowly (a few minutes).
  Hot cans give off wisps of steam, then make the air above them shimmer, and glow a dull red past about 450 degrees.
- **Sound:** suppressed shots, first-round pops, the bullet crack and the forest echo are synthesised by
  `tools/audio/gen_suppressed_audio.py`. If those sounds are missing, the normal shot is played much quieter instead.

## Ammo choice

Picking a load refills the gun's magazines with it (the chamber is emptied, like unloading and loading again).
The menu shows bullet weight, muzzle speed from that gun's barrel, energy, how well it carries (ballistic
coefficient), typical group size and recoil compared with the default load. Recoil scales with the load's momentum
(bullet plus powder gas).

## Files

| File | What it does |
|---|---|
| `tools/blender/build_attachments.py` | Builds every optic, mount and can (Blender 5.x, after `holdover_lib.py` and `holdover_lib2.py`) |
| `tools/blender/finish_attachments.py` | Unwraps, bakes three 2K texture sets (Optics, Mounts, Sups) and exports `SM_*.fbx` |
| `tools/unreal/import_attachments.py` | Imports them to `/Game/Attachments` and makes every material (metal, red dot glass, scope lens, heat shimmer) |
| `tools/audio/gen_suppressed_audio.py` | Writes the suppressed sounds next to the normal gun sounds; import them with `tools/unreal/import_fx.py` |
| `Weapons/HoldoverAttachmentCatalog` | Every part's numbers, what fits which gun, saving the choice |
| `Weapons/HoldoverGunAttachments` | Puts the parts on the gun, draws the dot and the prism picture, suppressor sound, flash, heat |
| `UI/SHoldoverGunsmithPage` | The Gunsmith menu page |

## Getting them into the game (Miles's PC)

1. Put the exported files in `D:\Claude area\Holdover\art\attachments\export\` (Claude copies them there).
2. Run `tools/audio/gen_suppressed_audio.py`, then `tools/unreal/import_fx.py`, then `tools/unreal/import_attachments.py`
   (Claude runs these through Remote Control).
3. Without the imported models the game still runs: the menu works, ammo choice works, the suppressor still changes
   sound and flash, but no optic or can is drawn.

## Picture test

`holdover.AttachShots 1` (for example `-ExecCmds="holdover.AttachShots 1"` on the gray range) fits every optic and
then the suppressor to every gun in turn and photographs each set-up aimed from the eye, from the side and close
beside the gun; with the suppressor it also photographs a shot (flash held still), the smoke, and the can after
about 20 quick shots. Pictures: `Saved/Screenshots/attach/<GunId>_<part>_<view>.png`. The player's saved choices are
put back at the end, then the game quits (`2` stays open).
