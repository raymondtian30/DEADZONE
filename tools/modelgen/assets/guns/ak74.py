"""AK-74: stamped receiver with a ribbed dust cover, laminated wood stock and handguards, gas tube over the barrel,
two-chamber muzzle brake, curved 30-round plum magazine (45-round RPK-74 one as the extended magazine).

Frame: mm, +X muzzle, +Y left, +Z up, bore on the X axis, trigger blade at x = 0.
"""

from mg import *

W = 12.5            # receiver half width
REC_R, REC_F = -112.0, 132.0


def build():
    a = Asset("gun", "ak74", "assets/models/guns/ak74", wear=True)
    body = a.part("body", budget=9000)

    # ---- stamped receiver with magwell dimples, trunnion rivets & ribbed dust cover ----
    rec = slab([(REC_R, -38), (REC_F, -38), (REC_F, 12), (REC_R, 12)], -W, W)
    rec = bevel(rounded(rec, 2.0, axis="x"), 0.8, axis="y")
    rec = cut(rec, box(10, 100, -W - 1, -W + 2, -2, 10))                  # ejection port
    for sd in (1, -1):                                                     # magwell stamping dimples
        y0, y1 = sorted((sd * (W - 1.3), sd * (W + 1.5)))
        rec = cut(rec, box(52, 74, y0, y1, -20, -10))
    body.add(rec, "steel_black")
    cover = slab_yz([(-W + 0.5, 10), (W - 0.5, 10), (W - 0.5, 15), (W - 3, 21), (-W + 3, 21), (-W + 0.5, 15)],
                    REC_R - 4, 112)
    cover = rounded(cover, 2.0, axis="x")
    for k in range(5):
        cover = cut(cover, box(REC_R + 12 + k * 24, REC_R + 18 + k * 24, -W - 1, W + 1, 19.3, 23))
    body.add(cover, "steel_black")
    body.add(box(REC_R - 9, REC_R - 2, -4, 4, 2, 10), "steel_dark")        # recoil-spring button
    # Safety selector lever (right side) with finger shelf and fire-mode notches.
    body.add(bevel(box(-12, 72, -W - 1.7, -W, -4, 7), 0.5, axis="y"), "steel_black")
    body.add(slab([(-14, -4), (2, -4), (-2, -14), (-16, -14)], -W - 1.7, -W), "steel_black")
    body.add(box(44, 74, -W - 2.6, -W - 1.5, -6, -3), "steel_dark")        # selector finger tab
    # Left-side dovetail optic rail with relief cut.
    rail_l = box(-20, 92, W, W + 2.2, -26, -14)
    rail_l = cut(rail_l, box(8, 62, W + 1.0, W + 3.0, -23, -17))
    body.add(rail_l, "steel_dark")
    # Front & rear trunnion rivet pattern + trigger/hammer axis pins.
    for sd in (1, -1):
        body.add(pin_heads([(-100, -10), (-90, -26), (-74, -10),
                            (104, -2), (116, -2), (110, -24), (122, -24)],
                           sd * W, side=sd, r=1.8, h=0.8), "steel", tol=0.35, ang=0.7)
        body.add(pin_heads([(-60, -22), (-2, -22), (46, -22), (108, -22)],
                           sd * W, side=sd, r=2.0, h=0.8), "steel", tol=0.35, ang=0.7)
    # Rear sight block, graduated leaf & slider.
    rs = slab([(REC_F - 8, 0), (REC_F + 30, 0), (REC_F + 30, 20), (REC_F + 4, 28), (REC_F - 8, 28)], -9, 9)
    body.add(bevel(rounded(rs, 2.0, axis="y"), 0.8, axis="x"), "steel_black")
    body.add(box(REC_F - 6, REC_F + 22, -6, 6, 28, 33), "steel_black")
    body.add(cut(box(REC_F - 6.5, REC_F - 1.5, -6.5, 6.5, 33, 48), box(REC_F - 8, REC_F, -1.6, 1.6, 41, 50)),
             "steel_black")                                                    # notch plate, notch down to 41 mm

    # Trigger guard and magazine catch.
    guard = slab([(-24, -30), (40, -30), (36, -36), (24, -46), (-18, -46), (-26, -40)], -4, 4)
    guard = cut(guard, slab([(-20, -30), (30, -30), (20, -42), (-16, -42)], -5, 5))
    body.add(guard, "steel_black")
    body.add(box(36, 44, -5, 5, -36, -28), "steel_black")

    # Plum pistol grip with ferrule collar.
    grip = slab([(-12, -28), (-46, -28), (-80, -112), (-74, -118), (-48, -118), (-24, -60)], -14, 14)
    body.add(rounded(grip, 4.5, axis="y"), "plum")
    body.add(box(-46, -12, -14.5, 14.5, -31, -27), "steel_black")

    # ---- buttstock (warm satin wood) ----
    profile = [(REC_R + 4, 8), (REC_R - 22, 6), (-200, 0), (-300, -6), (-370, -10), (-382, -12), (-388, -18),
               (-388, -126), (-380, -130), (-352, -126), (-300, -110), (-250, -94), (-200, -78), (-160, -62),
               (REC_R - 26, -44), (REC_R + 4, -38)]
    stock = rounded(slab(profile, -16, 16), 6.0, axis="y")
    for sd in (1, -1):                                                       # lightening grooves along each side
        groove = slab([(-340, -46), (-182, -36), (-178, -46), (-336, -64)], 13.5 if sd > 0 else -17,
                      17 if sd > 0 else -13.5)
        stock = cut(stock, groove)
    body.add(stock, "wood")
    plate = slab([(-388, -16), (-396, -19), (-396, -130), (-388, -128)], -17, 17)
    body.add(rounded(plate, 2.0, axis="y"), "steel_black")
    body.add(box(-397, -395, -8, 8, -100, -50), "steel")                     # trap door
    body.add(swivel(-300, -112), "steel")

    # ---- barrel, gas system, vented handguards ----
    body.add(lathe([(REC_F, 12), (REC_F + 22, 12), (REC_F + 22, 8.0), (520, 8.0)]), "steel_black")
    body.add(tube(152, 350, 9.0, z=22.0), "steel_black")                     # gas tube
    body.add(bevel(slab([(330, -8), (352, -8), (352, 30), (330, 30)], -10, 10), 0.8, axis="y"), "steel_black")
    upper_hg = slab_yz([(-14, 15), (14, 15), (14, 26), (9, 33), (-9, 33), (-14, 26)], 152, 292)
    body.add(rounded(upper_hg, 3.0, axis="x"), "wood")
    lower_hg = slab_yz([(-17, 12), (17, 12), (19, -6), (13, -22), (-13, -22), (-19, -6)], 146, 304)
    lower_hg = rounded(lower_hg, 4.0, axis="x")
    for k in range(3):
        lower_hg = cut(lower_hg, box(176 + k * 30, 190 + k * 30, -21, 21, -12, 0))   # side cooling vents
    body.add(lower_hg, "wood")
    body.add(tube(140, 152, 18), "steel_black")                              # handguard retainer
    body.add(tube(300, 312, 16), "steel_black")
    body.add(tube(300, 516, 3.0, z=-14.0), "steel")                          # cleaning rod
    # Front sight base with ears (post strictly at 48 mm).
    fsb = slab([(440, -14), (480, -14), (478, 10), (470, 32), (450, 32), (442, 10)], -9, 9)
    body.add(bevel(fsb, 0.7, axis="y"), "steel_black")
    for side in (-1, 1):
        body.add(box(454, 466, side * 6 - 1.6, side * 6 + 1.6, 30, 47.5), "steel_black")
    body.add(cyl((460, 0, 30), (460, 0, 48), 1.2), "steel_black")
    body.add(tube(440, 480, 11.0), "steel_black")
    body.add(box(486, 500, -6, 6, -16, -8), "steel_black")                  # bayonet lug

    muzzle = a.part("muzzle", budget=800)
    muzzle.add(ak_brake(520, length=54.0), "steel_black")

    # ---- moving parts ----
    mag = a.part("mag", budget=1500)
    mb, ribs, plate = curved_mag(84, 32, -26, 160, 12.0, 58, ribs=3, rib_h=1.0, vertical_ribs=True)
    mag.add(mb, "plum").add(ribs, "plum").add(plate, "steel_black")
    ext = a.part("mag_extended", budget=1500)
    eb, eribs, eplate = curved_mag(84, 32, -26, 220, 12.0, 92, ribs=4, rib_h=1.0, vertical_ribs=True)
    ext.add(eb, "plum").add(eribs, "plum").add(eplate, "steel_black")

    ch = a.part("charging_handle", budget=700)
    ch.add(box(14, 112, -W - 1.2, -W + 1, 2, 8), "steel_dark")
    ch.add(cyl((104, -W, 5), (104, -W - 18, 5), 3.5), "steel_black")
    ch.add(sphere((104, -W - 19, 5), 5.5), "steel_black")

    trig = a.part("trigger", budget=300)
    trig.add(slab([(-1, -28), (5, -28), (4, -34), (0, -42), (-4, -46), (-3, -38)], -2.5, 2.5), "steel_black")

    # ---- extra detail ----
    body.add(ring_marks(200, 266, 10.6, 2, z=22.0, width=5.0), "steel_black")
    body.add(sphere((516, 0, -14), 3.9), "steel")
    for sd in (1, -1):
        body.add(grip_ridges(lambda z: -46 + (z + 28) * 0.405 + 5, lambda z: -24 + (z + 60) * 0.414 - 4,
                             [-66, -74, -82, -90, -98, -106], sd * 14.0, side=sd), "plum")
        body.add(screw_heads([(-70, -4), (60, -4)], sd * W, side=sd, r=1.8), "steel", tol=0.35, ang=0.7)
    body.add(box(REC_F + 4, REC_F + 24, -3, 3, 33, 38), "steel_black")              # rear sight leaf slider
    body.add(ring_marks(444, 476, 11.7, 3, width=2.0), "steel_black")

    a.align = {"bore_y": 0, "rail_top": 0.021, "sight_y": 0.048, "rail_z0": 0.146, "rail_z1": 0.304, "rail_side": 0.019, "rail_under": -0.022}
    return a
