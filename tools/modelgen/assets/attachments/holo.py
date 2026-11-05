"""Holographic sight: long base with the battery housing and buttons at the back, an open rectangular window under a
protective hood. Frame: mm, +X forward, +Y left, +Z up, mount bottom at z = 0."""
from mg import *

AXIS = 36.0


def build():
    a = Asset("attachment", "holo", "assets/models/attachments/holo")
    p = a.part("holo", budget=2200)
    base = slab([(-50, 0), (50, 0), (50, 10), (44, 18), (-44, 18), (-50, 12)], -16, 16)
    base = cut(base, box(-52, 52, -6, 6, -1, 4))
    p.add(rounded(base, 2.0, axis="x"), "alu_black")
    batt = slab_yz([(-15, 10), (15, 10), (15, 22), (10, 28), (-10, 28), (-15, 22)], -48, -14)
    p.add(rounded(batt, 2.0, axis="x"), "alu_black")
    for k, y in enumerate((-6, 6)):
        p.add(box(-48, -44, y - 3.5, y + 3.5, 14, 24), "rubber")           # rear buttons
    hood = slab_yz([(-19, 18), (19, 18), (19, 50), (14, 56), (-14, 56), (-19, 50)], -8, 34)
    hood = cut(hood, slab_yz([(-15, 22), (15, 22), (15, 48), (-15, 48)], -10, 36))   # the open window
    p.add(rounded(hood, 1.5, axis="x"), "alu_black")
    p.add(cut(box(-2, 0, -15.5, 15.5, 22, 48), box(-3, 1, -14, 14, 23.5, 46.5)), "glass")   # window edge tint
    p.add(cyl((20, -19, 40), (20, -23, 40), 3.5), "steel_black")           # side screw
    p.add(box(30, 46, -18, -14, 2, 12), "steel_black")                      # cross-bolt
    a.align = {"sight_y": AXIS / 1000}
    return a
