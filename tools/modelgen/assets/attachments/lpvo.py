"""1-6x LPVO (low-power variable optic): a slim tube with a short objective, a throw lever on the power ring, rings
on the rail. Frame: mm, +X forward, +Z up, mount bottom at z = 0. Seen through the game's scope overlay when aiming."""
import os
import sys

sys.path.insert(0, os.path.dirname(__file__))
from _scope import scope  # noqa: E402
from mg import *  # noqa: E402,F401,F403


def build():
    a = scope("lpvo", 270, 16, axis=40, parallax=False)
    p = a.parts[-1]
    p.add(box(-100, -92, -3, 3, 40 + 17, 40 + 30), "alu_black")          # throw lever on the power ring
    return a
