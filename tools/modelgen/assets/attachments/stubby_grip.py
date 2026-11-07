"""Stubby vertical grip: half the length of a full foregrip, with a rail clamp and three rings.
Frame: mm, +X forward, +Z up, clamp top at z = 0."""
from mg import *


def build():
    a = Asset("attachment", "stubby_grip", "assets/models/attachments/stubby_grip")
    p = a.part("stubby_grip", budget=1200)
    clamp = cut(slab([(-24, 0), (24, 0), (24, -10), (18, -14), (-18, -14), (-24, -10)], -13, 13),
                box(-26, 26, -11, 11, -1, 1), box(-26, 26, -8, 8, -6, 1))
    p.add(rounded(clamp, 1.5, axis="x"), "polymer")
    p.add(lathe([(-12, 15.0), (-30, 15.5), (-48, 16.0), (-56, 13.0)], axis="z"), "polymer")
    for k in range(3):
        p.add(lathe([(-20 - k * 11, 16.2), (-23 - k * 11, 16.2)], axis="z"), "polymer_dark")
    return a
