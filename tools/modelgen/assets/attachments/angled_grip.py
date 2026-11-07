"""Angled foregrip: a low wedge that sweeps forward along the handguard. Frame: mm, +X forward, clamp top at z = 0."""
from mg import *


def build():
    a = Asset("attachment", "angled_grip", "assets/models/attachments/angled_grip")
    p = a.part("angled_grip", budget=1500)
    w = slab([(-50, 0), (46, 0), (46, -8), (30, -16), (-10, -24), (-42, -44), (-50, -40)], -14, 14)
    w = cut(w, box(-52, 48, -11, 11, -1, 1), box(-52, 48, -8, 8, -5, 1))
    w = rounded(w, 3.0, axis="y")
    for k in range(3):
        w = cut(w, box(-4 + k * 10, 2 + k * 10, -15, -13, -22, -4), box(-4 + k * 10, 2 + k * 10, 13, 15, -22, -4))
    p.add(w, "polymer")
    p.add(cyl((20, -14, -5), (20, -19, -5), 3.5), "steel_black")
    p.add(rounded(slab([(-50, -40), (-42, -44), (-36, -50), (-46, -52), (-56, -46)], -12, 12), 2.0, axis="y"), "polymer")   # thumb ledge
    return a
