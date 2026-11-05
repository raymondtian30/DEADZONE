"""4x prism combat sight (ACOG style): ribbed housing with a fibre-optic strip on top, wide objective, flat-top mount.
Seen through the game's scope overlay when aiming. Frame: mm, +X forward, +Y left, +Z up, mount bottom at z = 0."""
from mg import *

AXIS = 40.0


def build():
    a = Asset("attachment", "acog", "assets/models/attachments/acog")
    p = a.part("acog", budget=2600)
    mount = slab([(-30, 0), (30, 0), (30, 10), (22, 16), (-22, 16), (-30, 10)], -13, 13)
    mount = cut(mount, box(-32, 32, -6, 6, -1, 4))
    p.add(rounded(mount, 1.5, axis="x"), "alu_black")
    p.add(cyl((-14, -13, 6), (-14, -22, 6), 5.5), "steel_black")            # thumb nuts
    p.add(cyl((14, -13, 6), (14, -22, 6), 5.5), "steel_black")
    hous = slab_yz([(-17, 14), (17, 14), (19, 40), (15, 56), (-15, 56), (-19, 40)], -42, 50)
    hous = rounded(hous, 3.0, axis="x")
    p.add(hous, "alu_black")
    p.add(lathe([(-75, 17), (-60, 17), (-56, 14), (-42, 14)], z=AXIS), "alu_black")      # eyepiece
    p.add(cut(tube(-76, -73, 15.5, z=AXIS), tube(-77, -72, 12.5, z=AXIS)), "rubber")
    p.add(lathe([(50, 15), (58, 21), (78, 22), (80, 20)], z=AXIS), "alu_black")          # objective bell
    p.add(cut(tube(79, 81, 19, z=AXIS), tube(78, 82, 16, z=AXIS)), "glass")
    p.add(box(-30, 36, -4, 4, 56, 61), "glass_amber")                                    # fibre-optic strip
    p.add(cyl((4, 0, 56), (4, 0, 64), 6.0), "alu_black")                                 # elevation cap
    p.add(cyl((4, -19, AXIS), (4, -26, AXIS), 6.0), "alu_black")                         # windage cap
    a.align = {"sight_y": AXIS / 1000}
    return a
