"""Breach charge: a flat tan block of explosive in a plastic case with a black strap, a red blasting cap and a short
fuse lead. Frame: mm, +Z up, centred on the origin."""
from mg import *


def build():
    a = Asset("grenade", "breach", "assets/models/grenades/breach")
    p = a.part("breach", budget=1800)
    p.add(rounded(box(-48, 48, -32, 32, -14, 14), 4.0), "polymer_tan")                 # the charge
    p.add(box(-14, -6, -33, 33, -15, 15), "steel_black")                               # strap
    p.add(box(14, 22, -33, 33, -15, 15), "steel_black")
    p.add(cyl((30, 0, 14), (30, 0, 26), 6.0), "red")                                   # blasting cap
    p.add(cyl((30, 0, 26), (30, 0, 30), 3.0), "steel_black")
    p.add(cyl((30, 0, 30), (46, 18, 34), 1.5), "red")                                  # lead
    return a
