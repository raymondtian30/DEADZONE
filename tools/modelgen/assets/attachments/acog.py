"""4x prism combat sight (ACOG style): ribbed housing with a fibre-optic strip on top, wide objective, flat-top mount.
Seen through the game's scope overlay when aiming. Frame: mm, +X forward, +Y left, +Z up, mount bottom at z = 0."""
from mg import *

AXIS = 40.0


def build():
    a = Asset("attachment", "acog", "assets/models/attachments/acog", wear=True)
    p = a.part("acog", budget=2900)
    mount = slab([(-30, 0), (30, 0), (30, 10), (22, 16), (-22, 16), (-30, 10)], -13, 13)
    mount = cut(mount, box(-32, 32, -6, 6, -1, 4))
    p.add(rounded(mount, 1.5, axis="x"), "alu_black", tol=0.22, ang=0.45)
    p.add(cyl((-14, -13, 6), (-14, -22, 6), 5.5), "steel_black", tol=0.35, ang=0.65)      # thumb nuts
    p.add(cyl((14, -13, 6), (14, -22, 6), 5.5), "steel_black", tol=0.35, ang=0.65)
    hous = slab_yz([(-17, 14), (17, 14), (19, 40), (15, 56), (-15, 56), (-19, 40)], -42, 50)
    hous = rounded(hous, 3.0, axis="x")
    hous = cut(hous, tube(-44, 52, 12, z=AXIS))                                          # the sight line: open end to end
    for k in range(5):                                                                    # ribs along the housing
        hous = cut(hous, box(-30 + k * 14, -24 + k * 14, -21, -18, 20, 50), box(-30 + k * 14, -24 + k * 14, 18, 21, 20, 50))
    p.add(hous, "alu_black", tol=0.20, ang=0.40)
    eyep = lathe([(-75, 16.4), (-74.3, 17), (-60, 17), (-56, 14), (-42, 14)], z=AXIS)     # eyepiece (smooth ~56 segments)
    p.add(cut(eyep, tube(-76, -41, 12, z=AXIS)), "alu_black", tol=0.05, ang=0.11)
    p.add(cut(tube(-76, -73, 15.5, z=AXIS), tube(-77, -72, 12.5, z=AXIS)), "rubber", tol=0.05, ang=0.11)
    bell = lathe([(50, 15), (58, 21), (78, 22), (80, 20)], z=AXIS)                       # objective bell
    p.add(cut(bell, tube(49, 81, 14.5, z=AXIS)), "alu_black", tol=0.18, ang=0.35)
    p.add(cut(tube(79, 81, 19, z=AXIS), tube(78, 82, 16, z=AXIS)), "glass", tol=0.25, ang=0.45)
    p.add(box(-30, 36, -4, 4, 56, 61), "glass_amber")                                    # fibre-optic strip
    p.add(cyl((4, 0, 56), (4, 0, 64), 6.0), "alu_black", tol=0.30, ang=0.55)             # elevation cap
    for k in range(6):                                                                    # lean knurling on cap
        p.add(rot(box(9.5, 10.5, -1, 1, 56, 63.5), "z", k * 60, about=(4, 0, 0)), "alu_black")
    hood = lathe([(78, 21.5), (96, 21.5), (96, 20.0), (78, 20.0)], z=AXIS)               # lens hood
    p.add(hood, "alu_black", tol=0.20, ang=0.38)
    p.add(cyl((4, -19, AXIS), (4, -26, AXIS), 6.0), "alu_black", tol=0.30, ang=0.55)     # windage cap
    a.align = {"sight_y": AXIS / 1000}
    return a
