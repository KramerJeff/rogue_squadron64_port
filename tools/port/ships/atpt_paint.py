import math

import numpy as np

from atat_paint import drips
from paint import Sheet, box, circle, draw, stain

SIDE = ((-8.8, 7.8), (10.8, 20.4))
FACE = ((-2.8, 2.8), (10.8, 19.2))
ROOF = ((-3.0, 3.0), (-8.8, 5.8))
BACK = ((-3.0, 3.0), (12.8, 20.3))

HULL = (0.375, 0.385, 0.390)
PALE = (0.50, 0.51, 0.515)
SOOT = (0.055, 0.056, 0.058)
PIT = (0.020, 0.020, 0.022)


def worn(s, flow=(0.5, 4), grime=0.22, streaks=0.16):
    s.weather(flow=flow, grime=grime, streaks=streaks)
    return s


def smoke(s, *spots):
    for x, y, wide, high, much in spots:
        stain(s, box(x - wide / 2, y - high / 2, x + wide / 2, y + high / 2), SOOT, much, min(wide, high) * 0.36)


def side():
    s = Sheet(*SIDE, 90, HULL, seed=421)
    s.outline([(-0.25, 14.45), (3.18, 14.45), (3.92, 15.75), (3.62, 18.55), (2.55, 19.35), (-0.25, 18.95)], width=0.09, dark=0.85)
    s.outline([(4.28, 15.55), (6.02, 15.15), (5.12, 18.25), (4.02, 18.75)], [(4.45, 13.05), (6.75, 12.65), (6.12, 14.75), (4.32, 15.2)], width=0.07, dark=0.7)
    s.outline(box(-5.05, 15.70, -2.72, 19.95), box(-8.18, 17.05, -5.18, 19.95), box(-4.80, 17.35, -3.10, 19.75), width=0.07, dark=0.75)
    s.groove([(-8.4, 15.62), (-2.4, 15.62)], [(-5.12, 12.6), (-5.12, 20.1)], [(-0.5, 13.9), (4.2, 13.9)], [(5.6, 18.6), (7.3, 12.9)], [(-1.4, 12.5), (-1.4, 19.6)], width=0.06, dark=0.7)
    s.blend(s.area(box(-2.1, 17.1, -0.75, 18.7)) * 0.75, SOOT)
    s.rivets(*[(-5.6, z) for z in np.arange(17.3, 19.8, 0.45)], *[(y, 15.85) for y in np.arange(-4.9, -2.8, 0.4)], radius=0.05)
    smoke(s, (1.5, 13.4, 3.6, 1.6, 0.60), (1.6, 16.2, 1.8, 1.4, 0.38), (3.4, 14.6, 0.9, 0.9, 0.40), (-1.6, 16.8, 1.0, 1.8, 0.38), (-6.8, 14.6, 3.0, 2.2, 0.50), (-3.6, 13.6, 1.8, 1.8, 0.48), (-7.4, 18.0, 1.0, 1.8, 0.28), (5.6, 13.2, 1.8, 1.0, 0.36), (4.6, 17.4, 0.6, 1.2, 0.2))
    drips(s, [(0.8, 18.2), (1.7, 18.2), (0.85, 16.3), (-3.6, 17.3), (-4.4, 17.3), (-6.1, 17.0), (-7.6, 18.6), (4.8, 15.2), (5.6, 15.1)], wide=0.22, long=2.2, amount=0.35)
    return worn(s)


def face():
    s = Sheet(*FACE, 110, HULL, seed=423)
    s.blend(s.area([(-1.55, 18.7), (1.55, 18.7), (2.05, 14.5), (-2.05, 14.5)]) * 0.4, PALE)
    s.groove([(-2.4, 12.62), (2.4, 12.62)], [(-1.95, 14.5), (-2.4, 13.3)], [(1.95, 14.5), (2.4, 13.3)], width=0.06, dark=0.75)
    smoke(s, (0.0, 14.5, 3.6, 0.5, 0.50), (-1.9, 13.4, 0.8, 1.2, 0.45), (1.9, 13.4, 0.8, 1.2, 0.45), (0, 12.3, 3.0, 0.7, 0.55))
    return worn(s)


def crest(s, x, y, r):
    s.blend(s.round_area((x, y), r * 1.32), SOOT)
    s.blend(s.round_area((x, y), r * 1.10), PALE)
    s.blend(s.round_area((x, y), r * 0.98), (0.045, 0.046, 0.048))
    s.blend(s.round_area((x, y), r * 0.90), PALE)
    s.blend(s.round_area((x, y), r * 0.78), (0.045, 0.046, 0.048))
    for i in range(6):
        t = math.radians(60 * i)
        a, b = np.array((math.cos(t), math.sin(t))), np.array((-math.sin(t), math.cos(t)))
        s.blend(s.area([np.array((x, y)) + a * d * r + b * w * r for d, w in ((0.34, -0.10), (0.34, 0.10), (0.80, 0.23), (0.80, -0.23))]), PALE)
    s.blend(s.area([(x + math.cos(math.radians(60 * i + 30)) * r * 0.40, y + math.sin(math.radians(60 * i + 30)) * r * 0.40) for i in range(6)]), PALE)
    s.outline(circle(x, y, r * 1.32), width=0.05, dark=0.6)


def roof():
    s = Sheet(*ROOF, 90, HULL, seed=425)
    s.outline([(-2.7, -2.5), (2.7, -2.5), (2.7, -7.65), (-2.7, -7.65)], width=0.07, dark=0.75)
    crest(s, 0, -5.15, 1.92)
    s.blend(s.area(box(-2.6, -8.45, 2.6, -7.86)) * 0.85, PIT)
    s.groove([(-2.8, -2.27), (2.8, -2.27)], [(-1.7, -0.58), (1.7, -0.58)], [(-1.7, 2.73), (1.7, 2.73)], [(-0.1, 2.7), (-0.1, -0.5)], width=0.06, dark=0.75)
    s.outline(box(-1.50, 3.02, -0.52, 5.10), box(-1.40, 0.25, -0.18, 2.35), width=0.07, dark=0.75)
    s.blend(s.area(box(0.08, 0.95, 1.16, 2.35)) * 0.6, SOOT)
    smoke(s, (0.6, 3.9, 1.4, 1.2, 0.45), (0.2, 0.2, 1.6, 0.9, 0.40), (0, -1.4, 3.6, 0.9, 0.30), (-1.9, -7.0, 1.0, 1.0, 0.32), (2.1, -3.2, 0.9, 0.9, 0.32))
    return worn(s, (1.5, 1.5))


def back():
    s = Sheet(*BACK, 110, HULL, seed=427)
    s.blend(s.area(box(-2.42, 13.3, 2.42, 19.72)) * 0.55, SOOT)
    for k in (1, -1):
        for points in ([(0.07, 16.62), (2.28, 16.62), (2.28, 19.62), (0.82, 19.62), (0.07, 18.85)], box(0.42, 14.72, 2.28, 16.48), box(0.52, 13.25, 2.20, 14.60)):
            points = [(x * k, z) for x, z in points]
            s.blend(s.area(points), HULL)
            s.outline(points, width=0.06, dark=0.8)
        for x in np.arange(0.78, 2.05, 0.21):
            for z in np.arange(13.48, 14.45, 0.21):
                s.hole(box(min(x * k, x * k + 0.10 * k), z, max(x * k, x * k + 0.10 * k), z + 0.10), PIT, 1.0)
    crest(s, 0, 14.12, 0.28)
    smoke(s, (-1.2, 18.4, 1.6, 1.2, 0.42), (1.1, 17.0, 1.6, 0.8, 0.45), (0, 17.6, 0.7, 2.2, 0.40), (1.4, 15.6, 1.9, 1.7, 0.36), (-1.4, 15.6, 1.9, 1.7, 0.36), (0, 13.3, 3.6, 0.6, 0.45))
    return worn(s)


def skin():
    s = Sheet((-9, 9), (-9, 9), 55, np.array(HULL) * 0.95, seed=429)
    s.patches(60, ((-9, -9), (9, 9)), amount=0.14, smallest=0.4, largest=1.8, step=0.2)
    smoke(s, *((x, y, 2.4, 2.0, 0.22) for x in range(-8, 9, 4) for y in range(-8, 9, 4)))
    return worn(s, (0.6, 2.5), 0.22, 0.14)


def limb():
    s = Sheet((-9, 9), (-9, 9), 55, np.array(HULL) * 0.60, seed=431)
    s.patches(90, ((-9, -9), (9, 9)), amount=0.24, smallest=0.3, largest=1.4, step=0.2)
    smoke(s, *((x + 0.7, y - 0.5, 2.0, 1.6, 0.34) for x in range(-8, 9, 4) for y in range(-8, 9, 4)))
    return worn(s, (0.6, 2.5), 0.26, 0.18)


SHEETS = {"side": side, "face": face, "roof": roof, "back": back, "skin": skin, "limb": limb}


if __name__ == "__main__":
    draw(SHEETS)
