"""HK416 D14.5RS: piston AR with a flat-top upper, a free-floating quad rail running almost to the muzzle (no front
sight base: a flip-up front sight sits on the rail), 14.5 in barrel, HK E1 stock, HK steel 30-round magazine.
Real: overall 900-940 mm, barrel 368 mm.

Frame: mm, +X muzzle, +Y left, +Z up, bore on the X axis, trigger blade at x = 0.
"""

from mg import *

RAIL_Z = 20.0                # top flat of the upper receiver above the bore
UP_R, UP_F = -118.0, 62.0    # upper receiver rear / front
W_UP = 11.0                  # half width of the upper
W_LO = 11.5                  # half width of the lower


def build():
    a = Asset("gun", "hk416", "assets/models/guns/hk416")
    body = a.part("body", budget=9000)

    # ---- upper receiver ----
    upper = slab([(UP_R, -16), (UP_F, -16), (UP_F, RAIL_Z), (UP_R, RAIL_Z)], -W_UP, W_UP)
    upper = rounded(upper, 2.5, axis="x")
    upper = cut(upper, box(-40, 20, -W_UP - 1, -W_UP + 3, -6, 8))          # ejection port (right side is -Y)
    body.add(upper, "alu_black")
    fa = union(cyl((-95, -W_UP + 2, 4), (-72, -W_UP - 5, 4), 6.0),         # forward assist
               cyl((-76, -W_UP - 3, 4), (-64, -W_UP - 11, 4), 4.6))
    body.add(fa, "alu_black")
    body.add(box(-30, -16, -W_UP - 5, -W_UP, 6, 17), "alu_black")           # brass deflector
    body.add(box(-42, 22, -W_UP - 0.8, -W_UP + 0.2, -7, 9), "steel_black")  # dust cover (closed)
    body.add(picatinny(UP_R + 4, UP_F, RAIL_Z), "alu_black")

    # ---- lower receiver ----
    # (Proportioned from reference photos: the lower sits well below the bore.)
    lower = slab([(UP_R + 2, -16), (UP_F - 6, -16), (UP_F - 6, -26), (92, -32), (92, -50), (18, -50), (12, -38),
                  (-10, -32), (-38, -44), (-74, -44), (-100, -28), (UP_R + 2, -28)], -W_LO, W_LO)
    lower = rounded(lower, 2.0, axis="y")
    lower = cut(lower, box(22, 86, -10.5, 10.5, -56, -15))
    body.add(lower, "alu_black")
    flare = cut(slab([(18, -34), (92, -34), (96, -54), (14, -54)], -13.2, 13.2), box(22, 86, -10.5, 10.5, -58, -15))
    body.add(rounded(flare, 1.5, axis="z"), "alu_black")
    body.add(box(8, 20, W_LO - 0.2, W_LO + 1.8, -18, -6), "steel_black")              # bolt catch (left)
    body.add(cyl((14, -W_LO + 1, -24), (14, -W_LO - 2.5, -24), 4.5), "steel_black")  # mag release (right)
    for x in (-26, 50):
        body.add(cyl((x, -W_LO - 1.2, -18), (x, W_LO + 1.2, -18), 1.8), "steel")      # takedown / pivot pins
    sel = slab([(-44, -13), (-30, -13), (-30, -19), (-44, -19)], W_LO, W_LO + 1.6)    # safety selector
    body.add(sel, "steel_black")

    guard = slab([(-28, -42), (24, -42), (24, -48), (16, -60), (-26, -60), (-30, -56)], -4, 4)
    guard = cut(guard, slab([(-24, -42), (18, -42), (12, -56), (-22, -56)], -5, 5))
    body.add(guard, "alu_black")

    grip = slab([(-14, -36), (-44, -36), (-82, -128), (-78, -134), (-50, -136), (-32, -98), (-28, -78), (-18, -62)],
                -14.0, 14.0)
    grip = rounded(grip, 4.0, axis="y")
    body.add(grip, "polymer")

    # ---- buffer tube and stock ----
    body.add(tube(-262, UP_R + 2, 15.0, z=2.0), "alu_black")
    body.add(tube(UP_R - 8, UP_R + 2, 17.5, z=2.0), "steel_black")      # castle nut
    body.add(box(UP_R - 2, UP_R + 4, -W_LO, W_LO, -20, 9), "alu_black")   # end plate
    # HK E1 stock: a deeper, squarer body with a raised cheek and a long angled toe.
    stock = slab([(-184, 24), (-276, 26), (-300, 34), (-312, 34), (-314, -100), (-296, -102), (-270, -58), (-240, -22),
                  (-184, -18)], -19, 19)
    stock = rounded(stock, 5.0, axis="y")
    stock = cut(stock, tube(-190, -260, 15.5, z=2.0))
    body.add(stock, "polymer")
    body.add(box(-322, -312, -20, 20, -104, 36), "rubber")                # butt pad
    body.add(box(-238, -204, -6, 6, -24, -15), "polymer_dark")            # adjustment lever
    body.add(swivel(-280, -70), "steel")

    # ---- barrel, handguard, front sight ----
    body.add(tube(UP_F, UP_F + 18, 17.0), "steel_black")                    # barrel nut
    body.add(lathe([(UP_F, 9.5), (215, 9.5), (215, 7.6), (262, 7.6), (262, 9.0), (290, 9.0), (290, 7.2), (455, 7.2),
                    (455, 6.0), (462, 6.0)]), "steel_black")
    oct_ = [(-18, -19), (18, -19), (25, -11), (25, 11), (18, 19), (-18, 19), (-25, 11), (-25, -11)]
    hg = cut(slab_yz(oct_, UP_F + 18, 330), tube(UP_F + 10, 335, 12.5))
    for k in range(6):                                                     # vent holes along the sides
        hg = cut(hg, cyl((110 + k * 36, -30, 0), (110 + k * 36, 30, 0), 4.5))
    body.add(hg, "alu_black")
    for deg in (0, 90, 180, 270):                                           # quad rails, full length
        body.add(rot(picatinny(UP_F + 18, 330, 19.0, height=8.0), "x", deg), "alu_black")
    # Flip-up front sight on the rail's front end (standing): sight line 66 mm, like the M4's.
    body.add(box(306, 326, -11, 11, 27, 38), "steel_black")
    body.add(box(312, 320, -7, 7, 38, 58), "steel_black")
    body.add(box(315, 317, -1.0, 1.0, 58, 66), "steel_black")
    body.add(tube(330, 345, 9.5), "steel_black")                            # barrel nut ring past the rail
    body.add(cyl((248, -26, -8), (248, 26, -8), 2.2), "steel")             # rail cross bolts
    body.add(cyl((298, -26, -8), (298, 26, -8), 2.2), "steel")

    muzzle = a.part("muzzle", budget=700)
    muzzle.add(a2_flash_hider(462), "steel_black")

    # ---- moving parts ----
    mag = a.part("mag", budget=1400)
    mb, ribs, plate = curved_mag(86, 24, -30, 150, 11.5, 34)
    mag.add(mb, "steel_dark").add(ribs, "steel_dark").add(plate, "polymer")
    ext = a.part("mag_extended", budget=1400)
    eb, eribs, eplate = curved_mag(86, 24, -30, 196, 11.5, 48, ribs=4)
    ext.add(eb, "polymer_dark").add(eribs, "polymer_dark").add(eplate, "polymer_dark")

    ch = a.part("charging_handle", budget=600)
    ch.add(box(UP_R - 22, UP_R + 30, -4, 4, RAIL_Z - 8, RAIL_Z - 2), "alu_black")
    latch = slab_xy([(UP_R - 22, -16), (UP_R - 13, -16), (UP_R - 13, 16), (UP_R - 22, 16)], RAIL_Z - 8, RAIL_Z - 1)
    ch.add(rounded(latch, 2.0, axis="z"), "alu_black")

    trig = a.part("trigger", budget=300)
    trig.add(slab([(-3, -30), (3, -30), (2, -40), (-2, -50), (-6, -54), (-5, -46), (-4, -38)], -2.5, 2.5), "steel_black")

    # ---- extra detail ----

    # Buffer tube adjustment notches, stock and grip texture, lower receiver screws, gas block ring.
    body.add(ring_marks(-256, -198, 15.9, 7, z=2.0), "alu_black")
    for sd in (1, -1):
        body.add(ridges(-302, -284, -62, -22, sd * 17.0, 6, side=sd, along="x"), "polymer")
        body.add(screw_heads([(-60, -36), (70, -24)], sd * W_LO, side=sd, r=1.8), "steel")
        body.add(grip_ridges(lambda z: -44 + (z + 36) * 0.41 + 5, lambda z: -28 - max(0.0, -78 - z) * 0.38 - 4,
                             [-74, -82, -90, -98, -106, -114], sd * 14.0, side=sd), "polymer")
    body.add(ring_marks(UP_F + 196, 300, 7.8, 3, width=2.2), "steel_black")        # piston block under the rails
    body.add(box(UP_R - 10, UP_R - 2, -W_LO + 0.5, W_LO - 0.5, 0.0, 9.0), "steel_dark")   # buffer retainer pin housing

    a.align = {"bore_y": 0, "rail_top": 0.0294, "sight_y": 0.066, "rail_z0": 0.080, "rail_z1": 0.330, "rail_side": 0.027, "rail_under": -0.027}
    return a
