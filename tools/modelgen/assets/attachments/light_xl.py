"""High-output weapon light: a long body with a big reflector head and a knurled tailcap, on an offset rail mount.
Drawn as clamped on top of a rail. Frame: mm, +X forward, +Z away from the rail, clamp bottom at z = 0."""
from mg import *


def build():
    a = Asset("attachment", "light_xl", "assets/models/attachments/light_xl")
    p = a.part("light_xl", budget=2200)
    clamp = cut(slab([(10, 0), (60, 0), (60, 10), (10, 10)], -12, 12), box(8, 62, -6, 6, -1, 3.5))
    p.add(rounded(clamp, 1.2, axis="x"), "alu_black")
    p.add(box(24, 46, -8, 8, 10, 20), "alu_black")                           # offset arm
    p.add(lathe([(-10, 12.0), (0, 12.0), (0, 13.0), (80, 13.0), (92, 19.0), (120, 19.0)], z=32), "alu_black")
    p.add(cyl((119, 0, 32), (121, 0, 32), 17.0), "glass")                    # lens
    for k in range(5):
        p.add(cut(tube(-8 + k * 3, -6.5 + k * 3, 12.8, z=32), tube(-9 + k * 3, -6 + k * 3, 12.0, z=32)), "steel_dark")   # knurling
    for k in range(6):
        p.add(cut(tube(94 + k * 4, 96 + k * 4, 19.6, z=32), tube(93 + k * 4, 97 + k * 4, 18.8, z=32)), "alu_black")      # head fins
    return a
