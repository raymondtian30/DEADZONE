"""Shared riflescope builder for scope_4x / scope_6x / scope_8x (files starting with _ are not run on their own)."""
from mg import *


def scope(name, length, obj_r, axis=42.0, parallax=False):
    a = Asset("attachment", name, f"assets/models/attachments/{name}")
    p = a.part(name, budget=3000)
    half = length / 2
    prof = [(-half, 21), (-half + 40, 21), (-half + 56, 15), (half - 70, 15), (half - 44, obj_r), (half, obj_r)]
    body = lathe(prof, z=axis)
    body = cut(body, tube(-half - 1, -half + 40, 17, z=axis))              # eyepiece bore through the bell (the game looks through it)
    body = cut(body, tube(half - 3, half + 1, obj_r - 3, z=axis))          # objective recess
    p.add(body, "alu_black")
    for k in range(5):
        x = -half + 6 + k * 6
        # Diopter ring grip: a band proud of the bell. Its inside stays buried in the bell wall (17 to 21): cut at the
        # bore's own 17 it shared the bore's surface and z-fought into black hatching down the eyepiece (#26).
        p.add(cut(tube(x, x + 3, 21.6, z=axis), tube(x - 1, x + 4, 20.4, z=axis)), "rubber")
    p.add(cut(tube(-half + 0.5, -half + 2, 17.4, z=axis), tube(-half, -half + 3, 15.6, z=axis)), "glass")   # lens rim only: open, you look through it
    p.add(tube(half - 2, half - 0.5, obj_r - 3, z=axis), "glass")
    p.add(tube(-12, 12, 18.5, z=axis), "alu_black")                         # turret saddle
    p.add(cyl((0, 0, axis + 15), (0, 0, axis + 30), 11.0), "alu_black")    # elevation
    p.add(cyl((0, -15, axis), (0, -30, axis), 11.0), "alu_black")          # windage
    if parallax:
        p.add(cyl((0, 15, axis), (0, 26, axis), 9.0), "alu_black")
    for x in (-38, 38):                                                     # rings and bases
        p.add(cut(tube(x - 8, x + 8, 19.5, z=axis), tube(x - 9, x + 9, 15.2, z=axis)), "steel_black")
        p.add(box(x - 8, x + 8, -9, 9, 4, axis - 15), "steel_black")
        p.add(cut(box(x - 12, x + 12, -14, 14, 0, 10), box(x - 13, x + 13, -6, 6, -1, 4)), "steel_black")
        p.add(cyl((x, -14, 6), (x, -20, 6), 4.5), "steel_black")
    # Flip-up caps, open (swung up out of the view), the screws on the rings, and the power ring knurl.
    for x, sgn in ((-half, -1), (half, 1)):
        r0 = 21 if sgn < 0 else obj_r
        p.add(cyl((x, 0, axis + r0), (x + sgn * 4, 0, axis + r0), 3.0), "polymer_dark")
        cap = cyl((x, 0, axis + r0 + r0), (x + sgn * 3, 0, axis + r0 + r0), r0 - 1)
        p.add(rot(cap, "y", sgn * -70, about=(x, 0, axis + r0)), "polymer_dark")
    for x in (-38, 38):
        for y in (-1, 1):
            p.add(cyl((x - 4, y * 12, axis + 17), (x - 4, y * 12, axis + 20), 2.2), "steel")
            p.add(cyl((x + 4, y * 12, axis + 17), (x + 4, y * 12, axis + 20), 2.2), "steel")
    for k in range(8):
        p.add(cut(tube(-half + 44 + k * 1.6, -half + 44.8 + k * 1.6, 15.7, z=axis), tube(-half + 43, -half + 46 + k * 1.6, 15.0, z=axis)), "alu_black")
    a.align = {"sight_y": axis / 1000}
    return a
