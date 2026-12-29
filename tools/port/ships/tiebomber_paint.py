import math

import numpy as np

from paint import Sheet, box, circle, draw, stain
from tieinter_paint import BLUE, BUMP, DUST, MESH, PATCH, RING, along, wear

ROUND = math.tau * 3.1
WIDE = (-10.7, 10.7)
FOLD, NOSE, TOP, SPAN = 3.36, 10.6, 7.5, math.hypot(3.30, 5.40)
TICK = (0.09, 0.095, 0.10)


def ticks(s, *spots, long=0.12, wide=0.045):
    for u, v in spots:
        for shift in (0, 0.1):
            s.blend(s.area(box(u, v + shift, u + long, v + shift + wide)), TICK)


def hoop(radius):
    return [(math.sin(math.tau * i / 72) * radius, math.cos(math.tau * i / 72) * radius) for i in range(73)]


def pod(seed):
    s = Sheet((0, ROUND), (-3.7, 8.7), 80, BLUE, seed=seed)
    s.groove([(0, 6.05), (ROUND, 6.05)], [(0, 1.7), (ROUND, 1.7)], dark=0.5)
    s.groove([(0, -2.9), (ROUND, -2.9)], width=0.02, dark=0.35)
    s.soot(box(0, 1.9, ROUND, 5.5), 0.14, 0.3)
    s.soot(box(0, -3.7, ROUND, -3.0), 0.18, 0.3)
    stain(s, box(0, 1.4, ROUND, 5.7), DUST, 0.12, 0.4)
    return s


def at(angle):
    return (angle % 360) / 360 * ROUND


def cabin_pod():
    s = pod(251)
    for i in range(8):
        s.groove([(at(22.5 + 45 * i), 5.7), (at(22.5 + 45 * i), 8.6)], width=0.024, dark=0.45)
    s.groove([(0, 7.3), (ROUND, 7.3)], width=0.024, dark=0.4)
    for a in (58, 122, 238, 302):
        s.groove([(at(a), -2.9), (at(a), 1.7)], dark=0.4)
    s.outline(box(at(60), -1.6, at(82), 0.2), box(at(278), -1.6, at(300), 0.2), dark=0.4)
    ticks(s, (at(12), 6.3), (at(66), 0.9), (at(294), 0.9), (at(118), -2.3), (at(242), -2.3))
    return wear(s, flow=(0.5, 4), grime=0.18, streaks=0.10)


def bomb_pod():
    s = pod(253)
    for a in (8, 48, 72, 108, 140, 196, 232, 262, 318, 344):
        s.groove([(at(a), -2.9), (at(a), 1.7)], width=0.024, dark=0.4)
    s.outline(box(at(350) - 0.9, -1.5, at(350) + 0.1, -0.1), box(at(54), -1.7, at(70), -0.3), box(at(168), -0.6, at(192), 1.2), box(at(326), 0.5, at(338), 1.5), dark=0.55)
    s.hole(box(at(300), -1.8, at(303), 0.6), PATCH, 0.4)
    s.outline(box(at(268), -2.5, at(284), 1.3), dark=0.4)
    ticks(s, (at(330), 1.15), (at(312), -0.4), (at(312), 0.7), (at(350), -2.4), (at(20), 5.75), (at(120), -1.4), (at(120), -0.4), (at(150), -2.2), (at(240), -1.2))
    s.hole(box(at(2), 5.7, at(5), 5.9), TICK, 0.2)
    return wear(s, flow=(0.5, 4), grime=0.18, streaks=0.10)


def knurl():
    s = Sheet((0, ROUND), (-4.6, -3.6), 112, BLUE, seed=255)
    x = (np.arange(s.wide) + 0.5) / s.density
    line = np.clip(1.4 - np.abs((x % 0.1) - 0.05) / 0.018, 0, 1)[None, :] * np.ones((s.high, 1))
    y = (np.arange(s.high) + 0.5) / s.density - 4.6
    line = line * ((y > -4.36) & (y < -3.76))[:, None]
    s.colour *= (1 - 0.45 * line)[..., None]
    s.height -= line * 0.8
    s.groove([(0, -4.4), (ROUND, -4.4)], dark=0.5)
    return wear(s, flow=(4, 0.5))


def dish():
    s = Sheet((-2.9, 2.9), (-2.9, 2.9), 112, BLUE, seed=257)
    s.colour *= 1.06
    for i in range(48):
        t = math.tau * i / 48
        s.groove([(math.sin(t) * 0.30, math.cos(t) * 0.30), (math.sin(t) * 2.26, math.cos(t) * 2.26)], width=0.026, dark=0.5)
    s.groove(hoop(2.32), width=0.06, dark=0.8)
    s.soot(circle(0, 0, 2.6), 0.22, 0.2)
    stain(s, circle(0, 0, 2.85), DUST, 0.18, 0.2)
    return wear(s, flow=(1, 1), grime=0.22)


def dome():
    s = Sheet((-3.2, 3.2), (-3.2, 3.2), 112, BLUE, seed=259)
    s.groove(hoop(2.95), dark=0.5)
    s.soot(circle(0, 0, 1.6), 0.16, 0.3)
    stain(s, circle(0, 0, 3.1), DUST, 0.12, 0.3)
    return wear(s, flow=(0.5, 3))


def window():
    s = Sheet((-2.5, 2.5), (-2.5, 2.5), 150, RING, seed=261)
    for i in range(8):
        t = math.radians(45 * i + 22.5)
        c, d = math.sin(t), math.cos(t)
        s.groove([(c * 2.1, d * 2.1), (c * 2.5, d * 2.5)], width=0.03, dark=0.9)
        for shift in (-0.24, -0.12, 0.12, 0.24):
            s.hole(circle(c * 2.33 + d * shift, d * 2.33 - c * shift, 0.028), (0.16, 0.15, 0.14), -0.5)
    stain(s, box(-2.5, -2.5, 2.5, 2.5), (0.13, 0.112, 0.095), 0.3, 0.1)
    s.rough[:] = 0.48
    return wear(s, grime=0.35)


def mid_out():
    s = Sheet(WIDE, (-3.5, 3.5), 96, BLUE, seed=263)
    for inset in (0.34, 1.02):
        s.outline(box(-NOSE + inset, -2.95 if inset < 1 else -2.55, NOSE - inset, 2.95 if inset < 1 else 2.55), width=0.03, dark=0.55)
    for way in (1, -1):
        s.outline(box(-2.6, 2.63 * way - 0.1, 0.9, 2.63 * way + 0.1), box(5.6, 2.63 * way - 0.1, 6.6, 2.63 * way + 0.1), dark=0.4)
        ticks(s, (6.0, 3.08 * way), (4.7, 3.08 * way), (-5.4, 3.08 * way), (-0.4, 3.08 * way))
    s.soot(box(2.0, -3.4, 5.5, 3.4), 0.18, 0.3)
    return wear(s)


def mid_in():
    s = Sheet(WIDE, (-3.5, 3.5), 96, BLUE, seed=265)
    s.outline(box(-NOSE + 0.4, -3.2, NOSE - 0.4, 3.2), dark=0.5)
    s.outline(box(7.1, -2.4, 9.4, 2.4), box(-9.2, -2.3, -0.2, 2.3), box(-5.0, -2.1, -2.0, 2.1), dark=0.5)
    s.groove([(-9.2, 0.3), (-5.0, 0.3)], [(-9.2, -0.3), (-5.0, -0.3)], [(-8.2, -2.3), (-8.2, 2.3)], dark=0.4)
    ticks(s, (9.8, 2.4), (9.8, -2.4), (7.4, 2.0), (7.4, -2.1), (-3.2, 2.1), (-6.4, -1.9))
    s.soot(box(-0.5, -3.3, 7.2, 3.3), 0.30, 0.4)
    stain(s, box(-0.2, -3.2, 7.4, 3.2), DUST, 0.35, 0.5)
    return wear(s, grime=0.22)


def slant(inner):
    s = Sheet(WIDE, (-0.2, 6.5), 96, BLUE, seed=267 + inner)
    for way in (1, -1):
        for shift in ((0.26, 0.70) if not inner else (0.16,)):
            s.groove(along((NOSE * way, 0), (TOP * way, SPAN), shift * way, 0.03, 0.97), width=0.03, dark=0.5)
        ticks(s, (8.9 * way, 2.0), (7.3 * way, 5.2))
    for v in ((SPAN - 0.26, SPAN - 0.62) if not inner else (SPAN - 0.16,)):
        s.groove([(-7.3, v), (7.3, v)], width=0.03, dark=0.5)
    s.outline([(8.95, 0.38), (4.4, 0.38), (4.3, 4.97), (6.82, 4.97)], [(-8.95, 0.38), (3.0, 0.38), (3.14, 4.97), (-6.82, 4.97)], width=0.03, dark=0.45)
    ticks(s, (1.9, 5.9), (-1.6, 5.9), (-4.6, 5.9), (5.0, 5.9))
    s.soot(box(2.6, -0.2, 4.9, 5.2), 0.18, 0.3)
    stain(s, box(-9.0, -0.2, 9.0, 0.6), DUST, 0.14, 0.4)
    return wear(s)


def cells():
    s = Sheet(WIDE, (-2.4, 5.0), 96, MESH, seed=271)
    pitch, line = 0.17, 0.15
    x, y = np.meshgrid((np.arange(s.wide) + 0.5) / s.density, (np.arange(s.high) + 0.5) / s.density)
    row = np.floor(y / line)
    across = (x + (row % 2) * pitch / 2) % pitch - pitch / 2
    up = y - (row + 0.5) * line
    knob = np.clip(1.15 - np.abs(across) / (pitch * 0.42) - np.abs(up) / (line * 0.42), 0, 1)
    shade = 0.75 + 0.5 * s.noise(2.5)
    s.blend(knob * 0.8, BUMP)
    s.colour *= shade[..., None]
    s.height += knob * 1.1
    s.rough[:] = 0.42
    return s


def rim():
    s = Sheet((0, 15), (0, 0.34), 112, BLUE, seed=273)
    s.groove([(-1, 0.17), (16, 0.17)], width=0.04, dark=0.7)
    return wear(s, flow=(5, 1))


def skin():
    s = Sheet((-9.2, 9.2), (-11.2, 11.2), 64, BLUE, seed=275)
    s.colour *= (0.90 + 0.2 * s.noise(0.5))[..., None]
    stain(s, box(-9.2, -11.2, 9.2, 11.2), DUST, 0.12, 0.2)
    return wear(s, flow=(1.0, 1.2), grime=0.20, streaks=0.10)


SHEETS = {
    "cabin_pod": cabin_pod, "bomb_pod": bomb_pod, "knurl": knurl, "dish": dish, "dome": dome, "window": window, "mid_out": mid_out, "mid_in": mid_in,
    "slant_out": lambda: slant(0), "slant_in": lambda: slant(1), "cells": cells, "rim": rim, "skin": skin,
}


if __name__ == "__main__":
    draw(SHEETS)
