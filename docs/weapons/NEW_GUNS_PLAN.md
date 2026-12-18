# New guns plan (December 2026)

Miles asked (2026-12-09) for a plan first, then the build once his PC is back.

**Picked (2026-12-09): 1 striker-fired pistol, 3 bolt-action rifle, 7 SKS-style carbine, and the lever-action rifle from the brainstorm below.** Build order: pistol, bolt-action, SKS, lever-action.

## What the game has now

Six guns, keys 1 to 6: M9-style pistol, AK-style rifle, 1911-style pistol, FAL-style battle rifle, AR-15-style carbine, M16-style rifle. Two pistols with hammers, four rifles that all reload from a box magazine. Nothing yet that loads one round at a time, nothing with a cylinder, no shotgun, no bolt-action (the plan has always listed a bolt-action rifle for "later").

So the new guns are chosen to feel different in the hands, not to be more of the same.

## Candidates

Each is an original model built from public side photos at real size, with no brand names or logos, like the first six.

| # | Gun | What makes it new to play | Build size |
|---|---|---|---|
| 1 | **Striker-fired polymer pistol** (Glock 17-style, 9 mm) | A modern pistol: no hammer, no safety lever, a trigger blade safety, a light crisp trigger. The everyday pistol people actually shoot. | Small: works like the pistols already in the game. |
| 2 | **Pump-action shotgun** (870-style, 12 gauge) | You load shells one at a time into a tube under the barrel and work the pump yourself. Buckshot throws a spread of pellets (a cluster of holes on paper, several hits on steel); slugs fly as one heavy bullet. | Big: new loading, new pellet spread, new hold with the hand on the pump. |
| 3 | **Bolt-action rifle** (Mosin-Nagant-style, 7.62x54R, wood stock) | The four-step bolt: lift, pull back, push forward, push down. Loads from a stripper clip or round by round. Slow, heavy, long-range. | Big: the bolt is a new kind of action. |
| 4 | **Double-action revolver** (686-style, .357, stainless) | Six chambers in a cylinder that swings out. Empties stay in the gun until you push the ejector rod and they all fall at once. Reload one by one or with a speedloader. Fire with a long heavy pull, or cock the hammer first for a light one. | Big: a cylinder instead of a magazine. |
| 5 | **Submachine gun** (MP5-style, 9 mm) | Small, full auto, very controllable. Charging handle at the front left that you lock up and slap down. Uses the same 9 mm as the pistols. | Medium: close to the rifles already in the game. |
| 6 | M1 Garand-style rifle (.30-06) | Loads an 8-round clip pushed in with the thumb; the empty clip flies out with a "ping" after the last shot. | Big: a new clip system. |
| 7 | SKS-style carbine (7.62x39, the AK round) | A fixed 10-round magazine filled from stripper clips; the bolt locks open when empty. | Medium. |
| 8 | .22 rimfire rifle (10/22-style) | Tiny recoil, quiet, a rotary magazine. A relaxed plinker for steel. | Small to medium. |

Clean side photos for all of these are on Wikimedia Commons (several are US government photos, free to use), so each can be traced at true size like the first six.

## Recommended order

1. **Striker-fired pistol first.** Quick to build, uses the pistol code that works today, and checks that the whole pipeline (photo, Blender, bake, hold pose, sounds, import) still runs after the hands and attachment changes.
2. **Pump-action shotgun.** The biggest change in feel, and it brings shot spread, which also suits steel targets.
3. **Bolt-action rifle.** Long-standing item on the plan. Pairs with the scopes already made.
4. **Revolver.**
5. **Submachine gun.**
6. Later, if wanted: M1 Garand, SKS, .22.

## What every gun needs

| Step | Where it is done | Needs Miles's PC? |
|---|---|---|
| Model traced from a side photo at true size, with moving parts on their own bones | Blender scripts in `tools/blender/` | No: can be built and checked in the cloud |
| Textures baked at 2K, exported (skeletal mesh, magazine or loose parts, round and casing) | Blender | No for the bake; yes to copy the large files into the repo (Git LFS) |
| Hold pose for both hands, fitted to the new grip | `tools/anim/hold_remake.py`, `Data/HoldPoses/<GunId>.json` | No |
| Moves: fire, reload, rack/pump/bolt, checks, safety, clearing jams | `tools/anim/gen_gun_anims.py` writes `Data/GunAnims/<GunId>.json` | No |
| Gun settings: rounds, bullet, recoil, sway, sights | `Weapons/HoldoverGunData.cpp` | No to write; yes to build |
| New code for new kinds of action (tube magazine, cylinder, four-step bolt, pellets) | `Weapons/HoldoverGun`, `Player/HoldoverCharacter` | No to write; yes to build |
| Sounds: shot synthesized; handling (pump, bolt, cylinder, shell loading) from CC0 Freesound recordings | `tools/audio/` | No to make; yes to import |
| Attachments: mount, optic, suppressor where it fits | attachments work (PR #70, not merged yet) | Yes |
| Import, game check, automatic play test (`holdover.TestShots`), pictures from the eye | Unreal on Miles's PC | Yes |

Blender runs on only one thread at a time on the PC. Keys 1 to 6 are taken; with more than four new guns the game needs a way to pick a gun at the bench (roadmap item 33) instead of number keys.

## Things to decide per gun (later, one at a time)

- Finish and wood colour.
- Shotgun: barrel length, buckshot or slugs or both.
- Bolt-action: iron sights only, or with a scope option.
- Revolver: barrel length, speedloader or only one by one.

## Brainstorm (2026-12-09), for later

Best fits for the hands-on idea: lever-action rifle (picked), double-barrel shotgun (break open, two triggers), single-action cowboy revolver (cock every shot, load through a gate), black-powder muzzleloader (powder, ball, ramrod, cap). Pistols: Luger-style toggle, broomhandle-style (stripper clip), Hi-Power-style or Makarov-style. Rifles: Lee-Enfield-style bolt, G3-style battle rifle, bullpup (AUG-style), Dragunov-style marksman rifle. Submachine guns: Thompson-style drum, Uzi-style open bolt. Other: break-barrel air rifle. Not picked from the first list: pump shotgun, double-action revolver, MP5-style, M1 Garand-style, .22.
