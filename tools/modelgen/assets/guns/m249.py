"""M249 light machine gun: stamped box receiver with the feed cover and its top rail, fixed polymer stock, barrel with
a carry handle, gas tube under the barrel, handguard, bipod folded back under it, 200-round box (a bigger box as
the extended magazine).

Frame: mm, +X muzzle, +Y left, +Z up, bore on the X axis, trigger blade at x = 0.
"""

from mg import *

REC_R, REC_F = -64.0, 232.0
W = 22.0


def build():
    a = Asset("gun", "m249", "assets/models/guns/m249")
    body = a.part("body", budget=10000)

    # ---- receiver and feed cover ----
    # (Matched to a reference photo: a deep receiver, about a fifth as tall as the gun is long with the grip.)
    rec = slab([(REC_R, -54), (REC_F, -54), (REC_F, 24), (REC_R, 24)], -W, W)
    rec = rounded(rec, 3.0, axis="x")
    rec = cut(rec, box(40, 130, -W - 1, -W + 3, -46, -24))                # ejection port, right underside
    body.add(rec, "steel_black")
    cover = slab([(-50, 24), (150, 24), (150, 34), (130, 40), (-36, 40), (-50, 34)], -W + 1, W - 1)
    body.add(rounded(cover, 3.0, axis="y"), "steel_black")
    body.add(picatinny(-30, 146, 40), "steel_black")                      # top rail, top at 49 mm
    body.add(box(-48, -36, -W - 2, W + 2, 26, 36), "steel_black")         # cover latch
    for x in (-40, 30, 120, 200):
        body.add(cyl((x, -W - 1.2, -30), (x, W + 1.2, -30), 2.4), "steel")
    body.add(box(150, 210, W, W + 18, -18, 18), "steel_black")            # feed tray (left)
    body.add(box(60, 150, -W - 2, -W, 0, 14), "steel_black")              # charging rail (right)
    # Rear sight on the cover.
    body.add(box(-28, -12, -8, 8, 49, 60), "steel_black")
    body.add(cut(box(-24, -16, -6, 6, 60, 64), box(-26, -14, -1.2, 1.2, 61, 66)), "steel_black")

    guard = slab([(-30, -54), (38, -54), (34, -64), (20, -74), (-24, -74), (-34, -64)], -5, 5)
    guard = cut(guard, slab([(-26, -54), (30, -54), (18, -68), (-20, -68)], -6, 6))
    body.add(guard, "steel_black")
    grip = slab([(-14, -52), (-50, -52), (-86, -146), (-80, -152), (-52, -152), (-26, -86)], -15, 15)
    body.add(rounded(grip, 4.5, axis="y"), "polymer")
    body.add(cyl((-30, -W, -10), (-30, W, -10), 4.0), "steel")            # push-button safety

    # ---- stock ----
    stock = slab([(REC_R + 4, 22), (-310, 24), (-320, 28), (-320, -146), (-306, -148), (-220, -100), (-140, -76),
                  (REC_R + 4, -54)], -24, 24)
    stock = rounded(stock, 6.0, axis="y")
    stock = cut(stock, slab([(-130, -8), (-250, -8), (-250, -60), (-170, -60)], -26, 26))   # skeleton cutout
    body.add(stock, "polymer")
    body.add(box(-330, -320, -25, 25, -150, 30), "rubber")

    # ---- barrel, handle, gas system, handguard ----
    body.add(lathe([(REC_F - 6, 15.0), (REC_F + 30, 15.0), (REC_F + 30, 10.5), (640, 9.5)]), "steel_black")
    body.add(tube(REC_F + 30, 300, 13.0), "steel_black")                  # barrel socket
    handle = slab([(270, 10), (290, 10), (290, 50), (380, 50), (380, 62), (262, 62)], -6, 6)
    body.add(rounded(handle, 3.0, axis="y"), "polymer")
    body.add(tube(REC_F, 520, 8.0, z=-26), "steel_black")                 # gas tube
    body.add(slab([(500, 8), (540, 8), (540, -38), (500, -38)], -10, 10), "steel_black")   # gas block
    hg = slab_yz([(-22, -6), (22, -6), (24, -34), (18, -54), (-18, -54), (-24, -34)], REC_F, 380)
    hg = rounded(hg, 5.0, axis="x")
    for k in range(5):
        hg = cut(hg, box(250 + k * 22, 262 + k * 22, -26, 26, -46, -20))  # vents
    body.add(hg, "polymer")
    # Front sight on the barrel near the muzzle, sight line at 64 mm.
    fs = slab([(590, 0), (614, 0), (610, 30), (594, 30)], -8, 8)
    body.add(fs, "steel_black")
    body.add(box(600, 604, -1.2, 1.2, 30, 64), "steel_black")
    body.add(tube(588, 616, 12.0), "steel_black")
    # Bipod folded back under the handguard.
    clamp, legs = folded_bipod(520, -38, length=-180, spread=14)
    body.add(clamp, "steel_black").add(legs, "steel_black")

    muzzle = a.part("muzzle", budget=700)
    muzzle.add(a2_flash_hider(640, length=46, r=11.0), "steel_black")

    # ---- moving parts ----
    mag = a.part("mag", budget=1200)
    box_mag = rounded(box(30, 150, -18, 64, -54, -166), 6.0, axis="x")
    mag.add(box_mag, "polymer_od")
    mag.add(box(42, 138, -19, 65, -110, -118), "polymer_dark")            # strap band
    mag.add(box(70, 110, 20, 40, -52, -30), "polymer_od")                 # feed chute
    ext = a.part("mag_extended", budget=1200)
    ext.add(rounded(box(22, 158, -20, 72, -54, -204), 6.0, axis="x"), "polymer_od")
    ext.add(box(34, 146, -21, 73, -110, -118), "polymer_dark")
    ext.add(box(70, 110, 20, 40, -38, -30), "polymer_od")

    ch = a.part("charging_handle", budget=500)
    ch.add(box(130, 150, -W - 6, -W, 2, 12), "steel_black")
    ch.add(box(132, 148, -W - 28, -W - 6, 2, 12), "steel_black")
    ch.add(sphere((140, -W - 30, 7), 6.0), "polymer")

    trig = a.part("trigger", budget=300)
    trig.add(slab([(-1, -40), (5, -40), (3, -48), (0, -56), (-4, -58), (-3, -50)], -2.5, 2.5), "steel_black")

    # ---- extra detail ----

    # Ammunition belt across the feed tray, carry handle grip rings, stock texture, sling loop, gas tube bands.
    body.add(belt(156, W + 1, W + 17, 20.0, 6, 9.0), "brass")
    for k in range(6):
        body.add(box(152 + k * 9 + 3, 152 + k * 9 + 6, W + 1, W + 17, 15.5, 17.5), "steel_dark")   # links
    for k in range(8):
        body.add(box(296 + k * 10, 301 + k * 10, -7.2, 7.2, 49.0, 63.0), "rubber")
    for sd in (1, -1):
        body.add(ridges(-312, -290, -112, -28, sd * 24.0, 8, side=sd, along="x"), "polymer")   # on the stock's sides
        body.add(screw_heads([(-30, 0), (180, -8)], sd * W, side=sd, r=2.4), "steel")
    body.add(swivel(-290, -139), "steel")                                 # under the stock (its bottom edge there)
    body.add(ring_marks(REC_F + 20, 500, 8.8, 4, z=-26, width=3.0), "steel_black")

    a.align = {"bore_y": 0, "rail_top": 0.0494, "sight_y": 0.064, "rail_z0": 0.236, "rail_z1": 0.376, "rail_side": 0.024, "rail_under": -0.054}
    return a
