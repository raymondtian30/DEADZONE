"""Riflescope, scope_6x: 220 mm long, 28 mm objective radius, rings on the rail. Frame: mm, +X forward, +Z up,
mount bottom at z = 0. Seen through the game's scope overlay when aiming."""
import os
import sys

sys.path.insert(0, os.path.dirname(__file__))
from _scope import scope  # noqa: E402


def build():
    return scope("scope_6x", 220, 28, axis=44, parallax=True)
