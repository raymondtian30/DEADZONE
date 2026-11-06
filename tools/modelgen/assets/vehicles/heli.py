"""Enemy transport helicopter (utility-helicopter style, Black Hawk-like): the reinforcement ship of a raid.

Frame: mm, +X forward (the nose), +Y left, +Z up, the origin on the ground under the main rotor mast (wheels on z = 0).
Three parts: `body` (everything that does not move), `rotor` (main rotor centred on its hub, spins about Z) and
`tail_rotor` (centred on its hub, spins about Y). align.txt says where the hubs and the fast-rope points sit (mm).
"""
import math

from mg import *

ROTOR_Z = 3450.0
TAIL_X, TAIL_Y, TAIL_Z = -9650.0, -330.0, 3150.0
ROPE_X, ROPE_Y, ROPE_Z = -250.0, 1700.0, 2250.0


def section(x, w, z0, z1, n=16, p=2.6):
    """A rounded-box cross-section (superellipse) w wide from z0 to z1, at x."""
    cy, cz, ry, rz = 0.0, (z0 + z1) / 2, w / 2, (z1 - z0) / 2
    pts = []
    for k in range(n):
        a = 2 * math.pi * k / n
        c, s = math.cos(a), math.sin(a)
        pts.append((cy + ry * math.copysign(abs(c) ** (2 / p), c), cz + rz * math.copysign(abs(s) ** (2 / p), s)))
    return (x, pts)


def build():
    a = Asset("vehicle", "heli", "assets/models/vehicles/heli", tolerance=10.0)
    body = a.part("body", budget=7000)

    # ---- fuselage: nose, cabin, then the tail boom, one smooth loft ----
    hull = loft_x([
        section(5650, 260, 1150, 1450),
        section(5150, 1400, 780, 1950),
        section(4100, 2050, 640, 2300),
        section(2600, 2300, 600, 2450),
        section(-1500, 2300, 600, 2450),
        section(-2900, 1500, 1050, 2380),
        section(-4100, 760, 1620, 2280),
        section(-9300, 380, 1880, 2220),
    ])
    # Glass: the windscreen and the cockpit and cabin side windows are the hull's own surface there, in glass.
    glass_tools = [
        box(4050, 5300, -900, 900, 1650, 2400),           # windscreen over the nose
        box(2650, 3950, -1300, -800, 1500, 2200),         # cockpit doors
        box(2650, 3950, 800, 1300, 1500, 2200),
        box(1100, 1900, -1300, -800, 1550, 2150),         # cabin windows ahead of the doors
        box(1100, 1900, 800, 1300, 1550, 2150),
    ]
    glass = None
    for t in glass_tools:
        piece = hull & t
        glass = piece if glass is None else glass + piece
        hull = hull - t
    # The open side doors: a dark bay cut into each flank of the cabin.
    for sgn in (1, -1):
        bay = box(-1450, 850, sgn * 820, sgn * 1400, 720, 2250)
        hull = hull - bay
        body.add(box(-1450, 850, sgn * 800, sgn * 830, 720, 2250), "polymer_dark")   # the cabin's dark inside
        body.add(box(-1450, 850, -820, 820, 700, 730), "polymer_dark")              # its floor
    body.add(hull, "od_paint")
    body.add(glass, "glass")

    # ---- engine deck, mast, exhausts ----
    deck = rounded(box(-1600, 1900, -760, 760, 2380, 2980), 160, axis="x")
    body.add(deck, "od_paint")
    body.add(cyl((0, 0, 2950), (0, 0, ROTOR_Z - 120), 170), "steel_dark")           # mast
    for sgn in (1, -1):
        body.add(cyl((-1500, sgn * 620, 2700), (-2300, sgn * 860, 2650), 170), "steel_black")   # exhaust
        body.add(box(1900, 2300, sgn * 450, sgn * 760, 2380, 2800), "polymer_dark")         # intake

    # ---- tail: fin, stabiliser, a pylon for the tail rotor ----
    body.add(slab([(-8700, 2000), (-9900, 2000), (-10150, 3950), (-9700, 3950), (-9050, 2250)], -110, 110), "od_paint")
    body.add(box(-9000, -9700, -1450, 1450, 2050, 2140), "od_paint")
    body.add(cyl((TAIL_X, -100, TAIL_Z), (TAIL_X, TAIL_Y + 60, TAIL_Z), 140), "steel_dark")

    # ---- landing gear: two mains under the cabin, a tail wheel ----
    for sgn in (1, -1):
        body.add(cyl((2800, sgn * 1250, 330), (2800, sgn * 1050, 330), 330), "rubber")
        body.add(cyl((2800, sgn * 1150, 330), (2900, sgn * 900, 900), 70), "steel_dark")
        body.add(cyl((2800, sgn * 1150, 330), (2300, sgn * 900, 760), 60), "steel_dark")
    body.add(cyl((-7600, 90, 260), (-7600, -90, 260), 260), "rubber")
    body.add(cyl((-7600, 0, 260), (-7300, 0, 1850), 70), "steel_dark")

    # ---- fast-rope arms over the doors, a door gun stub, antennas ----
    for sgn in (1, -1):
        body.add(cyl((ROPE_X, sgn * 1100, ROPE_Z), (ROPE_X, sgn * ROPE_Y, ROPE_Z), 55), "steel")
        body.add(cyl((ROPE_X, sgn * ROPE_Y, ROPE_Z + 60), (ROPE_X, sgn * ROPE_Y, ROPE_Z - 160), 45), "steel")
        body.add(cyl((2300, sgn * 1150, 1750), (3400, sgn * 1250, 1650), 40), "steel_black")   # door gun barrel
    body.add(cyl((-3500, 0, 2300), (-3800, 0, 2900), 25), "steel_black")
    body.add(box(5300, 5700, -60, 60, 900, 1000), "steel_black")                            # nose sensor

    # ---- main rotor: hub and four blades (8 m) ----
    rotor = a.part("rotor", budget=900)
    rotor.add(cyl((0, 0, -140), (0, 0, 160), 330), "steel_dark")
    rotor.add(cyl((0, 0, 160), (0, 0, 320), 150), "steel_dark")
    for k in range(4):
        blade = box(300, 8000, -270, 270, -45, 45)
        rotor.add(rot(blade, "z", 90 * k), "polymer_dark")

    # ---- tail rotor: hub and four blades (1.6 m), turning about Y ----
    tail = a.part("tail_rotor", budget=400)
    tail.add(cyl((0, 80, 0), (0, -80, 0), 140), "steel_dark")
    for k in range(4):
        blade = box(120, 1650, -25, 25, -110, 110)
        tail.add(rot(blade, "y", 90 * k), "polymer_dark")

    a.align = {"rotor_x": 0.0, "rotor_z": ROTOR_Z, "tail_x": TAIL_X, "tail_y": TAIL_Y, "tail_z": TAIL_Z,
               "rope_x": ROPE_X, "rope_y": ROPE_Y, "rope_z": ROPE_Z}
    return a
