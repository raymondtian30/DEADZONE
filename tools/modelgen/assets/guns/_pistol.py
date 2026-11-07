"""Shared handgun frame for beretta_m9 / glock18 / sw686 (files starting with _ are not run on their own).

Handgun models are made in the game's built-in pistol frame so the hands, sights and attachment spots line up:
mm, +X forward, +Y left, +Z up, bore at z = 9, slide back face at x = -44, grip axis leaning back 14 degrees from
its top at (x -23, z -21.9), front sight tip at z = 47 (pistols) or 36 (revolver).
"""
import math

from mg import *

LEAN = math.radians(14.0)
G_TOP_Z, G_TOP_X = -21.9, -23.0
GRIP_LEN = 124.0
# The built-in grip outline: (u down the grip, v forward of its axis), cm.
GRIP = [(-0.4, 2.6), (2.4, 2.9), (4.2, 2.45), (5.4, 2.95), (6.9, 2.5), (8.3, 2.95), (9.9, 2.55), (12.0, 2.85),
        (12.4, 2.4), (12.4, -2.8), (11.9, -3.1), (6.5, -2.85), (3.2, -3.25), (1.0, -3.5), (-0.2, -4.3), (-0.9, -4.0),
        (-0.6, -2.7)]


# Grip length scale: matched to reference photos (the built-in grip made every pistol about 35 mm too tall).
U_SCALE = 0.82


def grip_at(u, v):
    """A point on the grip, u mm down its axis and v mm forward of it, as (x, z)."""
    u = u * U_SCALE
    z = G_TOP_Z - u * math.cos(LEAN) - v * math.sin(LEAN)
    x = G_TOP_X - u * math.sin(LEAN) + v * math.cos(LEAN)
    return (x, z)


def grip_shape(half_w=17.5, u_scale=1.0):
    return slab([grip_at(u * 10 * u_scale, v * 10) for u, v in GRIP], -half_w, half_w)


def grip_panel(half_w=18.4, u0=24, u1=106, v0=-23, v1=19):
    return slab([grip_at(u0, v1), grip_at(u1, v1), grip_at(u1, v0), grip_at(u0, v0)], -half_w, half_w)


def stick_mag(u_top, u_bottom, v0=-22, v1=20, half_w=12.0, plate=True):
    """A magazine along the grip axis from u_top to u_bottom mm, with its floorplate."""
    body = slab([grip_at(u_top, v1), grip_at(u_bottom, v1), grip_at(u_bottom, v0), grip_at(u_top, v0)], -half_w, half_w)
    if not plate:
        return body, None
    fp = slab([grip_at(u_bottom, v1 + 6), grip_at(u_bottom + 6, v1 + 6), grip_at(u_bottom + 6, v0 - 8),
               grip_at(u_bottom, v0 - 8)], -half_w - 7.5, half_w + 7.5)
    return body, rounded(fp, 2.0, axis="y")


def trigger_guard(half_w=4.2):
    """The trigger guard (matched to reference photos: a big loop reaching well forward under the frame) and the frame
    web that joins it to the grip."""
    outer = slab([(-14, -30), (40, -30), (44, -38), (40, -52), (30, -58), (-10, -58), (-16, -50)], -half_w, half_w)
    inner = slab([(-9, -33), (34, -33), (37, -40), (32, -51), (24, -53), (-6, -53), (-9, -46)], -half_w - 1, half_w + 1)
    web = slab([(-44, -30), (-12, -30), (-14, -46), (-30, -50), (-44, -40)], -half_w - 6, half_w + 6)
    return union(cut(outer, inner), web)


def trigger_blade(half_w=3.4):
    pts = [(-1.0, 0.3), (-1.0, 1.1), (-2.4, 1.3), (-3.9, 0.9), (-4.2, 0.4), (-3.6, 0.5), (-2.4, 0.6)]
    return slab([(z * 10, y * 10) for y, z in pts], -half_w, half_w)
