"""SVD Dragunov (7.62x54R): long AK-like receiver, skeleton wooden thumbhole stock with a cheek rest, slim ribbed
wooden handguard, long 620 mm barrel with a slotted flash hider, 10-round magazine. The PSO-1 scope is drawn by the
game on the receiver's mount. Real: overall 1225 mm, barrel 620 mm.

Frame: mm, +X muzzle, +Y left, +Z up, bore on the X axis, trigger blade at x = 0.
"""

from mg import *

W = 12.5            # receiver half width
REC_R, REC_F = -112.0, 132.0


def build():
    a = Asset("gun", "svd", "assets/models/guns/svd")
    body = a.part("body", budget=9000)

    # ---- receiver ----
    rec = slab([(REC_R, -30), (REC_F, -30), (REC_F, 12), (REC_R, 12)], -W, W)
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
    body.add(picatinny(REC_R + 20, REC_F - 10, 21.0, height=7.0), "steel_black")   # the scope mount (as a rail)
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
    # Skeleton thumbhole stock: the comb, the open frame and the grip in one piece of wood.
    profile = [(REC_R + 4, 10), (-200, 6), (-380, -10), (-396, -16), (-396, -150), (-380, -152), (-250, -110),
               (-150, -74), (REC_R - 20, -40), (REC_R + 4, -30)]
    stock = rounded(slab(profile, -15, 15), 5.0, axis="y")
    stock = cut(stock, slab([(-190, -14), (-350, -24), (-354, -110), (-270, -96), (-170, -50)], -17, 17))   # the frame's hole
    body.add(stock, "wood_dark")
    body.add(box(-340, -220, -16, 16, 6, 18), "polymer_dark")             # cheek rest
    plate = slab([(-396, -14), (-404, -16), (-404, -154), (-396, -152)], -16, 16)
    body.add(rounded(plate, 2.0, axis="y"), "steel_black")                   # butt plate
    body.add(swivel(-300, -130), "steel")

    # ---- barrel, gas system, handguards ----
    body.add(lathe([(REC_F, 12), (REC_F + 22, 12), (REC_F + 22, 8.0), (720, 7.4)]), "steel_black")
    body.add(tube(152, 420, 9.0, z=22.0), "steel_black")                     # gas tube
    body.add(slab([(400, -8), (424, -8), (424, 30), (400, 30)], -10, 10), "steel_black")   # gas block
    upper_hg = slab_yz([(-14, 15), (14, 15), (14, 26), (9, 33), (-9, 33), (-14, 26)], 152, 360)
    body.add(rounded(upper_hg, 3.0, axis="x"), "wood_dark")
    lower_hg = slab_yz([(-16, 12), (16, 12), (17, -6), (12, -20), (-12, -20), (-17, -6)], 146, 372)
    lower_hg = rounded(lower_hg, 4.0, axis="x")
    for k in range(6):
        lower_hg = cut(lower_hg, box(166 + k * 34, 172 + k * 34, -21, 21, -14, 8))   # vent slots
    body.add(lower_hg, "wood_dark")
    body.add(tube(140, 152, 18), "steel_black")                              # handguard retainer
    body.add(tube(368, 380, 15), "steel_black")
        # Front sight base with its ears.
    fsb = slab([(640, -12), (680, -12), (678, 10), (670, 32), (650, 32), (642, 10)], -9, 9)
    body.add(fsb, "steel_black")
    for side in (-1, 1):
        body.add(box(654, 666, side * 6 - 1.6, side * 6 + 1.6, 30, 47.5), "steel_black")   # ears, just under the post
    body.add(cyl((660, 0, 30), (660, 0, 48), 1.2), "steel_black")           # front post: sight line 48 mm
    body.add(tube(640, 680, 10.0), "steel_black")
    body.add(box(690, 704, -6, 6, -16, -8), "steel_black")                  # bayonet lug

    muzzle = a.part("muzzle", budget=800)
    hider = tube(720, 790, 11.0, rin=5.0)
    for deg in (0, 72, 144, 216, 288):                                      # five long slots
        hider = cut(hider, rot(box(736, 786, -1.6, 1.6, 4, 14), "x", deg))
    muzzle.add(hider, "steel_black")

    # ---- moving parts ----
    mag = a.part("mag", budget=1400)
    mb, ribs, plate = curved_mag(92, 30, -26, 96, 13.0, 14, ribs=2)   # the short 10-round box
    mag.add(mb, "steel_dark").add(ribs, "steel_dark").add(plate, "steel_dark")
    ext = a.part("mag_extended", budget=1400)
    eb, eribs, eplate = curved_mag(92, 30, -26, 136, 13.0, 22, ribs=3)
    ext.add(eb, "steel_dark").add(eribs, "steel_dark").add(eplate, "steel_dark")

    ch = a.part("charging_handle", budget=700)
    ch.add(box(14, 112, -W - 1.2, -W + 1, 2, 8), "steel_black")             # carrier showing through the port
    ch.add(cyl((104, -W, 5), (104, -W - 18, 5), 3.5), "steel_black")
    ch.add(sphere((104, -W - 19, 5), 5.5), "steel_black")

    trig = a.part("trigger", budget=300)
    trig.add(slab([(-1, -28), (5, -28), (4, -34), (0, -42), (-4, -46), (-3, -38)], -2.5, 2.5), "steel_black")

    # ---- extra detail ----

    # Gas tube clamps, cleaning rod knob, stock and grip texture, receiver screws.
    body.add(ring_marks(220, 340, 10.6, 2, z=22.0, width=5.0), "steel_black")
    for sd in (1, -1):
        body.add(grip_ridges(lambda z: -46 + (z + 28) * 0.405 + 5, lambda z: -24 + (z + 60) * 0.414 - 4,
                             [-66, -74, -82, -90, -98, -106], sd * 14.0, side=sd), "bakelite")
        body.add(screw_heads([(-70, -4), (60, -4)], sd * W, side=sd, r=1.8), "steel")
    body.add(box(REC_F + 4, REC_F + 24, -3, 3, 33, 38), "steel_black")              # rear sight leaf slider
    body.add(ring_marks(644, 676, 10.7, 3, width=2.0), "steel_black")

    a.align = {"bore_y": 0, "rail_top": 0.028, "sight_y": 0.048, "rail_z0": 0.146, "rail_z1": 0.372, "rail_side": 0.019, "rail_under": -0.022}
    return a
