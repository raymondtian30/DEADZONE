"""Shared riflescope builder for scope_4x / scope_6x / scope_8x (files starting with _ are not run on their own)."""
from build123d import Axis, Location, Polyline, make_face, revolve
from mg import *


def _hollow_lathe(pts_xr, z=0.0):
    """Revolves a closed (x, r) ring profile directly around X without boolean cuts — clean topology & exact segments."""
    face = make_face(Polyline(*[(a, 0.0, r) for a, r in pts_xr], close=True))
    return revolve(face, Axis.X, 360).moved(Location((0, 0, z)))


def scope(name, length, obj_r, axis=42.0, parallax=False):
    a = Asset("attachment", name, f"assets/models/attachments/{name}", wear=True)
    p = a.part(name, budget=2950)
    half = length / 2

    # Eyepiece bell as a single hollow revolved ring (no boolean cut!): 64 smooth segments on BOTH inner & outer rims.
    # Kept well under budget so fast_simplification never runs and the ADS rim stays perfectly round (#1160).
    eyep_ring = [(-half + 0.6, 21.0), (-half, 20.4), (-half, 17.5), (-half + 0.6, 17.0),
                 (-half + 40, 17.0), (-half + 40, 21.0)]
    p.add(_hollow_lathe(eyep_ring, z=axis), "alu_black", tol=0.05, ang=0.11)

    # Taper + main tube + objective bell (clean moderate angular resolution).
    body_prof = [(-half + 40, 21.0), (-half + 56, 15.0), (half - 70, 15.0), (half - 44, obj_r), (half, obj_r)]
    body = lathe(body_prof, z=axis)
    body = cut(body, tube(half - 3, half + 1, obj_r - 3, z=axis))
    p.add(body, "alu_black", tol=0.22, ang=0.40)

    # Eyepiece rubber diopter grip: compact hollow sleeve (no boolean cuts, smooth rim contour).
    x0 = -half + 8
    diop_ring = [(x0, 20.6), (x0, 21.6), (x0 + 6, 21.6), (x0 + 6, 20.9),
                 (x0 + 11, 20.9), (x0 + 11, 21.6), (x0 + 17, 21.6), (x0 + 17, 20.6)]
    p.add(_hollow_lathe(diop_ring, z=axis), "rubber", tol=0.10, ang=0.18)

    # Objective glass only (no blue glass ring inside the eyepiece bore — removes the #1160 inner-rim artifact).
    p.add(tube(half - 2, half - 0.5, obj_r - 3, z=axis), "glass", tol=0.30, ang=0.55)

    # Turret saddle and drums.
    p.add(tube(-12, 12, 18.5, z=axis), "alu_black", tol=0.30, ang=0.55)
    p.add(cyl((0, 0, axis + 15), (0, 0, axis + 30), 11.0), "alu_black", tol=0.30, ang=0.55)
    p.add(cyl((0, -15, axis), (0, -30, axis), 11.0), "alu_black", tol=0.30, ang=0.55)
    if parallax:
        p.add(cyl((0, 15, axis), (0, 26, axis), 9.0), "alu_black", tol=0.30, ang=0.55)

    # Scope rings and rail bases.
    for x in (-38, 38):
        p.add(cut(tube(x - 8, x + 8, 19.5, z=axis), tube(x - 9, x + 9, 15.2, z=axis)), "steel_black", tol=0.30, ang=0.55)
        p.add(box(x - 8, x + 8, -9, 9, 4, axis - 15), "steel_black")
        p.add(cut(box(x - 12, x + 12, -14, 14, 0, 10), box(x - 13, x + 13, -6, 6, -1, 4)), "steel_black")
        p.add(box(x - 4, x + 4, -20, -14, 2, 10), "steel_black")

    # Flip-up caps, open: smooth rear cap visible right above the rim in ADS.
    for x, sgn in ((-half, -1), (half, 1)):
        r0 = 21 if sgn < 0 else obj_r
        p.add(box(min(x, x + sgn * 4), max(x, x + sgn * 4), -3, 3, axis + r0 - 3, axis + r0 + 3), "polymer_dark")
        cap = cyl((x, 0, axis + r0 + r0), (x + sgn * 3, 0, axis + r0 + r0), r0 - 1)
        if sgn < 0:
            p.add(rot(cap, "y", sgn * -70, about=(x, 0, axis + r0)), "polymer_dark", tol=0.08, ang=0.16)
        else:
            p.add(rot(cap, "y", sgn * -70, about=(x, 0, axis + r0)), "polymer_dark", tol=0.25, ang=0.45)

    # Ring screws (clean compact hex-block heads: 12 tris each instead of 60).
    for x in (-38, 38):
        for y in (-1, 1):
            p.add(box(x - 6, x - 2, y * 12 - 2, y * 12 + 2, axis + 17, axis + 20), "steel")
            p.add(box(x + 2, x + 6, y * 12 - 2, y * 12 + 2, axis + 17, axis + 20), "steel")

    # Power ring knurl: 3 crisp thin bands (lean triangle count).
    for k in range(3):
        kx = -half + 43 + k * 4.0
        p.add(tube(kx, kx + 1.5, 15.8, z=axis), "alu_black", tol=0.35, ang=0.65)

    a.align = {"sight_y": axis / 1000}
    return a
