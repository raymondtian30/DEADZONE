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
    upper = slab([(UP_R, -22), (UP_F, -22), (UP_F, RAIL_Z), (UP_R, RAIL_Z)], -W, W)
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
    # (A thin ghost ring on two ears, not a plate with a pinhole: close to the eye a plate hides the target.)
    body.add(tube(UP_R + 20, UP_R + 23, 6.6, z=66, rin=5.0), "steel_black")
    for sd in (-1, 1):
        body.add(box(UP_R + 20, UP_R + 23, sd * 5.0 if sd > 0 else -6.6, 6.6 if sd > 0 else -5.0, RAIL_Z + 18, 66), "steel_black")
    body.add(box(UP_F - 26, UP_F - 6, -11, 11, RAIL_Z + 9, RAIL_Z + 18), "steel_black")
    body.add(box(UP_F - 19, UP_F - 13, -1.2, 1.2, RAIL_Z + 18, 66), "steel_black")

    # ---- lower receiver (polymer) ----
    # (Matched to a reference photo: a deep lower under a tall upper, a chunky solid stock.)
    lower = slab([(UP_R + 4, -22), (100, -22), (100, -48), (40, -54), (12, -52), (-24, -50), (-44, -60),
                  (-80, -60), (-110, -48), (UP_R + 4, -46)], -W + 1, W - 1)
    body.add(rounded(lower, 2.5, axis="y"), "polymer_tan")
    well = slab([(32, -42), (100, -42), (104, -76), (28, -76)], -15, 15)
    well = cut(well, box(36, 96, -12.5, 12.5, -80, -38))
    body.add(rounded(well, 2.0, axis="z"), "polymer_tan")
    guard = slab([(-30, -52), (26, -52), (24, -62), (10, -74), (-26, -74), (-32, -66)], -4.5, 4.5)
    guard = cut(guard, slab([(-26, -54), (20, -54), (8, -68), (-22, -68)], -5, 5))
    body.add(guard, "polymer_tan")
    grip = slab([(-22, -50), (-58, -50), (-92, -144), (-86, -150), (-58, -150), (-36, -92)], -15, 15)
    body.add(rounded(grip, 4.5, axis="y"), "polymer_tan")
    body.add(box(-40, -26, W - 1, W + 1.5, -30, -20), "steel_black")       # selector (left)
    body.add(box(10, 28, -W - 1.5, -W + 1, -28, -20), "steel_black")       # bolt release (right)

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
    stock = slab([(UP_R - 14, 24), (-330, 26), (-370, 30), (-380, 30), (-380, -110), (-362, -112), (-320, -76),
                  (-260, -48), (UP_R - 14, -36)], -17, 17)
    stock = cut(stock, slab([(-250, -12), (-330, -10), (-336, -60), (-280, -44)], -19, 19))   # a small grip hole
    body.add(rounded(stock, 4.0, axis="y"), "polymer_tan")
    body.add(box(-330, -230, -14, 14, 19, 31), "polymer_tan")             # cheek riser, on the stock's top
    body.add(box(-390, -380, -18, 18, -114, 32), "rubber")                # butt pad

    # ---- moving parts ----
    mag = a.part("mag", budget=1400)
    mb, ribs, plate = curved_mag(92, 40, -42, 150, 12.5, 18, ribs=3)
    mag.add(mb, "steel_dark").add(ribs, "steel_dark").add(plate, "polymer")
    ext = a.part("mag_extended", budget=1400)
    eb, eribs, eplate = curved_mag(92, 40, -42, 196, 12.5, 26, ribs=4)
    ext.add(eb, "polymer_dark").add(eribs, "polymer_dark").add(eplate, "polymer_dark")

    ch = a.part("charging_handle", budget=600)
    ch.add(box(40, 70, W - 2, W + 4, 3, 9), "steel_black")
    ch.add(rounded(cyl((60, W + 4, 6), (60, W + 20, 6), 5.0), 1.0), "polymer_dark")

    trig = a.part("trigger", budget=300)
    trig.add(slab([(-3, -52), (3, -52), (2, -60), (-2, -68), (-6, -72), (-5, -62)], -2.5, 2.5), "steel_black")

    # ---- extra detail ----
    for sd in (1, -1):
        body.add(screw_heads([(-100, -14), (80, -14), (200, 0)], sd * W, side=sd, r=2.0), "steel")
    body.add(ridges(-370, -330, -90, 10, 15.5, 5, side=1, along="z"), "polymer_tan")

    a.align = {"bore_y": 0, "rail_top": 0.0334, "sight_y": 0.066, "rail_z0": 0.170, "rail_z1": 0.258,
               "rail_side": 0.024, "rail_under": -0.020}
    return a
