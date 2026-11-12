"""Slide-mounted micro red dot for handguns (a compact open reflector, 46 mm long): a low base, two side posts, a hood
over an open window with a lens at the front. Open at the back, so you look through it when aiming. The game draws the
dot itself on the sight line.
Frame: mm, +X forward, +Y left, +Z up, mount bottom at z = 0."""
from mg import *

WINDOW = 15.0   # centre of the window above the mount bottom


def build():
    a = Asset("attachment", "micro_dot", "assets/models/attachments/micro_dot")
    p = a.part("micro_dot", budget=1200)
    base = slab([(-23, 0), (23, 0), (23, 6), (16, 9), (-17, 9), (-23, 6)], -12, 12)
    p.add(rounded(base, 1.0, axis="x"), "alu_black")
    for y0, y1 in ((-12, -9.5), (9.5, 12)):
        post = slab([(-12, 6), (22, 6), (23, 30), (-12, 30)], y0, y1)   # side posts framing the window
        p.add(rounded(post, 0.8, axis="x"), "alu_black")
    # (A taller window: 12 mm of open glass above the dot. With 6 mm the hood sat just over the aim point.)
    hood = slab_yz([(-12, 27.5), (12, 27.5), (12, 32), (9, 33.5), (-9, 33.5), (-12, 32)], -14, 23)
    p.add(rounded(hood, 1.0, axis="x"), "alu_black")
    # The lens is only a thin rim: the window must stay clear to look through (the game draws the dot in it).
    p.add(cut(box(20, 22, -9.5, 9.5, 8.5, 28), box(19, 23, -8.3, 8.3, 9.7, 27)), "glass_amber")
    p.add(cyl((-3, 12, 15), (-3, 15, 15), 2.5), "steel_black")              # brightness button
    a.align = {"sight_y": WINDOW / 1000, "scale_cm": 100}
    return a
