"""Small surface details shared by the gun scripts: screw heads, raised ridges, ring marks, checkering, belts of rounds.

All of them return a solid to add to a part (raised features, so they never fail like a boolean cut can)."""

from .shapes import box, cyl, rot, sphere, slab, tube, union


def pin_heads(points, y, side=1, r=1.6, h=0.6):
    """Clean cross-pins / rivets on a flat face at y, each point (x, z)."""
    out = []
    for x, z in points:
        out.append(cyl((x, y, z), (x, y + side * h, z), r))
    return union(*out)


def serrations(x0, step, count, y_surf, side, z0, z1, depth=1.0, width=1.6, tilt=0.0):
    """Crisp cocking/grip serration cuts to subtract from a slide or charging handle."""
    out = []
    zc = (z0 + z1) * 0.5
    for k in range(count):
        x = x0 + k * step
        y0 = y_surf - side * depth if side > 0 else y_surf - 1.5
        y1 = y_surf + 1.5 if side > 0 else y_surf + abs(depth)
        cut_box = box(x, x + width, min(y0, y1), max(y0, y1), z0, z1)
        if abs(tilt) > 1e-3:
            cut_box = rot(cut_box, "y", tilt, about=(x + width * 0.5, y_surf, zc))
        out.append(cut_box)
    return union(*out)


def screw_heads(points, y, side=1, r=2.0, h=0.9):
    """Slotted screw heads on a flat face at y, each point (x, z); side +1 stands out to the left, -1 to the right."""
    out = []
    for x, z in points:
        out.append(cyl((x, y, z), (x, y + side * h, z), r))
        a, b = y + side * h, y + side * (h + 0.35)
        out.append(box(x - r * 0.85, x + r * 0.85, min(a, b), max(a, b), z - 0.3, z + 0.3))
    return union(*out)


def ridges(x0, x1, z0, z1, y, n, side=1, h=0.8, t=1.3, along="x"):
    """n raised strips on a flat face at y. along 'x': horizontal strips spread over z; 'z': vertical strips over x."""
    out = []
    for k in range(n):
        f = k / max(1, n - 1)
        a, b = sorted((y, y + side * h))
        if along == "x":
            z = z0 + (z1 - z0 - t) * f
            out.append(box(x0, x1, a, b, z, z + t))
        else:
            x = x0 + (x1 - x0 - t) * f
            out.append(box(x, x + t, a, b, z0, z1))
    return union(*out)


def checker(x0, x1, z0, z1, y, side=1, nx=6, nz=4, h=0.7, t=1.2):
    """Cross-hatched checkering on a flat face at y: nz horizontal and nx vertical raised strips."""
    return union(ridges(x0, x1, z0, z1, y, nz, side, h, t, "x"), ridges(x0, x1, z0, z1, y, nx, side, h, t, "z"))


def ring_marks(x0, x1, r, n, y=0.0, z=0.0, width=1.4):
    """n thin rings round a tube along X from x0 to x1: adjustment notches, clamps, thread marks."""
    step = (x1 - x0) / max(1, n - 1)
    return union(*[tube(x0 + k * step, x0 + k * step + width, r, y=y, z=z) for k in range(n)])


def grip_ridges(xf, xb, z_list, y, side=1, h=0.8, t=1.3):
    """Horizontal strips on a pistol grip's flat side: xf(z) and xb(z) give the front and back edge at each height."""
    out = []
    for z in z_list:
        x0, x1 = xf(z), xb(z)
        if x1 - x0 > 4:
            a, b = sorted((y, y + side * h))
            out.append(box(x0, x1, a, b, z, z + t))
    return union(*out)


def belt(x0, y0, y1, z, count, pitch, r=3.2):
    """A short belt of brass rounds lying along Y between y0 and y1, count of them from x0 forward."""
    out = []
    for k in range(count):
        x = x0 + k * pitch
        out.append(cyl((x, y0, z), (x, y1, z), r))
    return union(*out)
