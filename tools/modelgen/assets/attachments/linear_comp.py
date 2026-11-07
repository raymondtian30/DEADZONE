"""Linear compensator: a sleeve round the brake that throws the blast forward, away from the shooter, rather than
to the sides. Frame: mm, +X forward along the bore, threaded end at x = 0."""
from mg import *


def build():
    a = Asset("attachment", "linear_comp", "assets/models/attachments/linear_comp")
    p = a.part("linear_comp", budget=1200)
    p.add(cut(lathe([(0, 10.0), (14, 10.0), (14, 14.0), (64, 14.0), (64, 12.0), (68, 12.0)]),
              cyl((-1, 0, 0), (70, 0, 0), 7.0)), "steel_black")
    for k in range(4):
        p.add(cut(tube(20 + k * 11, 24 + k * 11, 14.4), tube(19 + k * 11, 25 + k * 11, 13.5)), "steel_dark")   # grip rings
    return a
