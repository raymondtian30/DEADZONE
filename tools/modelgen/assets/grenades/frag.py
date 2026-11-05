"""Fragmentation grenade (M67 style): smooth olive sphere, fuze assembly on top, safety lever down the side, pull ring.
Frame: mm, +Z up, centred on the origin."""
from mg import *


def build():
    a = Asset("grenade", "frag", "assets/models/grenades/frag")
    p = a.part("frag", budget=1800)
    p.add(sphere((0, 0, -4), 31.0), "od_paint")
    p.add(lathe([(-6, 31.3), (-2, 31.3)], axis="z"), "yellow")                     # marking band
    p.add(lathe([(22, 12.0), (34, 11.0), (42, 9.0), (44, 6.0)], axis="z"), "steel_dark")
    lever = slab([(-6, 40), (8, 46), (16, 40), (34, 10), (36, -18), (32, -20), (30, 10), (12, 38)], -6, 6)
    p.add(lever, "steel_dark")
    p.add(cyl((-4, -12, 34), (-4, 12, 34), 2.0), "steel")                         # pin
    ring = cut(cyl((-4, -14, 34), (-4, -16, 34), 11.0), cyl((-4, -13, 34), (-4, -17, 34), 9.0))
    p.add(ring, "steel")
    return a
