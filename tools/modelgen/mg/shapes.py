"""Shape helpers for gun-style hard-surface modelling.

Modelling frame for every script: millimetres, +X toward the muzzle (forward), +Y the gun's left, +Z up, the bore on
the X axis (y = z = 0). asset.py turns this into the game's glTF axes (+Z forward, +Y up, +X the gun's left, metres).
"""

import math

from build123d import (Axis, Location, Plane, Polyline, Solid, Vector, extrude, fillet, chamfer, make_face, revolve,
                       Edge, Wire, Face, Compound, loft, Sketch)

__all__ = ["box", "slab", "slab_yz", "slab_xy", "tube", "cyl", "frustum", "lathe", "sphere", "mv", "rot", "rounded",
           "bevel", "picatinny", "union", "cut", "mirror_y", "ellipse_tube", "loft_x", "edges_along", "torus_x"]


def _poly_face(pts3):
    return make_face(Polyline(*pts3, close=True))


def box(x0, x1, y0, y1, z0, z1):
    """Axis-aligned box between two corners."""
    lo = (min(x0, x1), min(y0, y1), min(z0, z1))
    hi = (max(x0, x1), max(y0, y1), max(z0, z1))
    return Solid.make_box(hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2], Plane.XY.offset(0).move(Location(lo)))


def slab(pts_xz, y0, y1):
    """A side profile (points in X, Z) pushed across the gun from y0 to y1: receivers, stocks, grips, magazines."""
    face = _poly_face([(x, y0, z) for x, z in pts_xz])
    return extrude(face, amount=y1 - y0, dir=(0, 1, 0))


def slab_yz(pts_yz, x0, x1):
    """A cross-section (points in Y, Z) pushed along the bore from x0 to x1: rails, handguards, slides."""
    face = _poly_face([(x0, y, z) for y, z in pts_yz])
    return extrude(face, amount=x1 - x0, dir=(1, 0, 0))


def slab_xy(pts_xy, z0, z1):
    """A top-view outline (points in X, Y) pushed up from z0 to z1."""
    face = _poly_face([(x, y, z0) for x, y in pts_xy])
    return extrude(face, amount=z1 - z0, dir=(0, 0, 1))


def _axis_plane(p0, p1):
    d = Vector(p1) - Vector(p0)
    return Plane(origin=Vector(p0), z_dir=d.normalized()), d.length


def cyl(p0, p1, r):
    """A round bar from point p0 to point p1."""
    pl, h = _axis_plane(p0, p1)
    return Solid.make_cylinder(r, h, pl)


def tube(x0, x1, r, y=0.0, z=0.0, rin=0.0):
    """A round bar (or a pipe when rin > 0) along the bore direction."""
    s = cyl((x0, y, z), (x1, y, z), r)
    if rin > 0:
        s = s - cyl((x0 - 1, y, z), (x1 + 1, y, z), rin)
    return s


def frustum(p0, p1, r0, r1):
    """A cone cut flat at both ends, radius r0 at p0 and r1 at p1."""
    pl, h = _axis_plane(p0, p1)
    return Solid.make_cone(r0, r1, h, pl)


def lathe(profile, y=0.0, z=0.0, axis="x"):
    """A turned part: profile is a list of (along, radius) points, closed back along the axis. Barrels, cans, scopes."""
    pts = [(profile[0][0], 0.0)] + list(profile) + [(profile[-1][0], 0.0)]
    clean = []
    for p in pts:
        if not clean or (abs(clean[-1][0] - p[0]) > 1e-6 or abs(clean[-1][1] - p[1]) > 1e-6):
            clean.append(p)
    if axis == "x":
        face = _poly_face([(a, 0.0, r) for a, r in clean])
        s = revolve(face, Axis.X, 360)
        return s.moved(Location((0, y, z)))
    face = _poly_face([(r, 0.0, a) for a, r in clean])
    s = revolve(face, Axis.Z, 360)
    return s.moved(Location((0, y, 0)))


def torus_x(x, r_major, r_minor, y=0.0, z=0.0):
    """A ring around the bore axis at x."""
    return Solid.make_torus(r_major, r_minor, Plane(origin=(x, y, z), z_dir=(1, 0, 0)))


def ellipse_tube(x0, x1, ry, rz, y=0.0, z=0.0, n=24):
    """An oval bar along X (ry wide, rz tall)."""
    pts = [(y + ry * math.cos(2 * math.pi * k / n), z + rz * math.sin(2 * math.pi * k / n)) for k in range(n)]
    return slab_yz(pts, x0, x1)


def loft_x(sections):
    """A smooth body through cross-sections: [(x, [(y, z), ...]), ...], every section with the same point count."""
    wires = [Polyline(*[(x, y, z) for y, z in pts], close=True) for x, pts in sections]
    return loft([make_face(w) for w in wires], ruled=False)


def sphere(c, r):
    return Solid.make_sphere(r, Plane(origin=c))


def mv(s, x=0.0, y=0.0, z=0.0):
    return s.moved(Location((x, y, z)))


def rot(s, axis, deg, about=(0, 0, 0)):
    """Turn a shape about an axis ('x', 'y' or 'z') through the point `about`."""
    ax = {"x": (1, 0, 0), "y": (0, 1, 0), "z": (0, 0, 1)}[axis]
    return s.rotate(Axis(about, ax), deg)


def mirror_y(s):
    """The shape mirrored to the other side of the gun's centre plane."""
    return s.mirror(Plane.XZ)


def union(*shapes):
    out = None
    for s in shapes:
        if s is None:
            continue
        out = s if out is None else out + s
    return out


def cut(s, *tools):
    for t in tools:
        if t is not None:
            s = s - t
    return s


def edges_along(s, axis):
    """The shape's straight edges that run along 'x', 'y' or 'z'."""
    return s.edges().filter_by({"x": Axis.X, "y": Axis.Y, "z": Axis.Z}[axis])


def rounded(s, r, axis=None, edges=None):
    """Fillets edges (all, those along an axis, or a given list). Returns the shape unchanged if the kernel refuses."""
    try:
        es = edges if edges is not None else (edges_along(s, axis) if axis else s.edges())
        if not es:
            return s
        return fillet(es, r)
    except Exception:
        return s


def bevel(s, d, axis=None, edges=None):
    """Chamfers edges, like rounded(). Returns the shape unchanged if the kernel refuses."""
    try:
        es = edges if edges is not None else (edges_along(s, axis) if axis else s.edges())
        if not es:
            return s
        return chamfer(es, d)
    except Exception:
        return s


def picatinny(x0, x1, z_base, width=21.2, height=9.4, slots=True):
    """A MIL-STD-1913 rail along X on a flat at z_base: dovetail section with cross slots every 10 mm."""
    w = width / 2
    sec = [(-w + 2.5, z_base), (w - 2.5, z_base), (w - 2.5, z_base + 3.0), (w, z_base + 5.6), (w - 1.6, z_base + height),
           (-w + 1.6, z_base + height), (-w, z_base + 5.6), (-w + 2.5, z_base + 3.0)]
    r = slab_yz(sec, x0, x1)
    if slots:
        n = int((x1 - x0 - 4) // 10.0)
        start = x0 + (x1 - x0 - (n - 1) * 10.0) / 2 - 2.6
        tools = None
        for k in range(n):
            t = box(start + k * 10.0, start + k * 10.0 + 5.2, -w - 1, w + 1, z_base + 4.0, z_base + height + 1)
            tools = t if tools is None else tools + t
        if tools is not None:
            r = r - tools
    return r
