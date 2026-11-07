"""FN Five-seveN (5.7x28): a long, slim polymer pistol. Polymer-covered slide with a rounded top, polymer frame with
an under rail, long thin grip, 20-round magazine. Built in the game's pistol frame (see _pistol.py).
Real: overall 208 mm, barrel 122 mm."""
import os
import sys

sys.path.insert(0, os.path.dirname(__file__))
from _pistol import *  # noqa: E402,F401,F403


def build():
    a = Asset("gun", "fiveseven", "assets/models/guns/fiveseven")
    frame = a.part("frame", budget=4000)
    dust = slab([(-40, -30), (150, -30), (150, -10), (-40, -10)], -13.5, 13.5)
    dust = rounded(dust, 2.0, axis="x")
    for k in range(3):
        dust = cut(dust, box(80 + k * 20, 90 + k * 20, -14, 14, -28, -24))           # rail slots
    frame.add(dust, "polymer_dark")
    frame.add(grip_shape(half_w=15.5, u_scale=1.08), "polymer_dark")
    frame.add(grip_panel(half_w=16.2, u0=24, u1=114), "polymer")
    frame.add(trigger_guard(half_w=4.4), "polymer_dark")
    frame.add(tube(160, 168, 6.5, z=9), "steel_dark")

    slide = a.part("slide", budget=2500)
    s = slab_yz([(-12.5, -10), (12.5, -10), (12.5, 28), (8, 35), (-8, 35), (-12.5, 28)], -44, 164)
    s = rounded(s, 3.0, axis="y")
    s = cut(s, box(14, 46, -14, -7, 6, 28))                                          # ejection port
    for k in range(6):
        s = cut(s, box(-38 + k * 5, -36 + k * 5, -14, -11, -6, 26), box(-38 + k * 5, -36 + k * 5, 11, 14, -6, 26))
    slide.add(s, "polymer_dark")
    rear = a.part("rear_sight", budget=200)
    rear.add(cut(box(-42, -24, -8, 8, 35, 50), box(-44, -22, -3.5, 3.5, 44, 52)), "steel_black")
    slide.add(box(150, 158, -2.2, 2.2, 33, 47), "steel_black")                     # front sight: tip at 47

    trig = a.part("trigger", budget=300)
    trig.add(trigger_blade(), "polymer_dark")

    mag = a.part("mag", budget=800)
    mb, mp = stick_mag(10, 124 + 18, half_w=11.0)
    mag.add(mb, "polymer_dark").add(mp, "polymer_dark")
    ext = a.part("mag_extended", budget=800)
    eb, ep = stick_mag(10, 124 + 50, half_w=11.0)
    ext.add(eb, "polymer_dark").add(ep, "polymer_dark")

    return a
