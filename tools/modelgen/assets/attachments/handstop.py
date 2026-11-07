"""Hand stop: a short angled stub on the under rail that the support hand pushes against.
Frame: mm, +X forward, +Z up, clamp top at z = 0."""
from mg import *


def build():
    a = Asset("attachment", "handstop", "assets/models/attachments/handstop")
    p = a.part("handstop", budget=800)
    clamp = cut(box(-22, 22, -12, 12, -9, 0), box(-24, 24, -8, 8, -6, 1))
    p.add(rounded(clamp, 1.5, axis="x"), "polymer")
    p.add(rounded(slab([(-16, -8), (14, -8), (22, -30), (6, -32)], -10, 10), 3.0, axis="y"), "polymer")
    p.add(cyl((0, -12, -5), (0, -17, -5), 3.0), "steel_black")
    return a
