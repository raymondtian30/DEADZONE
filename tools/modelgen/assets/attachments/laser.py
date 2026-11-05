"""IR / visible laser aiming module (PEQ style), drawn as clamped on top of a rail: tan housing, two emitters,
buttons on top, battery cap at the back. Frame: mm, +X forward, +Z away from the rail, clamp bottom at z = 0."""
from mg import *


def build():
    a = Asset("attachment", "laser", "assets/models/attachments/laser")
    p = a.part("laser", budget=2000)
    clamp = slab([(6, 0), (60, 0), (60, 9), (6, 9)], -13, 13)
    clamp = cut(clamp, box(4, 62, -6, 6, -1, 4))
    p.add(clamp, "polymer_dark")
    p.add(cyl((30, -13, 5), (30, -20, 5), 4.5), "steel_black")
    hous = slab_yz([(-24, 9), (24, 9), (26, 20), (24, 34), (-24, 34), (-26, 20)], 0, 92)
    hous = rounded(hous, 3.0, axis="x")
    p.add(hous, "polymer_tan")
    for y, r in ((-11, 6.5), (11, 5.0)):
        p.add(cut(cyl((90, y, 22), (96, y, 22), r + 2.5), cyl((92, y, 22), (98, y, 22), r)), "polymer_tan")
        p.add(cyl((90, y, 22), (94, y, 22), r), "glass")                    # emitters
    for x in (30, 50):
        p.add(cyl((x, 0, 34), (x, 0, 38), 5.0), "rubber")                   # buttons
    p.add(cyl((-6, 0, 22), (2, 0, 22), 11.0), "polymer_dark")               # battery cap
    return a
