"""FN P90: 5.7x28 bullpup PDW. A rounded polymer body with a thumbhole grip, the 50-round magazine lying along the top
over the action, a ring sight on a rail above it, short barrel. Real: overall 500 mm, barrel 263 mm.

Frame: mm, +X muzzle, +Y left, +Z up, bore on the X axis, trigger blade at x = 0.
"""

from mg import *

W = 26.0
BUTT, NOSE = -260.0, 186.0
MAG_Z = 14.0        # bottom of the magazine, set into the top of the body
RAIL_Z = 54.0       # the rail over the magazine (the sight sits on it)


def build():
    a = Asset("gun", "p90", "assets/models/guns/p90")
    body = a.part("body", budget=8000)

    # One rounded body: butt, thumbhole grip, and the trigger group, all one moulding.
    # (Matched to a reference photo: the butt, a big thumbhole loop under the middle and the trigger-guard loop ahead
    # of it, all one rounded moulding under the flat top that carries the magazine.)
    shell = slab([(BUTT, -60), (BUTT, 26), (NOSE - 30, 26), (NOSE, 10), (NOSE, -30), (120, -44), (96, -98),
                  (70, -104), (30, -104), (12, -84), (-6, -104), (-60, -110), (-110, -104), (-130, -80), (-170, -64),
                  (BUTT + 20, -64)], -W, W)
    shell = rounded(shell, 8.0, axis="x")
    shell = cut(shell, slab([(-104, -46), (-30, -46), (-12, -60), (-26, -92), (-70, -96), (-104, -82)], -W - 1, W + 1))   # thumbhole
    shell = cut(shell, slab([(26, -46), (100, -46), (84, -90), (40, -92), (26, -70)], -W - 1, W + 1))                    # trigger loop
    body.add(shell, "polymer_dark")
    body.add(box(BUTT - 8, BUTT, -W, W, -62, 26), "rubber")
    # The sight rail stands on a bridge over the magazine.
    body.add(box(40, 130, -12, 12, MAG_Z, RAIL_Z), "polymer_dark")
    body.add(picatinny(10, 150, RAIL_Z, height=7.0), "polymer_dark")
    for deg in (90, 270):
        body.add(rot(picatinny(110, NOSE - 6, W, height=6.0), "x", deg), "polymer_dark")
    body.add(lathe([(NOSE, 9.0), (226, 9.0), (226, 7.4), (238, 7.4)]), "steel_black")
    for x in (-200, -60, 120):
        body.add(cyl((x, -W - 1, -10), (x, W + 1, -10), 3.0), "steel")

    muzzle = a.part("muzzle", budget=400)
    hider = tube(238, 268, 10.0, rin=5.5)
    for deg in (0, 90, 180, 270):
        hider = cut(hider, rot(box(248, 270, -1.4, 1.4, 0, 14), "x", deg))
    muzzle.add(hider, "steel_black")

    # The magazine: a long translucent box along the top, its feed at the front.
    mag = a.part("mag", budget=900)
    m = rounded(box(-200, 120, -18, 18, MAG_Z, MAG_Z + 34), 4.0, axis="x")
    mag.add(m, "polymer_dark")
    for sd in (-1, 1):                                                        # rounds showing through the shell
        mag.add(box(-170, 90, sd * 18.2 - 0.3, sd * 18.2 + 0.3, MAG_Z + 15, MAG_Z + 21), "brass")
    ext = a.part("mag_extended", budget=900)
    ext.add(rounded(box(-214, 124, -19, 19, MAG_Z, MAG_Z + 36), 4.0, axis="x"), "polymer_dark")

    ch = a.part("charging_handle", budget=400)
    for sd in (-1, 1):
        ch.add(box(130, 150, sd * W, sd * (W + 6), -6, 4), "polymer_dark")

    trig = a.part("trigger", budget=300)
    trig.add(slab([(34, -48), (40, -48), (40, -60), (36, -70), (32, -72), (32, -60)], -2.5, 2.5), "polymer_dark")

    for sd in (1, -1):
        body.add(ridges(-240, -150, -56, 10, sd * W, 6, side=sd, along="z"), "polymer")

    # rail_z0 / rail_z1 / rail_side: the side rails above, so lasers and lights clamp on them (without these the game
    # placed them on a conventional handguard, out in front of this short bullpup).
    a.align = {"bore_y": 0, "rail_top": (RAIL_Z + 7.0) / 1000.0, "sight_y": 0.085, "hand_z": 0.08,
               "rail_z0": 110 / 1000.0, "rail_z1": (NOSE - 6) / 1000.0, "rail_side": (W + 6.0) / 1000.0}
    return a
