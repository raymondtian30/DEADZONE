"""HK USP45: the steel slide with its rounded flanks and top, polymer frame with HK's accessory rail, an exposed
hammer behind the slide, 12-round .45 magazine. Built in the game's pistol frame (see _pistol.py).
Real: overall 200 mm, barrel 112 mm."""
import os
import sys

sys.path.insert(0, os.path.dirname(__file__))
from _pistol import *  # noqa: E402,F401,F403


def build():
    a = Asset("gun", "usp", "assets/models/guns/usp")
    frame = a.part("frame", budget=4000)
    dust = slab([(-40, -32), (128, -32), (128, -10), (-40, -10)], -15, 15)
    dust = rounded(dust, 2.5, axis="x")
    for k in range(2):
        dust = cut(dust, box(74 + k * 24, 86 + k * 24, -16, 16, -30, -26))           # rail grooves
    frame.add(dust, "polymer")
    frame.add(grip_shape(half_w=17.0), "polymer")
    frame.add(grip_panel(half_w=17.8), "polymer_dark")
    frame.add(trigger_guard(half_w=4.6), "polymer")
    frame.add(box(-28, -12, -15.5, 15.5, -24, -16), "steel_dark")                   # slide release
    frame.add(box(-40, -26, 15, 18, -14, -4), "polymer_dark")                       # decocker / safety lever
    frame.add(tube(150, 158, 7.0, z=9), "steel_dark")
    # The exposed hammer behind the slide.
    frame.add(slab([(-50, 4), (-44, 4), (-44, 26), (-48, 30), (-56, 26)], -4, 4), "steel_black")

    slide = a.part("slide", budget=2500)
    s = slab_yz([(-14, -10), (14, -10), (15, 22), (11, 33), (-11, 33), (-15, 22)], -44, 156)
    s = rounded(s, 3.0, axis="y")
    s = cut(s, box(14, 48, -16, -9, 6, 28))                                          # ejection port
    for k in range(6):
        s = cut(s, box(-38 + k * 5, -36 + k * 5, -16, -13, -6, 26), box(-38 + k * 5, -36 + k * 5, 13, 16, -6, 26))
    slide.add(s, "steel_black")
    rear = a.part("rear_sight", budget=200)
    rear.add(cut(box(-42, -24, -9, 9, 33, 50), box(-44, -22, -4, 4, 44, 52)), "steel_black")
    slide.add(box(140, 150, -2.5, 2.5, 31, 47), "steel_black")                     # front sight: tip at 47

    trig = a.part("trigger", budget=300)
    trig.add(trigger_blade(), "steel_dark")

    mag = a.part("mag", budget=800)
    mb, mp = stick_mag(10, 124 + 4, half_w=12.5)
    mag.add(mb, "steel_dark").add(mp, "polymer_dark")
    ext = a.part("mag_extended", budget=800)
    eb, ep = stick_mag(10, 124 + 40, half_w=12.5)
    ext.add(eb, "steel_dark").add(ep, "polymer_dark")

    return a
