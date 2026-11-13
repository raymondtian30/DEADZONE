#!/usr/bin/env python3
"""Restore the missing transparency in the searsia scan's black-backed leaf atlas.

The model marks these parts as alpha cutouts, but the source atlas exported with
opaque alpha. Run after converting that model; requires ffmpeg for PNG decoding.
"""

import pathlib
import struct
import subprocess
import zlib


def png_chunk(kind, payload):
    return struct.pack(">I", len(payload)) + kind + payload + struct.pack(">I", zlib.crc32(kind + payload))


for index in (0, 2):
    path = pathlib.Path(__file__).resolve().parents[1] / f"assets/models/world/searsia_lucida_{index}_c.png"
    rgba = bytearray(subprocess.check_output([
        "ffmpeg", "-v", "error", "-i", str(path), "-f", "rawvideo", "-pix_fmt", "rgba", "-"
    ]))
    width = height = 512
    assert len(rgba) == width * height * 4
    for offset in range(0, len(rgba), 4):
        # Black is the atlas background. The narrow transition retains antialiased leaf edges.
        value = max(rgba[offset:offset + 3])
        rgba[offset + 3] = max(0, min(255, (value - 8) * 255 // 26))
    rows = b"".join(b"\0" + rgba[y * width * 4:(y + 1) * width * 4] for y in range(height))
    data = (b"\x89PNG\r\n\x1a\n" + png_chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
            + png_chunk(b"IDAT", zlib.compress(rows, 9)) + png_chunk(b"IEND", b""))
    path.write_bytes(data)
    print(path)
