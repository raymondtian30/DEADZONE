"""RPK: the AK's light machine gun. Heavier, longer 590 mm barrel with its front sight far out, a folded bipod, the
club-foot wooden stock, and a 75-round drum (a 40-round box as the alternative). Real: overall 1040 mm.

Frame: mm, +X muzzle, +Y left, +Z up, bore on the X axis, trigger blade at x = 0.
"""

from mg import *

W = 12.5            # receiver half width
REC_R, REC_F = -112.0, 132.0


def build():
    a = Asset("gun", "rpk", "assets/models/guns/rpk")
    body = a.part("body", budget=9000)

    # ---- receiver ----
    rec = slab([(REC_R, -38), (REC_F, -38), (REC_F, 12), (REC_R, 12)], -W, W)
    rec = rounded(rec, 2.0, axis="x")
    rec = cut(rec, box(10, 100, -W - 1, -W + 2, -2, 10))                  # ejection port
    body.add(rec, "steel_black")
    cover = slab_yz([(-W + 0.5, 10), (W - 0.5, 10), (W - 0.5, 15), (W - 3, 21), (-W + 3, 21), (-W + 0.5, 15)],
                    REC_R - 4, 112)
    cover = rounded(cover, 2.0, axis="x")
    for k in range(4):
        cover = cut(cover, box(REC_R + 12 + k * 7, REC_R + 15 + k * 7, -W - 1, W + 1, 19.5, 23))   # rear ribs
    body.add(cover, "steel_black")
    body.add(box(-10, 70, -W - 1.6, -W, -4, 7), "steel_black")              # safety lever (right side)
    body.add(slab([(-14, -4), (2, -4), (-2, -14), (-16, -14)], -W - 1.6, -W), "steel_black")
    body.add(box(-12, 92, W, W + 0.8, -26, -18), "steel_black")              # side stiffening rail
    for x in (-60, -2, 46, 108):
        body.add(cyl((x, -W - 1, -22), (x, W + 1, -22), 2.0), "steel")      # rivets and pins
    # Rear sight block and leaf.
    rs = slab([(REC_F - 8, 0), (REC_F + 30, 0), (REC_F + 30, 20), (REC_F + 4, 28), (REC_F - 8, 28)], -9, 9)
    body.add(rounded(rs, 2.0, axis="y"), "steel_black")
    body.add(box(REC_F - 6, REC_F + 22, -6, 6, 28, 33), "steel_black")       # leaf
    body.add(cut(box(REC_F - 6.5, REC_F - 1.5, -6.5, 6.5, 33, 48), box(REC_F - 8, REC_F, -1.6, 1.6, 41, 50)),
             "steel_black")                                                    # notch plate, notch down to 41 mm

    # Trigger guard and magazine catch.
    guard = slab([(-24, -30), (40, -30), (36, -36), (24, -46), (-18, -46), (-26, -40)], -4, 4)
    guard = cut(guard, slab([(-20, -30), (30, -30), (20, -42), (-16, -42)], -5, 5))
    body.add(guard, "steel_black")
    body.add(box(36, 44, -5, 5, -36, -28), "steel_black")

    # Pistol grip.
    grip = slab([(-12, -28), (-46, -28), (-80, -112), (-74, -118), (-48, -118), (-24, -60)], -14, 14)
    body.add(rounded(grip, 4.5, axis="y"), "bakelite")

    # ---- buttstock ----
    # The fixed laminated-wood AK-74 stock: a slim wrist from the receiver tang, the comb falling about 40 mm below the
    # bore by the heel (the AK's characteristic drop; the old one was a near-level plank), a slightly hollow belly down
    # to a tall butt (about 115 mm), the lightening groove along each side, and a steel butt plate with a trap door.
    # (Matched to reference photos: the comb runs almost level with the receiver; the butt is about 110 mm tall.)
    profile = [(REC_R + 4, 8), (REC_R - 22, 6), (-200, 0), (-300, -6), (-370, -10), (-382, -12), (-388, -18),
               (-388, -126), (-380, -130), (-352, -126), (-300, -110), (-250, -94), (-200, -78), (-160, -62),
               (REC_R - 26, -44), (REC_R + 4, -38)]
    stock = rounded(slab(profile, -16, 16), 6.0, axis="y")
    body.add(stock, "wood_dark")
    plate = slab([(-388, -16), (-396, -19), (-396, -130), (-388, -128)], -17, 17)
    body.add(rounded(plate, 2.0, axis="y"), "steel_black")                   # butt plate
    body.add(box(-397, -395, -8, 8, -100, -50), "steel")                     # its trap door
    body.add(swivel(-300, -110), "steel")

    # ---- barrel, gas system, handguards ----
    body.add(lathe([(REC_F, 12.5), (REC_F + 22, 12.5), (REC_F + 22, 10.0), (700, 9.0)]), "steel_black")
    body.add(tube(152, 350, 9.0, z=22.0), "steel_black")                     # gas tube
    body.add(slab([(330, -8), (352, -8), (352, 30), (330, 30)], -10, 10), "steel_black")   # gas block
    upper_hg = slab_yz([(-14, 15), (14, 15), (14, 26), (9, 33), (-9, 33), (-14, 26)], 152, 292)
    body.add(rounded(upper_hg, 3.0, axis="x"), "wood_dark")
    lower_hg = slab_yz([(-17, 12), (17, 12), (19, -6), (13, -22), (-13, -22), (-19, -6)], 146, 304)
    lower_hg = rounded(lower_hg, 4.0, axis="x")
    for k in range(3):
        lower_hg = cut(lower_hg, box(176 + k * 30, 190 + k * 30, -21, 21, -12, 0))   # finger grooves
    body.add(lower_hg, "wood_dark")
    body.add(tube(140, 152, 18), "steel_black")                              # handguard retainer
    body.add(tube(300, 312, 16), "steel_black")
    body.add(tube(300, 560, 3.0, z=-14.0), "steel")                          # cleaning rod
    # Front sight base with its ears.
    fsb = slab([(620, -14), (660, -14), (658, 10), (650, 32), (630, 32), (622, 10)], -9, 9)
    body.add(fsb, "steel_black")
    for side in (-1, 1):
        body.add(box(634, 646, side * 6 - 1.6, side * 6 + 1.6, 30, 47.5), "steel_black")   # ears, just under the post
    body.add(cyl((640, 0, 30), (640, 0, 48), 1.2), "steel_black")           # front post: sight line 48 mm
    body.add(tube(620, 660, 11.0), "steel_black")
    clamp, legs = folded_bipod(560, -12, length=230, spread=16)
    body.add(clamp, "steel_black").add(legs, "steel_black")                    # bipod, folded

    muzzle = a.part("muzzle", budget=800)
    muzzle.add(cut(tube(700, 730, 10.0), cyl((698, 0, 0), (732, 0, 0), 4.2)), "steel_black")   # thread cap

    # ---- moving parts ----
    mag = a.part("mag", budget=1400)
    # The 75-round drum: a feed tower into the well and a fat disc under it.
    mag.add(rounded(box(36, 82, -12, 12, -26, -70), 2.0, axis="y"), "steel_dark")
    drum = cyl((58, -38, -118), (58, 38, -118), 62.0)
    drum = cut(drum, cyl((58, -40, -118), (58, -30, -118), 18.0))
    mag.add(drum, "steel_dark")
    mag.add(cyl((58, -39, -118), (58, 39, -118), 14.0), "steel")           # winding key hub
    ext = a.part("mag_extended", budget=1400)
    eb, eribs, eplate = curved_mag(86, 32, -26, 205, 12.5, 96, ribs=4)
    ext.add(eb, "steel_dark").add(eribs, "steel_dark").add(eplate, "steel_dark")

    ch = a.part("charging_handle", budget=700)
    ch.add(box(14, 112, -W - 1.2, -W + 1, 2, 8), "steel_black")             # carrier showing through the port
    ch.add(cyl((104, -W, 5), (104, -W - 18, 5), 3.5), "steel_black")
    ch.add(sphere((104, -W - 19, 5), 5.5), "steel_black")

    trig = a.part("trigger", budget=300)
    trig.add(slab([(-1, -28), (5, -28), (4, -34), (0, -42), (-4, -46), (-3, -38)], -2.5, 2.5), "steel_black")

    # ---- extra detail ----

    # Gas tube clamps, cleaning rod knob, stock and grip texture, receiver screws.
    body.add(ring_marks(200, 266, 10.6, 2, z=22.0, width=5.0), "steel_black")
    body.add(sphere((560, 0, -14), 3.9), "steel")
    for sd in (1, -1):
        body.add(grip_ridges(lambda z: -46 + (z + 28) * 0.405 + 5, lambda z: -24 + (z + 60) * 0.414 - 4,
                             [-66, -74, -82, -90, -98, -106], sd * 14.0, side=sd), "bakelite")
        body.add(screw_heads([(-70, -4), (60, -4)], sd * W, side=sd, r=1.8), "steel")
    body.add(box(REC_F + 4, REC_F + 24, -3, 3, 33, 38), "steel_black")              # rear sight leaf slider
    body.add(ring_marks(624, 656, 11.7, 3, width=2.0), "steel_black")

    a.align = {"bore_y": 0, "rail_top": 0.021, "sight_y": 0.048, "rail_z0": 0.146, "rail_z1": 0.304, "rail_side": 0.019, "rail_under": -0.022}
    return a
