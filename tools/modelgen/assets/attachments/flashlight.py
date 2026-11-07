"""Weapon light: tube body with a wide bezel, offset rail mount, tail-cap switch. Drawn as clamped on top of a rail.
Frame: mm, +X forward, +Z away from the rail, clamp bottom at z = 0."""
import math

from mg import *

AXIS = 22.0


def build():
    a = Asset("attachment", "flashlight", "assets/models/attachments/flashlight")
    p = a.part("flashlight", budget=2600)
    mount = slab([(20, 0), (72, 0), (72, 9), (64, 14), (28, 14), (20, 9)], -13, 13)
    mount = cut(mount, box(18, 74, -6, 6, -1, 4))
    p.add(rounded(mount, 1.5, axis="x"), "alu_black")
    p.add(cyl((46, -13, 5), (46, -17, 5), 5.0), "steel_black")   # inside the bezel width: the game centres on the box
    p.add(lathe([(0, 9.0), (6, 12.5), (90, 12.5), (98, 17.5), (124, 17.5), (126, 16.0)], z=AXIS), "alu_black")
    lens = [(15.0 * math.cos(math.pi * k / 8), AXIS + 15.0 * math.sin(math.pi * k / 8)) for k in range(16)]
    p.add(slab_yz(lens, 125, 127.5), "glass")                                          # lens: a flat 16-sided disc
    for k in range(6):
        p.add(tube(100 + k * 3.6, 101.8 + k * 3.6, 18.0, z=AXIS), "alu_black")          # cooling fins
    p.add(tube(-6, 0, 8.0, z=AXIS), "rubber")                                          # tail switch
    for k in range(10):                                                                # knurled body
        p.add(cut(tube(12 + k * 7, 15 + k * 7, 13.1, z=AXIS), tube(11 + k * 7, 16 + k * 7, 12.4, z=AXIS)), "steel_dark")
    p.add(cut(tube(2, 6, 14.5, z=AXIS), tube(1, 7, 12.6, z=AXIS)), "alu_black")         # lanyard ring
    p.add(cyl((-6, 0, AXIS - 3), (-20, 0, AXIS - 10), 1.8), "rubber")                   # pressure-switch cable
    return a
