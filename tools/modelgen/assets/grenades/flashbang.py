"""Stun grenade (M84 style): grey perforated steel canister with black end caps, fuze, lever and pull ring.
Frame: mm, +Z up, centred on the origin."""
from mg import *


def build():
    a = Asset("grenade", "flashbang", "assets/models/grenades/flashbang")
    p = a.part("flashbang", budget=2200)
    can = lathe([(-52, 22.0), (40, 22.0)], axis="z")
    for row in range(4):
        for k in range(6):
            hole = cyl((0, 0, -36 + row * 22), (30, 0, -36 + row * 22), 4.5)
            can = cut(can, rot(hole, "z", k * 60 + row * 30))
    p.add(can, "grey_paint")
    p.add(lathe([(-56, 23.5), (-46, 23.5)], axis="z"), "steel_black")
    p.add(lathe([(36, 23.5), (46, 23.5), (46, 14), (58, 11), (62, 6)], axis="z"), "steel_black")
    p.add(lathe([(-10, 22.4), (-4, 22.4)], axis="z"), "yellow")                   # marking band
    lever = slab([(-4, 62), (8, 66), (14, 60), (26, 30), (26, -20), (23, -22), (22, 28), (10, 56)], -6, 6)
    p.add(lever, "steel_dark")
    ring = cut(cyl((-4, -14, 54), (-4, -16, 54), 11.0), cyl((-4, -13, 54), (-4, -17, 54), 9.0))
    p.add(ring, "steel")
    return a
