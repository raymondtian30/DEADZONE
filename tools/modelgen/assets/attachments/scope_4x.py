"""Riflescope, scope_4x: 190 mm long, 24 mm objective radius, rings on the rail. Frame: mm, +X forward, +Z up,
mount bottom at z = 0. Seen through the game's scope overlay when aiming."""
import os
import sys

sys.path.insert(0, os.path.dirname(__file__))
from _scope import scope  # noqa: E402


def build():
    return scope("scope_4x", 190, 24, axis=42, parallax=False)
