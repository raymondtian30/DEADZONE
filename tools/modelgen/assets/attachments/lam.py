"""Laser aiming module with a white light (LAM): a squared housing with the light's lens and the laser's emitter side by
side at the front, a toggle on top. Drawn as clamped on top of a rail. Frame: mm, +X forward, +Z away from the rail."""
from mg import *


def build():
    a = Asset("attachment", "lam", "assets/models/attachments/lam")
    p = a.part("lam", budget=2200)
    clamp = cut(slab([(8, 0), (58, 0), (58, 8), (8, 8)], -12, 12), box(6, 60, -6, 6, -1, 3.5))
    p.add(rounded(clamp, 1.2, axis="x"), "alu_black")
    hous = rounded(box(0, 86, -18, 18, 8, 36), 3.0, axis="x")
    hous = cut(hous, cyl((84, -6, 22), (88, -6, 22), 9.0), cyl((84, 11, 22), (88, 11, 22), 4.5))
    p.add(hous, "polymer_dark")
    p.add(cyl((80, -6, 22), (84, -6, 22), 8.5), "glass")                      # light lens
    p.add(cyl((80, 11, 22), (84, 11, 22), 4.0), "red")                        # laser emitter
    p.add(box(30, 50, -6, 6, 36, 40), "rubber")                               # toggle
    for k in range(4):
        p.add(box(10 + k * 12, 16 + k * 12, -18.6, -18.0, 12, 32), "polymer_dark")   # grip ribs
    return a
