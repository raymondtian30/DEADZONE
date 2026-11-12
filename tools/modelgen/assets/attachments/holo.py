"""Holographic sight: long base with the battery housing and buttons at the back, an open rectangular window under a
protective hood. Frame: mm, +X forward, +Y left, +Z up, mount bottom at z = 0."""
from mg import *

AXIS = 36.0


def build():
    a = Asset("attachment", "holo", "assets/models/attachments/holo")
    p = a.part("holo", budget=3000)
    base = slab([(-50, 0), (50, 0), (50, 10), (44, 18), (-44, 18), (-50, 12)], -16, 16)
    base = cut(base, box(-52, 52, -6, 6, -1, 4))
    p.add(rounded(base, 2.0, axis="x"), "alu_black")
    batt = slab_yz([(-15, 10), (15, 10), (15, 22), (10, 28), (-10, 28), (-15, 22)], -48, -14)
    p.add(rounded(batt, 2.0, axis="x"), "alu_black")
    for k, y in enumerate((-6, 6)):
        p.add(box(-48, -44, y - 3.5, y + 3.5, 14, 24), "rubber")           # rear buttons
    # The hood: an arched frame round the window, thicker at the sides, with the "ears" that protect it.
    hood = slab_yz([(-19, 18), (19, 18), (20, 44), (17, 52), (10, 57), (-10, 57), (-17, 52), (-20, 44)], -8, 34)
    hood = cut(hood, slab_yz([(-15, 22), (15, 22), (15.5, 44), (12, 50), (-12, 50), (-15.5, 44)], -10, 36))   # window
    hood = cut(hood, box(4, 26, -21, 21, 30, 40))                                  # side cut-outs in the ears
    p.add(bevel(rounded(hood, 1.5, axis="x"), 0.8), "alu_black")
    p.add(cyl((-14, 0, 22), (-30, 0, 22), 8.5), "alu_black")                       # battery tube cap
    p.add(cut(cyl((-30, 0, 22), (-33, 0, 22), 8.0), cyl((-34, -1, 22), (-29, 1, 22), 2.0)), "steel_black")
    # (The front lens is its tinted edge only: a solid pane is drawn opaque and hid the target.)
    p.add(cut(box(30, 34, -15, 15, 22, 48), box(29, 35, -13.6, 13.6, 23.4, 46.6)), "glass")
    p.add(cut(box(-2, 0, -15.5, 15.5, 22, 48), box(-3, 1, -14, 14, 23.5, 46.5)), "glass")   # window edge tint
    p.add(cyl((20, -19, 40), (20, -23, 40), 3.5), "steel_black")           # side screw
    p.add(box(30, 46, -18, -14, 2, 12), "steel_black")                      # cross-bolt
    a.align = {"sight_y": AXIS / 1000}
    return a
