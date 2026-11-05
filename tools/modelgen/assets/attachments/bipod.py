"""Folding bipod (modelled folded, legs forward): rail clamp, pivot block, two telescoping legs with rubber feet.
Frame: mm, +X forward, clamp top at z = 0."""
from mg import *


def build():
    a = Asset("attachment", "bipod", "assets/models/attachments/bipod")
    p = a.part("bipod", budget=2000)
    clamp = slab([(-22, 0), (22, 0), (22, -12), (-22, -12)], -16, 16)
    clamp = cut(clamp, box(-24, 24, -11, 11, -1, 1), box(-24, 24, -8, 8, -5, 1))
    p.add(rounded(clamp, 1.5, axis="x"), "alu_black")
    p.add(box(-16, 16, -20, 20, -22, -12), "alu_black")                     # pivot block
    for side in (-1, 1):
        p.add(cyl((0, side * 18, -18), (130, side * 20, -20), 5.0), "alu_black")     # upper leg
        p.add(cyl((120, side * 20, -20), (175, side * 21, -21), 3.8), "steel")      # extension
        p.add(cyl((175, side * 21, -21), (186, side * 21, -21), 6.5), "rubber")     # foot
        p.add(cyl((0, side * 22, -18), (0, side * 27, -18), 6.0), "steel_black")    # pivot knob
    return a
