"""Smoke grenade (AN-M18 style): a plain sheet-steel can painted grey-green with a white band, emission holes in the
top, a fuze, spoon and pull ring. Frame: mm, +Z up, centred on the origin."""
from mg import *


def build():
    a = Asset("grenade", "smoke", "assets/models/grenades/smoke")
    p = a.part("smoke", budget=2000)
    can = lathe([(-58, 30.0), (44, 30.0)], axis="z")
    p.add(can, "od_paint")
    p.add(lathe([(-62, 31.0), (-56, 31.0)], axis="z"), "steel_dark")                # rolled bottom seam
    lid = lathe([(42, 31.0), (48, 31.0), (48, 26), (50, 24)], axis="z")
    for k in range(4):                                                               # emission holes in the lid
        lid = cut(lid, rot(cyl((19, 0, 40), (19, 0, 54), 3.4), "z", k * 90 + 45))
    p.add(lid, "steel_dark")
    p.add(lathe([(-2, 30.4), (10, 30.4)], axis="z"), "grey_paint")                   # marking band (colour of the smoke)
    p.add(lathe([(50, 12.0), (60, 12.0), (64, 8.0)], axis="z"), "steel_black")       # fuze
    spoon = slab([(-4, 64), (8, 68), (14, 62), (33, 36), (33, -30), (30, -32), (29, 34), (10, 58)], -6, 6)
    p.add(spoon, "steel_dark")
    ring = cut(cyl((-4, -14, 58), (-4, -16, 58), 11.0), cyl((-4, -13, 58), (-4, -17, 58), 9.0))
    p.add(ring, "steel")
    return a
