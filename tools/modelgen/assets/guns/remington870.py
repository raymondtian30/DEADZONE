"""Remington 870: milled receiver, 18.5 in barrel with a vent rib and bead, tube magazine under it, walnut stock
and a grooved pump forend that rides on the magazine tube (the `pump` part racks back).

Frame: mm, +X muzzle, +Y left, +Z up, bore on the X axis, trigger blade at x = 0.
"""

from mg import *

REC_R, REC_F = -70.0, 160.0
W = 15.0
TUBE_Z = -26.0


def build():
    a = Asset("gun", "remington870", "assets/models/guns/remington870")
    body = a.part("body", budget=8000)

    # ---- receiver ----
    rec = slab([(REC_R, -40), (REC_F, -40), (REC_F, 12), (REC_F - 12, 17), (REC_R + 12, 17), (REC_R, 13)], -W, W)
    rec = rounded(rec, 4.0, axis="x")
    rec = cut(rec, box(20, 110, -W - 1, -W + 3, -10, 12))                 # ejection port (right)
    rec = cut(rec, box(10, 120, -9, 9, -44, -30))                         # loading port underneath
    body.add(rec, "steel_black")
    body.add(box(24, 104, -W - 0.5, -W + 0.3, -8, 10), "steel_dark")     # bolt face seen in the port
    body.add(box(-62, -40, -W - 1.2, W + 1.2, -8, 2), "steel")            # pin heads
    # Trigger plate and guard.
    tp = slab([(-60, -38), (40, -38), (40, -46), (-60, -46)], -8, 8)
    guard = slab([(-28, -44), (32, -44), (28, -56), (14, -66), (-20, -66), (-30, -54)], -4.5, 4.5)
    guard = cut(guard, slab([(-24, -44), (24, -44), (12, -60), (-18, -60)], -5, 5))
    body.add(tp, "steel_black").add(guard, "steel_black")
    body.add(cyl((-34, -9, -42), (-34, 9, -42), 3.5), "steel")            # cross-bolt safety
    body.add(box(38, 52, -5, 5, -46, -38), "steel_black")                 # action release

    # ---- stock (walnut, sporting wrist) ----
    # (Matched to a reference photo: the comb drops only a little from the receiver; the butt is about 130 mm tall.)
    # (The comb sits about 35 mm under the sight line, as on the real gun (drop at comb about 1.5 in, at heel
    # 2.5 in): nearer the line, its top filled the lower half of the view when aiming down the rib.)
    stock = slab([(REC_R + 2, -6), (REC_R - 40, -16), (-400, -45), (-404, -47), (-404, -150), (-398, -152),
                  (-200, -86), (-110, -64), (-80, -54), (REC_R + 2, -40)], -19, 19)
    stock = rounded(stock, 7.0, axis="y")
    body.add(stock, "wood")
    body.add(box(-416, -404, -20, 20, -138, -16), "rubber")               # recoil pad
    body.add(swivel(-330, -118), "steel")

    # ---- barrel, rib, magazine tube ----
    body.add(lathe([(REC_F - 6, 13.0), (REC_F + 26, 13.0), (REC_F + 26, 11.0), (620, 10.5)]), "steel_black")
    rib = box(REC_F + 20, 616, -3.5, 3.5, 11, 15)
    for k in range(18):
        rib = cut(rib, box(REC_F + 32 + k * 24, REC_F + 44 + k * 24, -4, 4, 11, 13))   # vent posts
    body.add(rib, "steel_black")
    body.add(sphere((610, 0, 16.5), 2.6), "brass")                        # bead (sight line ~ 18 mm)
    body.add(tube(REC_F - 4, 520, 12.0, z=TUBE_Z), "steel_black")         # magazine tube
    body.add(tube(520, 546, 13.0, z=TUBE_Z), "steel_black")               # cap
    body.add(slab([(500, -10), (530, -10), (530, TUBE_Z - 10), (500, TUBE_Z - 10)], -6, 6), "steel_black")  # barrel ring
    body.add(swivel(536, TUBE_Z - 13), "steel")

    # ---- pump forend on the tube, with the action bars ----
    pump = a.part("pump", budget=1500)
    fe = slab_yz([(-17, -2), (17, -2), (21, -18), (17, -42), (-17, -42), (-21, -18)], 200, 420)
    fe = rounded(fe, 6.0, axis="x")
    for k in range(12):
        fe = cut(fe, box(216 + k * 16, 222 + k * 16, -23, 23, -36, -6))   # grip grooves
    pump.add(fe, "wood")
    for side in (-1, 1):
        pump.add(box(REC_F - 20, 202, side * 12 - 1.2, side * 12 + 1.2, -36, -30), "steel")   # action bars

    trig = a.part("trigger", budget=300)
    trig.add(slab([(0, -38), (6, -38), (4, -48), (0, -58), (-4, -60), (-3, -50)], -2.5, 2.5), "steel_black")

    # ---- extra detail ----

    # Checkering on the wrist and forend-side of the stock, receiver details, magazine tube bands.
    for sd in (1, -1):
        body.add(checker(-190, -128, -62, -26, sd * 19.0, side=sd, nx=9, nz=6), "wood_dark")
        body.add(screw_heads([(-52, -30), (120, -30)], sd * W, side=sd, r=2.2), "steel")
    body.add(ring_marks(REC_F + 20, 500, 12.8, 3, z=TUBE_Z, width=3.0), "steel_black")
    body.add(box(60, 90, W - 0.4, W + 1.0, -14, -4), "steel_dark")                   # loading gate (left)

    a.align = {"bore_y": 0, "rail_top": 0.017, "sight_y": 0.019, "hand_z": 0.30, "rail_z0": 0.224, "rail_z1": 0.376, "rail_side": 0.021, "rail_under": -0.042}
    return a
