"""Download the photo-scanned surface textures of the 3D world (CC0, ambientCG.com) and shrink them for the game.

usage: python3 -I tools/fetch_textures.py <download-dir> [material ...]

For each material below: fetches <asset>_1K-JPG.zip into its own new folder under <download-dir> (a scratch folder,
not the repo), takes only the colour, DirectX normal and roughness maps out of it (nothing else is extracted, and
no archive path is trusted), and writes assets/textures/<material>_color.png, _normal.png and _rough.png at 512 x
512 with macOS `sips`. gfx/World3D.cpp loads them in place of the procedural texture of that material
(World3D's `Mat` names); materials with no files keep the procedural one. All ambientCG assets are CC0 (no
attribution required); the list of what was used is written to assets/textures/SOURCES.md.
"""
import os
import subprocess
import sys
import urllib.request
import zipfile

# material -> ambientCG asset id
ASSETS = {
    "brick": "Bricks105",
    "concrete": "Concrete034",
    "planks": "Planks037A",
    "grass": "Grass004",
    "asphalt": "Asphalt031",
    "diamond": "DiamondPlate008A",
    "corrugated": "CorrugatedSteel005",
    "fabric": "Fabric085",
    "tiles": "Tiles140",
    "carpet": "Carpet016",
    "gravel": "Gravel023",
    # (no "leaves": ambientCG's leaf litter is autumn yellow; hedges and trees keep the procedural green)
    "ceiling": "OfficeCeiling001",
    "pavers": "PavingStones128",
    "rubber": "Rubber004",
    "plaster": "Plaster001",
    "bark": "Bark012",
}
SIZE = 512
WANT = {"color": "_Color.jpg", "normal": "_NormalDX.jpg", "rough": "_Roughness.jpg"}


def fetch(mat, asset, root, out):
    folder = os.path.join(root, mat)
    os.makedirs(folder, exist_ok=False)   # a new, empty folder per download
    zpath = os.path.join(folder, asset + ".zip")
    url = "https://ambientcg.com/get?file=" + asset + "_1K-JPG.zip"
    req = urllib.request.Request(url, headers={"User-Agent": "fps-game-texture-fetch"})
    with urllib.request.urlopen(req, timeout=120) as r, open(zpath, "wb") as f:
        f.write(r.read())
    with zipfile.ZipFile(zpath) as z:
        names = z.namelist()
        for kind, suffix in WANT.items():
            match = [n for n in names if n.endswith(suffix) and "/" not in n and ".." not in n]
            if not match:
                print("  %s: no %s map in %s" % (mat, kind, asset))
                return False
            src = os.path.join(folder, kind + ".jpg")
            with z.open(match[0]) as zi, open(src, "wb") as fo:
                fo.write(zi.read())
            dst = os.path.join(out, "%s_%s.png" % (mat, kind))
            subprocess.run(["sips", "-s", "format", "png", "-z", str(SIZE), str(SIZE), src, "--out", dst],
                           check=True, capture_output=True)
    return True


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(1)
    root = sys.argv[1]
    only = sys.argv[2:]
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "assets", "textures")
    os.makedirs(out, exist_ok=True)
    done = []
    for mat, asset in ASSETS.items():
        if only and mat not in only:
            continue
        print(mat, asset)
        if fetch(mat, asset, root, out):
            done.append((mat, asset))
    with open(os.path.join(out, "SOURCES.md"), "w") as f:
        f.write("# Surface textures\n\nPhoto-scanned materials from https://ambientcg.com (CC0 1.0, public domain), "
                "1K JPG sets reduced to 512 x 512 PNG by tools/fetch_textures.py.\n\n| Material | ambientCG asset |\n|---|---|\n")
        listed = dict(done)
        for mat, asset in ASSETS.items():
            if mat in listed or os.path.exists(os.path.join(out, mat + "_color.png")):
                f.write("| %s | [%s](https://ambientcg.com/view?id=%s) |\n" % (mat, asset, asset))
    print("wrote", len(done), "materials to", out)


if __name__ == "__main__":
    main()
