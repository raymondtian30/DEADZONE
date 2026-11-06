"""Combat knife: stacked leather-washer grip with a steel pommel, cross guard, clip-point coated blade with a bright
edge bevel. Made in the game's melee frame: mm, +X along the blade, +Z the spine side, grip from x = -90 to 0."""
from mg import *


def build():
    a = Asset("melee", "knife", "assets/models/melee/knife")
    p = a.part("knife", budget=2000)
    p.add(lathe([(-90, 13.0), (-84, 14.5), (-8, 14.5), (0, 13.5)]), "fabric")       # grip core
    for k in range(10):
        p.add(ellipse_tube(-82 + k * 7.6, -79 + k * 7.6, 11.8, 15.6), "wood_dark")              # leather washers
    p.add(ellipse_tube(-98, -88, 12.5, 16.5), "steel_black")                                      # pommel
    p.add(rounded(box(0, 9, -11, 11, -24, 24), 2.0, axis="x"), "steel_black")                    # guard
    blade = slab([(9, -16), (120, -16), (150, -10), (166, 2), (140, 8), (118, 14), (9, 16)], -2.4, 2.4)
    p.add(blade, "steel_black")
    edge = slab([(14, -16), (120, -16), (150, -10), (166, 2), (160, 1), (146, -8), (120, -12.5), (14, -12.5)], -2.7, 2.7)
    p.add(edge, "steel_bright")
    p.add(slab([(20, 4), (100, 4), (100, 7), (20, 7)], -2.6, 2.6), "steel_dark")                 # fuller
    # ---- extra detail ----

    for x in (-60, -30):
        p.add(cyl((x, -15.4, 0), (x, 15.4, 0), 2.4), "steel")                               # handle pins
    p.add(box(10, 18, -2.6, 2.6, -10, 10), "steel_bright")                                   # ricasso plate

    return a
