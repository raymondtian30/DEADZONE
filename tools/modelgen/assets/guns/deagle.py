"""IMI Desert Eagle Mark XIX (.50 AE): a big gas-operated pistol. Fixed barrel with its triangular top and a rail
along it, a short slide at the back, a long steel frame with an under rail, thick grip, seven-round magazine.
Built in the game's pistol frame (see _pistol.py). Real: overall 270 mm, barrel 152 mm."""
import os
import sys

sys.path.insert(0, os.path.dirname(__file__))
from _pistol import *  # noqa: E402,F401,F403


def build():
    a = Asset("gun", "deagle", "assets/models/guns/deagle")
    frame = a.part("frame", budget=4000)
    dust = slab([(-44, -34), (150, -34), (150, -10), (-44, -10)], -16, 16)
    frame.add(rounded(dust, 2.0, axis="x"), "stainless")
    frame.add(rot(picatinny(80, 148, 16.0, height=6.0), "x", 180), "stainless")     # under rail
    frame.add(grip_shape(half_w=19.5, u_scale=1.04), "stainless")
    frame.add(grip_panel(half_w=20.4, u0=20, u1=112), "rubber")                       # wrap-around grips
    frame.add(trigger_guard(half_w=5.0), "stainless")
    frame.add(box(-30, -14, -16.5, 16.5, -26, -16), "steel_dark")                    # slide stop
    # The fixed barrel: a long triangular-topped block over the frame, with the rail on top.
    barrel = slab_yz([(-15, -10), (15, -10), (15, 22), (9, 34), (-9, 34), (-15, 22)], 40, 180)
    barrel = rounded(barrel, 1.5, axis="x")
    frame.add(barrel, "stainless")
    frame.add(picatinny(52, 170, 34.0, height=6.0, slots=True), "stainless")           # top rail, under the sight line
    frame.add(tube(180, 186, 8.0, z=9), "stainless")                                 # crown
    frame.add(box(172, 178, -2.5, 2.5, 34, 47), "steel_black")                       # front sight: tip at 47

    slide = a.part("slide", budget=2500)
    s = slab_yz([(-16, -10), (16, -10), (16, 28), (11, 36), (-11, 36), (-16, 28)], -44, 40)
    s = rounded(s, 1.5, axis="y")
    s = cut(s, box(4, 36, -17, -10, 6, 28))                                          # ejection port
    for k in range(7):
        s = cut(s, box(-40 + k * 5, -38 + k * 5, -17, -14, -6, 28), box(-40 + k * 5, -38 + k * 5, 14, 17, -6, 28))
    slide.add(s, "stainless")
    rear = a.part("rear_sight", budget=200)
    rear.add(cut(box(-42, -24, -10, 10, 36, 50), box(-44, -22, -4, 4, 44, 52)), "steel_black")
    slide.add(box(-46, -40, 14, 19, 8, 20), "steel")                                 # safety (left)

    trig = a.part("trigger", budget=300)
    trig.add(trigger_blade(half_w=3.6), "steel_dark")

    mag = a.part("mag", budget=800)
    mb, mp = stick_mag(10, 124 + 6, half_w=13.5)
    mag.add(mb, "steel_dark").add(mp, "steel_dark")
    ext = a.part("mag_extended", budget=800)
    eb, ep = stick_mag(10, 124 + 34, half_w=13.5)
    ext.add(eb, "steel_dark").add(ep, "steel_dark")

    for sd in (1, -1):
        frame.add(screw_heads([(-10, -24), (120, -24)], sd * 16.0, side=sd, r=2.0), "steel")
    return a
