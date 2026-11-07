"""Folding vertical grip: a hinge block on the rail clamp and a grip with finger grooves that can fold forward (shown
down). Frame: mm, +X forward, +Z up, clamp top at z = 0."""
from mg import *


def build():
    a = Asset("attachment", "folding_grip", "assets/models/attachments/folding_grip")
    p = a.part("folding_grip", budget=1600)
    clamp = cut(slab([(-28, 0), (28, 0), (28, -10), (-28, -10)], -13, 13), box(-30, 30, -11, 11, -1, 1), box(-30, 30, -8, 8, -6, 1))
    p.add(rounded(clamp, 1.5, axis="x"), "polymer")
    p.add(rounded(box(-14, 14, -12, 12, -22, -10), 2.0, axis="x"), "polymer")   # hinge block
    p.add(cyl((0, -13, -16), (0, 13, -16), 4.0), "steel_black")              # hinge pin
    g = slab([(-12, -20), (12, -20), (14, -40), (12, -60), (14, -80), (12, -96), (-12, -96), (-14, -80), (-12, -60),
              (-14, -40)], -13, 13)
    p.add(rounded(g, 4.0, axis="z"), "polymer")
    p.add(box(14, 16, -4, 4, -90, -30), "rubber")                           # release button strip
    return a
