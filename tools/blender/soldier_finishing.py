"""Fit boots, sleeve cuffs and collar to an MHSK v1 soldier in game axes.

The exporter calls finish() after all other equipment. To update a previously
exported body without rebuilding the MPFB source, run this file on that body.
"""
import math
from pathlib import Path
import struct
import sys

VERTEX = struct.Struct("<6f4Bf4B4f")
HEADER = 12 + 15*12


def finishing_mesh():
    vertices = []

    def triangle(a, b, c, bone, material):
        u = [b[i]-a[i] for i in range(3)]
        v = [c[i]-a[i] for i in range(3)]
        cross = [u[i-2]*v[i-1] - u[i-1]*v[i-2] for i in range(3)]
        length = math.hypot(*cross)
        if length < 1e-10:
            return
        normal = [n/length for n in cross]
        # The exporter mirrors the source Y axis, reversing triangle winding.
        for p in (a, c, b):
            vertices.append(VERTEX.pack(*p, *normal, 255, 255, 255, 255, material,
                                        bone, 0, 0, 0, 1, 0, 0, 0))

    def loft(rings, bone, region, fabric=False):
        material = 128*region + (9 if fabric else 0)
        for lower, upper in zip(rings, rings[1:]):
            for i in range(len(lower)):
                triangle(lower[i-1], lower[i], upper[i], bone, material)
                triangle(lower[i-1], upper[i], upper[i-1], bone, material)
        for i in range(2, len(rings[0])):
            triangle(rings[0][0], rings[0][i], rings[0][i-1], bone, material)
            triangle(rings[-1][0], rings[-1][i-1], rings[-1][i], bone, material)

    angles = [i*math.tau/16 for i in range(16)]

    def ring(x, y, z, rx, ry, power=.58):
        def curve(t):
            return math.copysign(abs(t)**power, t)
        return [(x+rx*curve(math.cos(a)), y+ry*curve(math.sin(a)), z) for a in angles]

    for side, foot, wrist in ((1, 11, 5), (-1, 14, 8)):
        # A broad toe box, rounded sole and narrower heel rising to the ankle.
        x = side*.220
        loft([ring(x,.073,0,.061,.137), ring(x,.073,.022,.065,.141)], foot, 4)
        loft([ring(x,.073,.018,.063,.139), ring(x,.072,.048,.060,.136),
              ring(x,.043,.075,.054,.105), ring(x,.013,.105,.049,.067),
              ring(x,.002,.136,.047,.053)], foot, 1)
        loft([ring(x,.003,.119,.049,.055), ring(x,.002,.143,.050,.055)], foot, 4, True)
        loft([ring(x,.151,.042,.054,.049), ring(x,.148,.056,.047,.042)], foot, 4)

        # Cross sections perpendicular to the forearm. Put the band just
        # behind the wrist so rotating the hand does not drag the sleeve.
        axis = (side*.118,.163,-.104)
        length = math.hypot(*axis)
        dx, dy, dz = [t/length for t in axis]
        h = math.hypot(dx, dy)
        u = (-dy/h, dx/h, 0)
        v = (-dz*dx/h, -dz*dy/h, h)
        pivot = (side*.431,.176,1.063)
        def cuff(t, r):
            return [tuple(pivot[i] + t*axis[i]/length + r*(math.cos(a)*u[i]+math.sin(a)*v[i])
                          for i in range(3)) for a in angles]
        loft([cuff(-.047,.047), cuff(-.012,.040), cuff(-.006,.042)], wrist-1, 0, True)
        loft([cuff(-.022,.044), cuff(-.013,.043)], wrist-1, 4)

    # Spine-mounted collar clears the chin and stays with the jacket.
    loft([ring(0,.022,1.344,.104,.091,1), ring(0,.022,1.384,.074,.071,1),
          ring(0,.022,1.409,.069,.067,1)], 1, 0, True)
    loft([ring(0,.022,1.396,.073,.070,1), ring(0,.022,1.410,.071,.069,1)], 1, 4, True)
    return vertices


def finish(vertices):
    # Some toe vertices were weighted to root. Keep the entire forefoot
    # inside the boot when the leg swings, including blended toe triangles.
    for i, data in enumerate(vertices):
        x, _, z = struct.unpack_from("<3f", data)
        if z < .085 and abs(x) > .14:
            vertices[i] = data[:32] + struct.pack("<4B4f", 11 if x > 0 else 14, 0, 0, 0, 1, 0, 0, 0)
    vertices.extend(finishing_mesh())


if __name__ == "__main__":
    path = Path(sys.argv[1])
    data = path.read_bytes()
    magic, version, count = struct.unpack_from("<4sII", data)
    if magic != b"MHSK" or version != 1 or len(data) != HEADER + count*VERTEX.size:
        raise ValueError("Expected an MHSK v1 body")
    if not data.endswith(b"".join(finishing_mesh())):
        vertices = [data[i:i+VERTEX.size] for i in range(HEADER, len(data), VERTEX.size)]
        finish(vertices)
        path.write_bytes(data[:8] + struct.pack("<I",len(vertices)) + data[12:HEADER] + b"".join(vertices))
