# M16A2-style rifle (carry handle)

Modeled on the M16A2 with the fixed carry handle (Miles, 2026-11-28: "the m16. with the carry handle"), without any manufacturer markings. It has:

- A forged upper with the fixed carry handle and the A2 rear sight: a dual aperture, with a windage knob and an elevation drum.
- A forward assist, a dust cover and a brass deflector.
- A2 ribbed round handguards with the delta ring.
- A 20 inch barrel with the A2 front sight base, the bayonet lug and the A2 compensator.
- A fixed A2 stock with the trap door and a ridged butt plate, and an A2 pistol grip with a finger swell.
- A 30-round curved aluminium magazine, firing 5.56x45 mm.
- Selector marks reading SAFE, SEMI and BURST.

Finishes: black anodized aluminium, dark phosphate steel and black polymer.

It is traced at true size from a right-side photo (overall about 1006 mm, 508 mm barrel, sight line 56 mm above the bore). The build scripts are:

- `tools/blender/trace_m16.py`, which writes the outlines to `m16_frame.json`.
- `tools/blender/build_m16_v2.py`, which runs after `holdover_lib.py` and `holdover_lib2.py`.
- `tools/blender/finish_gun.py`, which unwraps and bakes.

Files:

- Blender file: `D:\Claude area\Holdover\art\weapons\rifle_m16\rifle_m16.blend`
- Export folder: `...\rifle_m16\export\`. It holds `SK_Rifle_M16.fbx`, `SM_Rifle_M16_Mag.fbx`, `SM_Round_556x45.fbx`, `SM_Casing_556x45.fbx` and `T_Rifle_M16_BaseColor/ORM/Normal.png` (2K).

## Bones and how each part moves

Positions are in millimetres in gun space: X forward, Y left, Z up, with the bore axis at Z = 0 and the bolt face at X = 0. These are starting values; tune them in Unreal.

| Bone | Pivot (mm) | Motion |
|---|---|---|
| `Root` | 0, 0, 0 | Holds the upper with its carry handle and rear sight base, the lower, the stock, the grip, the barrel, the handguards, the front sight and the compensator. |
| `BoltCarrier` | -80, 0, 2 | Slides straight back along -X, about 95 mm. The bolt catch holds it back on an empty magazine. |
| `Bolt` | -6, 0, 0 (child of `BoltCarrier`) | Turns about 22 degrees around the bore axis to unlock in the first 8 mm of carrier travel, then slides back with the carrier. |
| `ChargingHandle` | -176, 0, 13 | Pulls straight back along -X, up to about 95 mm, dragging the bolt carrier with it; then it is pushed home again. It does not move when the rifle fires. |
| `DustCover` | -41, -16.7, -3 (hinge) | Right side. Springs open the first time the bolt moves, turning about 100 degrees down around the X axis. |
| `Trigger` | -100, 0, -46 | Turns rearward about the left-right axis, about 8 degrees. |
| `Selector` | -131, 15.6, -37.2 | Left-side lever. It turns about the left-right axis: SAFE (lever forward) = 0, SEMI = 90 degrees, BURST = 180 degrees. The game has no burst mode yet. |
| `BoltCatch` | -62, 15.6, -22 | Left-side paddle. Turns up about 8 degrees to hold the bolt open. |
| `MagRelease` | -67, -14.6, -37 | Right-side round button inside its fence. Pushes in about 3 mm (toward +Y). |
| `Magazine` | -29, 0, -14 | Drops straight down along -Z, about 170 mm, to clear the magazine well. |
| `MagFollower` | -29, 0, -17.5 (child of `Magazine`) | Drops about 4.5 mm per round. |
| `RearSight` | -137, 0, 46 | The A2 dual aperture: flips between the small and large hole (cosmetic in v1). |

Socket bones:

| Socket | Position (mm) | Note |
|---|---|---|
| `Muzzle` | 554, 0, 0 | |
| `Chamber` | 25, 0, 0 | |
| `EjectionPort` | -40, -15.5, 6 | |
| `SightRear` | -137, 0, 56 | Centre of the aperture |
| `SightFront` | 370.5, 0, 56 | Top of the post |
| `MagWell` | -29, 0, -14 | |
| `ChargingHandleKnob` | -178, 18, 13.5 | The latch the hand pulls |
| `GripHand` | -154.4, 0, -84 | |
| `SupportHand` | 170, 0, -18 | |
| `Shoulder` | -452.3, 0, -57.2 | |

Casings eject to the right (-Y) and slightly rearward, off the brass deflector.

## Unreal import

The steps are the same as for every gun (see [README.md](README.md)). In the game it is gun 6 (key 6).
