"""Barrett M82A1 (.50 BMG): a big stamped upper and lower receiver, the barrel that recoils inside the upper with
its cooling holes, the double-chamber arrowhead muzzle brake, a top rail for the scope, carry handle, folded bipod,
monopod under the butt, 10-round .50 magazine. The scope is drawn by the game on the rail.
Real: overall 1448 mm, barrel 737 mm.

Frame: mm, +X muzzle, +Y left, +Z up, bore on the X axis, trigger blade at x = 0.
"""

from mg import *

W = 22.0
REC_R, REC_F = -420.0, 360.0
RAIL_Z = 34.0


def build():
    a = Asset("gun", "m82", "assets/models/guns/m82")
    body = a.part("body", budget=9000)

    # ---- upper receiver: a long steel box, wider at the front where the barrel slides ----
    upper = slab([(REC_R + 100, -10), (REC_F, -10), (REC_F, 30), (REC_R + 100, 30)], -W, W)
    upper = rounded(upper, 3.0, axis="x")
    for k in range(9):
        upper = cut(upper, cyl((80 + k * 30, -W - 2, 10), (80 + k * 30, W + 2, 10), 7.0))   # cooling holes
    body.add(upper, "steel_black")
    body.add(picatinny(REC_R + 160, 220, RAIL_Z - 4, height=8.0), "steel_black")
    body.add(box(-60, 20, -6, 6, RAIL_Z + 4, RAIL_Z + 34), "steel_black")       # carry handle post
    body.add(box(-150, 20, -6, 6, RAIL_Z + 30, RAIL_Z + 38), "steel_black")     # carry handle

    # ---- lower receiver with the grip, magazine well and butt ----
    lower = slab([(REC_R, 20), (REC_R + 100, 20), (REC_R + 100, -10), (120, -10), (120, -30), (60, -40), (-20, -38),
                  (-60, -44), (-200, -44), (REC_R + 40, -90), (REC_R, -96)], -W + 2, W - 2)
    body.add(rounded(lower, 3.0, axis="y"), "steel_black")
    well = cut(slab([(40, -36), (130, -36), (134, -66), (36, -66)], -20, 20), box(46, 124, -16, 16, -70, -30))
    body.add(well, "steel_black")
    guard = slab([(-34, -40), (34, -40), (30, -52), (14, -60), (-30, -60)], -5, 5)
    body.add(cut(guard, slab([(-30, -42), (28, -42), (12, -54), (-26, -54)], -6, 6)), "steel_black")
    grip = slab([(-24, -40), (-60, -40), (-88, -128), (-80, -134), (-54, -134), (-36, -78)], -15, 15)
    body.add(rounded(grip, 4.5, axis="y"), "polymer_dark")
    body.add(box(REC_R - 16, REC_R, -W, W, -100, 24), "rubber")                # recoil pad
    body.add(cyl((REC_R + 80, 0, -76), (REC_R + 80, 0, -150), 6.0), "steel_black")   # monopod, down from inside the butt
    body.add(box(REC_R + 70, REC_R + 90, -14, 14, -156, -150), "rubber")

    # ---- barrel and brake ----
    body.add(lathe([(REC_F, 16.0), (REC_F + 30, 16.0), (REC_F + 30, 14.0), (900, 13.0)]), "steel_black")
    clamp, legs = folded_bipod(REC_F + 40, -12, length=300, spread=22, leg_r=6.0)
    body.add(clamp, "steel_black").add(legs, "steel_black")

    muzzle = a.part("muzzle", budget=900)
    # The arrowhead brake: two side chambers, wide and flat.
    brake = slab_xy([(900, -16), (930, -42), (980, -42), (1010, -20), (1010, 20), (980, 42), (930, 42), (900, 16)], -16, 16)
    brake = cut(brake, box(912, 942, -44, -18, -12, 12))
    brake = cut(brake, box(912, 942, 18, 44, -12, 12))
    brake = cut(brake, box(956, 986, -44, -18, -12, 12))
    brake = cut(brake, box(956, 986, 18, 44, -12, 12))
    muzzle.add(rounded(brake, 2.0, axis="z"), "steel_black")

    # ---- moving parts ----
    mag = a.part("mag", budget=900)
    mag.add(rounded(box(48, 122, -15, 15, -36, -150), 3.0, axis="y"), "steel_black")
    mag.add(box(46, 124, -16, 16, -150, -158), "steel_dark")
    ext = a.part("mag_extended", budget=900)
    ext.add(rounded(box(48, 122, -15, 15, -36, -180), 3.0, axis="y"), "steel_black")

    ch = a.part("charging_handle", budget=400)
    ch.add(box(-20, 20, -W - 2, -W, 4, 14), "steel_black")
    ch.add(rounded(cyl((0, -W, 9), (0, -W - 30, 9), 6.0), 1.0), "steel_black")

    trig = a.part("trigger", budget=300)
    trig.add(slab([(-3, -40), (3, -40), (2, -48), (-2, -56), (-6, -58), (-5, -50)], -2.5, 2.5), "steel_black")

    for sd in (1, -1):
        body.add(grip_ridges(lambda z: -60 + (z + 40) * 0.32 + 5, lambda z: -36 - max(0.0, -78 - z) * 0.3 - 4,
                             [-86, -96, -106, -116, -126], sd * 15.0, side=sd), "polymer")
        body.add(screw_heads([(-300, 0), (-150, 0), (40, 10), (300, 10)], sd * W, side=sd, r=2.6), "steel")

    a.align = {"bore_y": 0, "rail_top": (RAIL_Z + 4.0) / 1000.0, "sight_y": 0.07, "hand_z": 0.18}
    return a
