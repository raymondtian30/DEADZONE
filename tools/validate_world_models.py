"""Check converted world models before they are used by the renderer.

usage: python3 tools/validate_world_models.py [assets/models/world]
"""

import math
import os
import struct
import sys


def read_model(path):
    data = open(path, "rb").read()
    if len(data) < 24 or data[:4] != b"FPSM":
        raise ValueError("missing FPSM header")
    version, count, sx, sy, sz = struct.unpack_from("<II3f", data, 4)
    if version != 1 or count == 0 or count > 64:
        raise ValueError("bad version or empty material list")
    if not all(math.isfinite(v) and v > 0 for v in (sx, sy, sz)):
        raise ValueError("invalid model bounds")
    pos = 24
    triangles = 0
    for k in range(count):
        if len(data) - pos < 12:
            raise ValueError("truncated submesh header")
        cut, normal, png, reserved, nv, ni = struct.unpack_from("<4BII", data, pos)
        pos += 12
        if cut > 1 or normal > 1 or png > 1 or reserved or ni % 3:
            raise ValueError("invalid submesh flags or triangle indices")
        if nv > 2_000_000 or ni > 6_000_000 or pos + nv * 32 + ni * 4 > len(data):
            raise ValueError("truncated or excessive geometry")
        for values in struct.iter_unpack("<8f", data[pos:pos + nv * 32]):
            if not all(math.isfinite(v) for v in values):
                raise ValueError("non-finite vertex")
        pos += nv * 32
        indices = struct.unpack_from("<%dI" % ni, data, pos)
        pos += ni * 4
        if indices and max(indices) >= nv:
            raise ValueError("index outside vertex array")
        triangles += ni // 3
        base = os.path.basename(path).removesuffix("_lod.mdl").removesuffix(".mdl")
        folder = os.path.dirname(path)
        color = os.path.join(folder, f"{base}_{k}_c.{ 'png' if png else 'jpg'}")
        if not os.path.isfile(color):
            raise ValueError(f"missing colour texture {os.path.basename(color)}")
        if normal and not os.path.isfile(os.path.join(folder, f"{base}_{k}_n.jpg")):
            raise ValueError(f"missing normal texture for material {k}")
    if pos != len(data) or triangles == 0:
        raise ValueError("trailing data or empty model")
    return (sx, sy, sz), count, triangles


def main(folder):
    failed = False
    for name in sorted(os.listdir(folder)):
        if not name.endswith(".mdl") or name.endswith("_lod.mdl"):
            continue
        try:
            full = read_model(os.path.join(folder, name))
            lod = read_model(os.path.join(folder, name[:-4] + "_lod.mdl"))
            if full[1] != lod[1]:
                raise ValueError("LOD material count differs")
            if any(not 0.8 <= l / f <= 1.2 for f, l in zip(full[0], lod[0])):
                raise ValueError("LOD bounds differ by more than 20%")
            print(f"OK {name}: {full[2]} / {lod[2]} triangles")
        except (OSError, ValueError) as exc:
            print(f"FAIL {name}: {exc}", file=sys.stderr)
            failed = True
    return int(failed)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1] if len(sys.argv) > 1 else "assets/models/world"))
