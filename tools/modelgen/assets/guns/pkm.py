"""PKM (7.62x54R): belt-fed general purpose machine gun. Long stamped receiver with a hinged feed cover and its rear
sight, skeleton polymer stock, heavy fluted barrel with a folded carry handle and conical flash hider, gas tube under
the barrel, folded bipod, 100-round belt box hanging on the right. Real: overall 1173 mm, barrel 605 mm.

Frame: mm, +X muzzle, +Y left, +Z up, bore on the X axis, trigger blade at x = 0.
"""

from mg import *

W = 15.0
REC_R, REC_F = -170.0, 230.0
SIGHT = 58.0        # sight line above the bore: the front post's tip


def build():
    a = Asset("gun", "pkm", "assets/models/guns/pkm")
    body = a.part("body", budget=9000)

    # (Matched to a reference photo: a deeper receiver.)
    rec = slab([(REC_R, -42), (REC_F, -42), (REC_F, 18), (REC_R, 18)], -W, W)
    rec = cut(rounded(rec, 2.0, axis="x"), box(-20, 80, -W - 1, -W + 3, -24, -4))   # feed / ejection (right side)
    body.add(rec, "steel_black")
    cover = slab_yz([(-W + 1, 18), (W - 1, 18), (W - 2, 28), (-W + 2, 28)], REC_R + 20, 140)
    body.add(rounded(cover, 2.0, axis="x"), "steel_black")
    # Rear sight on the cover: a ladder base with a notch at the sight line.
    body.add(box(-60, -20, -8, 8, 28, 36), "steel_black")
    # (The leaf tops out at the sight line with an open notch: it used to stand 6 mm above the line with a slit.)
    body.add(cut(box(-48, -40, -8, 8, 36, SIGHT), box(-50, -38, -1.8, 1.8, SIGHT - 3, SIGHT + 1)), "steel_black")
    body.add(box(160, 230, -W - 3, -W, -8, 4), "steel_black")              # side mount rail (dovetail)
    guard = slab([(-30, -42), (34, -42), (30, -54), (14, -62), (-28, -62)], -4.5, 4.5)
    body.add(cut(guard, slab([(-26, -44), (28, -44), (12, -56), (-24, -56)], -5, 5)), "steel_black")
    grip = slab([(-22, -42), (-58, -42), (-88, -132), (-80, -138), (-52, -138), (-34, -84)], -15, 15)
    body.add(rounded(grip, 4.5, axis="y"), "polymer")

    # ---- skeleton stock ----
    frame = slab([(REC_R, 14), (-430, 10), (-450, 8), (-460, 8), (-460, -130), (-444, -132), (-370, -96),
                  (REC_R, -38)], -12, 12)
    frame = cut(frame, slab([(-200, 0), (-410, -6), (-432, -8), (-432, -104), (-380, -82), (-200, -18)], -14, 14))
    body.add(rounded(frame, 3.0, axis="y"), "polymer")
    body.add(box(-472, -460, -14, 14, -134, 12), "rubber")

    # ---- barrel, gas tube, carry handle folded to the left, front sight ----
    barrel = lathe([(REC_F, 14.0), (REC_F + 24, 14.0), (REC_F + 24, 11.0), (740, 10.0)])
    for k in range(4):
        barrel = cut(barrel, rot(box(REC_F + 60, 560, -2, 2, 9.5, 14), "x", k * 90))   # flutes
    body.add(barrel, "steel_black")
    body.add(tube(REC_F, 600, 7.0, z=-22.0), "steel_black")                 # gas tube under the barrel
    body.add(slab([(590, -34), (620, -34), (620, 10), (590, 10)], -10, 10), "steel_black")   # gas block
    body.add(box(300, 320, -14, 14, -6, 14), "steel_black")                 # carry handle collar
    body.add(rounded(box(250, 370, W, W + 22, -2, 8), 3.0, axis="x"), "wood_dark")   # the handle, folded flat
    body.add(box(690, 714, -8, 8, 10, 34), "steel_black")                   # front sight base
    for sd in (-1, 1):
        body.add(box(696, 708, sd * 6 - 1.4, sd * 6 + 1.4, 34, SIGHT - 1), "steel_black")   # ears
    body.add(cyl((702, 0, 34), (702, 0, SIGHT), 1.2), "steel_black")         # post: the sight line
    clamp, legs = folded_bipod(612, -36, length=300, spread=18)
    body.add(clamp, "steel_black").add(legs, "steel_black")

    muzzle = a.part("muzzle", budget=700)
    muzzle.add(cut(frustum((740, 0, 0), (790, 0, 0), 11.0, 15.0), cyl((738, 0, 0), (792, 0, 0), 6.0)), "steel_black")

    # ---- moving parts: the belt box and the cocking handle ----
    mag = a.part("mag", budget=900)
    mag.add(rounded(box(-10, 110, -W - 70, -W - 2, -42, -152), 3.0, axis="z"), "od_paint")   # 100-round box (right)
    mag.add(box(20, 80, -W - 72, -W, -32, -42), "steel_dark")               # its clip on the receiver
    mag.add(box(10, 100, -W - 4, -W, -30, -6), "brass")                     # the belt going in
    ext = a.part("mag_extended", budget=900)
    ext.add(rounded(box(-30, 130, -W - 90, -W - 2, -42, -182), 3.0, axis="z"), "od_paint")   # 200-round box

    ch = a.part("charging_handle", budget=400)
    ch.add(box(40, 70, -W - 2, -W, -16, -6), "steel_black")
    ch.add(rounded(cyl((55, -W, -11), (55, -W - 24, -11), 5.5), 1.0), "steel_black")

    trig = a.part("trigger", budget=300)
    trig.add(slab([(-3, -42), (3, -42), (2, -50), (-2, -58), (-6, -60), (-5, -52)], -2.5, 2.5), "steel_black")

    for sd in (1, -1):
        body.add(screw_heads([(-140, -10), (-90, -10), (100, -10), (200, -10)], sd * W, side=sd, r=2.0), "steel")

    a.align = {"bore_y": 0, "rail_top": 0.028, "sight_y": SIGHT / 1000.0, "hand_z": 0.30}
    return a
