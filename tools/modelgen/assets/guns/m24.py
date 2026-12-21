"""M24 SWS: round Remington 700 short action with a scope rail, heavy 24 in barrel, olive drab composite stock with
a high comb and vertical wrist, folded bipod under the forend, five-round box magazine (ten-round extended).
The scope is drawn by the game on the rail.

Frame: mm, +X muzzle, +Y left, +Z up, bore on the X axis, trigger blade at x = 0.
"""

from mg import *

REC_R, REC_F = -72.0, 150.0
REC_RAD = 17.0


def build():
    a = Asset("gun", "m24", "assets/models/guns/m24", wear=True)
    body = a.part("body", budget=9000)

    # ---- action ----
    rec = tube(REC_R, REC_F, REC_RAD)
    rec = cut(rec, box(-10, 66, -REC_RAD - 2, -4, -2, REC_RAD + 2))      # ejection port, right top
    body.add(rec, "steel_black")
    body.add(tube(REC_F - 10, REC_F + 20, 18.5), "steel_black")           # recoil lug / barrel shank
    body.add(picatinny(REC_R + 2, REC_F - 4, REC_RAD), "steel_black")     # one-piece scope base, top at 26.4 mm
    body.add(box(REC_R + 6, REC_F - 8, -9, 9, REC_RAD - 6, REC_RAD + 1), "steel_black")
    body.add(box(-4, 62, -REC_RAD + 4, -REC_RAD + 6, -1, 9), "steel")     # bolt body seen through the port

    # ---- stock (clean muted OD H-S Precision composite, no chunky checker texels) ----
    stock = slab([(REC_F + 180, -16), (REC_F + 190, -20), (REC_F + 190, -40), (REC_F + 150, -48), (60, -50),
                  (40, -48), (-24, -48), (-34, -74), (-40, -108), (-56, -114), (-80, -112), (-90, -72),
                  (-180, -78), (-300, -94), (-368, -108), (-380, -110), (-380, -6), (-220, -6), (-160, -10),
                  (REC_R - 4, -14), (REC_F + 40, -16)], -20, 20)
    stock = rounded(stock, 6.0, axis="y")
    stock = cut(stock, tube(REC_F, REC_F + 200, 15.5))                    # barrel channel (free floated)
    body.add(stock, "polymer_od")
    body.add(box(-392, -380, -21, 21, -112, -4), "rubber")                # recoil pad
    # Subtle palm-swell grip bands on wrist & clean recessed forend gripping flats.
    for sd in (1, -1):
        y0, y1 = sorted((sd * 19.6, sd * 20.8))
        body.add(bevel(box(195, 325, y0, y1, -38, -20), 0.7, axis="x"), "polymer_od")
        body.add(pin_heads([(-300, -20), (-260, -20)], sd * 20.0, side=sd, r=2.6, h=0.7), "steel_dark", tol=0.35, ang=0.7)
    for k in range(3):
        body.add(box(-50 - k * 8, -46 - k * 8, -20.5, 20.5, -92 + k * 2, -56), "polymer_od")
    # Bottom metal trigger guard & action screws.
    guard = slab([(-28, -44), (44, -44), (40, -54), (24, -64), (-20, -64), (-30, -54)], -5, 5)
    guard = cut(guard, slab([(-24, -44), (36, -44), (22, -58), (-18, -58)], -6, 6))
    body.add(guard, "steel_black")
    body.add(swivel(-320, -92), "steel")
    body.add(swivel(REC_F + 140, -48), "steel")

    # ---- barrel ----
    body.add(lathe([(REC_F + 20, 14.5), (REC_F + 80, 14.0), (720, 11.0), (726, 10.0)]), "steel_black")
    body.add(tube(724, 727, 6.0), "steel_dark")                           # crown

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
    mag.add(rounded(box(12, 84, -11, 11, -44, -70), 2.0, axis="y"), "steel_black")
    mag.add(ridges(20, 76, -66, -48, 11.0, 2, side=1, h=0.7, t=2.0, along="x"), "steel_dark")
    mag.add(ridges(20, 76, -66, -48, -11.0, 2, side=-1, h=0.7, t=2.0, along="x"), "steel_dark")
    mag.add(box(10, 86, -12, 12, -70, -76), "polymer_dark")
    ext = a.part("mag_extended", budget=900)
    ext.add(rounded(box(12, 84, -11, 11, -44, -104), 2.0, axis="y"), "steel_black")
    ext.add(ridges(20, 76, -98, -52, 11.0, 3, side=1, h=0.7, t=2.0, along="x"), "steel_dark")
    ext.add(ridges(20, 76, -98, -52, -11.0, 3, side=-1, h=0.7, t=2.0, along="x"), "steel_dark")
    ext.add(box(10, 86, -12, 12, -104, -110), "polymer_dark")

    # ---- extra detail ----
    body.add(tube(704, 727, 11.8), "steel_dark")
    body.add(ring_marks(706, 724, 12.2, 3, width=1.6), "steel_black")
    body.add(cyl((-74, 0, 6), (-88, 0, 6), 3.2), "steel_bright")

    a.align = {"bore_y": 0, "rail_top": 0.0264, "sight_y": 0.058, "rail_z0": 0.19, "rail_z1": 0.33, "rail_side": 0.02, "rail_under": -0.048}
    return a
