"""Vertical foregrip with a rail clamp and finger ribs. Frame: mm, +X forward, +Z up, clamp top at z = 0."""
from mg import *


def build():
    a = Asset("attachment", "vertical_grip", "assets/models/attachments/vertical_grip")
    p = a.part("vertical_grip", budget=1500)
    clamp = slab([(-30, 0), (30, 0), (30, -10), (24, -15), (-24, -15), (-30, -10)], -14, 14)
    clamp = cut(clamp, box(-32, 32, -11, 11, -1, 1), box(-32, 32, -8, 8, -6, 1))   # rail slot
    p.add(rounded(clamp, 1.5, axis="x"), "polymer")
    grip = lathe([(-15, 15.5), (-30, 16.0), (-55, 15.0), (-80, 16.0), (-100, 16.5), (-108, 14.0)], axis="z")
    p.add(grip, "polymer")
    for k in range(4):
        p.add(lathe([(-36 - k * 16, 16.6), (-40 - k * 16, 16.6)], axis="z"), "polymer_dark")
    p.add(cyl((0, -14, -7), (0, -20, -7), 4.0), "steel_black")              # clamp screw
    return a
