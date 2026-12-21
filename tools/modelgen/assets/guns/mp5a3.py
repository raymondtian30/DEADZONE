"""MP5A3: round stamped receiver with the cocking tube over the barrel, drum rear sight and hooded front sight,
slim handguard, polymer trigger group, retractable two-strut stock, curved 30-round 9 mm magazine.

Frame: mm, +X muzzle, +Y left, +Z up, bore on the X axis, trigger blade at x = 0.
"""

from mg import *

REC_R, REC_F = -95.0, 100.0   # (matched to a reference photo: the slim handguard starts right ahead of the magazine well)
RC_Z, RC_R = 10.0, 21.0     # receiver tube centre height and radius


def build():
    a = Asset("gun", "mp5a3", "assets/models/guns/mp5a3", wear=True)
    body = a.part("body", budget=8500)

    # ---- receiver: rounded stamped box over bore with stiffening flutes & claw-mount blocks ----
    rec = slab_yz([(-RC_R, RC_Z - 12), (-RC_R, RC_Z + 6), (-RC_R + 6, RC_Z + RC_R), (RC_R - 6, RC_Z + RC_R),
                   (RC_R, RC_Z + 6), (RC_R, RC_Z - 12), (RC_R - 4, RC_Z - 20), (-RC_R + 4, RC_Z - 20)], REC_R, REC_F)
    rec = bevel(rounded(rec, 2.0, axis="x"), 0.8, axis="y")
    rec = cut(rec, box(0, 44, -RC_R - 2, -RC_R + 4, -2, 12))                  # ejection port
    body.add(rec, "steel_black")
    # Darkened bolt carrier & extractor inside ejection port.
    body.add(box(2, 42, -RC_R + 2.5, -RC_R + 4.5, 0, 10), "steel_dark")
    body.add(box(14, 28, -RC_R + 1.8, -RC_R + 3.0, 4, 8), "steel")
    # Side stiffening flutes (retractable stock rail channels).
    for sd in (1, -1):
        y0, y1 = sorted((sd * (RC_R - 0.5), sd * (RC_R + 1.2)))
        body.add(box(REC_R + 2, REC_F - 8, y0, y1, 13, 18), "steel_dark")
    body.add(box(-60, 20, -10, 10, RC_Z + RC_R - 1, RC_Z + RC_R + 3), "steel_black")   # top weld seam
    for x in (-40, 50):
        cb = bevel(box(x, x + 16, -RC_R - 1.5, RC_R + 1.5, RC_Z + RC_R - 3, RC_Z + RC_R + 5), 0.8, axis="x")
        body.add(cb, "steel_black")                                           # claw notches

    # Magazine well with reinforcing ribs, paddle & button releases.
    mw = slab([(18, -8), (62, -8), (64, -40), (16, -40)], -13, 13)
    mw = cut(mw, box(22, 58, -9.5, 9.5, -44, -6))
    body.add(bevel(rounded(mw, 2.0, axis="z"), 0.8, axis="y"), "steel_black")
    for sd in (1, -1):
        body.add(ridges(24, 56, -34, -14, sd * 13.0, 2, side=sd, h=0.8, t=2.0, along="x"), "steel_dark")
    body.add(box(10, 18, -6, 6, -40, -34), "steel_black")                     # paddle release
    body.add(cyl((14, -13, -24), (14, -16, -24), 3.6), "steel_dark", tol=0.35, ang=0.7)  # push-button release

    # Contoured Navy/SEF polymer trigger group, grip, selector & fire-mode markings.
    tg = slab([(-70, -8), (8, -8), (14, -18), (14, -24), (-2, -46), (-38, -46), (-46, -30), (-70, -22)], -13, 13)
    tg = cut(tg, slab([(-14, -22), (8, -22), (-2, -40), (-14, -40)], -14, 14))
    body.add(rounded(tg, 3.0, axis="y"), "polymer")
    grip = slab([(-22, -36), (-52, -30), (-80, -110), (-74, -116), (-50, -116), (-24, -60)], -14, 14)
    body.add(rounded(grip, 4.5, axis="y"), "polymer")
    for sd in (1, -1):
        body.add(cyl((-30, sd * 13.5, -14), (-30, sd * 16.5, -14), 5.0), "steel_black", tol=0.3, ang=0.6)
        y0, y1 = sorted((sd * 14.0, sd * 16.5))
        body.add(box(-36, -24, y0, y1, -14, -6), "steel_black")
        # Safe/semi/auto paint indicator ticks.
        y0p, y1p = sorted((sd * 13.0, sd * 13.6))
        body.add(box(-40, -37, y0p, y1p, -10, -8), "red")
    for x in (-64, 2):
        body.add(cyl((x, -15.2, -16), (x, 15.2, -16), 2.3), "steel", tol=0.3, ang=0.6)   # trigger group push-pins

    # Drum rear sight with knurled adjustment notches.
    body.add(bevel(box(-92, -66, -12, 12, RC_Z + RC_R, RC_Z + RC_R + 8), 0.9, axis="x"), "steel_black")
    body.add(cyl((-82, -12, 40), (-82, 12, 40), 6.5), "steel_black", tol=0.14, ang=0.28)   # rotary drum
    body.add(tube(-83.5, -80.5, 6.6, z=53, rin=5.0), "steel_black", tol=0.12, ang=0.22)    # aperture ring (53 mm)

    # ---- cocking tube, barrel, handguard, front sight ----
    body.add(tube(REC_F - 20, 288, 11.0, z=RC_Z + 8), "steel_black")
    body.add(box(140, 250, 9.8, 11.6, RC_Z + 6, RC_Z + 10), "steel_dark")     # cocking slot guide
    body.add(lathe([(REC_F - 10, 10.5), (REC_F + 10, 10.5), (REC_F + 10, 8.0), (272, 8.0)]), "steel_black")
    hg = slab_yz([(-17, 16), (17, 16), (19, -2), (14, -18), (-14, -18), (-19, -2)], 68, 262)
    hg = rounded(hg, 5.0, axis="x")
    for k in range(9):
        hg = cut(hg, box(110 + k * 16, 116 + k * 16, -21, 21, -14, -4))       # grip ribs
    for k in range(4):
        hg = cut(hg, box(122 + k * 30, 140 + k * 30, -21, 21, 4, 10))         # cooling slots
    body.add(hg, "polymer")
    body.add(cyl((250, -19.5, 6), (250, 19.5, 6), 2.1), "steel", tol=0.35, ang=0.65)  # handguard push-pin
    # Hooded front sight: ring with post inside, sight line strictly at 53 mm.
    fs = slab([(262, 8), (290, 8), (290, 30), (262, 30)], -9, 9)
    body.add(bevel(fs, 0.8, axis="y"), "steel_black")
    hood = cut(cyl((270, 0, 47), (284, 0, 47), 13), cyl((268, 0, 47), (286, 0, 47), 10))
    hood = cut(union(hood, box(270, 284, -6, 6, 28, 38)), box(260, 300, -20, 20, 52.8, 70))
    body.add(hood, "steel_black", tol=0.12, ang=0.22)
    body.add(box(275, 279, -1.0, 1.0, 36, 53), "steel_black")
    body.add(tube(282, 296, 9.5, z=RC_Z + 8), "steel_black")                  # tube cap

    muzzle = a.part("muzzle", budget=500)
    m = tube(272, 296, 10.0, rin=4.5)
    for k in range(3):
        m = union(m, rot(box(274, 284, -2, 2, 9, 12.5), "x", 120 * k))        # three-lug adapter
    muzzle.add(m, "steel_black")

    # ---- retractable stock ----
    body.add(bevel(box(REC_R - 10, REC_R, -16, 16, -14, 28), 0.9, axis="x"), "steel_black")
    body.add(cyl((REC_R - 5, -17.2, 2), (REC_R - 5, 17.2, 2), 2.3), "steel", tol=0.3, ang=0.6)   # end-cap pin
    body.add(box(REC_R - 12, REC_R - 4, -18, -15, 20, 28), "steel_dark")      # stock release lever
    for side in (-1, 1):
        body.add(box(-250, REC_R - 8, side * 14 - 3, side * 14 + 3, 12, 22), "steel_black")
        body.add(ridges(-238, REC_R - 18, 12, 22, side * 14 + side * 3, 5, side=side, h=0.5, t=1.6, along="z"), "steel_dark")
    butt = slab([(-262, 30), (-246, 30), (-246, -86), (-262, -92)], -18, 18)
    butt = cut(butt, box(-270, -240, -10, 10, -40, 14))
    body.add(rounded(butt, 4.0, axis="y"), "steel_black")
    pad = box(-270, -260, -19, 19, -94, 32)
    for k in range(5):
        pad = cut(pad, box(-271, -268.5, -20, 20, -82 + k * 24, -76 + k * 24))
    body.add(pad, "rubber")

    # ---- moving parts ----
    mag = a.part("mag", budget=1300)
    mb, ribs, plate = curved_mag(58, 22, -20, 150, 9.5, 34, ribs=3, rib_h=1.0, vertical_ribs=True)
    mag.add(mb, "steel_black").add(ribs, "steel_dark").add(plate, "steel_black")
    ext = a.part("mag_extended", budget=1300)
    eb, eribs, eplate = curved_mag(58, 22, -20, 200, 9.5, 52, ribs=4, rib_h=1.0, vertical_ribs=True)
    ext.add(eb, "steel_dark").add(eribs, "steel_black").add(eplate, "polymer")

    ch = a.part("charging_handle", budget=500)
    ch.add(box(236, 252, RC_Z + 8 - 4, RC_Z + 8 + 4, RC_Z + 8 - 4, RC_Z + 8 + 4), "steel_black")
    ch.add(cyl((244, 8, RC_Z + 8), (250, 30, RC_Z + 10), 3.2), "steel_black")
    ch.add(sphere((250, 31, RC_Z + 10), 5.0), "polymer")

    trig = a.part("trigger", budget=300)
    trig.add(slab([(-4, -20), (2, -20), (0, -30), (-4, -36), (-8, -38), (-7, -30)], -2.5, 2.5), "steel_black")

    # ---- extra detail ----
    body.add(ring_marks(REC_F - 16, 280, 11.7, 5, z=RC_Z + 8, width=2.0), "steel_black")
    for sd in (1, -1):
        body.add(grip_ridges(lambda z: -52 + (z + 30) * 0.3625 + 5, lambda z: -24 + (z + 60) * 0.46 - 4,
                             [-62, -70, -78, -86, -94, -102], sd * 14.0, side=sd), "polymer_dark")
        body.add(screw_heads([(-60, RC_Z - 8), (90, RC_Z - 8)], sd * RC_R, side=sd, r=1.9), "steel", tol=0.35, ang=0.7)
        body.add(pin_heads([(-18, RC_Z - 14), (20, RC_Z - 14), (72, RC_Z - 14)], sd * RC_R, side=sd, r=1.6, h=0.6), "steel", tol=0.35, ang=0.7)
    body.add(cyl((-82, -9.5, 40), (-82, 9.5, 40), 6.9), "steel_dark", tol=0.18, ang=0.35)
    body.add(swivel(REC_F + 8, -17), "steel")

    a.align = {"bore_y": 0, "rail_top": 0.034, "sight_y": 0.053, "rail_z0": 0.156, "rail_z1": 0.26, "rail_side": 0.019, "rail_under": -0.018}
    return a
