"""Rifle suppressor: knurled rear mount, smooth body with a cerakote finish, stepped front cap.
Frame: mm, +X forward, bore on the X axis, back end at x = 0."""
from mg import *


def build():
    a = Asset("attachment", "suppressor", "assets/models/attachments/suppressor")
    p = a.part("suppressor", budget=2000)
    body = lathe([(0, 17.0), (4, 19.0), (172, 19.0), (176, 17.5), (182, 15.5)])
    body = cut(body, tube(-1, 184, 4.0))
    p.add(body, "steel_dark")
    for k in range(8):
        p.add(tube(6 + k * 4.5, 8.5 + k * 4.5, 19.6), "steel_black")       # knurled grip rings
    p.add(tube(160, 164, 19.6), "steel_black")
    p.add(cut(tube(182, 184, 12.0), tube(181, 185, 4.0)), "steel_black")   # front cap
    return a
