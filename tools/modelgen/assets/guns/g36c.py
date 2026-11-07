"""G36C: compact polymer rifle. Tall glass-fibre receiver with a low top rail, short handguard with side and under
rails, four-prong flash hider, skeleton side-folding stock (shown open), translucent 30-round magazine with lugs.
Real: overall 720 mm (stock open), barrel 228 mm.

Frame: mm, +X muzzle, +Y left, +Z up, bore on the X axis, trigger blade at x = 0.
"""

from mg import *

W = 15.0            # receiver half width
REC_R, REC_F = -128.0, 126.0
TOP = 26.0          # top of the receiver (the rail sits on it)


def build():
    a = Asset("gun", "g36c", "assets/models/guns/g36c")
    body = a.part("body", budget=9000)

    # ---- receiver: one polymer shell with the magazine well and pistol grip moulded in ----
    rec = slab([(REC_R, -18), (REC_R, TOP), (REC_F, TOP), (REC_F, -20), (104, -20), (100, -32), (40, -36),
                (20, -32), (-30, -28), (REC_R + 14, -24)], -W, W)
    rec = rounded(rec, 3.0, axis="x")
    rec = cut(rec, box(10, 70, -W - 1, -W + 3, -2, 12))                    # ejection port (right)
    body.add(rec, "polymer_dark")
    well = slab([(40, -30), (102, -30), (106, -56), (36, -56)], -W - 1, W + 1)
    well = cut(well, box(44, 98, -12.5, 12.5, -60, -26))
    body.add(rounded(well, 2.0, axis="z"), "polymer_dark")
    body.add(picatinny(REC_R + 20, REC_F - 2, TOP, height=7.0), "polymer_dark")   # low top rail
    # Charging handle slot on top under the rail, the handle folded to the left.
    body.add(box(-30, 20, W - 1, W + 4, TOP - 8, TOP - 3), "polymer_dark")
    # Trigger guard moulded with the grip, and the grip with its thumb shelf.
    guard = slab([(-34, -30), (30, -30), (28, -42), (12, -52), (-28, -52), (-36, -44)], -5, 5)
    guard = cut(guard, slab([(-28, -32), (22, -32), (8, -46), (-24, -46)], -6, 6))
    body.add(guard, "polymer_dark")
    grip = slab([(-28, -30), (-62, -30), (-92, -118), (-86, -124), (-60, -124), (-40, -70)], -14, 14)
    body.add(rounded(grip, 4.5, axis="y"), "polymer_dark")
    body.add(box(-20, -6, W, W + 3, -14, -4), "steel_black")              # safety selector (left)
    for x in (-90, -40, 60):
        body.add(cyl((x, -W - 1, 4), (x, W + 1, 4), 2.6), "steel")         # receiver pins

    # ---- barrel, handguard, flash hider ----
    body.add(lathe([(REC_F, 9.0), (330, 9.0), (330, 7.6), (346, 7.6)]), "steel_black")
    hg = slab_yz([(-17, -22), (17, -22), (21, -6), (21, 18), (-21, 18), (-21, -6)], REC_F, 238)
    hg = rounded(hg, 3.0, axis="x")
    for k in range(4):
        hg = cut(hg, box(146 + k * 22, 156 + k * 22, -25, 25, -14, 6))   # cooling slots
    body.add(hg, "polymer_dark")
    for deg, z in ((90, 21.0), (270, 21.0), (180, 22.0)):                  # side rails and the under rail
        body.add(rot(picatinny(160, 232, z, height=7.0), "x", deg), "polymer_dark")
    body.add(tube(238, 252, 12.0), "steel_black")                          # front ring

    muzzle = a.part("muzzle", budget=700)
    hider = tube(346, 386, 10.5, rin=6.0)
    for deg in (45, 135, 225, 315):                                         # four prongs
        hider = cut(hider, rot(box(364, 390, -1.6, 1.6, 0, 14), "x", deg))
    muzzle.add(hider, "steel_black")

    # ---- skeleton stock, folded open ----
    frame = slab([(REC_R, 14), (-300, 18), (-330, 22), (-338, 22), (-338, -98), (-326, -98), (-250, -44),
                  (REC_R, -16)], -6, 6)
    frame = cut(frame, slab([(-150, 4), (-290, 8), (-318, 8), (-318, -74), (-262, -38), (-150, -8)], -8, 8))
    body.add(rounded(frame, 2.5, axis="y"), "polymer_dark")
    body.add(box(-346, -336, -16, 16, -102, 26), "rubber")                 # butt pad
    body.add(box(REC_R - 8, REC_R + 4, -16, 16, -20, 18), "polymer_dark")  # hinge block
    body.add(cyl((REC_R - 2, -18, 0), (REC_R - 2, 18, 0), 3.5), "steel")

    # ---- moving parts ----
    mag = a.part("mag", budget=1400)
    mb, ribs, plate = curved_mag(98, 44, -30, 150, 12.0, 40, ribs=3)
    mag.add(mb, "polymer_dark").add(ribs, "polymer").add(plate, "polymer_dark")
    ext = a.part("mag_extended", budget=1400)
    eb, eribs, eplate = curved_mag(98, 44, -30, 200, 12.0, 60, ribs=4)
    ext.add(eb, "polymer_dark").add(eribs, "polymer").add(eplate, "polymer_dark")

    ch = a.part("charging_handle", budget=500)
    ch.add(box(-28, 18, -4, 4, TOP - 7, TOP - 3), "polymer_dark")
    ch.add(rounded(box(10, 22, -4, 22, TOP - 7, TOP - 1), 2.0, axis="z"), "polymer_dark")

    trig = a.part("trigger", budget=300)
    trig.add(slab([(-3, -30), (3, -30), (2, -38), (-2, -46), (-6, -48), (-5, -40)], -2.5, 2.5), "steel_black")

    # ---- extra detail ----
    for sd in (1, -1):
        body.add(grip_ridges(lambda z: -62 + (z + 30) * 0.34 + 5, lambda z: -40 - max(0.0, -70 - z) * 0.38 - 4,
                             [-70, -80, -90, -100, -110], sd * 14.0, side=sd), "polymer")
        body.add(screw_heads([(-110, 0), (90, 8)], sd * W, side=sd, r=2.0), "steel")
    body.add(ring_marks(252, 330, 9.6, 2, width=3.0), "steel_black")

    a.align = {"bore_y": 0, "rail_top": 0.033, "sight_y": 0.060, "rail_z0": 0.160, "rail_z1": 0.232,
               "rail_side": 0.021, "rail_under": -0.022}
    return a
