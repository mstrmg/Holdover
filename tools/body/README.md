# Clothed first-person body

`build_body.py` builds the body you see when you look down: a gray T-shirt (with the neck), and dark trousers with a belt
and brown ankle boots. Same free CC0 source as the arms skin (MakeHuman / MPFB2 base mesh, see `docs/ASSETS.md`), warped
onto Manny's joints and skinned to Manny's skeleton, so the game can pose it bone by bone from the mannequin
(`FHoldoverFollowSkin` in `Player/HoldoverBodyRig`).

- `SKM_BodyUpper` follows the first-person arms mesh (the chest the arms hang from). Its short sleeves end just past the
  shoulder with a folded hem; the arms skin brings the rest of the sleeve.
- `SKM_BodyLower` follows the walking body (hips, legs, feet).
- Maps (2K): `T_Body{Upper,Lower}_{BaseColor,Normal,Mask}.png`; Mask R = roughness, B = cloth (no skin scattering).

Run (Blender as a Python module, needs numpy, scipy, Pillow and a clone of https://github.com/makehumancommunity/mpfb2):

    SRC=<folder with SKM_ArmsSkin.fbx> MPFB=/tmp/mpfb2/src/mpfb/data OUT=<folder> python3 tools/body/build_body.py

On the PC the outputs go to `art/body/export/`, then `tools/unreal/import_body.py` imports them into `/Game/Characters/Body/`.
Outfit colours are the `COLORS` table at the top of the script (a look choice waiting for Miles, see `docs/DECISIONS.md`).
