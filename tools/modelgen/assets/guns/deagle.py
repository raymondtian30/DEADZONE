"""IMI Desert Eagle Mark XIX (.50 AE): a big gas-operated pistol. Fixed barrel with its triangular top and a rail
along it, a short slide at the back, a long steel frame with an under rail, thick grip, seven-round magazine.
Built in the game's pistol frame (see _pistol.py). Real: overall 270 mm, barrel 152 mm."""
import os
import sys

sys.path.insert(0, os.path.dirname(__file__))
from _pistol import *  # noqa: E402,F401,F403


def build():
    a = Asset("gun", "deagle", "assets/models/guns/deagle", wear=True)
    frame = a.part("frame", budget=4500)

    # Sculpted Mark XIX dust cover with angled front taper and chamfered rails.
    dust = slab([(-44, -32), (-32, -34), (144, -34), (150, -28), (150, -10), (-44, -10)], -16.0, 16.0)
    dust = bevel(dust, 1.8, axis="x")
    dust = rounded(dust, 1.6, axis="y")
    frame.add(dust, "stainless")
    frame.add(rot(picatinny(80, 146, 16.0, height=5.8), "x", 180), "stainless")       # under rail

    # Sculpted grip frame with contoured front strap and rear beavertail tang.
    g = rounded(grip_shape(half_w=19.2, u_scale=1.04), 2.5, axis="y")
    frame.add(g, "stainless")
    beaver = slab([(-44, -10), (-64, -12), (-68, -18), (-56, -26), (-42, -26)], -14.0, 14.0)
    frame.add(rounded(beaver, 3.0, axis="y"), "stainless")

    # Contoured wrap-around rubber grip panels with beveled perimeter & textured horizontal ribs.
    gp = rounded(grip_panel(half_w=20.6, u0=18, u1=114, v0=-25, v1=18), 2.2, axis="x")
    frame.add(gp, "rubber")
    for sd in (1, -1):
        # Inner recessed panel relief & horizontal molded traction strips so grip reads rich, not a flat black slab.
        for u in (30, 44, 58, 72, 86, 100):
            p0 = grip_at(u, -21)
            p1 = grip_at(u + 6, -21)
            p2 = grip_at(u + 6, 14)
            p3 = grip_at(u, 14)
            y0, y1 = sorted((sd * 20.4, sd * 21.3))
            frame.add(slab([p0, p1, p2, p3], y0, y1), "polymer_dark")
        # Front-strap rubber rib wraps.
        for u in (34, 56, 78, 100):
            f0 = grip_at(u, 17)
            f1 = grip_at(u + 9, 17)
            f2 = grip_at(u + 9, 25)
            f3 = grip_at(u, 25)
            frame.add(slab([f0, f1, f2, f3], -18.5, 18.5), "rubber")
        # Grip screw escutcheons & slotted screws.
        sc = grip_at(64, -2)
        frame.add(cyl((sc[0], sd * 20.4, sc[1]), (sc[0], sd * 21.6, sc[1]), 3.8), "steel_dark", tol=0.3, ang=0.6)
        frame.add(screw_heads([(sc[0], sc[1])], sd * 21.4, side=sd, r=2.3, h=0.6), "steel", tol=0.35, ang=0.7)

    # Trigger guard with squared front combat hook.
    frame.add(rounded(trigger_guard(half_w=5.2), 1.0, axis="y"), "stainless")

    # Frame controls: slide stop, takedown lever, mag release, cross-pins.
    frame.add(box(-32, -8, 15.2, 18.2, -23, -15), "steel_dark")                       # slide stop (left)
    frame.add(ridges(-28, -14, -22, -16, 18.1, 3, side=1, h=0.6, t=1.2, along="z"), "steel_dark")
    frame.add(slab([(20, -24), (48, -24), (50, -19), (24, -17)], 15.4, 18.0), "steel_dark")  # takedown lever (left)
    frame.add(cyl((36, -15.5, -21), (36, -17.6, -21), 4.0), "steel_dark", tol=0.35, ang=0.7) # takedown button (right)
    frame.add(cyl((4, 15.5, -39), (4, 19.2, -39), 4.2), "steel_dark", tol=0.35, ang=0.7)     # mag release button
    frame.add(cyl((4, -15.5, -39), (4, -17.5, -39), 4.0), "steel_dark", tol=0.35, ang=0.7)
    for sd in (1, -1):
        frame.add(pin_heads([(-24, -14), (10, -22), (124, -22)], sd * 15.8, side=sd, r=1.8, h=0.7), "steel", tol=0.35, ang=0.7)
        frame.add(screw_heads([(-10, -24), (112, -24)], sd * 15.9, side=sd, r=2.0, h=0.6), "steel", tol=0.35, ang=0.7)

    # Exposed hammer spur tucked behind the slide.
    ham = slab([(-42, 4), (-52, 4), (-58, 18), (-55, 22), (-48, 18), (-42, 10)], -3.5, 3.5)
    frame.add(rounded(ham, 1.0, axis="y"), "steel_dark")

    # Iconic fixed triangular Mark XIX barrel shroud with side lightening flutes & stepped crown.
    barrel = slab_yz([(-15.5, -10), (15.5, -10), (15.5, 20), (10.5, 33.5), (8.5, 34.0),
                      (-8.5, 34.0), (-10.5, 33.5), (-15.5, 20)], 40, 180)
    barrel = bevel(barrel, 1.4, axis="x")
    barrel = cut(barrel,
                 box(60, 166, -16.5, -13.8, 0, 14),                                   # right flute
                 box(60, 166, 13.8, 16.5, 0, 14))                                     # left flute
    frame.add(barrel, "stainless")
    frame.add(picatinny(50, 170, 34.0, height=5.8, slots=True), "stainless")          # top rail, under sight line
    crown = cut(tube(179, 186, 8.6, z=9), tube(178, 187, 5.2, z=9))                   # recessed .50 AE bore crown
    frame.add(crown, "stainless", tol=0.14, ang=0.25)
    frame.add(tube(176, 184, 5.3, z=9), "steel_black", tol=0.25, ang=0.45)            # darkened bore interior
    # Dovetail front sight blade: tip strictly at z = 47 mm.
    frame.add(box(170, 179, -5.5, 5.5, 33.8, 36.2), "steel_dark")
    frame.add(slab([(172, 36), (178, 36), (178, 47), (174, 47)], -2.5, 2.5), "steel_black")

    # Short Mark XIX rear slide with beveled shoulders, slanted serrations, ejection port, extractor & ambi safety.
    slide = a.part("slide", budget=2500)
    s = slab_yz([(-16.0, -10), (16.0, -10), (16.0, 26), (10.5, 36), (-10.5, 36), (-16.0, 26)], -44, 40)
    s = bevel(s, 1.4, axis="y")
    s = cut(s, box(4, 36, -17.0, -9.5, 6, 28))                                        # ejection port
    for sd in (1, -1):
        s = cut(s, serrations(-39, 4.6, 8, sd * 16.0, sd, -4, 24, depth=1.3, width=2.0, tilt=-10.0))
    slide.add(s, "stainless")
    # Darkened breech face & extractor visible in ejection port.
    slide.add(box(5, 35, -13.0, -9.0, 7, 25), "steel_dark")
    slide.add(box(-4, 10, -16.4, -14.8, 12, 17), "steel_black")
    # Ambidextrous wing safety levers with red-fire dot indicator.
    for sd in (1, -1):
        y0, y1 = sorted((sd * 14.2, sd * 19.8))
        slide.add(slab([(-45, 10), (-36, 12), (-36, 20), (-45, 18)], y0, y1), "steel_dark")
        slide.add(cyl((-40.5, sd * 19.6, 15), (-40.5, sd * 20.6, 15), 2.0), "steel", tol=0.35, ang=0.7)
        slide.add(cyl((-33, sd * 15.9, 15), (-33, sd * 16.5, 15), 1.3), "red", tol=0.4, ang=0.8)
    # Rear sight: kept as separate part for optic mounting.
    rear = a.part("rear_sight", budget=250)
    rs = cut(box(-42, -24, -10, 10, 36, 50), box(-44, -22, -4, 4, 44, 52))
    rear.add(bevel(rs, 0.8, axis="y"), "steel_black")

    trig = a.part("trigger", budget=300)
    trig.add(trigger_blade(half_w=3.6), "steel_dark")

    # Ribbed .50 AE magazines with witness slots & beveled bumper floorplates.
    def _deagle_mag(u_bot):
        mb, mp = stick_mag(10, u_bot, half_w=13.5, plate=False)
        mb = rounded(mb, 1.5, axis="y")
        rib_list = []
        for u in range(28, int(u_bot) - 10, 22):
            p0 = grip_at(u, -14)
            p1 = grip_at(u + 4, -14)
            p2 = grip_at(u + 4, 14)
            p3 = grip_at(u, 14)
            rib_list.append(slab([p0, p1, p2, p3], -14.2, 14.2))
        fp = slab([grip_at(u_bot, 27), grip_at(u_bot + 7, 27), grip_at(u_bot + 7, -30),
                   grip_at(u_bot, -30)], -21.0, 21.0)
        return mb, union(*rib_list), rounded(fp, 2.0, axis="y")

    mag = a.part("mag", budget=900)
    mb, mr, mp = _deagle_mag(130)
    mag.add(mb, "steel_dark").add(mr, "steel_black").add(mp, "polymer_dark")
    ext = a.part("mag_extended", budget=900)
    eb, er, ep = _deagle_mag(158)
    ext.add(eb, "steel_dark").add(er, "steel_black").add(ep, "polymer_dark")

    return a
