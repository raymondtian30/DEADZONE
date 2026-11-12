"""Open reflex sight on a low riser (RMR style): a small aluminium shroud with a sloped front window, the emitter at the
back of the base, an adjustment screw on top. Frame: mm, +X forward, +Y left, +Z up, mount bottom at z = 0. The game
draws the dot itself on the sight line."""
from mg import *

AXIS = 30.0


def build():
    a = Asset("attachment", "reflex", "assets/models/attachments/reflex")
    p = a.part("reflex", budget=2000)
    riser = cut(rounded(slab([(-22, 0), (22, 0), (22, 12), (-22, 12)], -12, 12), 1.5, axis="x"), box(-24, 24, -6, 6, -1, 4))
    p.add(riser, "alu_black")
    base = rounded(slab([(-20, 12), (20, 12), (20, 18), (-20, 18)], -13, 13), 1.5, axis="x")
    p.add(base, "alu_black")
    # The shroud: a hoop open front and back, thick at its sloped top.
    # (A taller window: the hoop's top sat 6 to 10 mm over the dot.)
    hoop = slab_yz([(-13, 18), (13, 18), (13, 42), (9, 48), (-9, 48), (-13, 42)], -4, 12)
    hoop = cut(hoop, slab_yz([(-10, 20), (10, 20), (10, 41), (7, 45), (-7, 45), (-10, 41)], -6, 14))
    p.add(rounded(hoop, 1.0, axis="x"), "alu_black")
    # (The window is its tinted edge only: a solid pane is drawn opaque and hid the target.)
    p.add(cut(box(10, 11.5, -10, 10, 20, 42), box(9, 12.5, -8.9, 8.9, 21.1, 40.9)), "glass")
    p.add(box(-16, -10, -3, 3, 18, 22), "steel_black")                     # emitter housing
    p.add(cyl((-6, 0, 18), (-6, 0, 21), 2.5), "steel_black")              # screw
    p.add(cyl((0, -13, 9), (0, -18, 9), 4.0), "steel_black")              # clamp screw
    a.align = {"sight_y": AXIS / 1000}
    return a
