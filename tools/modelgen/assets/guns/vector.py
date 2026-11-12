"""KRISS Vector (.45 ACP): the tall angular receiver with its off-axis bolt housing dropping below the bore in front of
the trigger, full top rail, short under rail, magazine well ahead of the grip, folding skeleton stock (open),
flip-up sights, short barrel with a shroud. Real: overall 620 mm (stock open), barrel 140 mm.

Frame: mm, +X muzzle, +Y left, +Z up, bore on the X axis, trigger blade at x = 0.
"""

from mg import *

W = 16.0
REC_R, REC_F = -130.0, 176.0
RAIL_Z = 22.0
SIGHT = 52.0


def build():
    a = Asset("gun", "vector", "assets/models/guns/vector")
    body = a.part("body", budget=8000)

    upper = slab([(REC_R, -12), (REC_R, RAIL_Z), (REC_F, RAIL_Z), (REC_F, -12)], -W, W)
    body.add(rounded(upper, 3.0, axis="x"), "polymer_dark")
    # The Super V housing: a slanted block below the bore ahead of the trigger.
    lower = slab([(-60, -12), (130, -12), (150, -36), (110, -96), (60, -96), (36, -50), (-50, -40)], -W + 1, W - 1)
    lower = cut(lower, box(40, 96, -12, 12, -100, -30))                       # magazine well
    body.add(rounded(lower, 4.0, axis="y"), "polymer_dark")
    body.add(picatinny(REC_R + 4, REC_F - 4, RAIL_Z, height=7.0), "polymer_dark")
    body.add(rot(picatinny(110, REC_F - 4, 12.0, height=6.0), "x", 180), "polymer_dark")   # about 62 mm, like the real one
    # Flip-up sights.
    body.add(box(REC_R + 8, REC_R + 24, -9, 9, RAIL_Z + 7, RAIL_Z + 14), "steel_black")
    # (A thin ghost ring on two ears, not a plate with a pinhole: close to the eye a plate hides the target.)
    body.add(tube(REC_R + 14, REC_R + 17, 6.6, z=SIGHT, rin=5.0), "steel_black")
    for sd in (-1, 1):
        body.add(box(REC_R + 14, REC_R + 17, sd * 5.0 if sd > 0 else -6.6, 6.6 if sd > 0 else -5.0, RAIL_Z + 14, SIGHT), "steel_black")
    body.add(box(REC_F - 20, REC_F - 6, -8, 8, RAIL_Z + 7, RAIL_Z + 14), "steel_black")
    for sd in (-1, 1):
        body.add(box(REC_F - 16, REC_F - 10, sd * 6 - 1.2, sd * 6 + 1.2, RAIL_Z + 14, SIGHT - 1), "steel_black")
    body.add(box(REC_F - 14, REC_F - 12, -0.9, 0.9, RAIL_Z + 14, SIGHT), "steel_black")

    guard = slab([(-30, -40), (32, -48), (30, -58), (14, -64), (-28, -60)], -4.5, 4.5)
    body.add(cut(guard, slab([(-26, -42), (26, -50), (12, -58), (-24, -56)], -5, 5)), "polymer_dark")
    grip = slab([(-22, -38), (-58, -38), (-84, -130), (-76, -136), (-50, -136), (-34, -76)], -14, 14)
    body.add(rounded(grip, 4.5, axis="y"), "polymer_dark")
    body.add(box(-40, -26, W - 1, W + 1.5, -24, -14), "steel_black")

    body.add(lathe([(REC_F, 12.0), (226, 12.0), (226, 8.0), (236, 8.0)]), "steel_black")   # shroud then barrel

    muzzle = a.part("muzzle", budget=400)
    muzzle.add(cut(tube(236, 252, 9.0), cyl((234, 0, 0), (256, 0, 0), 6.0)), "steel_black")

    frame = slab([(REC_R, 16), (-340, 18), (-352, 22), (-360, 22), (-360, -98), (-348, -100), (-290, -52),
                  (REC_R, -10)], -7, 7)
    frame = cut(frame, slab([(-150, 4), (-320, 6), (-342, 6), (-342, -80), (-300, -44), (-150, -2)], -9, 9))
    body.add(rounded(frame, 2.5, axis="y"), "polymer_dark")
    body.add(box(-368, -360, -16, 16, -102, 24), "rubber")

    mag = a.part("mag", budget=900)
    mb, ribs, plate = curved_mag(92, 44, -40, 120, 11.0, 4, ribs=2)
    mag.add(mb, "polymer_dark").add(ribs, "polymer").add(plate, "polymer")
    ext = a.part("mag_extended", budget=900)
    eb, eribs, eplate = curved_mag(92, 44, -40, 170, 11.0, 6, ribs=3)
    ext.add(eb, "polymer_dark").add(eribs, "polymer").add(eplate, "polymer")

    ch = a.part("charging_handle", budget=400)
    ch.add(box(60, 100, W - 2, W + 3, 0, 8), "steel_black")
    ch.add(rounded(box(86, 98, W, W + 14, -2, 10), 2.0, axis="y"), "polymer_dark")

    trig = a.part("trigger", budget=300)
    trig.add(slab([(-3, -40), (3, -40), (2, -48), (-2, -56), (-6, -58), (-5, -50)], -2.5, 2.5), "steel_black")

    for sd in (1, -1):
        body.add(grip_ridges(lambda z: -58 + (z + 38) * 0.28 + 5, lambda z: -34 - max(0.0, -76 - z) * 0.28 - 4,
                             [-84, -94, -104, -114, -124], sd * 14.0, side=sd), "polymer")
        body.add(screw_heads([(-100, 4), (0, -2), (120, -40)], sd * W, side=sd, r=2.0), "steel")

    a.align = {"bore_y": 0, "rail_top": 0.029, "sight_y": SIGHT / 1000.0, "rail_z0": 0.110, "rail_z1": 0.172,
               "rail_side": 0.017, "rail_under": -0.018}
    return a
