"""2x prism sight: a squat body with a short objective bell, an ocular ring at the back, turrets and an integral
rail mount. Frame: mm, +X forward, +Y left, +Z up, mount bottom at z = 0. Seen through the game's scope overlay."""
from mg import *

AXIS = 40.0


def build():
    a = Asset("attachment", "prism", "assets/models/attachments/prism", wear=True)
    p = a.part("prism", budget=2800)
    # The eyepiece is its own short piece (as on the ACOG): when aiming the game keeps what is within about 3 cm of
    # the eye and looks through the rest, so nothing that reaches further forward may start inside that stretch.
    eyep = lathe([(-46, 16.4), (-45.3, 17.0), (-40, 17.0), (-38, 14.0), (-15, 14.0)], z=AXIS)
    p.add(cut(eyep, tube(-47, -14, 12.0, z=AXIS)), "alu_black", tol=0.05, ang=0.11)
    body = lathe([(-15, 14.0), (20, 14.0), (34, 18.0), (46, 18.0)], z=AXIS)
    p.add(cut(body, tube(-16, 50, 12.0, z=AXIS)), "alu_black", tol=0.14, ang=0.28)           # looked through
    hous = rounded(box(-14, 18, -16, 16, AXIS - 14, AXIS + 10), 3.0, axis="x")               # the prism housing
    p.add(cut(hous, tube(-16, 20, 12.0, z=AXIS)), "alu_black", tol=0.18, ang=0.35)           # (bored: it sits across the sight line)
    # Objective lens only (removed eyepiece blue glass ring that caused #1160 inner-rim artifacts).
    p.add(cut(tube(44, 46, 15.5, z=AXIS), tube(43, 47, 12.2, z=AXIS)), "glass", tol=0.22, ang=0.40)
    p.add(cyl((-6, 0, AXIS + 10), (-6, 0, AXIS + 20), 7.0), "alu_black", tol=0.25, ang=0.45)   # elevation
    p.add(cyl((-6, -16, AXIS), (-6, -24, AXIS), 7.0), "alu_black", tol=0.25, ang=0.45)         # windage
    mount = cut(slab([(-28, 0), (16, 0), (16, AXIS - 14), (-28, AXIS - 14)], -12, 12), box(-30, 18, -6, 6, -1, 4))
    p.add(rounded(mount, 1.5, axis="x"), "alu_black", tol=0.25, ang=0.5)
    p.add(cyl((-6, -12, 8), (-6, -18, 8), 4.5), "steel_black", tol=0.35, ang=0.6)
    a.align = {"sight_y": AXIS / 1000}
    return a
