"""Glock 18: squared slide with chamfered top edges, compensator cuts in the slide top, selector switch at the back
of the slide, polymer frame with an accessory rail, long 33-round magazine (extended one 60 mm longer). No hammer
(striker fired). Built in the game's pistol frame (see _pistol.py)."""
import os
import sys

sys.path.insert(0, os.path.dirname(__file__))
from _pistol import *  # noqa: E402,F401,F403


def build():
    a = Asset("gun", "glock18", "assets/models/guns/glock18")
    frame = a.part("frame", budget=4000)
    dust = slab([(-40, -32), (125, -32), (125, -10), (-40, -10)], -15, 15)
    dust = rounded(dust, 2.0, axis="x")
    for k in range(3):
        dust = cut(dust, box(60 + k * 22, 70 + k * 22, -16, 16, -30, -26))           # rail slots
    frame.add(dust, "polymer")
    g = grip_shape()
    frame.add(g, "polymer")
    frame.add(grip_panel(half_w=18.0), "polymer_dark")                               # texture panels
    frame.add(trigger_guard(half_w=4.6), "polymer")
    frame.add(box(-24, -10, -15.5, 15.5, -24, -16), "steel_dark")                   # slide lock
    frame.add(box(0, 10, -19, -15, -44, -36), "polymer_dark")                       # mag release
    frame.add(tube(160, 172, 7.0, z=9), "steel_dark")                               # barrel crown

    slide = a.part("slide", budget=2500)
    s = slab_yz([(-14, -10), (14, -10), (14, 30), (10, 36), (-10, 36), (-14, 30)], -44, 170)
    s = rounded(s, 1.5, axis="y")
    s = cut(s, box(16, 50, -16, -9, 6, 30))                                          # ejection port
    for k in range(3):
        s = cut(s, box(130 + k * 9, 135 + k * 9, -3, 3, 26, 40))                     # compensator ports
    for k in range(6):
        s = cut(s, box(-38 + k * 5, -36 + k * 5, -16, -13, -6, 26), box(-38 + k * 5, -36 + k * 5, 13, 16, -6, 26))
    slide.add(s, "steel_black")
    rear = a.part("rear_sight", budget=200)                                         # off when an optic is fitted
    rear.add(cut(box(-42, -24, -9, 9, 36, 50), box(-44, -22, -4, 4, 44, 52)), "steel_black")
    slide.add(box(154, 164, -2.5, 2.5, 34, 47), "steel_black")
    slide.add(box(-44, -38, 13, 18, 2, 14), "steel")                                 # selector switch (left)

    trig = a.part("trigger", budget=300)
    trig.add(trigger_blade(), "polymer_dark")

    mag = a.part("mag", budget=800)
    mb, mp = stick_mag(10, 124 + 95, half_w=12.5)
    mag.add(mb, "polymer_dark").add(mp, "polymer_dark")
    ext = a.part("mag_extended", budget=800)
    eb, ep = stick_mag(10, 124 + 155, half_w=12.5)
    ext.add(eb, "polymer_dark").add(ep, "polymer_dark")
    # ---- extra detail ----

    # Grip stippling ridges, trigger safety, slide cover plate, lanyard loop.
    for sd in (1, -1):
        frame.add(grip_ridges(lambda z: grip_at(20, -22)[0] - (z + 25) * 0.2, lambda z: grip_at(20, 20)[0] - (z + 25) * 0.2,
                              [-44, -52, -60, -68, -76, -84, -92, -100, -108], sd * 18.0, side=sd), "polymer_dark")
    frame.add(box(-10, 4, -1.2, 1.2, -42, -36), "polymer")                          # trigger safety lever
    frame.add(swivel(-52, -118), "steel")

    return a
