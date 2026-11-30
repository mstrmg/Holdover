# Realistic first-person arms

The arms and hands you see in game are a skin fitted onto the Manny mannequin's skeleton, so every grip, hold pose and
finger curl stays exactly as it was: the game (`UHoldoverBodyRig::UpdateArmsSkin`) gives each skin bone the same move from
the reference pose as the hidden mannequin arm's bone.

Source: the MakeHuman / MPFB2 base mesh (`hm08`, CC0) from https://github.com/makehumancommunity/mpfb2
(`src/mpfb/data/3dobjs/base.obj`, `rigs/standard/*.game_engine.json`, `textures/mpfb_fingernails.jpg`).

Pipeline (Blender as a Python module, `python3` with `bpy`; paths in the scripts point at the cloud work folders):
1. `fit_skin.py`: maps every arm, hand and finger segment of the MPFB mesh onto Manny's reference joints (direction, length,
   twist from the palm, thickness slightly slimmer than the mannequin) and blends the moves with the MPFB weights. The open shoulder edge is tucked in toward the upper-arm axis
   (`TUCK`, last five rings of vertices) so its ragged outline stays inside the mannequin's chest.
2. `build_skin.py`: builds the `SkinArms` mesh on Manny's armature; the forearm, upper-arm and palm weights are split onto
   Manny's twist and metacarpal bones using the mannequin's own weights.
3. `bake_skin.py`: knuckle, back-of-hand and region attributes, a packed UV map (hands get 1.7x the texture space) and a
   procedural skin (mottling, freckles, redder knuckles, pink palms, knuckle wrinkles, pores, nails) baked to 2K maps. The upper arm wears a short gray T-shirt sleeve (`SLEEVE_END`, fraction of
   the upper arm from the shoulder, default 0.52): its vertices are pushed out a few millimetres, with a hem and knit texture.
4. `export_skin.py`: `SKM_ArmsSkin.fbx` (armature node named `root`) and `T_ArmsSkin_BaseColor/Normal/Mask.png` (Mask: R roughness, G nails, B sleeve).
5. `preview.py`: renders the skin (or Manny) in a hold-pose blend from the eye, the sides, looking down (`down`) and at the shoulder (`shoulder`).

On the PC the exports go to `art/hands/export/`; `tools/unreal/import_hands.py` imports them into `/Game/Characters/Hands/`
with a Subsurface Profile skin material (`M_ArmsSkin`, `Tint` parameter for the skin tone).
