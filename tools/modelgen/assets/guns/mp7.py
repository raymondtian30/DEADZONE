"""HK MP7A1: compact 4.6x30 PDW. Short polymer receiver with a full top rail and short side rails, the magazine
inside the pistol grip, folding vertical foregrip (folded forward), telescoping stock (pulled out), flip-up sights.
Real: overall 638 mm (stock out), barrel 180 mm.

Frame: mm, +X muzzle, +Y left, +Z up, bore on the X axis, trigger blade at x = 0.
"""

from mg import *

W = 14.0
REC_R, REC_F = -86.0, 142.0
RAIL_Z = 22.0
SIGHT = 52.0        # sight line above the bore: the front post's tip


def build():
    a = Asset("gun", "mp7", "assets/models/guns/mp7")
    body = a.part("body", budget=8000)

    # ---- receiver ----
    rec = slab([(REC_R, -24), (REC_R, RAIL_Z), (REC_F, RAIL_Z), (REC_F, -14), (110, -24), (60, -26)], -W, W)
    rec = rounded(rec, 3.5, axis="x")
    rec = cut(rec, box(-4, 40, -W - 1, -W + 3, -4, 10))                    # ejection port (right)
    body.add(rec, "polymer_dark")
    body.add(picatinny(REC_R + 2, REC_F - 4, RAIL_Z, height=7.0), "polymer_dark")
    for deg in (90, 270):
        body.add(rot(picatinny(70, REC_F - 4, 14.0, height=6.0), "x", deg), "polymer_dark")
    # Flip-up sights on the rail: rear aperture, front post (the post's tip is the sight line).
    body.add(box(REC_R + 6, REC_R + 22, -9, 9, RAIL_Z + 7, RAIL_Z + 14), "steel_black")
    # (A thin ghost ring on two ears, not a plate with a pinhole: close to the eye a plate hides the target.)
    body.add(tube(REC_R + 12, REC_R + 15, 6.6, z=SIGHT, rin=5.0), "steel_black")
    for sd in (-1, 1):
        body.add(box(REC_R + 12, REC_R + 15, sd * 5.0 if sd > 0 else -6.6, 6.6 if sd > 0 else -5.0, RAIL_Z + 14, SIGHT), "steel_black")
    body.add(box(REC_F - 20, REC_F - 6, -8, 8, RAIL_Z + 7, RAIL_Z + 14), "steel_black")
    for sd in (-1, 1):
        body.add(box(REC_F - 16, REC_F - 10, sd * 6 - 1.2, sd * 6 + 1.2, RAIL_Z + 14, SIGHT - 1), "steel_black")   # ears
    body.add(box(REC_F - 14, REC_F - 12, -0.9, 0.9, RAIL_Z + 14, SIGHT), "steel_black")                          # post

    # ---- grip with the magazine well through it, trigger guard ----
    grip = slab([(-14, -24), (-58, -24), (-78, -120), (-70, -126), (-36, -126), (-24, -64)], -15, 15)
    grip = cut(grip, slab([(-22, -20), (-52, -20), (-70, -130), (-44, -130)], -11.5, 11.5))
    body.add(rounded(grip, 4.0, axis="y"), "polymer_dark")
    guard = slab([(-16, -24), (34, -24), (32, -34), (18, -44), (-14, -44)], -4.5, 4.5)
    guard = cut(guard, slab([(-12, -26), (28, -26), (16, -38), (-10, -38)], -5, 5))
    body.add(guard, "polymer_dark")
    body.add(box(-10, 4, W, W + 2, -14, -6), "steel_black")                 # selector

    # ---- barrel, folded foregrip ----
    body.add(lathe([(REC_F, 8.0), (196, 8.0), (196, 6.4), (214, 6.4)]), "steel_black")
    fg = slab_xy([(60, -8), (136, -8), (136, 8), (60, 8)], -36, -26)       # folded forward under the receiver
    body.add(rounded(fg, 3.0, axis="x"), "polymer_dark")
    body.add(cyl((60, -10, -28), (60, 10, -28), 4.0), "steel_black")       # its hinge

    muzzle = a.part("muzzle", budget=400)
    muzzle.add(cut(tube(214, 236, 8.0), cyl((212, 0, 0), (240, 0, 0), 3.0)), "steel_black")   # thread protector

    # ---- telescoping stock, pulled out ----
    for sd in (-1, 1):
        body.add(tube(-250, REC_R + 4, 4.0, y=sd * 10.0, z=4.0), "steel_black")
    plate = slab([(-262, 18), (-250, 18), (-250, -54), (-262, -58)], -16, 16)
    body.add(rounded(plate, 3.0, axis="y"), "polymer_dark")
    body.add(box(-266, -262, -16, 16, -58, 18), "rubber")

    # ---- moving parts ----
    mag = a.part("mag", budget=900)
    mb, ribs, plate = curved_mag(-24, -50, -24, 118, 10.5, 0, ribs=2)   # straight, up the grip
    mag.add(mb, "polymer_dark").add(ribs, "polymer").add(plate, "polymer")
    ext = a.part("mag_extended", budget=900)
    eb, eribs, eplate = curved_mag(-24, -50, -24, 158, 10.5, 0, ribs=3)
    ext.add(eb, "polymer_dark").add(eribs, "polymer").add(eplate, "polymer")

    ch = a.part("charging_handle", budget=400)
    ch.add(box(REC_R - 4, REC_R + 30, -10, 10, RAIL_Z - 6, RAIL_Z - 1), "polymer_dark")
    ch.add(box(REC_R - 10, REC_R - 2, -14, 14, RAIL_Z - 7, RAIL_Z), "polymer_dark")

    trig = a.part("trigger", budget=300)
    trig.add(slab([(-3, -24), (3, -24), (2, -32), (-2, -40), (-6, -42), (-5, -34)], -2.5, 2.5), "steel_black")

    for sd in (1, -1):
        body.add(grip_ridges(lambda z: -58 + (z + 24) * 0.21 + 5, lambda z: -24 - max(0.0, -64 - z) * 0.2 - 4,
                             [-70, -80, -90, -100, -110], sd * 15.0, side=sd), "polymer")
        body.add(screw_heads([(-60, 4), (100, 0)], sd * W, side=sd, r=1.8), "steel")

    a.align = {"bore_y": 0, "rail_top": 0.0290, "sight_y": SIGHT / 1000.0, "rail_z0": 0.070, "rail_z1": 0.138,
               "rail_side": 0.020, "rail_under": -0.026, "hand_z": 0.10}
    return a
