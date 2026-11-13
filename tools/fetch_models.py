"""Download the scanned 3D models of the world's props, trees and rocks (CC0, polyhaven.com) and convert them.

usage: python3 -I tools/fetch_models.py <download-dir> [model ...]

For each model below: fetches its 1K glTF set through the Poly Haven API into its own new folder under
<download-dir> (a scratch folder, not the repo), then runs Blender headless on it
(tools/blender/convert_world_model.py: join, triangulate, reduce to the triangle budget, pack textures) and writes
assets/models/world/<model>.mdl with its textures. All Poly Haven assets are CC0; what was used is listed in
assets/models/world/SOURCES.md. Needs Blender (brew install --cask blender).
"""
import json
import os
import subprocess
import sys
import urllib.request

BLENDER = "/Applications/Blender.app/Contents/MacOS/Blender"
UA = {"User-Agent": "fps-game-model-fetch"}
# Poly Haven id -> triangle budget
MODELS = {
    # trees and plants
    # (Poly Haven's trees are film models of 0.3 to 17 million polygons: the lighter ones, thinned by the converter.)
    "jacaranda_tree": 24000, "island_tree_02": 24000, "searsia_lucida": 20000, "quiver_tree_01": 16000,
    "shrub_01": 6000, "shrub_02": 6000, "shrub_03": 6000, "shrub_04": 6000,
    # rocks
    "boulder_01": 5000, "namaqualand_boulder_02": 5000, "namaqualand_boulder_03": 5000, "namaqualand_boulder_05": 5000,
    "rock_07": 4000, "rock_09": 4000, "rock_moss_set_01": 6000,
    # crates, barrels, boxes
    "wooden_crate_01": 3000, "wooden_crate_02": 3000, "old_military_crate": 3000, "wooden_military_crate": 3000,
    "Barrel_01": 3000, "Barrel_02": 3000, "barrel_03": 3000, "cardboard_box_01": 1500,
    "plastic_crate_01": 2500, "metal_trash_can": 3000, "propane_tank": 3000, "old_tyre": 3000,
    # street and yard
    "concrete_road_barrier": 3000, "concrete_road_barrier_02": 3000, "street_lamp_01": 4000, "street_lamp_02": 4000,
    "fire_hydrant": 3000, "exterior_aircon_unit": 3000, "utility_box_01": 2500, "portable_generator": 6000,
    "planter_box_01": 3000, "planter_box_02": 3000,
    # indoors
    "metal_office_desk": 4000, "WoodenTable_01": 3000, "SchoolDesk_01": 3000, "SchoolChair_01": 3000,
    "plastic_monobloc_chair_01": 3000, "steel_frame_shelves_01": 5000, "steel_frame_shelves_02": 5000,
    "worn_metal_rack": 5000, "drawer_cabinet": 3000, "old_bed_frame": 4000, "Sofa_01": 4000,
}


def get(url, dst=None):
    req = urllib.request.Request(url, headers=UA)
    with urllib.request.urlopen(req, timeout=180) as r:
        data = r.read()
    if dst is None:
        return data
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    with open(dst, "wb") as f:
        f.write(data)


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(1)
    root = sys.argv[1]
    only = sys.argv[2:]
    repo = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
    out = os.path.join(repo, "assets", "models", "world")
    os.makedirs(out, exist_ok=True)
    for mid, budget in MODELS.items():
        if only and mid not in only:
            continue
        name = mid.lower()
        folder = os.path.join(root, name)
        if os.path.exists(folder):
            print(name, "already downloaded")
        else:
            files = json.loads(get("https://api.polyhaven.com/files/" + mid))
            g = files["gltf"]["1k"]["gltf"]
            os.makedirs(folder)
            get(g["url"], os.path.join(folder, name + ".gltf"))
            for rel, inc in g["include"].items():
                # Only plain relative paths inside the model's own folder.
                if rel.startswith("/") or ".." in rel.split("/"):
                    continue
                get(inc["url"], os.path.join(folder, rel))
        for old in os.listdir(out):
            if old == name + ".mdl" or old.startswith(name + "_"):
                os.remove(os.path.join(out, old))
        # The full model, then a low-detail one (a sixth of the triangles) for far away.
        for extra in ([str(budget)], [str(max(300, budget // 6)), "lod"]):
            r = subprocess.run([BLENDER, "--background", "--factory-startup", "--python",
                                os.path.join(repo, "tools", "blender", "convert_world_model.py"), "--",
                                os.path.join(folder, name + ".gltf"), out, name] + extra,
                               capture_output=True, text=True)
            line = [l for l in r.stdout.splitlines() if l.startswith("wrote ")]
            print(line[-1] if line else "FAILED %s\n%s" % (name, (r.stdout + r.stderr)[-1500:]))
    with open(os.path.join(out, "SOURCES.md"), "w") as f:
        f.write("# World models\n\nScanned and hand-made models from https://polyhaven.com (CC0 1.0, public domain), "
                "1K glTF sets reduced and repacked by tools/fetch_models.py with Blender.\n\n| File | Poly Haven asset |\n|---|---|\n")
        for mid in MODELS:
            if os.path.exists(os.path.join(out, mid.lower() + ".mdl")):
                f.write("| %s.mdl | [%s](https://polyhaven.com/a/%s) |\n" % (mid.lower(), mid, mid))


if __name__ == "__main__":
    main()
