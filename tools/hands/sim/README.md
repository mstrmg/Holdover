# Cloud check of the first-person arms (no PC needed)

A Blender (`bpy`) copy of the game's arm solver (`UHoldoverBodyRig::SolveArmTo` / `UpdateArmsFromHold`), used to try arm
changes and render eye-view pictures in the cloud before the game is built. It loads the realistic arms skin, applies a
hold pose from `Holdover/Data/HoldPoses/`, solves both elbows like the game and renders from the eye with Cycles.

- `scene.py`: loads the skin, gun and hold pose, eye camera (90° FOV, 1 cm near clip), materials, render setup.
- `solver.py`: the solver port. `CROSS` holds the keep-apart rules (same numbers as the C++ `bKeepArmsApart`,
  `ElbowInwardMargin`, `ElbowOutwardMargin`, `ArmsApartClearance`, `ElbowRaiseCost`); `solve(..., lean=1)` turns the arms
  down with the view about the eye like `ArmsDownPitchFollow = 1`.
- `run.py`: renders cases. Environment: `GUN` (1911, ak), `HOLD` (hold pose file name), `CASES` (JSON list of
  `[mode, pitch, lean]`, e.g. `[["ready",-45,1]]`), `RES`, `SAMPLES`, `OUT`, `CROSSFIX=1` + `CROSSOPT` (JSON), `SKIN_FBX`,
  `SKIN_TEX`, `BODY=tools/hands/sim/body_inc.py` (adds the clothed body from `BODY_DIR`), and `SIDE`/`FRONT`/`SHOULDER`/`TOP`
  for outside views.
- `check_all.py`: elbow distances and arm gaps for every hold pose, with and without the keep-apart rules.
- `build_gun.py`: builds a gun `.blend` from the gun scripts in the project files (`GUN=1911 FRAME=<frame json>`), into `GUN_DIR`.

Example (pistol, looking 45° down, new rules):

    GUN=1911 HOLD=Pistol_1911 CROSSFIX=1 \
    CROSSOPT='{"weight":2000,"span":72,"up":1500,"out_margin":3,"out_w":50,"clear":[10.5,8.5]}' \
    CASES='[["ready",-45,1]]' python3 tools/hands/sim/run.py

## Pistol grip refit (grip_fit.py)

`grip_fit.py` refits a pistol hold pose's hands and fingers against the realistic arms skin, which is what the
game draws (old poses were fitted on the fatter mannequin hands, so the skin floated off the grip).
Run like the other sim scripts, with `GUN=1911 HOLD=Pistol_1911 OUTJ=<out.json>` plus `SKIN_FBX`/`SKIN_TEX`.
It needs the gun's frame file in the guns folder (the M9's `m9_frame.json` is only on the PC so far).
`scene.hold_pose` reads `HOLD_JSON` first, so renders and `wrist_check.py` can test a refit before it is copied
into `Holdover/Data/HoldPoses/`. Wrist limits used: bend <= 30-45 deg, side <= 25-30 deg at aim.
