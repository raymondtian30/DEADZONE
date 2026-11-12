"""Benelli M4 / M1014: gas-operated semi-auto 12 gauge. Receiver with a top rail and ghost-ring sights, 18.5 in
barrel with a front blade, seven-shell tube magazine, fixed polymer forend, collapsible stock with a pistol grip.
Real: overall 885-1010 mm, barrel 470 mm.

Frame: mm, +X muzzle, +Y left, +Z up, bore on the X axis, trigger blade at x = 0.
"""

from mg import *

REC_R, REC_F = -70.0, 160.0
W = 15.0
TUBE_Z = -26.0


def build():
    a = Asset("gun", "m1014", "assets/models/guns/m1014")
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

    # ---- pistol grip and collapsible stock ----
    grip = slab([(-30, -40), (-62, -40), (-90, -128), (-82, -134), (-56, -134), (-40, -78)], -14, 14)
    body.add(rounded(grip, 4.5, axis="y"), "polymer")
    body.add(tube(-330, REC_R + 2, 14.0, z=-6.0), "alu_black")             # buffer tube
    stock = slab([(-240, 14), (-330, 16), (-344, 22), (-352, 22), (-352, -112), (-336, -112), (-300, -54),
                  (-270, -24), (-240, -24)], -18, 18)
    body.add(rounded(stock, 5.0, axis="y"), "polymer")
    body.add(box(-362, -352, -19, 19, -114, 24), "rubber")
    body.add(picatinny(REC_R + 6, REC_F - 6, 17.0), "alu_black")           # receiver rail
    # Ghost-ring rear sight on the rail; the front blade on the barrel is the sight line (40 mm).
    body.add(box(REC_R + 10, REC_R + 34, -12, 12, 26, 32), "steel_black")
    # (A real ghost ring: thin, wide, and centred on the sight line. It was a block with a 6 mm hole 2 mm too high.)
    body.add(tube(REC_R + 20, REC_R + 23, 8.4, z=40, rin=6.6), "steel_black")
    for sd in (-1, 1):
        body.add(box(REC_R + 20, REC_R + 23, sd * 6.6 if sd > 0 else -8.4, 8.4 if sd > 0 else -6.6, 32, 40), "steel_black")
    # ---- barrel, rib, magazine tube ----
    body.add(lathe([(REC_F - 6, 13.0), (REC_F + 26, 13.0), (REC_F + 26, 11.0), (620, 10.5)]), "steel_black")
    body.add(box(586, 604, -6, 6, 10, 26), "steel_black")                 # front sight base
    for sd in (-1, 1):
        body.add(box(590, 600, sd * 5 - 1.2, sd * 5 + 1.2, 26, 38), "steel_black")   # protective ears
    body.add(box(593, 597, -1.0, 1.0, 26, 40), "steel_black")             # front blade: tip at 40 mm
    body.add(tube(REC_F - 4, 520, 12.0, z=TUBE_Z), "steel_black")         # magazine tube
    body.add(tube(520, 546, 13.0, z=TUBE_Z), "steel_black")               # cap
    body.add(slab([(500, -10), (530, -10), (530, TUBE_Z - 10), (500, TUBE_Z - 10)], -6, 6), "steel_black")  # barrel ring
    body.add(swivel(536, TUBE_Z - 13), "steel")

    # ---- fixed forend round the magazine tube ----
    fe = slab_yz([(-17, -2), (17, -2), (21, -18), (17, -42), (-17, -42), (-21, -18)], 200, 400)
    fe = rounded(fe, 6.0, axis="x")
    for k in range(6):
        fe = cut(fe, box(230 + k * 24, 238 + k * 24, -23, 23, -34, -10))   # grip ribs
    body.add(fe, "polymer")

    trig = a.part("trigger", budget=300)
    trig.add(slab([(0, -38), (6, -38), (4, -48), (0, -58), (-4, -60), (-3, -50)], -2.5, 2.5), "steel_black")

    # ---- extra detail ----

    # Checkering on the wrist and forend-side of the stock, receiver details, magazine tube bands.
    for sd in (1, -1):
        body.add(screw_heads([(-52, -30), (120, -30)], sd * W, side=sd, r=2.2), "steel")
    body.add(ring_marks(REC_F + 20, 500, 12.8, 3, z=TUBE_Z, width=3.0), "steel_black")
    body.add(box(60, 90, W - 0.4, W + 1.0, -14, -4), "steel_dark")                   # loading gate (left)

    a.align = {"bore_y": 0, "rail_top": 0.0264, "sight_y": 0.040, "hand_z": 0.30, "rail_z0": 0.224, "rail_z1": 0.376, "rail_side": 0.021, "rail_under": -0.042}
    return a
