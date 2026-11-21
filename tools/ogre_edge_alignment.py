#!/usr/bin/env python3
"""W11: how well the OGRE frame's geometry lines up with the legacy frame's.

Each frame is blurred (Gaussian, 3 px) and reduced to 300 x 200, so photo textures and noise drop out and the
structure stays: silhouettes, wall and roof edges, kerbs. The strongest 5 % of Sobel edges are kept. The score is
the share of legacy edges with an OGRE edge within one cell (4 px at 1200 x 800). Legacy's first-person weapon
(bottom right) is left out: OGRE does not draw it yet (C). As a control, the score is repeated with the OGRE frame
shifted 3 cells (12 px): aligned geometry scores clearly above it. Lighting differences (W08, W09, F) can add or
remove edges, so a low score is a prompt to look, not a verdict.

usage: ogre_edge_alignment.py REGION legacy.png ogre.png [legacy.png ogre.png ...]
REGION: full | lower (the ground half: terrain) | upper (above the horizon line: buildings and vegetation)
"""
import sys

import numpy as np
from PIL import Image, ImageFilter

W, H = 300, 200


def edges(path):
    image = Image.open(path).convert("L").filter(ImageFilter.GaussianBlur(3)).resize((W, H), Image.BILINEAR)
    a = np.asarray(image, dtype=np.float32)
    gx = np.zeros_like(a)
    gy = np.zeros_like(a)
    gx[1:-1, 1:-1] = (a[:-2, 2:] + 2 * a[1:-1, 2:] + a[2:, 2:]) - (a[:-2, :-2] + 2 * a[1:-1, :-2] + a[2:, :-2])
    gy[1:-1, 1:-1] = (a[2:, :-2] + 2 * a[2:, 1:-1] + a[2:, 2:]) - (a[:-2, :-2] + 2 * a[:-2, 1:-1] + a[:-2, 2:])
    mag = np.hypot(gx, gy)
    return mag >= np.percentile(mag, 95)


def dilate(mask, r):
    out = mask.copy()
    for dy in range(-r, r + 1):
        for dx in range(-r, r + 1):
            out |= np.roll(np.roll(mask, dy, 0), dx, 1)
    return out


def region(name):
    keep = np.zeros((H, W), bool)
    if name == "full":
        keep[:] = True
    elif name == "lower":
        keep[H // 2:] = True
    elif name == "upper":
        keep[: H // 2] = True
    else:
        raise SystemExit("region must be full, lower or upper")
    keep[:3], keep[-3:], keep[:, :3], keep[:, -3:] = False, False, False, False
    keep[110:, 130:240] = False   # legacy's weapon
    return keep


def main():
    if len(sys.argv) < 4 or len(sys.argv) % 2:
        raise SystemExit(__doc__)
    keep = region(sys.argv[1])
    for legacy, ogre in zip(sys.argv[2::2], sys.argv[3::2]):
        a, b = edges(legacy) & keep, edges(ogre)
        if a.sum() < 50:
            print(f"{legacy} vs {ogre}: too few legacy edges in this region ({a.sum()})")
            continue
        matched = (a & dilate(b & keep, 1)).sum() / a.sum()
        control = (a & dilate(np.roll(np.roll(b, 3, 0), 3, 1) & keep, 1)).sum() / a.sum()
        print(f"{legacy} vs {ogre}: matched {matched:.3f}, control {control:.3f}, margin {matched - control:+.3f}")


if __name__ == "__main__":
    main()
