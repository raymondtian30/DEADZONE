"""Pieces several guns share: curved box magazines, flash hiders, folded bipods, sling swivels.

Same frame as shapes.py: mm, +X muzzle, +Y left, +Z up, bore on the X axis.
"""

from .shapes import *
from build123d import Axis, Location

__all__ = ["curved_mag", "a2_flash_hider", "folded_bipod", "swivel", "ak_brake"]


def curved_mag(x_front, x_back, top, depth, half_w, sweep, ribs=3, floor_h=8.0, steps=8, rib_h=0.9, lip=True,
               vertical_ribs=False):
    """A box magazine whose front and back edges curve forward by `sweep` mm over its depth (0 for a straight one).
    Returns (body, ribs, floorplate)."""
    front, back = [], []
    for k in range(steps + 1):
        f = k / steps
        z = top - depth * f
        s = sweep * f * f
        front.append((x_front + s, z))
        back.append((x_back + s * 0.85, z))
    body = slab(front + back[::-1], -half_w, half_w)
    body = rounded(body, min(2.0, half_w * 0.3), axis="y")
    rib_solid = None
    for k in range(ribs):
        f = (k + 1) / (ribs + 1)
        z = top - depth * f
        s = sweep * f * f
        rib = slab([(x_back + 4 + s * 0.85, z), (x_front - 4 + s, z), (x_front - 4 + s, z - 3),
                    (x_back + 4 + s * 0.85, z - 3)], -half_w - rib_h, half_w + rib_h)
        rib_solid = union(rib_solid, rib)
    if vertical_ribs:
        for frac in (0.30, 0.70):
            vfront, vback = [], []
            for k in range(steps + 1):
                f = k / steps
                z = top - depth * f
                s = sweep * f * f
                xf = x_front + s
                xb = x_back + s * 0.85
                xc = xb + (xf - xb) * frac
                vfront.append((xc + 2.0, z))
                vback.append((xc - 2.0, z))
            vrib = slab(vfront + vback[::-1], -half_w - rib_h * 0.65, half_w + rib_h * 0.65)
            rib_solid = union(rib_solid, vrib)
    fb, ff = back[-1], front[-1]
    pad = 3.2 if lip else 2.2
    plate = slab([(fb[0] - pad, fb[1] + 1.5), (ff[0] + pad, ff[1] + 1.5), (ff[0] + pad, ff[1] - floor_h),
                  (fb[0] - pad, fb[1] - floor_h)], -half_w - 1.5, half_w + 1.5)
    plate = rounded(plate, 1.8, axis="y")
    return body, rib_solid, plate


def a2_flash_hider(x0, length=46.0, r=10.0):
    """A birdcage flash hider from x0 forward: slotted all round except underneath."""
    fh = tube(x0, x0 + length, r, rin=r - 3.0)
    for k in range(5):
        fh = cut(fh, rot(box(x0 + 12, x0 + length + 2, -1.6, 1.6, 0, r + 2), "x", 72 * k + 36))
    return fh


def ak_brake(x0, length=82.0, r=12.0):
    """The AK-74's two-chamber muzzle brake: a cylinder with big side ports and a slanted face, from x0 forward."""
    L = length
    b = tube(x0, x0 + L, r, rin=3.5)
    b = cut(b, box(x0 + 0.29 * L, x0 + 0.49 * L, -r - 2, r + 2, -5, 5))   # first chamber, through both sides
    b = cut(b, box(x0 + 0.58 * L, x0 + 0.76 * L, -r - 2, r + 2, -4, 4))
    b = cut(b, rot(box(x0 + L - 6, x0 + L + 10, -r - 2, r + 2, -r - 2, r + 2), "y", -25,
                   about=(x0 + L, 0, 0)))                            # the slanted front
    return b


def folded_bipod(x_pivot, z_top, length=220.0, spread=14.0, leg_r=4.5):
    """A Harris-style bipod folded forward under the barrel, clamp at x_pivot, legs running forward."""
    clamp = box(x_pivot - 20, x_pivot + 20, -spread - 6, spread + 6, z_top - 14, z_top)
    clamp = rounded(clamp, 3.0, axis="x")
    legs = None
    for side in (-1, 1):
        leg = cyl((x_pivot, side * spread, z_top - 10), (x_pivot + length, side * (spread + 2), z_top - 12), leg_r)
        foot = sphere((x_pivot + length, side * (spread + 2), z_top - 12), leg_r + 2.5)
        legs = union(legs, leg, foot)
    return clamp, legs


def swivel(x, z, y=0.0, r=7.0):
    """A sling swivel: a small rectangular loop hanging under the gun with its top at z (four bars, cheap to draw)."""
    t = 1.4
    loop = union(box(x - r, x + r, y - t, y + t, z - t * 2, z),
                 box(x - r, x + r, y - t, y + t, z - 2 * r, z - 2 * r + t * 2),
                 box(x - r, x - r + t * 2, y - t, y + t, z - 2 * r, z),
                 box(x + r - t * 2, x + r, y - t, y + t, z - 2 * r, z))
    return loop
