"""Muzzle brake: flat-sided block with three big ports each side and a flat crown.
Frame: mm, +X forward, bore on the X axis, back end at x = 0."""
from mg import *


def build():
    a = Asset("attachment", "muzzle_brake", "assets/models/attachments/muzzle_brake")
    p = a.part("muzzle_brake", budget=900)
    b = lathe([(0, 12.0), (6, 13.5), (70, 13.5)])
    b = cut(b, box(-1, 72, -20, -11, -20, 20), box(-1, 72, 11, 20, -20, 20))   # flat sides
    b = cut(b, tube(-1, 72, 4.5))
    for k in range(3):
        b = cut(b, box(18 + k * 16, 28 + k * 16, -16, 16, -6, 6))           # side ports, through
    p.add(b, "steel_black")
    return a
