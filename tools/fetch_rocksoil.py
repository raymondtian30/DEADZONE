"""Fetch the CC0 Poly Haven rocks_ground_02 material used for the outdoor field.

Run from the repository root: python3 tools/fetch_rocksoil.py
The 1K JPEG maps are verified and reduced to 512px PNGs for the game's texture array.
"""

import hashlib
import json
import pathlib
import subprocess
import tempfile
import urllib.request


ASSET = "rocks_ground_02"
MAPS = {"Diffuse": "color", "nor_gl": "normal", "Rough": "rough"}
ROOT = pathlib.Path(__file__).resolve().parents[1]
HEADERS = {"User-Agent": "fps-game-model-fetch"}


def fetch(url):
    request = urllib.request.Request(url, headers=HEADERS)
    with urllib.request.urlopen(request, timeout=180) as response:
        return response.read()


def main():
    listing = json.loads(fetch(f"https://api.polyhaven.com/files/{ASSET}"))
    with tempfile.TemporaryDirectory() as temp:
        for source, kind in MAPS.items():
            item = listing[source]["1k"]["jpg"]
            if not item["url"].startswith("https://dl.polyhaven.org/"):
                raise ValueError("unexpected texture host")
            data = fetch(item["url"])
            if hashlib.md5(data).hexdigest() != item["md5"]:
                raise ValueError(f"{kind} texture checksum mismatch")
            source_path = pathlib.Path(temp) / f"{kind}.jpg"
            source_path.write_bytes(data)
            target = ROOT / "assets" / "textures" / f"rocksoil_{kind}.png"
            subprocess.run(["sips", "-s", "format", "png", "-z", "512", "512",
                            str(source_path), "--out", str(target)], check=True, capture_output=True)
            print(target)


if __name__ == "__main__":
    main()
