"""Smith & Wesson 686: stainless frame with a top strap and adjustable rear sight, six-inch-style full-lug barrel
(shortened to the game's length), fluted six-shot cylinder on its crane (swings out left), exposed hammer, wood grip.
Built in the game's pistol frame (see _pistol.py)."""
import os
import sys

sys.path.insert(0, os.path.dirname(__file__))
from _pistol import *  # noqa: E402,F401,F403

CYL_Z, CYL_R = -5.0, 19.0


def build():
    a = Asset("gun", "sw686", "assets/models/guns/sw686")
    frame = a.part("frame", budget=4500)
    f = slab([(-40, -34), (110, -34), (110, 22), (-30, 22), (-40, 12)], -15, 15)
    f = rounded(f, 2.0, axis="y")
    f = cut(f, box(27, 103, -30, 30, -27, 16))                                       # cylinder window
    frame.add(f, "stainless")
    frame.add(grip_shape(half_w=17.0, u_scale=0.98), "wood")
    frame.add(grip_panel(half_w=18.0), "wood_dark")
    frame.add(trigger_guard(), "stainless")
    frame.add(box(-10, 8, 15, 17, 4, 12), "stainless")                               # cylinder release (left)
    frame.add(lathe([(106, 11.0), (120, 9.5), (255, 9.5)], z=9), "stainless")        # barrel
    frame.add(box(108, 250, -5, 5, 15, 21), "stainless")                             # rib
    lug = slab([(100, -1), (242, -1), (242, -14), (236, -18), (100, -18)], -8.5, 8.5)
    frame.add(rounded(lug, 3.0, axis="y"), "stainless")                              # full underlug
    frame.add(slab([(236, 18), (252, 18), (252, 36), (246, 36)], -2.5, 2.5), "steel_black")   # front ramp: tip 36
    rear = a.part("rear_sight", budget=200)                                          # off when an optic is fitted
    rear.add(cut(box(-30, -12, -9, 9, 22, 40), box(-32, -10, -3.5, 3.5, 36, 42)), "steel_black")
    frame.add(cut(tube(250, 256, 5.0, z=9), tube(248, 258, 4.4, z=9)), "steel_dark")

    cyl_ = a.part("cylinder", budget=2500)
    c = tube(29, 101, CYL_R, z=CYL_Z)
    for k in range(6):
        ang = 30 + 60 * k
        c = cut(c, rot(cyl((42, 0, CYL_Z + CYL_R + 1.5), (88, 0, CYL_Z + CYL_R + 1.5), 4.5), "x", ang,
                       about=(0, 0, CYL_Z)))                                         # flutes
        c = cut(c, rot(cyl((95, 0, CYL_Z + 12.5), (103, 0, CYL_Z + 12.5), 4.6), "x", 60 * k,
                       about=(0, 0, CYL_Z)))                                         # chamber mouths
    cyl_.add(c, "stainless")
    cyl_.add(tube(100, 104, 6.0, z=CYL_Z), "stainless")
    cyl_.add(box(100, 106, -6, 6, -27, CYL_Z), "stainless")                          # crane arm
    cyl_.add(tube(104, 232, 3.0, z=CYL_Z), "steel")                                  # ejector rod (in the lug)

    hammer = a.part("hammer", budget=400)
    hammer.add(slab([(-26, -2), (-34, -2), (-48, 22), (-44, 28), (-36, 24), (-24, 8)], -3.5, 3.5), "stainless")

    trig = a.part("trigger", budget=300)
    trig.add(trigger_blade(), "stainless")
    # ---- extra detail ----

    # Grip checkering, frame screws, front sight insert.
    for sd in (1, -1):
        frame.add(grip_ridges(lambda z: grip_at(20, -22)[0] - (z + 25) * 0.2, lambda z: grip_at(20, 18)[0] - (z + 25) * 0.2,
                              [-44, -52, -60, -68, -76, -84, -92, -100], sd * 18.0, side=sd), "wood")
        frame.add(screw_heads([(-24, -14), (6, -24)], sd * 15.0, side=sd, r=2.0), "steel")
    frame.add(box(246, 249, -1.0, 1.0, 26, 34), "red")                               # front sight insert

    a.align = {"hammer_y": 0.002, "hammer_z": -0.030, "cyl_y": CYL_Z / 1000, "chamber_r": 0.0125}
    return a
