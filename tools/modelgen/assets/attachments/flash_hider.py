"""Three-prong flash hider. Frame: mm, +X forward, bore on the X axis, back end at x = 0."""
from mg import *


def build():
    a = Asset("attachment", "flash_hider", "assets/models/attachments/flash_hider")
    p = a.part("flash_hider", budget=900)
    f = lathe([(0, 10.0), (20, 10.5), (56, 10.5)])
    f = cut(f, tube(-1, 58, 7.0))
    for k in range(3):
        f = cut(f, rot(box(22, 58, -2.2, 2.2, 0, 12), "x", 120 * k + 60))   # slots between the prongs
    f = cut(f, box(4, 14, -12, -9, -3, 3), box(4, 14, 9, 12, -3, 3))
    p.add(f, "steel_black")
    return a
