"""Run in the S25 scratch root with the game checkout as argv[1]."""
import struct
import sys
from pathlib import Path

import trimesh

models = Path(sys.argv[1]) / "assets/models"
body = (models / "soldier/body.mhsk").read_bytes()
assert body[:4] == b"MHSK" and struct.unpack_from("<I", body, 4)[0] == 1
with open("p00/actor.bin", "wb") as out:
    for x, y, z, nx, ny, nz, *_ in struct.iter_unpack("<3f3f4Bf4B4f", body[192:]):
        out.write(struct.pack("<6f", x, z, -y, nx, nz, -ny))

with open("p00/rifle.bin", "wb") as out:
    for part in ("body", "mag", "trigger", "sights"):
        scene = trimesh.load_scene(models / f"guns/m4a1/{part}.glb")
        mesh = scene.to_geometry()
        for face in mesh.faces:
            a, b, c = (mesh.vertices[i] for i in face)
            normal = trimesh.triangles.normals([[a, b, c]])[0]
            if len(normal):
                for v in (a, b, c):
                    out.write(struct.pack("<6f", *v, *normal[0]))
