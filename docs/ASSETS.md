# Asset sources and licenses

Every asset in the game, where it came from, and its license.

## Original assets (made for Holdover)

| Asset | Made with | Notes |
|---|---|---|
| M9-style pistol, magazine, 9 mm round and casing | Blender (Claude, Python) | Original model built from public reference photos and published dimensions (2026-11-28), no third-party meshes or textures, no markings; textures baked from procedural Blender materials. |
| AK-style rifle, magazine, 7.62x39 round and casing | Blender (Claude, Python) | Original model built from public reference photos and published dimensions (2026-11-28), no third-party meshes or textures, no markings. |
| FAL-style rifle, magazine, 7.62x51 round and casing | Blender (Claude, Python) | Original model built from public reference photos and published dimensions (2026-11-28), no third-party meshes or textures, no markings. |
| 1911-style pistol, magazine, .45 ACP round and casing | Blender (Claude, Python) | Original model built from public reference photos and published dimensions (2026-11-28), no third-party meshes or textures, no markings. |
| M16A2-style rifle (fixed carry handle), magazine, 5.56x45 round and casing | Blender (Claude, Python) | Original model built from public reference photos and published dimensions (2026-11-28), no third-party meshes or textures, no markings. |
| AR-15-style carbine, magazine, 5.56x45 round and casing | Blender (Claude, Python) | Original model, no third-party meshes or textures. |
| Paper target on wooden stand, steel plate on post, popper, shooting bench, stool, shooting mat, distance marker signs (5, 10, 25, 50 m) | Blender (Claude, Python) | Original low-poly models in `art/props/` (source `range_props.blend`, FBX per prop). Bullseye paper texture and sign lettering are generated in Blender. Wood and steel use the third-party textures below. |
| Plate rack, no-shoot target on stand, barricade, sandbag rest (lumpy, redone), ammo can | Blender (Claude, Python) | Original low-poly models in `art/props/`, same source file. The no-shoot paper (red border and X) is generated in Blender. Sandbags and the ammo can use plain procedural colours; the rest use the textures below. |
| Target frame, cardboard silhouette on stake, lane divider, spent-brass bin, steel gong on frame, bench seat, "FIRING LINE" and "CEASE FIRE" signs | Blender (Claude, Python) | Original low-poly models in `art/props/`, same source file. Sign lettering uses Blender's built-in font converted to mesh. |
| Woods range ground (`SM_WoodsGround_*`): valley, lane, pad, walkway, paths, forest floor | Unreal (Claude, C++ `Range/HoldoverWoodsGround`) | Original, baked from the range's own layout functions; textures below. |
| Firing-line shelter, rules board | Unreal (Claude, C++, built from engine cubes) | Original; world-projected Wood049 and Ground068 textures. |

## Third-party assets

| Asset | Source | License | Used on |
|---|---|---|---|
| Wood049 (1K JPG: color, roughness, normal) | ambientCG, https://ambientcg.com/a/Wood049 | CC0 1.0 (public domain) | Posts, feet, backer board, bench, stool, sign posts, barricade, plate rack, frames, dividers |
| Metal038 (1K JPG: color, roughness, metalness, normal) | ambientCG, https://ambientcg.com/a/Metal038 | CC0 1.0 (public domain) | Steel plates, popper, hinge and clips, plate rack hangers, ammo can latch, gong |
| ScatteredLeaves009 (1K JPG: color, roughness, normal) | ambientCG, https://ambientcg.com/a/ScatteredLeaves009 | CC0 1.0 (public domain) | Forest ground patch, forest range floor |
| Rock063 (1K JPG: color, roughness, normal) | ambientCG, https://ambientcg.com/a/Rock063 | CC0 1.0 (public domain) | Forest rocks |
| Bark014 (1K JPG: color, roughness, normal) | ambientCG, https://ambientcg.com/a/Bark014 | CC0 1.0 (public domain) | Forest logs, stumps and branches |
| Cardboard002 (1K JPG: color, roughness, normal) | ambientCG, https://ambientcg.com/a/Cardboard002 | CC0 1.0 (public domain) | Cardboard silhouette |
| Gravel042 (1K JPG: color, roughness, normal) | ambientCG, https://ambientcg.com/a/Gravel042 | CC0 1.0 (public domain) | Forest range firing pad (until Megascans) |
| Ground037 (1K JPG: color, roughness, normal) | ambientCG, https://ambientcg.com/a/Ground037 | CC0 1.0 (public domain) | Forest range lane and berm grass (until Megascans) |
| Ground068 (1K JPG: color, roughness, normal) | ambientCG, https://ambientcg.com/a/Ground068 | CC0 1.0 (public domain) | Forest range dirt paths (until Megascans) |
| Ground076 (1K JPG: color, roughness, normal) | ambientCG, https://ambientcg.com/a/Ground076 | CC0 1.0 (public domain) | Forest range backstop earth (until Megascans) |
| Megaplants: European Hornbeam, European Beech, English Oak (trees), Elder, European Spindle (young trees and shrubs), Bracken Fern | Fab, Quixel Megaplants, added in the editor 2026-11-20 (in `/Game/Megaplant_Library/`, untracked Content on Miles's PC) | Fab Standard License (free; accepted by Miles in the Fab window) | Forest range trees, understory and ferns |
| Wild Grass (medium quality) | Fab, Quixel Megascans, added 2026-11-20 (in `/Game/Fab/Megascans/`) | Fab Standard License (free) | Forest range tall grass along the lane and on the berms |
| MakeHuman base mesh hm08 (arms and hands), its game-engine rig weights and fingernail mask | MPFB2, https://github.com/makehumancommunity/mpfb2 (`src/mpfb/data/`), downloaded 2026-11-29 | CC0 1.0 (released by Data Collection AB, 2020) | Realistic first-person arms and hands (`SKM_ArmsSkin`, fitted to the mannequin skeleton by `tools/hands/`; skin textures baked from procedural Blender materials) |

Other ambientCG textures were downloaded to compare and are not used in any model (for example Planks040, Metal009, Wood094, Ground037). They sit in `art/textures/` and are also CC0.

Downloaded copies are kept in `art/textures/<AssetId>/` on Miles's PC (binary files, added through Git LFS from his PC).

## Generated effects and sounds (made for Holdover, no third-party material)

| Asset | Made with | Notes |
|---|---|---|
| Muzzle flash atlas (`T_MuzzleFlash`: cores, plumes, end-on bursts, fireballs) and smoke atlas (`T_MuzzleSmoke`) | `tools/fx/gen_fx_textures.py` (Python + numpy, procedural noise) | Written to `art/fx/textures/` on Miles's PC, imported to `/Game/FX` by `tools/unreal/import_fx.py`. 2K. |
| Steel target motion sounds: chains, plates on their stops, popper and rack plate falls | `tools/audio/gen_steel_audio.py` (Python + numpy modal synthesis) | Written to `art/audio/Range/` on Miles's PC, imported to `/Game/Audio/Range` by `tools/unreal/import_range_audio.py`. |
| Gun shots, echo tails and the action cycling inside a shot (handling, brass and drop sounds are recordings now, see below) | `tools/audio/gen_gun_audio.py` (Python + numpy synthesis) | Written to `art/audio/` on Miles's PC, imported to `/Game/Audio` by `tools/unreal/import_fx.py`. |
| `M_MuzzleFlash`, `M_MuzzleSmoke`, `M_Brass` materials | `tools/unreal/import_fx.py` | Built by script; `M_Brass` is assigned to the `SM_Casing_*` meshes. |
| Bullet impact atlases (`T_ImpactPaper`, `T_ImpactSteel`, `T_ImpactWood`, `T_ImpactGround` marks with normal and mask maps; `T_ImpactBits` flying pieces; `T_ImpactDust`) | `tools/fx/gen_impact_textures.py` (Python + numpy, procedural) | Written to `art/fx/impacts/` on Miles's PC, imported to `/Game/FX/Impacts` by `tools/unreal/import_impacts.py`. 2K. |
| Bullet impact sounds (`SW_Impact_*`, `SW_Ricochet_*`) | `tools/audio/make_impact_audio.py` (Python + numpy synthesis, layered with the CC0 recordings below when present) | Written to `art/audio/Impacts/`, imported to `/Game/Audio/Impacts` by `tools/unreal/import_impacts.py`. |
| `M_ImpactMark`, `MI_Mark_*`, `M_ImpactBits`, `M_ImpactDust`, `M_ImpactSpark` materials | `tools/unreal/import_impacts.py` | Built by script. |

## Freesound recordings (gun handling, brass and drops, downloaded 2026-11-29)

Real recordings replace the synthesized handling sounds (racking, bolts, magazines, safeties, dry fire, holster, pouch) and the brass, live round and magazine landing sounds. Shots, echo tails and the action noise inside a shot stay synthesized. The 128 kbps previews were downloaded to `art/audio_src/freesound/` on Miles's PC, decoded by `tools/audio/decode_mp3_blender.py` and cut by `tools/audio/make_foley_audio.py` into the same file names the game already uses. All CC0 (no credit needed; credited here anyway).

| Sound | Source | License | Used for |
|---|---|---|---|
| Glock 19 Handgun Pistol Slide Cocking Sounds by jackthemurray (Freesound 393734) | https://freesound.org/people/jackthemurray/sounds/393734/ | CC0 1.0 | Handling, brass and drops (cut by `tools/audio/make_foley_audio.py`) |
| Browning Hi-Power handgun being cocked 5x by serøutōnin--deprivəd (Freesound 674744) | https://freesound.org/people/ser%C3%B8ut%C5%8Dnin--depriv%C9%99d/sounds/674744/ | CC0 1.0 | Handling, brass and drops (cut by `tools/audio/make_foley_audio.py`) |
| A Glock handgun having its magazine removed and re-inserted // 3 takes by serøutōnin--deprivəd (Freesound 854460) | https://freesound.org/people/ser%C3%B8ut%C5%8Dnin--depriv%C9%99d/sounds/854460/ | CC0 1.0 | Handling, brass and drops (cut by `tools/audio/make_foley_audio.py`) |
| Dry Fire by brianhanson2nd (Freesound 171211) | https://freesound.org/people/brianhanson2nd/sounds/171211/ | CC0 1.0 | Handling, brass and drops (cut by `tools/audio/make_foley_audio.py`) |
| Taurus G2c Safety Switch by NoonerBear (Freesound 589843) | https://freesound.org/people/NoonerBear/sounds/589843/ | CC0 1.0 | Handling, brass and drops (cut by `tools/audio/make_foley_audio.py`) |
| A pistol or revolver being holstered/unholstered; 3 takes by serøutōnin--deprivəd (Freesound 755986) | https://freesound.org/people/ser%C3%B8ut%C5%8Dnin--depriv%C9%99d/sounds/755986/ | CC0 1.0 | Handling, brass and drops (cut by `tools/audio/make_foley_audio.py`) |
| EQUIPTact_DumpPouch_DropMagazine_05 by mosszaaa (Freesound 736382) | https://freesound.org/people/mosszaaa/sounds/736382/ | CC0 1.0 | Handling, brass and drops (cut by `tools/audio/make_foley_audio.py`) |
| AK-47 assault rifle being cocked 3x by serøutōnin--deprivəd (Freesound 675008) | https://freesound.org/people/ser%C3%B8ut%C5%8Dnin--depriv%C9%99d/sounds/675008/ | CC0 1.0 | Handling, brass and drops (cut by `tools/audio/make_foley_audio.py`) |
| Cocking M16.aif by maurosama (Freesound 133814) | https://freesound.org/people/maurosama/sounds/133814/ | CC0 1.0 | Handling, brass and drops (cut by `tools/audio/make_foley_audio.py`) |
| An M16 Rifle being reloaded while empty; full sequence by serøutōnin--deprivəd (Freesound 725397) | https://freesound.org/people/ser%C3%B8ut%C5%8Dnin--depriv%C9%99d/sounds/725397/ | CC0 1.0 | Handling, brass and drops (cut by `tools/audio/make_foley_audio.py`) |
| AK-47 Assault Rifle being unloaded and reloaded by serøutōnin--deprivəd (Freesound 674742) | https://freesound.org/people/ser%C3%B8ut%C5%8Dnin--depriv%C9%99d/sounds/674742/ | CC0 1.0 | Handling, brass and drops (cut by `tools/audio/make_foley_audio.py`) |
| AR15 M4 Gun Hardware Magazine Movement Sounds by jackthemurray (Freesound 393732) | https://freesound.org/people/jackthemurray/sounds/393732/ | CC0 1.0 | Handling, brass and drops (cut by `tools/audio/make_foley_audio.py`) |
| A rifle being dry fired once by serøutōnin--deprivəd (Freesound 725402) | https://freesound.org/people/ser%C3%B8ut%C5%8Dnin--depriv%C9%99d/sounds/725402/ | CC0 1.0 | Handling, brass and drops (cut by `tools/audio/make_foley_audio.py`) |
| Brass bullet shell casing drop onto concrete, multiple takes by GrayJoy (Freesound 210102) | https://freesound.org/people/GrayJoy/sounds/210102/ | CC0 1.0 | Handling, brass and drops (cut by `tools/audio/make_foley_audio.py`) |
| Bouncing Shell Casings (Various Sizes) by GryffDavid (Freesound 318964) | https://freesound.org/people/GryffDavid/sounds/318964/ | CC0 1.0 | Handling, brass and drops (cut by `tools/audio/make_foley_audio.py`) |
| Foley_Ammo_Bullet_Shell_Concrete_Drop_Sequence_Mono.wav by Nox_Sound (Freesound 490309) | https://freesound.org/people/Nox_Sound/sounds/490309/ | CC0 1.0 | Handling, brass and drops (cut by `tools/audio/make_foley_audio.py`) |
| .30 Shell Bouncing by Danwardvs (Freesound 205126) | https://freesound.org/people/Danwardvs/sounds/205126/ | CC0 1.0 | Handling, brass and drops (cut by `tools/audio/make_foley_audio.py`) |
| BLLTShel_30CAL BULLET DROP_MP.wav by MPierluissi (Freesound 460859) | https://freesound.org/people/MPierluissi/sounds/460859/ | CC0 1.0 | Handling, brass and drops (cut by `tools/audio/make_foley_audio.py`) |
| Bullet Shell Thrown On Table.wav by LilMati (Freesound 370805) | https://freesound.org/people/LilMati/sounds/370805/ | CC0 1.0 | Handling, brass and drops (cut by `tools/audio/make_foley_audio.py`) |
| Bullet Shells Thrown In Basket.wav by LilMati (Freesound 371199) | https://freesound.org/people/LilMati/sounds/371199/ | CC0 1.0 | Handling, brass and drops (cut by `tools/audio/make_foley_audio.py`) |
| Bullet Shell 1 by magnuswaker (Freesound 522092) | https://freesound.org/people/magnuswaker/sounds/522092/ | CC0 1.0 | Handling, brass and drops (cut by `tools/audio/make_foley_audio.py`) |
| Mag drop:table.mp3 by Pjkasinski3 (Freesound 171620) | https://freesound.org/people/Pjkasinski3/sounds/171620/ | CC0 1.0 | Handling, brass and drops (cut by `tools/audio/make_foley_audio.py`) |
| Pistol or revolver dropped on floor 3x by serøutōnin--deprivəd (Freesound 677157) | https://freesound.org/people/ser%C3%B8ut%C5%8Dnin--depriv%C9%99d/sounds/677157/ | CC0 1.0 | Handling, brass and drops (cut by `tools/audio/make_foley_audio.py`) |
| 22lr revolver handling clicking foley by serøutōnin--deprivəd (Freesound 677159) | https://freesound.org/people/ser%C3%B8ut%C5%8Dnin--depriv%C9%99d/sounds/677159/ | CC0 1.0 | Handling, brass and drops (cut by `tools/audio/make_foley_audio.py`) |
| A pistol being moved around and handled w/ foley by serøutōnin--deprivəd (Freesound 725400) | https://freesound.org/people/ser%C3%B8ut%C5%8Dnin--depriv%C9%99d/sounds/725400/ | CC0 1.0 | Handling, brass and drops (cut by `tools/audio/make_foley_audio.py`) |
| A rifle being moved around and handled w/ magazine removals by serøutōnin--deprivəd (Freesound 725403) | https://freesound.org/people/ser%C3%B8ut%C5%8Dnin--depriv%C9%99d/sounds/725403/ | CC0 1.0 | Handling, brass and drops (cut by `tools/audio/make_foley_audio.py`) |

## Poly Haven (woods range, downloaded 2026-11-27 with Miles's OK)

All from https://polyhaven.com, license CC0 1.0 (public domain), 2K glTF/JPG, fetched by `tools/range/fetch_polyhaven.py` into `art/polyhaven/`, imported to `/Game/Range/Woods/PolyHaven` and `/Game/Range/Woods/Textures`.

| Assets | Used for |
|---|---|
| Models: boulder_01, rock_07, rock_09, rock_moss_set_01, rock_moss_set_02, stone_01 | Rock outcrops, stones, boulders at the lane edge |
| Models: dead_tree_trunk, dead_tree_trunk_02, tree_stump_01, tree_stump_02, root_cluster_01, root_cluster_02, single_root, dry_branches_medium_01 | Fallen trunks, stumps, root plates, fallen branches and twigs, brush heaps |
| Models: fern_02, moss_01, shrub_01 to shrub_04, nettle_plant, celandine_01, grass_medium_01, grass_medium_02 (with their alpha masks) | Ferns, low plants, moss and grass |
| Models: old_military_crate, Barrel_02, hatchet | Ammo crates at the firing line, rubbish barrel, hatchet in a stump |
| Textures: forest_leaves_02, forest_leaves_04, leaves_forest_ground, forest_ground_05, dirt_floor, leafy_grass, mossy_rock, gravel, moss_wood, bark_brown_02 | Ground layers (leaf litter, worn soil, lane grass, gravel) |

## Freesound recordings (bullet impacts)

Short real hits from these CC0 recordings are layered over the synthesised impact sounds by `tools/audio/make_impact_audio.py` (fetched by `tools/audio/fetch_impact_sounds.py`, which keeps CC0 only). Downloaded 2026-12-03; all CC0 (no credit needed; credited here anyway).

| Sound | Source | License | Used for |
|---|---|---|---|
| bullet ricochet.wav by aust_paul (Freesound 30932) | https://freesound.org/people/aust_paul/sounds/30932/ | CC0 1.0 | Bullet impacts (layered by `tools/audio/make_impact_audio.py`) |
| .22 ricochet.mp3 by cedarstudios (Freesound 148827) | https://freesound.org/people/cedarstudios/sounds/148827/ | CC0 1.0 | Bullet impacts (layered by `tools/audio/make_impact_audio.py`) |
| ricochet.mp3 by cedarstudios (Freesound 148840) | https://freesound.org/people/cedarstudios/sounds/148840/ | CC0 1.0 | Bullet impacts (layered by `tools/audio/make_impact_audio.py`) |
| Gravel Impacts and Falls.wav by lolamadeus (Freesound 179341) | https://freesound.org/people/lolamadeus/sounds/179341/ | CC0 1.0 | Bullet impacts (layered by `tools/audio/make_impact_audio.py`) |
| Small Rock and Stone Hits 2.wav by lolamadeus (Freesound 179360) | https://freesound.org/people/lolamadeus/sounds/179360/ | CC0 1.0 | Bullet impacts (layered by `tools/audio/make_impact_audio.py`) |
| Foley bullet hit metal.wav by martian (Freesound 182240) | https://freesound.org/people/martian/sounds/182240/ | CC0 1.0 | Bullet impacts (layered by `tools/audio/make_impact_audio.py`) |
| Foley bullet hit metal pipe.wav by martian (Freesound 182262) | https://freesound.org/people/martian/sounds/182262/ | CC0 1.0 | Bullet impacts (layered by `tools/audio/make_impact_audio.py`) |
| Metal Sheet Hit by Stereo Surgeon (Freesound 262516) | https://freesound.org/people/Stereo%20Surgeon/sounds/262516/ | CC0 1.0 | Bullet impacts (layered by `tools/audio/make_impact_audio.py`) |
| Wood Impact by michorvath (Freesound 269717) | https://freesound.org/people/michorvath/sounds/269717/ | CC0 1.0 | Bullet impacts (layered by `tools/audio/make_impact_audio.py`) |
| Single rock hitting wood.wav by worthahep88 (Freesound 319226) | https://freesound.org/people/worthahep88/sounds/319226/ | CC0 1.0 | Bullet impacts (layered by `tools/audio/make_impact_audio.py`) |
| Wood impact 1.wav by deleted_user_2104797 (Freesound 325267) | https://freesound.org/people/deleted_user_2104797/sounds/325267/ | CC0 1.0 | Bullet impacts (layered by `tools/audio/make_impact_audio.py`) |
| Wood impact 5.wav by deleted_user_2104797 (Freesound 325271) | https://freesound.org/people/deleted_user_2104797/sounds/325271/ | CC0 1.0 | Bullet impacts (layered by `tools/audio/make_impact_audio.py`) |
| Stone hit by CamoMano (Freesound 431019) | https://freesound.org/people/CamoMano/sounds/431019/ | CC0 1.0 | Bullet impacts (layered by `tools/audio/make_impact_audio.py`) |
| Leaves Crunching by PaulOcone (Freesound 460236) | https://freesound.org/people/PaulOcone/sounds/460236/ | CC0 1.0 | Bullet impacts (layered by `tools/audio/make_impact_audio.py`) |
| Bullet impact ground (subsonic) SFX by modusmogulus (Freesound 789388) | https://freesound.org/people/modusmogulus/sounds/789388/ | CC0 1.0 | Bullet impacts (layered by `tools/audio/make_impact_audio.py`) |
