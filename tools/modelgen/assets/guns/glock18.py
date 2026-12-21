"""Glock 18: squared slide with chamfered top edges, compensator cuts in the slide top, selector switch at the back
of the slide, polymer frame with an accessory rail, long 33-round magazine (extended one 60 mm longer). No hammer
(striker fired). Built in the game's pistol frame (see _pistol.py)."""
import os
import sys

sys.path.insert(0, os.path.dirname(__file__))
from _pistol import *  # noqa: E402,F401,F403


def build():
    a = Asset("gun", "glock18", "assets/models/guns/glock18", wear=True)
    frame = a.part("frame", budget=4200)

    # Contoured polymer dust cover with beveled accessory rail and 3 crisp cross slots.
    dust = slab([(-40, -32), (122, -32), (125, -28), (125, -10), (-40, -10)], -15.0, 15.0)
    dust = bevel(dust, 1.4, axis="x")
    for k in range(3):
        dust = cut(dust, box(58 + k * 21, 67 + k * 21, -16, 16, -33, -26))
    frame.add(dust, "polymer")

    # Grip with rounded edges, textured side panels, front finger-groove ribs & backstrap texture.
    g = rounded(grip_shape(half_w=17.4), 2.2, axis="y")
    frame.add(g, "polymer")
    gp = rounded(grip_panel(half_w=18.2, u0=22, u1=108, v0=-23, v1=18), 1.4, axis="x")
    frame.add(gp, "polymer_dark")
    for sd in (1, -1):
        # Horizontal grip panel ribs & thumb-rest bezel border.
        for u in (32, 46, 60, 74, 88):
            p0, p1 = grip_at(u, -20), grip_at(u + 4.5, -20)
            p2, p3 = grip_at(u + 4.5, 15), grip_at(u, 15)
            y0, y1 = sorted((sd * 18.0, sd * 18.7))
            frame.add(slab([p0, p1, p2, p3], y0, y1), "polymer")
        # Raised thumb-rest ridge above grip panel.
        tr0, tr1, tr2, tr3 = grip_at(12, -16), grip_at(20, -16), grip_at(20, 14), grip_at(12, 14)
        y0, y1 = sorted((sd * 17.2, sd * 18.1))
        frame.add(slab([tr0, tr1, tr2, tr3], y0, y1), "polymer_dark")
    # Backstrap horizontal traction ribs.
    for u in (24, 38, 52, 66, 80, 94):
        b0, b1 = grip_at(u, -30), grip_at(u + 5, -30)
        b2, b3 = grip_at(u + 5, -24), grip_at(u, -24)
        frame.add(slab([b0, b1, b2, b3], -14.5, 14.5), "polymer_dark")

    # Trigger guard with squared front combat face.
    frame.add(rounded(trigger_guard(half_w=4.6), 0.9, axis="y"), "polymer")

    # Frame controls & locking pins (bright steel so they pop against charcoal polymer).
    frame.add(box(-24, -10, -16.0, 16.0, -24, -16), "steel_dark")                   # takedown slide lock
    frame.add(slab([(-22, -17), (-8, -17), (-8, -12), (-22, -12)], 15.0, 17.4), "steel_dark")  # slide stop lever
    frame.add(box(0, 11, -19.2, -15.0, -44, -35), "polymer_dark")                    # mag release (right)
    frame.add(box(0, 11, 15.0, 18.2, -44, -35), "polymer_dark")                      # mag release (left)
    for sd in (1, -1):
        frame.add(pin_heads([(4, -16), (4, -25), (-26, -18)], sd * 15.0, side=sd, r=1.7, h=0.7), "steel", tol=0.35, ang=0.7)

    # Exposed barrel crown & chamber hood.
    barrel_crown = cut(tube(158, 172, 7.2, z=9), tube(156, 174, 4.4, z=9))
    frame.add(barrel_crown, "steel_dark", tol=0.14, ang=0.25)
    frame.add(box(-10, 4, -1.3, 1.3, -42, -35), "polymer")                           # trigger safety blade
    frame.add(swivel(-52, -118), "steel")

    # Slide with chamfered upper shoulders, bull-nose bevel, rear & front serrations, comp ports & selector switch.
    slide = a.part("slide", budget=2500)
    s = slab_yz([(-14.0, -10), (14.0, -10), (14.0, 29), (10.0, 36), (-10.0, 36), (-14.0, 29)], -44, 170)
    s = bevel(s, 1.5, axis="y")
    s = cut(s, box(14, 50, -15.5, -8.5, 6, 30))                                      # ejection port
    for k in range(3):
        s = cut(s, box(128 + k * 9.5, 134 + k * 9.5, -3.5, 3.5, 24, 40))             # top compensator ports
    for sd in (1, -1):
        s = cut(s, serrations(-39, 4.6, 7, sd * 14.0, sd, -6, 26, depth=1.3, width=1.9))   # rear serrations
        s = cut(s, serrations(100, 4.6, 4, sd * 14.0, sd, -4, 24, depth=1.1, width=1.8))   # front press-check serrations
    slide.add(s, "steel_black")
    # Chamber hood & extractor visible on right side.
    slide.add(box(16, 48, -12.0, 10.0, 14, 30), "steel_dark")
    slide.add(box(-6, 15, -14.5, -13.0, 13, 19), "steel_dark")
    # Rear slide cover plate & Glock 18 auto selector switch (left rear).
    slide.add(box(-44.8, -43.5, -12.5, 12.5, -6, 28), "steel_dark")
    slide.add(rounded(box(-44, -36, 13.2, 18.8, 2, 15), 1.0, axis="x"), "steel")
    slide.add(ridges(-43, -37, 4, 13, 18.7, 3, side=1, h=0.6, t=1.2, along="x"), "steel_dark")
    # Front sight blade: tip strictly at z = 47 mm.
    slide.add(box(154, 164, -2.5, 2.5, 34, 47), "steel_black")

    rear = a.part("rear_sight", budget=250)                                          # off when an optic is fitted
    rear.add(bevel(cut(box(-42, -24, -9, 9, 36, 50), box(-44, -22, -4, 4, 44, 52)), 0.7, axis="y"), "steel_black")

    trig = a.part("trigger", budget=300)
    trig.add(trigger_blade(), "polymer_dark")

    # Ribbed Glock 33-round & extended magazines with witness ribs & beveled baseplates.
    def _glock_mag(u_bot):
        mb, mp = stick_mag(10, u_bot, half_w=12.5, plate=False)
        mb = rounded(mb, 1.4, axis="y")
        ribs = []
        for u in range(132, int(u_bot) - 10, 22):
            p0, p1 = grip_at(u, -13), grip_at(u + 4, -13)
            p2, p3 = grip_at(u + 4, 13), grip_at(u, 13)
            ribs.append(slab([p0, p1, p2, p3], -13.1, 13.1))
        fp = slab([grip_at(u_bot, 26), grip_at(u_bot + 7, 26), grip_at(u_bot + 7, -29),
                   grip_at(u_bot, -29)], -19.5, 19.5)
        return mb, union(*ribs), rounded(fp, 2.0, axis="y")

    mag = a.part("mag", budget=900)
    mb, mr, mp = _glock_mag(124 + 95)
    mag.add(mb, "polymer_dark").add(mr, "polymer").add(mp, "polymer_dark")
    ext = a.part("mag_extended", budget=900)
    eb, er, ep = _glock_mag(124 + 155)
    ext.add(eb, "polymer_dark").add(er, "polymer").add(ep, "polymer_dark")

    return a
