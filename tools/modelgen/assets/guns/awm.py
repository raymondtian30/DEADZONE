"""Accuracy International AWM (.338 Lapua): long action on an aluminium chassis inside a green thumbhole stock with
an adjustable cheek piece, 27 in fluted barrel with a big muzzle brake, folded bipod, five-round .338 magazine.
The scope is drawn by the game on the rail. Real: overall 1230 mm, barrel 686 mm.

Frame: mm, +X muzzle, +Y left, +Z up, bore on the X axis, trigger blade at x = 0.
"""

from mg import *

REC_R, REC_F = -96.0, 168.0
REC_RAD = 17.0


def build():
    a = Asset("gun", "awm", "assets/models/guns/awm")
    body = a.part("body", budget=9000)

    # ---- action ----
    rec = tube(REC_R, REC_F, REC_RAD)
    rec = cut(rec, box(-10, 66, -REC_RAD - 2, -4, -2, REC_RAD + 2))      # ejection port, right top
    body.add(rec, "steel_black")
    body.add(tube(REC_F - 10, REC_F + 20, 18.5), "steel_black")           # recoil lug / barrel shank
    body.add(picatinny(REC_R + 2, REC_F - 4, REC_RAD), "steel_black")    # one-piece scope base, top at 26 mm
    body.add(box(REC_R + 6, REC_F - 8, -9, 9, REC_RAD - 6, REC_RAD + 1), "steel_black")
    body.add(box(-4, 62, -REC_RAD + 4, -REC_RAD + 6, -1, 9), "steel")    # bolt body seen through the port

    # ---- stock ----
    # (Matched to a reference photo: the action and barrel sit on the stock; a deep butt with a tall cheek piece, a
    # thumbhole behind the grip, a 14 in length of pull.)
    stock = slab([(REC_F + 180, -16), (REC_F + 190, -20), (REC_F + 190, -42), (REC_F + 150, -50), (60, -52),
                  (40, -50), (-24, -50), (-34, -78), (-40, -116), (-56, -122), (-90, -120), (-130, -96),
                  (-250, -100), (-360, -120), (-372, -128), (-390, -128), (-390, -4), (-230, -4), (-160, -10),
                  (REC_R - 4, -14), (REC_F + 40, -16)], -20, 20)
    stock = rounded(stock, 6.0, axis="y")
    stock = cut(stock, tube(REC_F, REC_F + 200, 15.5))                    # barrel channel (free floated)
    stock = cut(stock, slab([(-66, -44), (-150, -40), (-170, -70), (-150, -96), (-80, -98), (-62, -74)], -22, 22))   # thumbhole
    body.add(stock, "polymer_od")
    body.add(box(-360, -200, -18, 18, -6, 12), "polymer_od")               # adjustable cheek piece
    body.add(cyl((-260, -19, 4), (-260, 19, 4), 4.0), "steel")            # its lock
    body.add(box(-402, -390, -21, 21, -130, -2), "rubber")                # recoil pad
    for k in range(4):
        body.add(box(-50 - k * 7, -46 - k * 7, -20.6, 20.6, -108 + k * 2, -64), "polymer_od")   # wrist stipple ribs
    guard = slab([(-28, -44), (44, -44), (40, -54), (24, -64), (-20, -64), (-30, -54)], -5, 5)
    guard = cut(guard, slab([(-24, -44), (36, -44), (22, -58), (-18, -58)], -6, 6))
    body.add(guard, "steel_black")
    body.add(swivel(-330, -116), "steel")
    body.add(swivel(REC_F + 140, -48), "steel")

    # ---- barrel ----
    barrel = lathe([(REC_F + 20, 15.0), (REC_F + 80, 14.5), (760, 12.0), (766, 11.0)])
    for k in range(6):                                                     # flutes
        barrel = cut(barrel, rot(box(REC_F + 120, 560, -2, 2, 11.0, 16), "x", k * 60))
    body.add(barrel, "steel_black")

    clamp, legs = folded_bipod(REC_F + 130, -46, length=210, spread=16)
    body.add(clamp, "steel_black").add(legs, "steel_black")

    # ---- moving parts ----
    bolt = a.part("bolt", budget=900)
    bolt.add(tube(REC_R - 26, REC_R + 2, 12.5), "steel_black")            # bolt shroud
    bolt.add(cyl((-44, -6, 4), (-50, -50, -16), 4.0), "steel_black")      # handle, swept down
    bolt.add(sphere((-51, -52, -17), 9.0), "polymer_dark")                # tactical knob
    trig = a.part("trigger", budget=300)
    trig.add(slab([(4, -44), (10, -44), (8, -52), (4, -60), (0, -62), (1, -54)], -2.5, 2.5), "steel")
    mag = a.part("mag", budget=900)
    mag.add(rounded(box(10, 100, -12, 12, -44, -80), 2.0, axis="y"), "steel_black")
    mag.add(box(8, 102, -13, 13, -80, -86), "polymer_dark")
    ext = a.part("mag_extended", budget=900)
    ext.add(rounded(box(12, 84, -11, 11, -44, -104), 2.0, axis="y"), "steel_black")
    ext.add(box(10, 86, -12, 12, -104, -110), "polymer_dark")

    # ---- extra detail ----

    # Stock screws, forend stipple, barrel thread protector, cocking indicator.
    for sd in (1, -1):
        body.add(screw_heads([(-320, -30), (-290, -30), (-260, -30)], sd * 20.0, side=sd, r=2.4), "steel")
        body.add(checker(200, 330, -42, -12, sd * 20.0, side=sd, nx=9, nz=4), "polymer_od")
        body.add(checker(-56, -38, -100, -64, sd * 20.0, side=sd, nx=3, nz=4), "polymer_od")
    brake = tube(766, 836, 15.0, rin=5.0)
    for k in range(4):
        brake = cut(brake, box(776 + k * 14, 784 + k * 14, -18, 18, -9, 9))   # side ports
    body.add(brake, "steel_black")
    body.add(cyl((-74, 0, 6), (-88, 0, 6), 3.2), "steel_bright")

    a.align = {"bore_y": 0, "rail_top": 0.0264, "sight_y": 0.058, "rail_z0": 0.21, "rail_z1": 0.35, "rail_side": 0.02, "rail_under": -0.048}
    return a
