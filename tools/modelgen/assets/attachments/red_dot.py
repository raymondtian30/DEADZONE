"""Micro red dot on a lower-third riser: hollow 30 mm tube (seen through when aiming), turrets, rail clamp.
Frame: mm, +X forward, +Y left, +Z up, mount bottom at z = 0. The game draws the dot itself on the sight line."""
from mg import *

AXIS = 36.0


def build():
    a = Asset("attachment", "red_dot", "assets/models/attachments/red_dot")
    p = a.part("red_dot", budget=2000)
    riser = slab([(-24, 0), (24, 0), (24, 14), (16, 22), (-16, 22), (-24, 14)], -12, 12)
    riser = cut(riser, box(-26, 26, -6, 6, -1, 4))                         # rail channel
    p.add(rounded(riser, 1.5, axis="x"), "alu_black")
    p.add(box(-10, 10, -16, -12, 2, 14), "alu_black")                      # clamp knob side
    p.add(cyl((0, -16, 8), (0, -22, 8), 5.0), "steel_black")
    tube_ = lathe([(-28, 15.5), (-24, 15.5), (-24, 14.0), (24, 14.0), (24, 16.5), (30, 16.5)], z=AXIS)
    tube_ = cut(tube_, tube(-40, 40, 11.0, z=AXIS))
    p.add(tube_, "alu_black")
    p.add(cut(tube(-29, -27, 12.5, z=AXIS), tube(-30, -26, 11.4, z=AXIS)), "glass")   # thin lens rims only
    p.add(cut(tube(27, 29, 14.0, z=AXIS), tube(26, 30, 11.4, z=AXIS)), "glass_amber")
    p.add(cyl((0, 0, AXIS + 12), (0, 0, AXIS + 21), 6.5), "alu_black")     # elevation turret
    p.add(cyl((0, -12, AXIS), (0, -21, AXIS), 6.5), "alu_black")           # windage turret
    p.add(box(-14, 14, -4, 4, 20, AXIS - 12), "alu_black")                 # web to the riser
    a.align = {"sight_y": AXIS / 1000}
    return a
