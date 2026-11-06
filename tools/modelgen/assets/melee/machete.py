"""Machete: riveted wood handle with a lanyard hole, long flat blade widening to a clipped point, bright edge.
Melee frame: mm, +X along the blade, +Z the spine side, handle from x = -110 to 0."""
from mg import *


def build():
    a = Asset("melee", "machete", "assets/models/melee/machete")
    p = a.part("machete", budget=2000)
    h = slab([(-114, -12), (-6, -15), (0, -16), (0, 16), (-6, 15), (-114, 14), (-120, 4), (-120, -4)], -12, 12)
    h = rounded(h, 4.0, axis="x")
    h = cut(h, cyl((-108, -14, 0), (-108, 14, 0), 3.5))                      # lanyard hole
    p.add(h, "wood")
    for x in (-80, -40):
        p.add(cyl((x, -12.6, 0), (x, 12.6, 0), 3.2), "brass")              # rivets
    blade = slab([(0, -24), (300, -30), (380, -26), (440, 6), (390, 20), (300, 24), (0, 22)], -2.2, 2.2)
    p.add(blade, "steel_black")
    p.add(slab([(10, -24), (300, -30), (380, -26), (440, 6), (430, 4), (372, -21), (300, -25), (10, -20)], -2.5, 2.5),
          "steel_bright")
    # ---- extra detail ----

    p.add(cyl((-100, -12.6, 0), (-100, 12.6, 0), 3.0), "brass")                              # third rivet
    p.add(box(2, 40, -2.6, 2.6, -22, 20), "steel_bright")                                    # ricasso
    for k in range(7):
        p.add(box(60 + k * 36, 64 + k * 36, -2.7, 2.7, 22.0, 24.0), "steel_dark")           # spine nicks

    return a
