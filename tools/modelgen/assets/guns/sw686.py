"""Smith & Wesson 686: stainless frame with a top strap and adjustable rear sight, 4 in full-lug barrel, fluted six-shot
cylinder on its crane (swings out left), exposed hammer, black rubber round-butt grip (matched to a reference photo).
Built in the game's pistol frame (see _pistol.py)."""
import os
import sys

sys.path.insert(0, os.path.dirname(__file__))
from _pistol import *  # noqa: E402,F401,F403

CYL_Z, CYL_R = -5.0, 19.0


def build():
    a = Asset("gun", "sw686", "assets/models/guns/sw686", wear=True)
    frame = a.part("frame", budget=4500)
    f = slab([(-40, -34), (110, -34), (110, 22), (-30, 22), (-40, 12)], -15, 15)
    f = bevel(rounded(f, 2.0, axis="y"), 1.0, axis="x")
    f = cut(f, box(27, 103, -30, 30, -27, 16))                                        # cylinder window
    frame.add(f, "stainless")
    # Contoured Hogue-style rubber grip with rounded edges & palm-swell ridges.
    frame.add(rounded(grip_shape(half_w=17.5, u_scale=0.94), 3.0, axis="y"), "rubber")
    frame.add(rounded(grip_panel(half_w=18.4, u0=18, u1=102, v0=-23, v1=18), 2.2, axis="x"), "rubber")
    for sd in (1, -1):
        for u in (32, 46, 60, 74, 88):
            p0, p1 = grip_at(u, -19), grip_at(u + 4.5, -19)
            p2, p3 = grip_at(u + 4.5, 14), grip_at(u, 14)
            y0, y1 = sorted((sd * 18.2, sd * 19.0))
            frame.add(slab([p0, p1, p2, p3], y0, y1), "polymer_dark")
        med = grip_at(42, -2)
        frame.add(cyl((med[0], sd * 18.2, med[1]), (med[0], sd * 19.2, med[1]), 3.5), "steel", tol=0.35, ang=0.7)
    frame.add(rounded(trigger_guard(), 1.0, axis="y"), "stainless")
    # Grooved cylinder release thumbpiece (left side).
    rel = bevel(box(-12, 8, 14.8, 17.8, 3, 12), 0.7, axis="x")
    frame.add(rel, "stainless")
    frame.add(ridges(-9, 5, 4, 11, 17.7, 4, side=1, h=0.6, t=1.1, along="z"), "steel_dark")
    # Barrel (4 in), serrated top rib, contoured full underlug & front ramp.
    frame.add(lathe([(106, 11.2), (120, 9.8), (210, 9.8)], z=9), "stainless")
    rib = bevel(box(108, 206, -5, 5, 15, 21), 0.6, axis="x")
    frame.add(rib, "stainless")
    lug = slab([(100, -1), (204, -1), (204, -14), (198, -18), (100, -18)], -8.5, 8.5)
    frame.add(bevel(rounded(lug, 3.0, axis="y"), 0.8, axis="x"), "stainless")
    frame.add(slab([(192, 18), (208, 18), (208, 36), (202, 36)], -2.5, 2.5), "steel_black")   # front ramp: tip 36
    rear = a.part("rear_sight", budget=250)                                           # off when an optic is fitted
    rear.add(bevel(cut(box(-30, -12, -9, 9, 22, 40), box(-32, -10, -3.5, 3.5, 36, 42)), 0.6, axis="y"), "steel_black")
    frame.add(cut(tube(206, 212, 5.2, z=9), tube(204, 214, 4.4, z=9)), "steel_dark", tol=0.14, ang=0.25)

    cyl_ = a.part("cylinder", budget=2500)
    c = tube(29, 101, CYL_R, z=CYL_Z)
    for k in range(6):
        ang = 30 + 60 * k
        c = cut(c, rot(cyl((42, 0, CYL_Z + CYL_R + 1.5), (88, 0, CYL_Z + CYL_R + 1.5), 4.6), "x", ang,
                       about=(0, 0, CYL_Z)))                                          # flutes
        c = cut(c, rot(cyl((95, 0, CYL_Z + 12.5), (103, 0, CYL_Z + 12.5), 4.6), "x", 60 * k,
                       about=(0, 0, CYL_Z)))                                          # chamber mouths
    cyl_.add(c, "stainless", tol=0.10, ang=0.20)
    cyl_.add(tube(100, 104, 6.2, z=CYL_Z), "stainless")
    cyl_.add(bevel(box(100, 106, -6, 6, -27, CYL_Z), 0.7, axis="y"), "stainless")     # crane arm
    cyl_.add(tube(104, 196, 3.0, z=CYL_Z), "steel")                                   # ejector rod (in the lug)

    hammer = a.part("hammer", budget=400)
    h = slab([(-26, -2), (-34, -2), (-48, 22), (-44, 28), (-36, 24), (-24, 8)], -3.5, 3.5)
    hammer.add(rounded(h, 0.8, axis="y"), "stainless")

    trig = a.part("trigger", budget=300)
    trig.add(trigger_blade(), "stainless")

    # Sideplate screws, pins & red front-sight ramp insert.
    for sd in (1, -1):
        frame.add(screw_heads([(-24, -14), (6, -24), (104, -24)], sd * 15.0, side=sd, r=2.0), "steel", tol=0.35, ang=0.7)
        frame.add(pin_heads([(-14, 10), (14, -24)], sd * 15.0, side=sd, r=1.5, h=0.6), "steel", tol=0.35, ang=0.7)
    frame.add(box(202, 205, -1.0, 1.0, 26, 34), "red")

    a.align = {"hammer_y": 0.002, "hammer_z": -0.030, "cyl_y": CYL_Z / 1000, "chamber_r": 0.0125}
    return a
