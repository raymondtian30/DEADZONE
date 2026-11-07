"""Triple-port muzzle brake: a squared body with three big ports each side and a top vent pair. Frame: mm, +X forward
along the bore, threaded end at x = 0."""
from mg import *


def build():
    a = Asset("attachment", "triple_brake", "assets/models/attachments/triple_brake")
    p = a.part("triple_brake", budget=1500)
    b = rounded(box(0, 66, -13, 13, -13, 13), 3.0, axis="x")
    b = cut(b, cyl((-1, 0, 0), (68, 0, 0), 5.5))
    for k in range(3):
        b = cut(b, box(10 + k * 17, 21 + k * 17, -15, 15, -8, 8))            # side ports
    for x in (44, 54):
        b = cut(b, cyl((x, 0, 6), (x, 0, 15), 2.5))                          # top vents
    p.add(b, "steel_black")
    p.add(cut(tube(0, 8, 13.5), tube(-1, 9, 10.0)), "steel_dark")            # lock collar
    return a
