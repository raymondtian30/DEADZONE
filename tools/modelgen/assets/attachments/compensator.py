"""Compensator: threaded on the barrel, ports cut through the top to push the muzzle down.
Frame: mm, +X forward, bore on the X axis, back end at x = 0."""
from mg import *


def build():
    a = Asset("attachment", "compensator", "assets/models/attachments/compensator")
    p = a.part("compensator", budget=900)
    c = lathe([(0, 10.5), (8, 11.5), (54, 11.5), (58, 10.5)])
    c = cut(c, tube(-1, 60, 4.2))
    for k in range(3):
        c = cut(c, box(16 + k * 12, 22 + k * 12, -4, 4, 2, 14))             # top ports
    c = cut(c, box(10, 52, -13, -10.2, -3, 3), box(10, 52, 10.2, 13, -3, 3))   # wrench flats
    p.add(c, "steel_black")
    return a
