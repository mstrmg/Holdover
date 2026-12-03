# Bullet impacts

What you see and hear where a bullet lands: holes in paper, lead splash and dents on steel, splinters from wood and
bark, dirt, leaves, grass and moss thrown up from the ground, chips and sparks from rock, and the sounds of all of it,
arriving late by the distance (sound travels 343 m/s, so a hit on the 100 m plate is heard 0.3 s after you see it).

Code: `Holdover/Source/Holdover/Impacts/HoldoverImpactSubsystem` (one per level). It listens to the ballistics
subsystem's `OnBulletImpact` and needs no setup: every bullet hit (entry, exit, ricochet) goes through it.

## What each surface does

| Surface | How it is recognised | Marks | Thrown up | Sound |
|---|---|---|---|---|
| Paper | the paper area of a paper target's backer | clean punched hole with a grey lead-wipe ring (pistol) or smaller crisp hole with torn fibres (rifle); tumbling bullets tear keyholes; a ragged exit hole on the back of the cardboard | paper and cardboard confetti, a puff of fibre dust | crisp "pap" |
| Cardboard | the backer outside the paper | rougher hole, torn card | cardboard flakes | same |
| Steel | physical surface 2 (Steel) | grey-white lead splash star on the paint (pistol), bright rifle splash with a dent ring; glancing hits leave a long smear | flattened lead fragments sprayed flat along the face, lead dust, sparks (rifle) | the plate rings, pitched by its size; rifle hits louder and brighter |
| Wood | physical surface 3, target legs, the shelter | splintered entry hole along the grain, blown-out exit on the far side | splinters, wood chips, sawdust | a hollow knock |
| Bark | tree trunk colliders, logs, stumps, roots, branches | bark knocked off showing pale wood | bark chips, splinters, dust | a dull thud |
| Dirt / leaves / grass / moss | the woods ground; which one is picked from the ground paint under the hit | crater of fresh dark soil, or leaves pushed aside, or torn turf | a jet of soil and a dust puff that drifts with the wind, clods, crumbs, leaves fluttering down, grass and moss bits | a thump, plus leaf crunch on litter |
| Gravel / rock / concrete | physical surfaces 5 and 7, rock and boulder meshes | pale chip scar on stone, pebbles pushed aside | stone chips, rock powder, an occasional spark | a hard crack; shallow hits whine away as ricochets |

Everything that falls lands on the ground and stays a while (Rest Time, 14 s) before fading. Marks stay until the range is
reset (`ResetRange`) or the paper is replaced, up to Max Marks (700), oldest first.

## Tuning (Project Settings or DefaultGame.ini, section `[/Script/Holdover.HoldoverImpactSubsystem]`)

| Setting | Default | What it does |
|---|---|---|
| MaxMarks | 700 | holes and marks kept before the oldest fades |
| MarkFadeScreenSize | 0.0015 | marks smaller than this on screen are not drawn (performance) |
| DebrisAmount, DustAmount, SparkAmount | 1 | scale how much is thrown up |
| RestTime | 14 | seconds pieces lie on the ground |
| Wind | (6, 20, 0) | cm/s drift of dust |
| Volume | 1 | impact sound volume |
| SpeedOfSound | 343 | m/s, for the sound delay |
| RifleSpeed | 560 | m/s; faster hits use the rifle looks and sounds |
| MarkRollOffset | 0 | degrees, turns every mark (if grain or smears point the wrong way) |

## Assets and how to rebuild them (Miles's PC, Unreal closed for step 6)

1. Textures: `python -I tools/fx/gen_impact_textures.py` writes `art/fx/impacts/T_Impact*.png` (2K atlases, 4x4 frames:
   paper, steel, wood, ground marks, flying bits, dust). All procedural, nothing third-party.
2. Recordings: `python -I tools/audio/fetch_impact_sounds.py` downloads the CC0 Freesound recordings listed in
   `tools/audio/impact_sources.py` (anything not CC0 is skipped).
3. `blender -b --factory-startup --python tools/audio/decode_mp3_blender.py` decodes them.
4. Sounds: `python -I tools/audio/make_impact_audio.py --preview` writes `art/audio/Impacts/SW_Impact_*_NN.wav` and
   `SW_Ricochet_NN.wav`: synthesised from the physics of each hit, layered with short real hits from the recordings.
   It prints the `docs/ASSETS.md` rows for the recordings it used. `--synth-only` skips the recordings.
5. (Python is Blender's: `"C:\Program Files\Blender Foundation\Blender 5.3\5.3\python\bin\python.exe"`.)
6. `UnrealEditor-Cmd.exe Holdover/Holdover.uproject -run=pythonscript -script="<repo>/tools/unreal/import_impacts.py" -unattended -nop4 -nosplash -NullRHI`
   imports textures to `/Game/FX/Impacts` (and builds `M_ImpactMark`, `MI_Mark_*`, `M_ImpactBits`, `M_ImpactDust`,
   `M_ImpactSpark`) and sounds to `/Game/Audio/Impacts`.

Without the imported assets the game still runs; impacts are just invisible and silent.

## Checking it

`holdover.ImpactShots 1` (console, or `-ExecCmds="holdover.ImpactShots 1"`) fires test shots at every surface (the
nearest paper target, a test steel plate, five kinds of ground, a tree, a rock, a log, a shelter post), in slow motion
for some, and saves pictures from the side, close up and from behind to `Saved/Screenshots/impacts/` with a log in
`impacts_log.txt`, then quits. `holdover.ImpactShots 2` does the same and stays open. `holdover.ImpactFreeze 1`
freezes flying pieces in place to look at them.
