"""Download the CC0 Poly Haven models and textures the ranges use (Miles OK'd free downloads, 2026-11-27).

Run with Blender's bundled Python (no extra modules needed):
  "C:\\Program Files\\Blender Foundation\\Blender 5.3\\5.3\\python\\bin\\python.exe" -I tools/range/fetch_polyhaven.py [woods|desert]
(no argument = the woods range's set).
Files land in art/polyhaven/<id>/ (glTF + 2K jpg textures for models, 2K jpg maps for textures).
Already-downloaded files are skipped. All Poly Haven assets are CC0 (public domain).
"""
import json
import os
import sys
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
ART = os.environ.get("HOLDOVER_ART", os.path.normpath(os.path.join(HERE, "..", "..", "..", "art")))
if not os.path.isdir(ART):
    ART = r"D:\Claude area\Holdover\art"
OUT = os.path.join(ART, "polyhaven")
RES = "2k"
UA = {"User-Agent": "HoldoverAssetFetch/1.0"}

MODELS = [
    # rocks
    "boulder_01", "rock_07", "rock_09", "rock_moss_set_01", "rock_moss_set_02", "stone_01",
    # dead wood, roots
    "dead_tree_trunk", "dead_tree_trunk_02", "tree_stump_01", "tree_stump_02",
    "root_cluster_01", "root_cluster_02", "single_root", "dry_branches_medium_01",
    # ground plants
    "fern_02", "moss_01", "shrub_01", "shrub_02", "shrub_03", "shrub_04", "nettle_plant", "celandine_01",
    "grass_medium_01", "grass_medium_02",
    # range extras
    "old_military_crate", "Barrel_02", "hatchet",
]
TEXTURES = [
    "forest_leaves_02", "forest_leaves_04", "leaves_forest_ground", "forest_ground_05", "dirt_floor",
    "leafy_grass", "mossy_rock", "gravel", "moss_wood", "bark_brown_02",
]
# The desert range (docs/maps/DESERT_RANGE.md): Poly Haven's Namaqualand collection (South African semi-desert),
# plus props for the firing line. Folders listed by the import script: tools/unreal/import_desert_assets.py.
DESERT_MODELS = [
    # granite boulders, boulder piles, cliffs, rocks and quartz stones
    "namaqualand_boulder_02", "namaqualand_boulder_03", "namaqualand_boulder_04", "namaqualand_boulder_05",
    "namaqualand_boulder_06", "namaqualand_boulders_01", "namaqualand_cliff_01", "namaqualand_cliff_02",
    "namaqualand_rocks_01", "namaqualand_stones_01", "sand_rocks_small_01",
    # quiver trees, shrubs, succulents, flowers
    "quiver_tree_01", "quiver_tree_02", "dead_quiver_trunk", "searsia_burchellii", "searsia_lucida", "wild_rooibos_bush",
    "didelta_spinosa", "othonna_cerarioides", "cheiridopsis_succulent", "crystalline_iceplant", "leipoldtia_schultzei",
    "flower_empodium", "flower_gazania", "flower_heliophila", "flower_stinkkruid", "flower_ursinia",
    # dead wood and litter
    "dead_quiver_branch_01", "dead_quiver_branch_02", "bark_debris_01", "dry_quiver_leaf",
    # range kit
    "ammo_box", "wooden_military_crate", "metal_jerrycan", "metal_jerrycan_green", "plastic_jerrycan", "plastic_crate_01",
    "metal_trash_can", "plastic_monobloc_chair_01", "outdoor_table_chair_set_01", "portable_generator",
    "concrete_road_barrier", "old_tyre", "rusted_wheel_rim_01", "barrel_03", "wooden_picnic_table",
]
DESERT_TEXTURES = [
    "gravelly_sand", "sandy_gravel_02", "sand_01", "red_laterite_soil_stones", "gravel", "rock_face", "tiger_rock",
    "concrete_floor_worn_02", "weathered_planks", "rusty_corrugated_iron", "rusty_metal_02",
]
if len(sys.argv) > 1 and sys.argv[1].lower() == "desert":
    MODELS, TEXTURES = DESERT_MODELS, DESERT_TEXTURES

TEX_MAPS = ["Diffuse", "nor_gl", "Rough", "Displacement", "AO"]


def get_json(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=60) as r:
        return json.loads(r.read().decode("utf-8"))


def download(url, dest):
    if os.path.isfile(dest) and os.path.getsize(dest) > 0:
        return 0
    os.makedirs(os.path.dirname(dest), exist_ok=True)
    tmp = dest + ".part"
    with urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=300) as r, open(tmp, "wb") as f:
        while True:
            chunk = r.read(1 << 20)
            if not chunk:
                break
            f.write(chunk)
    os.replace(tmp, dest)
    return os.path.getsize(dest)


def fetch_model(asset_id):
    files = get_json("https://api.polyhaven.com/files/" + asset_id)
    gl = files.get("gltf", {}).get(RES, {}).get("gltf")
    if not gl:
        print("  no %s gltf for %s" % (RES, asset_id))
        return 0
    folder = os.path.join(OUT, asset_id)
    total = download(gl["url"], os.path.join(folder, os.path.basename(gl["url"])))
    for rel, info in gl.get("include", {}).items():
        total += download(info["url"], os.path.join(folder, rel.replace("/", os.sep)))
    # The jpg glTF has no transparency: leaves need the separate alpha mask.
    alpha = files.get("Alpha", {}).get(RES, {})
    entry = alpha.get("jpg") or alpha.get("png")
    if entry:
        total += download(entry["url"], os.path.join(folder, "textures", os.path.basename(entry["url"])))
    return total


def fetch_texture(asset_id):
    files = get_json("https://api.polyhaven.com/files/" + asset_id)
    total = 0
    for m in TEX_MAPS:
        entry = files.get(m, {}).get(RES, {}).get("jpg") or files.get(m, {}).get(RES, {}).get("png")
        if entry:
            total += download(entry["url"], os.path.join(OUT, "textures", asset_id, os.path.basename(entry["url"])))
    return total


def main():
    grand = 0
    for a in MODELS:
        try:
            n = fetch_model(a)
            grand += n
            print("model %-24s %6.1f MB" % (a, n / 1e6))
        except Exception as e:  # keep going; report at the end
            print("model %-24s FAILED %s" % (a, e))
    for t in TEXTURES:
        try:
            n = fetch_texture(t)
            grand += n
            print("texture %-22s %6.1f MB" % (t, n / 1e6))
        except Exception as e:
            print("texture %-22s FAILED %s" % (t, e))
    print("total downloaded this run: %.1f MB -> %s" % (grand / 1e6, OUT))


if __name__ == "__main__":
    sys.exit(main())
