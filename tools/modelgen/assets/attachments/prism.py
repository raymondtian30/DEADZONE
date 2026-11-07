"""2x prism sight: a squat body with a short objective bell, an ocular ring at the back, turrets and an integral
rail mount. Frame: mm, +X forward, +Y left, +Z up, mount bottom at z = 0. Seen through the game's scope overlay."""
from mg import *

AXIS = 40.0


def build():
    a = Asset("attachment", "prism", "assets/models/attachments/prism")
    p = a.part("prism", budget=2800)
    body = lathe([(-46, 17.0), (-40, 17.0), (-38, 14.0), (20, 14.0), (34, 18.0), (46, 18.0)], z=AXIS)
    body = cut(body, tube(-50, 50, 11.0, z=AXIS))                         # looked through
    p.add(body, "alu_black")
    p.add(rounded(box(-30, 18, -16, 16, AXIS - 14, AXIS + 10), 3.0, axis="x"), "alu_black")   # the prism housing
    p.add(cut(tube(-47, -44, 13.0, z=AXIS), tube(-48, -43, 11.5, z=AXIS)), "glass")
    p.add(cut(tube(44, 46, 15.5, z=AXIS), tube(43, 47, 11.5, z=AXIS)), "glass")
    p.add(cyl((-6, 0, AXIS + 10), (-6, 0, AXIS + 20), 7.0), "alu_black")   # elevation
    p.add(cyl((-6, -16, AXIS), (-6, -24, AXIS), 7.0), "alu_black")         # windage
    mount = cut(slab([(-28, 0), (16, 0), (16, AXIS - 14), (-28, AXIS - 14)], -12, 12), box(-30, 18, -6, 6, -1, 4))
    p.add(rounded(mount, 1.5, axis="x"), "alu_black")
    p.add(cyl((-6, -12, 8), (-6, -18, 8), 4.5), "steel_black")
    a.align = {"sight_y": AXIS / 1000}
    return a
