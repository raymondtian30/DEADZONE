#!/usr/bin/env python3
"""Compare Metal floor paint against independently precoloured texture swatches."""
from pathlib import Path
import struct
import subprocess
from PIL import Image

OUT = Path("build/w12b-swatches")
BASE = [(40, 108, 152), (208, 108, 152)]
PAINT = (192, 160, 48)
BLOOD = (160, 24, 16)


def srgb_to_linear(x):
    return x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4


def encode(x):
    return round(255 * (12.92 * x if x <= 0.0031308 else 1.055 * x ** (1 / 2.4) - 0.055))


def swatch(base, column):
    # Game overlay colours use the world's 2.2 transfer. Store the reference
    # result as an sRGB texture so PBS applies its own kD to the whole blend.
    alpha = (0, 128 / 255, 1, 0.92)[column]
    colour = BLOOD if column == 3 else PAINT
    texture_weight = 0.1 if column == 3 else 0.18
    modulation = 1 - texture_weight + texture_weight * base[0] / 255
    return tuple(encode((1 - alpha) * srgb_to_linear(b / 255)
                        + alpha * (c / 255 * modulation) ** 2.2)
                 for b, c in zip(base, colour))


def board(name, reference):
    # FPSM v1, one opaque textured part. Each quad samples one texel centre.
    tex = Image.new("RGB", (8, 1))
    vertices = bytearray()
    indices = []
    for row, base in enumerate(BASE):
        for col in range(4):
            tile = 4 * row + col
            tex.putpixel((tile, 0), swatch(base, col) if reference else base)
            for dx, dy in [(0, 0), (1, 0), (1, 1), (0, 1)]:
                vertices.extend(struct.pack("<8f", (col + dx) * 100 - 200, (row + dy) * 100 - 100,
                                            0, 0, 0, 1, (tile + 0.5) / 8, 0.5))
            indices.extend(tile * 4 + i for i in (0, 1, 2, 0, 2, 3))
    tex.save(OUT / f"{name}_0_c.png")
    header = struct.pack("<4sII3f4BII", b"FPSM", 1, 1, 400, 200, 1, 0, 0, 1, 0, 32, 48)
    (OUT / f"{name}.mdl").write_bytes(header + vertices + struct.pack("<48I", *indices))


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    board("paint", False)
    board("reference", True)
    subprocess.run(["build/fpsgame-ogre", "--paint-check", str(OUT)], check=True)
    actual = Image.open(OUT / "paint.png").convert("RGB")
    expected = Image.open(OUT / "reference.png").convert("RGB")
    if actual.size != expected.size:
        raise SystemExit("Swatch capture sizes differ")
    samples = []
    for row in range(2):
        for col in range(4):
            # Vertical camera, focal 800 at height 400, logical viewport 1200x800.
            x = round(actual.width * (600 - 2 * (100 * col - 150)) / 1200)
            y = round(actual.height * (400 - 2 * (100 * row - 50)) / 800)
            pixel = actual.getpixel((x, y))
            target = expected.getpixel((x, y))
            error = max(abs(v - w) for v, w in zip(pixel, target))
            print(f"base red {BASE[row][0]}, column {col}: {pixel} vs {target}, error {error}")
            if error > 2:
                raise SystemExit("Paint swatch mismatch")
            samples.append(target)
    if len(set(samples)) != 8 or samples[4][0] - samples[0][0] < 80:
        raise SystemExit("Missing reference swatches or insufficient base-colour contrast")


if __name__ == "__main__":
    main()
