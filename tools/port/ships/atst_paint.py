import math

import numpy as np

from atat_paint import drips
from paint import Sheet, box, circle, draw, stain

HULL = (0.385, 0.396, 0.400)
RUST = (0.15, 0.135, 0.12)
SOOT = (0.049, 0.05, 0.051)
PIT = (0.018, 0.018, 0.019)


def worn(s, flow=(0.8, 5.0), grime=0.16, streaks=0.08):
    s.colour *= (0.96 + 0.08 * s.noise(3.0))[..., None]
    s.weather(flow=flow, grime=grime, streaks=streaks)
    return s


def flank():
    s = Sheet((-17, 22), (-10.5, 24.5), 40, HULL, seed=401)
    s.groove([(-15.0, 2.6), (0.0, 1.7), (3.4, -1.6)], width=0.12, dark=0.85)
    s.groove([(-4.6, 21.4), (-5.4, 16.6), (-1.4, 11.8)], width=0.3, dark=0.95)
    s.groove([(9.4, 18.6), (11.6, 9.6), (11.6, 0.4), (14.2, -9.6)], width=0.10, dark=0.7)
    s.groove([(5.6, 19.6), (7.2, 12.2)], width=0.18, dark=0.55)
    s.outline([(3.2, -5.6), (8.8, -3.8), (13.0, -8.4), (15.2, -8.4), (13.6, -2.4), (6.6, -2.6)], width=0.18, dark=0.6)
    s.groove([(-15.6, 12.6), (-6.4, 12.6)], width=0.16, dark=0.35)
    s.rivets(*[(-15.0, z) for z in np.arange(4, 23, 1.6)], *[(12.4, z) for z in np.arange(1.5, 15, 1.3)], radius=0.09)
    s.soot(circle(4.4, 5.0, 7.4), 0.5, 0.8)
    drips(s, [(x, z) for x, z in ((-12.2, 20.6), (-9.0, 19.4), (-2.0, 19.8), (2.4, 18.6), (-13.8, 11.8), (-7.4, 12.2), (13.2, 8.4))], wide=0.5, long=7.5, amount=0.3)
    drips(s, [(6.0, -2.6), (10.0, -2.8), (17.4, -0.4)], wide=0.5, long=4, amount=0.3)
    s.soot(box(-18, -11, 23, -6.6), 0.4, 0.8)
    return worn(s)


def face():
    s = Sheet((-8.6, 8.6), (0, 19), 56, HULL, seed=403)
    s.outline([(-5.2, 2.0), (5.2, 2.0), (6.1, 10.8), (-6.1, 10.8)], width=0.09, dark=0.6)
    s.groove([(-8.6, 12.4), (8.6, 12.4)], width=0.18, dark=0.6)
    s.rivets(*[(x, 11.4) for x in np.arange(-5.4, 5.5, 1.2)], *[(x, 2.6) for x in np.arange(-4.6, 4.7, 1.3)], radius=0.09)
    drips(s, [(-4.6, 12.0), (-2.6, 12.0), (3.0, 12.0), (5.0, 12.0), (0.4, 11.6)], wide=0.45, long=8, amount=0.25)
    s.soot(box(-7, 0, 7, 1.0), 0.5, 0.5)
    return worn(s)


def top():
    s = Sheet((-13, 13), (-16.5, 12), 36, HULL, seed=405)
    s.outline([(-9.6, -6.4), (9.6, -6.4), (7.4, 10.0), (-7.4, 10.0)], width=0.1, dark=0.75)
    s.groove([(-12, -7.2), (12, -7.2)], width=0.12, dark=0.8)
    s.soot(circle(0, -1.5, 5.6), 0.45, 0.6)
    s.outline(box(-6.6, 4.8, -2.2, 9.0), box(2.2, 4.8, 6.6, 9.0), width=0.17, dark=0.5)
    s.rivets(*[(x, 9.5) for x in np.arange(-6.6, 6.7, 1.1)], radius=0.09)
    s.soot(box(-13, -17, 13, -7.6), 0.35, 0.6)
    return worn(s, (2, 2))


def back():
    s = Sheet((-13.4, 13.4), (-1.5, 24.4), 38, np.array(HULL) * 0.86, seed=407)
    s.groove([(0, 13), (0, 22)], width=0.3, dark=0.95)
    s.outline(box(-9.2, 13.5, -0.8, 21.4), box(0.8, 13.5, 9.2, 21.4), width=0.09, dark=0.7)
    s.outline(box(-10.2, 0.4, 10.2, 12.4), width=0.12, dark=0.8)
    s.soot(circle(-5.9, 8.6, 3.8), 0.6, 0.5)
    s.soot(circle(5.9, 8.6, 3.8), 0.6, 0.5)
    for x in (-5.9, 5.9):
        s.hole(box(x - 2.6, 1.0, x + 2.6, 4.6), PIT, 1.0)
    s.rivets(*[(x, z) for x in (-8.8, -1.2, 1.2, 8.8) for z in np.arange(14, 21.5, 1.4)], radius=0.09)
    drips(s, [(-7.0, 16.0), (-3.4, 14.0), (3.0, 15.0), (7.6, 14.2)], wide=0.5, long=5, amount=0.3)
    return worn(s)


def skin():
    s = Sheet((-20, 20), (-20, 20), 27, np.array(HULL) * 0.93, seed=409)
    s.patches(70, ((-20, -20), (20, 20)), amount=0.13, smallest=0.7, largest=3.4, step=0.4)
    stain(s, box(-20, -20, 20, 20), RUST, 0.10, 0.3)
    return worn(s, (1.2, 4), 0.16, 0.08)


def ribs():
    s = Sheet((-7, 7), (-7, 7), 36, (0.055, 0.055, 0.056), seed=411)
    y = np.abs(((np.arange(s.wide) + 0.5) / 36 - 7 + 6.6) % 2.2 - 0.85)
    s.colour *= (1.5 - 0.8 * np.clip(y, 0, 1))[None, :, None]
    return worn(s, (2, 2), 0.2, 0.1)


SHEETS = {"flank": flank, "face": face, "top": top, "back": back, "skin": skin, "ribs": ribs}


if __name__ == "__main__":
    draw(SHEETS)
