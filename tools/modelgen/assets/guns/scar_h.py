"""FN SCAR-H (Mk 17): monolithic aluminium upper with a full-length top rail, short side and under rails at the front,
reciprocating charging handle on the left, polymer lower, side-folding stock with a cheek riser (shown open),
16 in barrel with the SCAR flash hider, 20-round 7.62 magazine. Flat dark earth.
Real: overall 997 mm (stock open), barrel 406 mm.

Frame: mm, +X muzzle, +Y left, +Z up, bore on the X axis, trigger blade at x = 0.
"""

from mg import *

W = 16.0            # upper half width
UP_R, UP_F = -138.0, 262.0
RAIL_Z = 24.0


def build():
    a = Asset("gun", "scar_h", "assets/models/guns/scar_h")
    body = a.part("body", budget=9000)

    # ---- upper receiver: one long aluminium extrusion ----
    upper = slab([(UP_R, -10), (UP_F, -10), (UP_F, RAIL_Z), (UP_R, RAIL_Z)], -W, W)
    upper = rounded(upper, 3.0, axis="x")
    upper = cut(upper, box(-40, 26, -W - 1, -W + 3, -6, 10))               # ejection port (right)
    upper = cut(upper, box(-10, 150, W - 2, W + 1, 2, 10))                  # charging handle slot (left)
    body.add(upper, "alu_tan")
    body.add(picatinny(UP_R + 4, UP_F, RAIL_Z), "alu_tan")
    for deg in (90, 270):
        body.add(rot(picatinny(170, UP_F - 4, 17.0, height=7.0), "x", deg), "alu_tan")   # side rails
    body.add(rot(picatinny(150, UP_F - 4, 12.0, height=8.0), "x", 180), "alu_tan")      # under rail
    # Folding sights on the top rail: rear aperture and front post (sight line 66 mm).
    body.add(box(UP_R + 12, UP_R + 34, -11, 11, RAIL_Z + 9, RAIL_Z + 18), "steel_black")
    body.add(cut(box(UP_R + 18, UP_R + 26, -8, 8, RAIL_Z + 18, 70), cyl((UP_R + 14, 0, 66), (UP_R + 30, 0, 66), 2.0)),
             "steel_black")
    body.add(box(UP_F - 26, UP_F - 6, -11, 11, RAIL_Z + 9, RAIL_Z + 18), "steel_black")
    body.add(box(UP_F - 19, UP_F - 13, -1.2, 1.2, RAIL_Z + 18, 66), "steel_black")

    # ---- lower receiver (polymer) ----
    lower = slab([(UP_R + 4, -10), (100, -10), (100, -24), (40, -30), (12, -26), (-24, -24), (-44, -34),
                  (-80, -34), (-110, -24), (UP_R + 4, -22)], -W + 1, W - 1)
    body.add(rounded(lower, 2.5, axis="y"), "polymer_tan")
    well = slab([(32, -22), (100, -22), (104, -50), (28, -50)], -15, 15)
    well = cut(well, box(36, 96, -12.5, 12.5, -54, -18))
    body.add(rounded(well, 2.0, axis="z"), "polymer_tan")
    guard = slab([(-30, -30), (26, -30), (24, -40), (10, -50), (-26, -50), (-32, -42)], -4.5, 4.5)
    guard = cut(guard, slab([(-26, -32), (20, -32), (8, -44), (-22, -44)], -5, 5))
    body.add(guard, "polymer_tan")
    grip = slab([(-22, -26), (-56, -26), (-88, -114), (-82, -120), (-56, -120), (-34, -66)], -14, 14)
    body.add(rounded(grip, 4.5, axis="y"), "polymer_tan")
    body.add(box(-40, -26, W - 1, W + 1.5, -18, -8), "steel_black")       # selector (left)
    body.add(box(10, 28, -W - 1.5, -W + 1, -16, -8), "steel_black")       # bolt release (right)

    # ---- barrel, gas block, flash hider ----
    body.add(lathe([(UP_F, 11.0), (UP_F + 12, 11.0), (UP_F + 12, 9.0), (430, 9.0), (430, 8.0), (444, 8.0)]),
             "steel_black")
    body.add(box(UP_F + 2, UP_F + 28, -12, 12, -4, 22), "steel_black")    # gas block / regulator
    body.add(cyl((UP_F + 15, 13, 14), (UP_F + 15, 20, 14), 5.0), "steel")  # gas regulator knob

    muzzle = a.part("muzzle", budget=700)
    hider = tube(444, 490, 11.0, rin=6.5)
    for deg in (0, 60, 120, 180, 240, 300):                                 # six slots
        hider = cut(hider, rot(box(458, 492, -1.5, 1.5, 4, 16), "x", deg))
    muzzle.add(hider, "steel_black")

    # ---- folding stock, open, with cheek riser ----
    hinge = box(UP_R - 14, UP_R + 2, -18, 18, -20, 20)
    body.add(rounded(hinge, 3.0, axis="y"), "polymer_tan")
    stock = slab([(UP_R - 14, 18), (-330, 22), (-370, 30), (-380, 30), (-380, -102), (-362, -104), (-320, -60),
                  (-260, -28), (UP_R - 14, -18)], -15, 15)
    stock = cut(stock, slab([(-190, 4), (-310, 8), (-340, 6), (-344, -70), (-310, -52), (-190, -12)], -17, 17))
    body.add(rounded(stock, 4.0, axis="y"), "polymer_tan")
    body.add(box(-330, -230, -14, 14, 19, 31), "polymer_tan")             # cheek riser, on the stock's top
    body.add(box(-390, -380, -17, 17, -106, 32), "rubber")                # butt pad

    # ---- moving parts ----
    mag = a.part("mag", budget=1400)
    mb, ribs, plate = curved_mag(92, 40, -24, 140, 12.5, 16, ribs=3)
    mag.add(mb, "steel_dark").add(ribs, "steel_dark").add(plate, "polymer")
    ext = a.part("mag_extended", budget=1400)
    eb, eribs, eplate = curved_mag(92, 40, -24, 190, 12.5, 24, ribs=4)
    ext.add(eb, "polymer_dark").add(eribs, "polymer_dark").add(eplate, "polymer_dark")

    ch = a.part("charging_handle", budget=600)
    ch.add(box(40, 70, W - 2, W + 4, 3, 9), "steel_black")
    ch.add(rounded(cyl((60, W + 4, 6), (60, W + 20, 6), 5.0), 1.0), "polymer_dark")

    trig = a.part("trigger", budget=300)
    trig.add(slab([(-3, -28), (3, -28), (2, -36), (-2, -44), (-6, -48), (-5, -38)], -2.5, 2.5), "steel_black")

    # ---- extra detail ----
    for sd in (1, -1):
        body.add(grip_ridges(lambda z: -56 + (z + 26) * 0.36 + 5, lambda z: -34 - max(0.0, -66 - z) * 0.40 - 4,
                             [-66, -76, -86, -96, -106], sd * 14.0, side=sd), "polymer_tan")
        body.add(screw_heads([(-100, -14), (80, -14), (200, 0)], sd * W, side=sd, r=2.0), "steel")
    body.add(ridges(-370, -330, -90, 10, 15.5, 5, side=1, along="z"), "polymer_tan")

    a.align = {"bore_y": 0, "rail_top": 0.0334, "sight_y": 0.066, "rail_z0": 0.170, "rail_z1": 0.258,
               "rail_side": 0.024, "rail_under": -0.020}
    return a
