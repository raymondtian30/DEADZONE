"""Compact visible/IR aiming laser: a slim black module (DBAL-style) with one emitter in a recessed bezel, windage and
elevation adjusters, an activation switch and a quick-detach rail clamp. Drawn as clamped on top of a rail.
Frame: mm, +X forward, +Z away from the rail, clamp bottom at z = 0."""
from mg import *


def build():
    a = Asset("attachment", "laser", "assets/models/attachments/laser")
    p = a.part("laser", budget=2600)
    # Rail clamp: a recoil lug block with a lever.
    clamp = slab([(8, 0), (56, 0), (56, 8), (8, 8)], -12, 12)
    clamp = cut(clamp, box(6, 58, -6, 6, -1, 3.5))
    p.add(rounded(clamp, 1.2, axis="x"), "alu_black")
    p.add(box(18, 46, -14.0, -12.0, 1.0, 6.5), "steel_black")                 # clamp lever (on the side)
    p.add(cyl((32, -12, 4), (32, -16, 4), 3.0), "steel_black")
    # Housing: rounded slab with a chamfered nose.
    hous = slab_yz([(-15, 8), (15, 8), (16, 14), (15, 26), (11, 30), (-11, 30), (-15, 26), (-16, 14)], 0, 78)
    hous = rounded(hous, 2.0, axis="x")
    hous = cut(hous, cyl((76, 0, 19), (80, 0, 19), 6.5))                       # emitter bezel recess
    p.add(hous, "alu_black")
    p.add(cut(tube(70, 78, 8.0, z=19), tube(69, 79, 6.3, z=19)), "alu_black")   # bezel ring
    p.add(cyl((72, 0, 19), (75, 0, 19), 6.0), "glass")                         # emitter lens
    # Adjusters (top and side), the switch and its cable stub at the back.
    p.add(cyl((50, 0, 30), (50, 0, 33.5), 4.2), "steel_black")
    p.add(cyl((50, 16, 19), (50, 19.5, 19), 4.2), "steel_black")
    p.add(rounded(box(-6, 6, -9, 9, 12, 26), 1.5, axis="x"), "rubber")         # pressure-switch boot
    p.add(cyl((-6, 0, 19), (-18, 0, 15), 2.0), "rubber")                       # cable
    for k in range(4):
        p.add(box(14 + k * 9, 18 + k * 9, -15.6, -15.0, 12, 26), "alu_black")  # grip ribs on the side
    return a
