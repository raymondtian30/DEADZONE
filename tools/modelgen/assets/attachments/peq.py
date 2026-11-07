"""PEQ-15 style aiming laser box: a squared housing with two emitters at the front, activation buttons on top and a
rail clamp. Frame: mm, +X forward, +Z up, clamp face at z = 0 (on top of the rail)."""
from mg import *


def build():
    a = Asset("attachment", "peq", "assets/models/attachments/peq")
    p = a.part("peq", budget=1500)
    housing = rounded(box(0, 90, -18, 18, 6, 40), 3.0, axis="x")
    housing = cut(housing, cyl((88, -8, 24), (92, -8, 24), 5.0), cyl((88, 9, 24), (92, 9, 24), 4.0))   # emitter windows
    p.add(housing, "polymer_tan")
    p.add(cut(box(14, 76, -12, 12, 0, 6), box(12, 78, -8, 8, -1, 3)), "polymer_dark")   # rail clamp
    for x in (30, 50):
        p.add(cyl((x, 0, 40), (x, 0, 44), 4.5), "rubber")               # buttons
    p.add(cyl((84, -8, 24), (89, -8, 24), 4.6), "glass")                 # visible laser lens
    p.add(cyl((84, 9, 24), (89, 9, 24), 3.6), "glass_amber")             # IR lens
    p.add(cyl((60, -18, 20), (60, -22, 20), 4.0), "polymer_dark")        # adjuster knob
    return a
