"""HK UMP45: .45 ACP polymer SMG. Boxy receiver with a top rail and front side and under rails, straight 25-round
magazine ahead of the trigger guard, side-folding skeleton stock (open), short barrel, aperture and hooded post sights.
Real: overall 690 mm (stock open), barrel 200 mm.

Frame: mm, +X muzzle, +Y left, +Z up, bore on the X axis, trigger blade at x = 0.
"""

from mg import *

W = 17.0
REC_R, REC_F = -150.0, 214.0
RAIL_Z = 24.0
SIGHT = 54.0


def build():
    a = Asset("gun", "ump45", "assets/models/guns/ump45")
    body = a.part("body", budget=8000)

    rec = slab([(REC_R, -26), (REC_R, RAIL_Z), (REC_F, RAIL_Z), (REC_F, -22), (120, -30), (40, -30),
                (-40, -26)], -W, W)
    rec = rounded(rec, 3.0, axis="x")
    rec = cut(rec, box(-20, 30, -W - 1, -W + 3, -4, 12))
    for k in range(4):
        rec = cut(rec, box(130 + k * 18, 140 + k * 18, -W - 1, W + 1, -14, 6))   # cooling slots in the handguard
    body.add(rec, "polymer_dark")
    body.add(picatinny(REC_R + 6, REC_F - 30, RAIL_Z, height=7.0), "polymer_dark")
    for deg in (90, 270):
        body.add(rot(picatinny(130, REC_F - 6, 17.0, height=6.0), "x", deg), "polymer_dark")
    body.add(rot(picatinny(126, REC_F - 6, 22.0, height=6.0), "x", 180), "polymer_dark")
    # Sights: a rear drum aperture and a hooded front post at the front of the receiver.
    body.add(cut(box(REC_R + 12, REC_R + 34, -10, 10, RAIL_Z + 7, SIGHT + 7),
                 cyl((REC_R + 8, 0, SIGHT), (REC_R + 38, 0, SIGHT), 2.0)), "polymer_dark")
    # The hood's ears stop just under the post's tip, so nothing out front stands above the sight line.
    hood = cut(box(REC_F - 24, REC_F - 6, -9, 9, RAIL_Z, SIGHT - 0.5), box(REC_F - 26, REC_F - 4, -6.5, 6.5, RAIL_Z + 4, SIGHT + 4))
    body.add(hood, "polymer_dark")
    body.add(box(REC_F - 16, REC_F - 14, -0.9, 0.9, RAIL_Z, SIGHT), "steel_black")

    well = slab([(28, -28), (92, -28), (94, -50), (26, -50)], -14, 14)
    body.add(rounded(cut(well, box(32, 88, -11, 11, -54, -24)), 2.0, axis="z"), "polymer_dark")
    guard = slab([(-30, -28), (24, -28), (22, -40), (8, -48), (-28, -48)], -4.5, 4.5)
    body.add(cut(guard, slab([(-26, -30), (18, -30), (6, -42), (-24, -42)], -5, 5)), "polymer_dark")
    grip = slab([(-22, -26), (-58, -26), (-86, -114), (-78, -120), (-52, -120), (-34, -64)], -14, 14)
    body.add(rounded(grip, 4.5, axis="y"), "polymer_dark")
    body.add(box(-40, -26, W, W + 2, -18, -8), "steel_black")

    body.add(lathe([(REC_F, 9.5), (240, 9.5), (240, 8.0), (252, 8.0)]), "steel_black")

    muzzle = a.part("muzzle", budget=400)
    muzzle.add(cut(tube(252, 272, 10.0), cyl((250, 0, 0), (276, 0, 0), 6.0)), "steel_black")

    # Skeleton stock, open.
    frame = slab([(REC_R, 16), (-370, 18), (-384, 22), (-392, 22), (-392, -96), (-380, -98), (-320, -50),
                  (REC_R, -20)], -7, 7)
    frame = cut(frame, slab([(-170, 4), (-350, 6), (-372, 6), (-372, -78), (-330, -42), (-170, -10)], -9, 9))
    body.add(rounded(frame, 2.5, axis="y"), "polymer_dark")
    body.add(box(-400, -392, -16, 16, -100, 24), "rubber")
    body.add(box(REC_R - 10, REC_R + 2, -18, 18, -22, 18), "polymer_dark")

    mag = a.part("mag", budget=900)
    mb, ribs, plate = curved_mag(88, 32, -28, 150, 11.5, 6, ribs=2)
    mag.add(mb, "polymer_dark").add(ribs, "polymer").add(plate, "polymer")
    ext = a.part("mag_extended", budget=900)
    eb, eribs, eplate = curved_mag(88, 32, -28, 200, 11.5, 8, ribs=3)
    ext.add(eb, "polymer_dark").add(eribs, "polymer").add(eplate, "polymer")

    ch = a.part("charging_handle", budget=400)
    ch.add(box(150, 180, W - 2, W + 3, 4, 12), "steel_black")
    ch.add(rounded(box(170, 182, W, W + 16, 2, 14), 2.0, axis="y"), "polymer_dark")

    trig = a.part("trigger", budget=300)
    trig.add(slab([(-3, -28), (3, -28), (2, -36), (-2, -44), (-6, -46), (-5, -38)], -2.5, 2.5), "steel_black")

    for sd in (1, -1):
        body.add(grip_ridges(lambda z: -58 + (z + 26) * 0.32 + 5, lambda z: -34 - max(0.0, -64 - z) * 0.32 - 4,
                             [-70, -80, -90, -100, -110], sd * 14.0, side=sd), "polymer")
        body.add(screw_heads([(-120, 0), (60, 4), (180, -10)], sd * W, side=sd, r=2.0), "steel")

    a.align = {"bore_y": 0, "rail_top": 0.031, "sight_y": SIGHT / 1000.0, "rail_z0": 0.130, "rail_z1": 0.208,
               "rail_side": 0.023, "rail_under": -0.028}
    return a
