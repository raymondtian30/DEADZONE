"""Drum magazine (about 60 rounds): a short feed tower that goes into the magazine well and a fat drum under it with
ribs round its rim, a winding key on the back face and a round-count window. Frame: mm, +X forward, +Y left, +Z up,
the top of the feed tower (the feed lips) at the origin."""
from mg import *

R = 62.0          # drum radius
T = 38.0          # half thickness
CZ = -112.0       # drum centre below the feed lips


def build():
    a = Asset("attachment", "drum", "assets/models/attachments/drum")
    p = a.part("drum", budget=3000)
    tower = slab([(-30, 0), (24, 0), (28, -50), (-26, -54)], -11.5, 11.5)
    p.add(rounded(tower, 2.0, axis="z"), "polymer_dark")
    drum = cyl((0, -T, CZ), (0, T, CZ), R)
    drum = rounded(drum, 4.0)
    p.add(drum, "polymer_dark")
    for k in range(8):                                                      # rim ribs
        ang = k * 45
        rib = rot(box(-6, 6, -T - 0.8, T + 0.8, CZ + R - 3, CZ + R + 1.5), "y", ang, about=(0, 0, CZ))
        p.add(rib, "polymer")
    for y in (-T, T):                                                       # the two halves' seam rings
        p.add(cut(cyl((0, y * 1.0, CZ), (0, y * 1.02, CZ), R - 8), cyl((0, y * 0.99, CZ), (0, y * 1.03, CZ), R - 14)), "polymer")
    p.add(cyl((0, T, CZ), (0, T + 8, CZ), 14.0), "steel_black")             # winding key hub (left face)
    p.add(box(-18, 18, T + 6, T + 10, CZ - 3, CZ + 3), "steel_black")       # the key's lever
    p.add(box(-6, 26, -T - 0.6, -T + 0.4, CZ + 10, CZ + 40), "glass_amber") # round-count window (right face)
    return a
