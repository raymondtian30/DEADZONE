"""Mk 14 EBR (7.62 NATO): an M14 action dropped into an aluminium chassis with rails top, sides and underneath, a
pistol grip, a telescoping stock with a cheek riser, an 18 in barrel with a muzzle brake, 20-round M14 magazine.
The scope is drawn by the game on the rail. Real: overall 889-1118 mm, barrel 457 mm.

Frame: mm, +X muzzle, +Y left, +Z up, bore on the X axis, trigger blade at x = 0.
"""

from mg import *

W = 16.0            # upper half width
UP_R, UP_F = -150.0, 330.0
RAIL_Z = 24.0


def build():
    a = Asset("gun", "mk14", "assets/models/guns/mk14")
    body = a.part("body", budget=9000)

    # ---- upper receiver: one long aluminium extrusion ----
    upper = slab([(UP_R, -10), (UP_F, -10), (UP_F, RAIL_Z), (UP_R, RAIL_Z)], -W, W)
    upper = rounded(upper, 3.0, axis="x")
    upper = cut(upper, box(-40, 26, -W - 1, -W + 3, -6, 10))               # ejection port (right)
    upper = cut(upper, box(-10, 150, W - 2, W + 1, 2, 10))                  # charging handle slot (left)
    body.add(upper, "alu_black")
    body.add(picatinny(UP_R + 4, UP_F, RAIL_Z), "alu_black")
    for deg in (90, 270):
        body.add(rot(picatinny(170, UP_F - 4, 17.0, height=7.0), "x", deg), "alu_black")   # side rails
    body.add(rot(picatinny(150, UP_F - 4, 12.0, height=8.0), "x", 180), "alu_black")      # under rail

    # ---- lower receiver (polymer) ----
    # (Matched to a reference photo: a deep lower under a tall upper, a chunky solid stock.)
    lower = slab([(UP_R + 4, -10), (100, -10), (100, -36), (40, -42), (12, -40), (-24, -38), (-44, -48),
                  (-80, -48), (-110, -36), (UP_R + 4, -34)], -W + 1, W - 1)
    body.add(rounded(lower, 2.5, axis="y"), "polymer")
    well = slab([(32, -30), (100, -30), (104, -64), (28, -64)], -15, 15)
    well = cut(well, box(36, 96, -12.5, 12.5, -68, -26))
    body.add(rounded(well, 2.0, axis="z"), "polymer")
    guard = slab([(-30, -40), (26, -40), (24, -50), (10, -62), (-26, -62), (-32, -54)], -4.5, 4.5)
    guard = cut(guard, slab([(-26, -42), (20, -42), (8, -56), (-22, -56)], -5, 5))
    body.add(guard, "polymer")
    grip = slab([(-22, -38), (-58, -38), (-92, -132), (-86, -138), (-58, -138), (-36, -80)], -15, 15)
    body.add(rounded(grip, 4.5, axis="y"), "polymer")
    body.add(box(-40, -26, W - 1, W + 1.5, -18, -8), "steel_black")       # selector (left)
    body.add(box(10, 28, -W - 1.5, -W + 1, -16, -8), "steel_black")       # bolt release (right)

    # ---- barrel, gas block, flash hider ----
    body.add(lathe([(UP_F, 11.0), (UP_F + 12, 11.0), (UP_F + 12, 9.4), (500, 9.0), (500, 8.0), (512, 8.0)]),
             "steel_black")
    body.add(box(UP_F + 2, UP_F + 28, -12, 12, -4, 22), "steel_black")    # gas block / regulator
    body.add(cyl((UP_F + 15, 13, 14), (UP_F + 15, 20, 14), 5.0), "steel")  # gas regulator knob

    muzzle = a.part("muzzle", budget=700)
    brake = tube(512, 566, 12.5, rin=5.0)
    for k in range(3):
        brake = cut(brake, box(522 + k * 13, 530 + k * 13, -15, 15, -7, 7))    # side ports
    muzzle.add(brake, "steel_black")

    # ---- folding stock, open, with cheek riser ----
    hinge = box(UP_R - 14, UP_R + 2, -18, 18, -20, 20)
    body.add(rounded(hinge, 3.0, axis="y"), "polymer")
    stock = slab([(UP_R - 14, 24), (-330, 26), (-370, 30), (-380, 30), (-380, -110), (-362, -112), (-320, -76),
                  (-260, -48), (UP_R - 14, -36)], -17, 17)
    stock = cut(stock, slab([(-250, -12), (-330, -10), (-336, -60), (-280, -44)], -19, 19))   # a small grip hole
    body.add(rounded(stock, 4.0, axis="y"), "polymer")
    body.add(box(-330, -230, -14, 14, 19, 31), "polymer")             # cheek riser, on the stock's top
    body.add(box(-390, -380, -18, 18, -114, 32), "rubber")                # butt pad

    # ---- moving parts ----
    mag = a.part("mag", budget=1400)
    mb, ribs, plate = curved_mag(96, 40, -30, 140, 13.5, 14, ribs=3)
    mag.add(mb, "steel_dark").add(ribs, "steel_dark").add(plate, "polymer")
    ext = a.part("mag_extended", budget=1400)
    eb, eribs, eplate = curved_mag(92, 40, -30, 196, 12.5, 26, ribs=4)
    ext.add(eb, "polymer_dark").add(eribs, "polymer_dark").add(eplate, "polymer_dark")

    ch = a.part("charging_handle", budget=600)
    ch.add(box(40, 70, W - 2, W + 4, 3, 9), "steel_black")
    ch.add(rounded(cyl((60, W + 4, 6), (60, W + 20, 6), 5.0), 1.0), "polymer_dark")

    trig = a.part("trigger", budget=300)
    trig.add(slab([(-3, -40), (3, -40), (2, -48), (-2, -56), (-6, -60), (-5, -50)], -2.5, 2.5), "steel_black")

    # ---- extra detail ----
    for sd in (1, -1):
        body.add(screw_heads([(-100, -14), (80, -14), (200, 0)], sd * W, side=sd, r=2.0), "steel")
    body.add(ridges(-370, -330, -90, 10, 15.5, 5, side=1, along="z"), "polymer")

    a.align = {"bore_y": 0, "rail_top": 0.0334, "sight_y": 0.066, "rail_z0": 0.170, "rail_z1": 0.326,
               "rail_side": 0.024, "rail_under": -0.020}
    return a
