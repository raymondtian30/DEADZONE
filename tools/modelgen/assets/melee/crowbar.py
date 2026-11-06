"""Crowbar: hexagonal red-painted bar with a black grip band, a flat chisel at the back and a curved claw at the
front. Melee frame: mm, +X along the bar, +Z the way the claw curls, held around x = -40."""
import math

from mg import *


def build():
    a = Asset("melee", "crowbar", "assets/models/melee/crowbar")
    p = a.part("crowbar", budget=2200)
    hexa = [(11 * math.cos(math.pi / 3 * k), 11 * math.sin(math.pi / 3 * k)) for k in range(6)]
    p.add(slab_yz(hexa, -110, 400), "red_paint")
    p.add(slab_yz([(y * 1.08, z * 1.08) for y, z in hexa], -90, 10), "rubber")   # grip band
    chisel = slab([(-110, -9), (-110, 9), (-140, 3), (-140, -3)], -14, 14)
    p.add(chisel, "steel_dark")
    # The claw: short straight pieces bending up and back.
    segs = 6
    x, z, ang = 400.0, 0.0, 0.0
    for k in range(segs):
        nx, nz = x + 18 * math.cos(ang), z + 18 * math.sin(ang)
        p.add(cyl((x, 0, z), (nx, 0, nz), 10.5), "red_paint")
        x, z, ang = nx, nz, ang + math.radians(28)
    claw = slab([(x - 8, z), (x + 10, z + 4), (x + 4, z + 26), (x - 4, z + 22)], -12, 12)
    claw = cut(claw, box(x - 12, x + 14, -2.5, 2.5, z + 8, z + 30))                # nail slot
    p.add(claw, "steel_dark")
    # ---- extra detail ----

    for k in range(5):
        p.add(slab_yz([(y * 1.12, z * 1.12) for y, z in hexa], 40 + k * 70, 46 + k * 70), "red_paint")   # raised bands
    p.add(slab_yz([(y * 1.06, z * 1.06) for y, z in hexa], 396, 404), "steel_dark")                 # claw collar

    return a
