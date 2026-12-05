# Desert range (the second range, started 2026-12-02)

A long-distance range in dry, rocky semi-desert. The look follows Poly Haven's free scanned **Namaqualand** collection
(the Karoo semi-desert of South Africa): stony sand and quartz pebbles underfoot, low grey-green and russet bushes,
succulents and the last spring flowers, sculptural quiver trees, and rounded granite boulder hills ("koppies"). Every
plant and rock comes from one real place, so they match each other. Late-afternoon sun, a deep clear sky with a few
clouds, mountains in the haze on the horizon.

Pick it with `RangeName=Desert` under `[/Script/Holdover.HoldoverGameMode]` in `Config/DefaultGame.ini`, or for one
launch with the map option `?Range=Desert`. The woods range stays the default.

## Layout (shooter at the origin facing downrange, metres)

| Part | Where and how |
|---|---|
| Firing line | A 23 m wide concrete slab under a steel-framed shade roof of rusty corrugated iron, timber baffle board along its front, timber screens between five bays (yours to your right), concrete road barriers at both ends, a red range flag, a range-rules board, jerrycans, ammo boxes, crates, a generator, plastic chairs and a camping table behind the line |
| Behind the line | A gravel parking spot where the farm track arrives, a stack of old tyres, a rusty barrel, a picnic table, two quiver trees |
| Lane | About 44 m wide, graded smooth long ago, edges ragged and wandering; sparse low bushes, grass tufts, stones and succulents grow in it everywhere except on a line of fire |
| Targets | Paper at 7, 10, 15, 25, 50, 100, 150, 200 and 300 m, near ones to the left and far ones to the right (6.4 m left to 11 m right), each at its own angle from the eye so none hides behind a nearer one, each with a trodden path from the track |
| Steel | Plate rack right at 10 m, three poppers right at 20 m, three hanging plates left at 50 m, a 12 inch plate left at 100 m, an 18 inch gong right at 200 m and a 24 inch gong left at 300 m; no line of sight to paper or steel passes within 25 cm of anything nearer, and nothing grows in those lines. The scoring monitor stands on your bench like on the woods range |
| Distance boards | 25, 50, 100, 150, 200, 250 and 300 m on the left |
| Farm track | A two-track with red wheel ruts and grass on the hump, from the gate behind-left past the parking spot, down the left of the lane to the backstop |
| Dry wash | A sandy stream bed about a metre deep winding across the range at about 127 m, thicker bushes and washed-up dead wood along it |
| Backstop | A 6.5 m bulldozed earth bank at about 322 m, gullies down its face, with a granite koppie rising 34 m behind it |
| Koppies | Ten granite boulder hills (13 to 42 m high) on both sides and beyond, each piled with rounded boulders, boulder heaps and rock faces, quiver trees on their slopes |
| Fences | Wooden-post wire fences along both sides (about 63 m out) and across the back, with a gap for the track |
| Power line | Wooden poles with sagging wires crossing the plain behind the range, horizon to horizon |
| Far away | Low hills from about 450 m, mountains up to about 260 m high from 1 to 2.5 km, higher ahead than behind |

## How it is built

`Range/HoldoverDesertRange` builds everything when you press Play in the empty map (the same seed lays out the same desert).

- **Ground**: 110 Nanite tiles (48 m, 0.5 m cells) over the range, plus one coarse far mesh (8 m cells, 6 km across)
  for the hills and mountains, tucked a metre under the tiles' edge (`/Game/Range/Desert/Ground`), baked from the
  class's own height and paint functions by `tools/unreal/build_desert_ground.py` (C++: `Range/HoldoverDesertGround`).
  Vertex colours paint `MI_DesertGround`: stony Namaqualand sand as the base (with a second sandy gravel in patches),
  loose pale sand (R), worn red soil (G: track ruts, paths, backstop), gravel (B: parking, round the slab) and bare
  granite (A: koppies, flat rock pavements, steep far slopes). Bump `AHoldoverDesertRange::GroundVersion` and re-bake
  after changing the ground shape. Without the tiles a generated ground stands in (range area only).
- **Plants and rocks** (all Poly Haven, CC0): namaqualand boulders, boulder piles, cliffs, rocks and quartz stones;
  quiver trees (live and dead); searsia, rooibos, didelta and othonna bushes; cheiridopsis, ice plant and leipoldtia
  succulents; five wildflowers; dead quiver branches, bark and leaves. Dry grass is the woods range's grass in a
  bleached material (`MI_DesertDryGrass_01/02`, tint `DryGrassTint`).
- **Shelter, fences, signs, power line**: engine shapes with world-projected Poly Haven textures (concrete, rusty
  steel, rusty corrugated iron, weathered planks: `MI_DesertConcrete/Steel/Roof/Timber`).
- **Light**: low warm sun behind-left (24° up, 4900 K), sky atmosphere with a little dust, volumetric clouds, thin
  far haze, eye adaptation.
- **Sounds**: ground is "Dirt", rocks and the slab "Concrete", roof and posts "Steel", timber "Wood".

## Tuning without a rebuild

Config section `[/Script/Holdover.HoldoverDesertRange]` in `Config/DefaultGame.ini`: `Density`, `ShrubDensity`,
`SucculentDensity`, `GrassDensity`, `FlowerDensity`, `QuiverTreeDensity`, `RockDensity`, `StoneDensity`, `DetailReach`,
`SmallCull`, `DryGrassTint`, `SunPitch`, `SunBearing`, `SunLux`, `SunKelvin`, `SkyHaze`, `bClouds`, `FogDensity`,
`ExposureBias`, `EyeMinEV`, `EyeMaxEV`, `WhiteBalance`, `Saturation`, `Contrast` and more (see the header). Layout
values (`LaneHalfWidth`, `BackstopToe`, `KoppieHeight`, `MountainHeight`, `WashDepth`...) change the ground, so they
need a re-bake.

## Pipeline (on the PC, editor closed, headless)

1. `tools/range/fetch_polyhaven.py desert` (Blender's Python): downloads the CC0 models and textures into `art/polyhaven`.
2. `tools/unreal/import_desert_assets.py`: imports them to `/Game/Range/Desert/PolyHaven` and `/Game/Range/Desert/Textures`.
3. `tools/unreal/make_desert_materials.py`: ground, world, foliage, surface and dry-grass materials; usage flags.
4. `tools/unreal/build_desert_ground.py`: bakes the ground.
5. `tools/range/desert_round.ps1 -Name rN [-Build] [-Import] [-Materials] [-Bake]`: waits for a free PC, builds, runs
   the steps asked for, then 12 eye-level check pictures at 1920x1080 on the desert range and a contact sheet in
   `art/range/desert/rN`.

The woods range's grass (`/Game/Range/Woods/PolyHaven/grass_medium_01/02`) and `stone_01` are reused, so the woods
assets must be imported too.
