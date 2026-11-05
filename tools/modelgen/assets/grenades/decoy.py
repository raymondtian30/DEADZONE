"""Decoy: a squat olive puck with a speaker grille on top, a whip antenna and a status light.
Frame: mm, +Z up, centred on the origin."""
from mg import *


def build():
    a = Asset("grenade", "decoy", "assets/models/grenades/decoy")
    p = a.part("decoy", budget=1800)
    puck = lathe([(-18, 36.0), (-14, 40.0), (12, 40.0), (18, 34.0)], axis="z")
    for k in range(5):
        puck = cut(puck, box(-22, 22, -16 + k * 8, -13 + k * 8, 15, 20))            # grille slots
    p.add(puck, "polymer_od")
    p.add(lathe([(-22, 34.0), (-18, 34.0)], axis="z"), "rubber")                    # base ring
    p.add(cyl((26, 0, 16), (26, 0, 70), 1.6), "steel_black")                        # antenna
    p.add(sphere((26, 0, 71), 2.6), "rubber")
    p.add(cyl((-26, 0, 16), (-26, 0, 21), 4.0), "red")                              # status light
    return a
