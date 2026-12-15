"""Fitted equipment in MHSK bind space (+Y forward, Z up, metres)."""
import math
import struct


def equipment():
    vertices = []
    # Both renderers mask off bit 6 for skinned materials. Mark detachable
    # pack triangles independently of their palette region.
    pack_bit = 0

    def triangle(a, b, c, bone, region):
        u = [j-i for i, j in zip(a, b)]
        v = [j-i for i, j in zip(a, c)]
        n = [u[i-2]*v[i-1] - u[i-1]*v[i-2] for i in range(3)]
        length = math.hypot(*n)
        if length < 1e-10:
            return
        normal = [t/length for t in n]
        # Match the reflected winding of the MPFB export.
        for p in (a, c, b):
            vertices.append(struct.pack("<6f4Bf4B4f", *p, *normal, 255, 255, 255, 255,
                                        region*128 + pack_bit + 9, bone, 0, 0, 0, 1, 0, 0, 0))

    def shell(rows, region, bone=1, sides=12, exponent=0.65):
        # Horizontal rounded cross sections (height, centre x/y, half width/depth).
        def rounded(x):
            return math.copysign(abs(x)**exponent, x)
        rings = []
        for z, x, y, w, d in rows:
            rings.append([(x+w*rounded(math.cos(i*math.tau/sides)),
                           y+d*rounded(math.sin(i*math.tau/sides)), z) for i in range(sides)])
        for lo, hi in zip(rings, rings[1:]):
            for i in range(sides):
                triangle(lo[i-1], lo[i], hi[i], bone, region)
                triangle(lo[i-1], hi[i], hi[i-1], bone, region)
        for i in range(2, sides):
            triangle(rings[0][0], rings[0][i], rings[0][i-1], bone, region)
            triangle(rings[-1][0], rings[-1][i-1], rings[-1][i], bone, region)

    def trim(x, y, z, w, d, h, region=4, bone=1):
        shell([(z-h, x, y, w, d), (z+h, x, y, w, d)], region, bone, 8, .42)

    # Vest tapers in at the waist and arm openings. The raised front panel
    # follows the chest rather than cutting across it at a constant depth.
    shell([(.96, 0, .029, .136, .112), (1.01, 0, .035, .157, .123),
           (1.20, 0, .051, .175, .134), (1.29, 0, .043, .141, .119),
           (1.32, 0, .037, .110, .093)], 2, sides=16, exponent=.86)
    shell([(1.05, 0, .149, .123, .024), (1.20, 0, .161, .132, .032),
           (1.28, 0, .141, .089, .026)], 2)
    for z, y in ((1.115, .177), (1.161, .185), (1.205, .191)):
        trim(0, y, z, .097, .006, .006)
    for x in (-.085, 0, .085):
        y = .176 if not x else .158
        trim(x, y, 1.036, .039, .032, .064)
        trim(x, y+.004, 1.084, .041, .034, .018, 2)
        trim(x, y+.034, 1.062, .010, .005, .020, 1)

    pack_bit = 64
    # Pack, top flap, rear pocket, compression tapes and buckles.
    shell([(.95, 0, -.118, .109, .055), (1.01, 0, -.139, .145, .084),
           (1.24, 0, -.128, .151, .084), (1.32, 0, -.105, .118, .064)], 4)
    shell([(1.22, 0, -.138, .153, .086), (1.28, 0, -.126, .149, .084),
           (1.332, 0, -.111, .111, .058)], 0)
    trim(0, -.211, 1.102, .107, .032, .075)
    trim(0, -.244, 1.151, .091, .005, .007, 0)
    for sign in (-1, 1):
        x = sign*.079
        shell([(.99, x, -.197, .012, .014), (1.045, x, -.233, .012, .012),
               (1.17, x, -.233, .012, .012), (1.24, x, -.215, .012, .011),
               (1.316, x, -.159, .012, .012)], 1, sides=8)
        trim(x, -.243, 1.182, .020, .009, .016, 0)
    pack_bit = 0
    for sign in (-1, 1):
        # Front and rear straps meet above each shoulder.
        x = sign*.107
        for front in (False, True):
            shell([(1.14, x, .153 if front else -.085, .025, .019),
                   (1.28, x, .133 if front else -.072, .024, .023),
                   (1.372, x, .079 if front else -.028, .026, .036),
                   (1.396, x, .026, .023, .035)], 1, sides=8)
        trim(x, .155, 1.274, .028, .008, .014)

        # Sit on the actual shin pivot, with the shell curling back on both
        # sides. The bands and front cap travel together below the knee.
        shin = 10 if sign > 0 else 13
        x = sign*.158
        for z, y in ((.386, .008), (.446, .025)):
            trim(x, y, z, .061, .070, .011, 4, shin)
        shell([(.361, x+sign*.012, .058, .032, .019),
               (.403, x+sign*.006, .067, .058, .039),
               (.451, x, .071, .060, .044),
               (.485, x, .071, .039, .029)], 4, shin, 12, .93)
        trim(x, .106, .433, .033, .011, .031, 2, shin)
        trim(sign*.13, .069, .826, .039, .060, .047, 4, shin-1)
    return vertices
