"""Tactical tomahawk: wood haft wrapped with cord at the grip, steel head with a bearded edge and a back spike.
Melee frame: mm, +X along the haft, +Z the edge side, held around x = -40."""
from mg import *


def build():
    a = Asset("melee", "tomahawk", "assets/models/melee/tomahawk")
    p = a.part("tomahawk", budget=2200)
    p.add(ellipse_tube(-96, 300, 11.0, 13.5), "wood")
    for k in range(14):
        p.add(ellipse_tube(-86 + k * 6.2, -82 + k * 6.2, 12.2, 14.7), "fabric")   # cord wrap
    p.add(ellipse_tube(-104, -96, 13.0, 15.5), "steel_black")                      # butt cap
    head = slab([(236, -16), (312, -16), (318, 20), (366, 56), (366, 76), (330, 74), (290, 40), (240, 30)], -6.5, 6.5)
    head = cut(head, slab([(268, 34), (300, 34), (330, 62), (300, 62)], -8, 8))     # weight-saving cut
    p.add(head, "steel_black")
    p.add(slab([(352, 52), (370, 52), (370, 80), (330, 78), (330, 72), (360, 72)], -6.8, 6.8), "steel_bright")   # edge
    spike = slab([(244, -16), (300, -16), (284, -30), (258, -48)], -5, 5)
    p.add(spike, "steel_black")
    # ---- extra detail ----

    for x in (250, 262):
        p.add(ellipse_tube(x, x + 4, 12.2, 14.7), "steel_dark")                             # head wedge rings
    p.add(ellipse_tube(280, 292, 11.6, 14.1), "steel_black")                                # collar below the head
    p.add(cyl((-112, 0, 0), (-96, 0, 0), 3.0), "steel_dark")                                # lanyard pin

    return a
