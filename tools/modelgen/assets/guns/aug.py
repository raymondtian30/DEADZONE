"""Steyr AUG A3: bullpup. One-piece polymer stock with the magazine behind the pistol grip, a full-hand trigger
guard, folding vertical foregrip, A3 receiver with a top rail, quick-change 16 in barrel with its gas cylinder and
a three-prong flash hider, translucent 30-round magazine. Olive drab.
Real: overall 720 mm (16 in barrel), the magazine well about 150 mm behind the trigger.

Frame: mm, +X muzzle, +Y left, +Z up, bore on the X axis, trigger blade at x = 0.
"""

from mg import *

W = 22.0            # stock half width
BUTT = -440.0


def build():
    a = Asset("gun", "aug", "assets/models/guns/aug")
    body = a.part("body", budget=9000)

    # ---- the stock: one polymer shell from the butt to the trigger guard ----
    shell = slab([(BUTT, -96), (BUTT, 14), (-200, 20), (-60, 20), (40, 18), (60, -10), (40, -32), (-60, -34),
                  (-90, -40), (-200, -44), (-300, -84), (BUTT + 16, -100)], -W, W)
    shell = rounded(shell, 6.0, axis="x")
    shell = cut(shell, box(-200, -110, -W - 1, W + 1, -60, -32))           # magazine well opening
    body.add(shell, "polymer_od")
    body.add(box(BUTT - 10, BUTT, -W, W, -100, 16), "rubber")              # butt plate
    for sd in (1, -1):                                                      # ejection port cover each side
        body.add(box(-250, -170, sd * W - (1 if sd > 0 else -1), sd * (W + 1), -6, 12), "polymer_dark")
    # Full-hand trigger guard, from the stock's belly forward round the grip.
    guard = slab([(-24, -32), (74, -14), (88, -40), (66, -134), (-52, -134), (-56, -118), (-44, -112)], -9, 9)
    guard = cut(guard, slab([(-12, -42), (64, -28), (72, -44), (54, -120), (-30, -120), (-18, -66)], -10, 10))
    body.add(rounded(guard, 3.0, axis="y"), "polymer_od")   # one closed loop round the grip and the trigger
    grip = slab([(-10, -34), (-42, -34), (-58, -122), (-50, -128), (-30, -128), (-18, -70)], -14, 14)
    body.add(rounded(grip, 4.5, axis="y"), "polymer_od")
    body.add(cyl((-6, -W - 2, -26), (-6, W + 2, -26), 4.0), "polymer_dark")   # cross-bolt safety

    # ---- receiver and top rail ----
    rec = slab([(-260, 14), (90, 14), (90, 30), (-260, 30)], -15, 15)
    body.add(rounded(rec, 3.0, axis="x"), "alu_black")
    body.add(picatinny(-250, 84, 30.0), "alu_black")
    body.add(box(-60, 40, -17, -15, 10, 22), "steel_black")                # cocking handle track (left side is +Y)

    # ---- barrel, gas cylinder, foregrip ----
    body.add(lathe([(40, 12.0), (100, 12.0), (100, 9.0), (360, 9.0), (360, 8.0), (380, 8.0)]), "steel_black")
    body.add(tube(80, 170, 7.0, z=18.0), "steel_black")                    # gas cylinder over the barrel
    body.add(box(96, 118, -16, 16, -14, 22), "steel_black")                # barrel lug / gas block
    fg = slab([(100, -10), (124, -10), (120, -108), (98, -108)], -12, 12)  # folding foregrip, down
    body.add(rounded(fg, 4.0, axis="y"), "polymer_od")
    body.add(box(96, 128, -14, 14, -14, -6), "polymer_od")                 # its hinge
    for k in range(5):
        body.add(box(101 + 0 * k, 121, -12.6, 12.6, -98 + k * 16, -94 + k * 16), "polymer_dark")   # grip rings

    muzzle = a.part("muzzle", budget=700)
    hider = tube(380, 424, 11.0, rin=6.0)
    for deg in (0, 120, 240):                                               # three prongs
        hider = cut(hider, rot(box(394, 426, -2.0, 2.0, 0, 14), "x", deg))
    muzzle.add(hider, "steel_black")

    # ---- moving parts ----
    mag = a.part("mag", budget=1400)
    mb, ribs, plate = curved_mag(-110, -196, -34, 150, 12.0, 30, ribs=2)
    mag.add(mb, "polymer_dark").add(ribs, "polymer").add(plate, "polymer_dark")
    ext = a.part("mag_extended", budget=1400)
    eb, eribs, eplate = curved_mag(-110, -196, -34, 196, 12.0, 46, ribs=3)
    ext.add(eb, "polymer_dark").add(eribs, "polymer").add(eplate, "polymer_dark")

    ch = a.part("charging_handle", budget=500)
    ch.add(box(10, 34, 15, 19, 12, 20), "steel_black")
    ch.add(rounded(cyl((22, 19, 16), (22, 34, 16), 5.0), 1.0), "polymer_dark")

    trig = a.part("trigger", budget=300)
    trig.add(slab([(-3, -36), (4, -36), (3, -44), (-1, -54), (-5, -56), (-4, -46)], -2.5, 2.5), "polymer_dark")

    # ---- extra detail ----
    for sd in (1, -1):
        body.add(ridges(-420, -330, -80, 0, sd * W, 6, side=sd, along="z"), "polymer_od")
        body.add(screw_heads([(-300, -20), (-120, 0)], sd * W, side=sd, r=2.2), "steel")
    body.add(ring_marks(180, 340, 9.6, 3, width=2.0), "steel_black")

    a.align = {"bore_y": 0, "rail_top": 0.0394, "sight_y": 0.060, "hand_z": 0.11}
    return a
