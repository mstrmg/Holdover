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
| Glock-style striker pistol and magazine (`Pistol_G17`) | Blender (Claude, Python) | Original model traced from reference photos at true size (2026-12-10), no third-party meshes or textures, no maker markings (only "9x19" and a made-up serial); reuses the M9's 9 mm round and casing. |
| Mosin-style bolt-action rifle (`Rifle_Mosin`), 5-round stripper clip, 7.62x54R round and casing | Blender (Claude, Python) | Original model traced from a public-domain museum photo at true size (2026-12-10), no third-party meshes or textures, no markings. |
| SKS-style carbine (`Rifle_SKS`) and its 10-round stripper clip | Blender (Claude, Python) | Original model traced from a public-domain museum photo at true size (2026-12-10), no third-party meshes or textures, no markings. |
| Lever-action rifle (`Rifle_Lever`), .30-30 round and casing | Blender (Claude, Python) | Original model traced at true size from a side photo used only as a shape guide (2026-12-15), no third-party meshes or textures, no markings. |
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

Reference photos used only as a guide for gun outlines (not shipped in the game; kept in `art/reference/new_guns/` on Miles's PC, sources in `sources.txt` there):

| Photo | Source | License |
|---|---|---|
| Glock 17 Gen 4, right and left sides (`g17_gen4_mod45160304.jpg`, `g17_gen4_mod45160305.jpg`) | Wikimedia Commons, UK Ministry of Defence photos 45160304 and 45160305 | Open Government Licence v1.0; attribution: "Contains public sector information licensed under the Open Government Licence v1.0", Crown copyright, UK MOD |
| Glock 17 on a transparent background (`g17_transparent_pd`) | Wikimedia Commons | Public domain |
| Mosin-Nagant M1891 and SKS side views | Wikimedia Commons, Armémuseum (Swedish Army Museum) | Public domain |
| Winchester Model 1894 side view | Wikimedia Commons | CC0 1.0 (overexposed and crooked; downloaded but not used for the trace) |
| "Winchester-94-32spl noBG" by Waltherppx (the lever-action's outline was traced from it) | Wikimedia Commons | CC BY-SA 4.0 (guide only: nothing from the photo is in the model, its textures or this repo) |

Other ambientCG textures were downloaded to compare and are not used in any model (for example Planks040, Metal009, Wood094, Ground037). They sit in `art/textures/` and are also CC0.

Downloaded copies are kept in `art/textures/<AssetId>/` on Miles's PC (binary files, added through Git LFS from his PC).

## Generated effects and sounds (made for Holdover, no third-party material)

| Asset | Made with | Notes |
|---|---|---|
| Muzzle flash atlas (`T_MuzzleFlash`: cores, plumes, end-on bursts, fireballs) and smoke atlas (`T_MuzzleSmoke`) | `tools/fx/gen_fx_textures.py` (Python + numpy, procedural noise) | Written to `art/fx/textures/` on Miles's PC, imported to `/Game/FX` by `tools/unreal/import_fx.py`. 2K. |
| Steel target motion sounds: chains, plates on their stops, popper and rack plate falls | `tools/audio/gen_steel_audio.py` (Python + numpy modal synthesis) | Written to `art/audio/Range/` on Miles's PC, imported to `/Game/Audio/Range` by `tools/unreal/import_range_audio.py`. |
| Gun shots, echo tails and the action cycling inside a shot (handling, brass and drop sounds are recordings now, see below) | `tools/audio/gen_gun_audio.py` (Python + numpy synthesis) | Written to `art/audio/` on Miles's PC, imported to `/Game/Audio` by `tools/unreal/import_fx.py`. |
| `M_MuzzleFlash`, `M_MuzzleSmoke`, `M_Brass` materials | `tools/unreal/import_fx.py` | Built by script; `M_Brass` is assigned to the `SM_Casing_*` meshes. |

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

