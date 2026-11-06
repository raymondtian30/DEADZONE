"""Beretta M9: open-top slide showing the barrel, slide-mounted safety levers, exposed hammer, black grips with
stippled panels, 15-round magazine (extended one 48 mm longer). Built in the game's pistol frame (see _pistol.py)."""
import os
import sys

sys.path.insert(0, os.path.dirname(__file__))
from _pistol import *  # noqa: E402,F401,F403


def build():
    a = Asset("gun", "beretta_m9", "assets/models/guns/beretta_m9")
    frame = a.part("frame", budget=4000)
    dust = slab([(-40, -32), (125, -32), (125, -10), (-40, -10)], -15, 15)
    frame.add(rounded(dust, 2.0, axis="x"), "steel_black")
    frame.add(grip_shape(), "steel_black")
    frame.add(grip_panel(), "polymer")
    frame.add(trigger_guard(), "steel_black")
    frame.add(cyl((-22, -16.5, -4), (-22, 16.5, -4), 3.0), "steel")                 # takedown lever pin
    frame.add(box(0, 12, -20, -15, -44, -34), "steel")                              # mag release (right)
    frame.add(box(-20, 10, 15, 15.6, -19, -13), "steel_black")                      # slide stop (left)
    frame.add(tube(54, 154, 8.0, z=9), "steel")                                     # barrel in the open top
    frame.add(cut(tube(146, 154, 8.0, z=9), tube(140, 160, 4.5, z=9)), "steel_dark")

    slide = a.part("slide", budget=2500)
    s = slab([(-44, -10), (152, -10), (152, 30), (146, 36), (-44, 36)], -14.5, 14.5)
    s = rounded(s, 2.0, axis="x")
    s = cut(s, box(46, 132, -9.5, 9.5, 18, 40))                                     # the open top over the barrel
    s = cut(s, box(14, 44, -16, -10, 6, 26))                                        # ejection port (right)
    for k in range(7):
        s = cut(s, box(-38 + k * 5, -36 + k * 5, -16, -13.5, -6, 28), box(-38 + k * 5, -36 + k * 5, 13.5, 16, -6, 28))
    slide.add(s, "steel_black")
    rear = a.part("rear_sight", budget=200)                                         # off when an optic is fitted
    rear.add(cut(box(-42, -22, -10, 10, 36, 50), box(-44, -20, -4, 4, 44, 52)), "steel_black")
    slide.add(box(136, 146, -2.5, 2.5, 34, 47), "steel_black")                      # front sight: tip at 47
    for y in (1, -1):
        slide.add(cyl((-30, y * 14.5, 22), (-30, y * 20, 22), 4.5), "steel_black")   # safety / decocker levers

    hammer = a.part("hammer", budget=400)
    hammer.add(slab([(-38, 8), (-44, 8), (-52, 26), (-49, 32), (-43, 30), (-36, 16)], -3.5, 3.5), "steel_black")

    trig = a.part("trigger", budget=300)
    trig.add(trigger_blade(), "steel")

    mag = a.part("mag", budget=800)
    mb, mp = stick_mag(10, 124)
    mag.add(mb, "steel_dark").add(mp, "polymer_dark")
    ext = a.part("mag_extended", budget=800)
    eb, ep = stick_mag(10, 172)
    ext.add(eb, "steel_dark").add(ep, "polymer_dark")
    # ---- extra detail ----

    # Grip checkering, slide front serrations, takedown and hammer pins, lanyard loop.
    for sd in (1, -1):
        frame.add(grip_ridges(lambda z: grip_at(20, -22)[0] - (z + 25) * 0.2, lambda z: grip_at(20, 20)[0] - (z + 25) * 0.2,
                              [-44, -52, -60, -68, -76, -84, -92, -100, -108], sd * 18.4, side=sd), "polymer")
        frame.add(screw_heads([(-18, -24)], sd * 15.0, side=sd, r=2.0), "steel")
    frame.add(swivel(-52, -118), "steel")

    a.align = {"hammer_y": 0.012, "hammer_z": -0.040}
    return a
