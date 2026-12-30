import math

import numpy as np

from paint import Sheet, box, circle, draw, stain

BLUE = (0.335, 0.425, 0.485)
MATTE = (0.115, 0.125, 0.135)
PATCH = (0.15, 0.16, 0.17)
SOOT = (0.045, 0.048, 0.052)
DUST = (0.40, 0.35, 0.27)
RING = (0.040, 0.036, 0.034)
MESH = (0.013, 0.0125, 0.0125)
BUMP = (0.105, 0.100, 0.088)

FLAT = ((-5.1, 14.5), (-3.2, 3.2))
SLANT = ((-5.1, 14.5), (-0.2, 5.8))
SPAN = math.hypot(3.09, 4.72)
FOLD, RAIL, TIP, CUT, REAR = 3.06, 2.6, 14.4, 2.55, -5.02
BALL = 3.1


def wear(s, flow=(5, 0.4), grime=0.17, streaks=0.10):
    s.weather(flow=flow, grime=grime, streaks=streaks)
    return s


def along(a, b, shift, start=0.0, stop=1.0):
    a, b = np.array(a, float), np.array(b, float)
    way = b - a
    side = np.array([-way[1], way[0]]) / np.hypot(*way)
    return [tuple(a + way * start + side * shift), tuple(a + way * stop + side * shift)]


def mid(inner):
    s = Sheet(*FLAT, 112, BLUE, seed=31 + inner)
    for way in (1, -1):
        s.groove([(REAR, 2.95 * way), (TIP, 2.95 * way)], [(-4.6, 2.62 * way), (TIP, 2.68 * way)], [(-4.6, 2.82 * way), (CUT, 2.82 * way)], width=0.03, dark=0.55)
        s.groove([(CUT, RAIL * way), (CUT, FOLD * way)], [(9.8, RAIL * way), (9.8, FOLD * way)], [(5.6, 2.68 * way), (5.6, 2.95 * way)], dark=0.5)
        s.outline(box(13.2, min(2.7 * way, 2.92 * way), 14.1, max(2.7 * way, 2.92 * way)), width=0.03, dark=0.6)
        s.soot(box(12.6, min(RAIL * way, FOLD * way), 14.5, max(RAIL * way, FOLD * way)), 0.12, 0.3)
        s.rivets(*[(u, 2.88 * way) for u in np.arange(-4.4, 14, 0.8)], radius=0.022)
        s.groove([(1.0, 0.95 * way), (1.0, 2.6 * way)], [(-1.2, 1.3 * way), (-0.3, 2.0 * way), (0.9, 2.0 * way)], dark=0.5)
    s.groove([(REAR + 0.14, -2.9), (REAR + 0.14, 2.9)], [(-4.6, -2.6), (-4.6, 2.6)], width=0.03, dark=0.55)
    s.soot(box(-1.3, -2.6, 1.3, 2.6), 0.22, 0.3)
    stain(s, box(-1.2, -2.0, 1.2, 2.0), DUST, 0.35, 0.4)
    return wear(s)


def slant(inner):
    s = Sheet(*SLANT, 112, BLUE, seed=41 + inner)
    nose, far, back = (TIP, 0.35), (1.32, SPAN), (-3.14, SPAN)
    for shift, start in ((0.12, 0.02), (0.30, 0.013), (0.42, 0.072)):
        s.groove(along(nose, far, shift, start, 0.985), width=0.03, dark=0.55)
    for shift, stop in ((0.14, 0.28), (0.34, 1.1)):
        s.groove([(REAR + 0.2, shift), (TIP - stop, shift)], width=0.03, dark=0.55)
        s.groove(along(back, (REAR, 0.0), shift, 0.02, 0.98), width=0.03, dark=0.5)
        s.groove([(-3.0, SPAN - shift), (1.2, SPAN - shift)], width=0.03, dark=0.5)
    for side in (1, -1):
        s.groove(along((-0.2, 0.0), (0.62, SPAN), 0.30 * side, 0.02, 0.95), along((-0.2, 0.0), (0.62, SPAN), 0.42 * side, 0.06, 0.9), width=0.03, dark=0.6)
    s.soot([(-0.9, -0.1), (0.7, -0.1), (0.9, 1.4), (-0.6, 1.4)], 0.15, 0.3)
    s.soot([(12.2, -0.1), (14.5, -0.1), (14.5, 0.4), (12.2, 1.1)], 0.12, 0.3)
    s.rivets(*[tuple(np.array(nose) + (np.array(far) - np.array(nose)) * t + np.array([-0.07, -0.19])) for t in np.linspace(0.06, 0.95, 16)], radius=0.022)
    return wear(s)


def cells():
    s = Sheet((-5.1, 14.5), (-2.9, 5.6), 112, MESH, seed=51)
    pitch, row = 0.158, 0.137
    x, y = np.meshgrid((np.arange(s.wide) + 0.5) / s.density, (np.arange(s.high) + 0.5) / s.density)
    line = np.floor(y / row)
    across = (x + (line % 2) * pitch / 2) % pitch - pitch / 2
    up = y - (line + 0.5) * row
    knob = np.clip(1.15 - np.abs(across) / (pitch * 0.40) - np.abs(up) / (row * 0.44), 0, 1)
    shade = 0.75 + 0.5 * s.noise(2.5)
    s.blend(knob * 0.9, BUMP)
    s.colour *= shade[..., None]
    s.height += knob * 1.1
    s.rough[:] = 0.42
    stain(s, box(-5, -2.9, 14.5, 5.6), (0.10, 0.085, 0.06), 0.16, 0.2)
    return s


def rim():
    s = Sheet((0, 15), (0, 0.34), 112, BLUE, seed=61)
    s.groove([(-1, 0.105), (16, 0.105)], [(-1, 0.235), (16, 0.235)], width=0.04, dark=0.75)
    for u in (1.8, 4.3, 7.7, 10.6, 13.1):
        s.groove([(u, 0), (u, 0.34)], dark=0.4)
    return wear(s, flow=(5, 1))


def skin():
    s = Sheet((-5.5, 16.5), (-8.5, 8.5), 64, BLUE, seed=71)
    s.colour *= (0.90 + 0.2 * s.noise(0.5))[..., None]
    stain(s, box(-5.5, -8.5, 16.5, 8.5), DUST, 0.10, 0.2)
    return wear(s, flow=(1.2, 1.0), grime=0.20, streaks=0.10)


def spot(x, z):
    far = math.hypot(x, z)
    return (x / far * math.asin(min(1, far)) * BALL, z / far * math.asin(min(1, far)) * BALL) if far else (0, 0)


def sweep(points, steps=8):
    out = []
    for (x0, z0), (x1, z1) in zip(points, points[1:]):
        out += [spot(x0 + (x1 - x0) * i / steps, z0 + (z1 - z0) * i / steps) for i in range(steps + 1)]
    return out


def ray(angle, start, stop):
    c, d = math.cos(math.radians(angle)), math.sin(math.radians(angle))
    return sweep([(c * start, d * start), (c * stop, d * stop)])


def sector(a, b, inner, outer):
    turns = [math.radians(a + (b - a) * i / 10) for i in range(11)]
    return [spot(math.cos(t) * inner, math.sin(t) * inner) for t in turns] + [spot(math.cos(t) * outer, math.sin(t) * outer) for t in turns[::-1]]


def lids(s):
    for way in (1, -1):
        gap = [(math.sin(math.radians(a)) * 0.578, 0.816 * way) for a in np.linspace(-90, 90, 41)]
        s.groove([spot(x, z) for x, z in gap], width=0.07, dark=0.9)
    return s


def ball_marks(s):
    s.groove(ray(42, 0.61, 1), ray(138, 0.61, 1), ray(-42, 0.61, 1), ray(-138, 0.61, 1), width=0.026, dark=0.4)
    s.groove(ray(14, 0.63, 1), ray(166, 0.63, 1), ray(-16, 0.63, 1), ray(-164, 0.63, 1), width=0.024, dark=0.35)


def front():
    s = Sheet((-5, 5), (-5, 5), 112, BLUE, seed=81)
    ball_marks(s)
    for way in (1, -1):
        s.groove(sweep([(0.24 * way, 0.80), (0.27 * way, 0.55)]), sweep([(0.15 * way, -0.61), (0.21 * way, -0.80)]), dark=0.6)
        s.blend(s.area(sector(90 - 22 * way, 90 - 55 * way, 0.60, 0.645)), MATTE)
        s.blend(s.area(sweep([(0.58 * way, 0.135), (0.76 * way, 0.13), (0.82 * way, 0.05), (0.88 * way, 0.14), (0.93 * way, 0.14), (0.93 * way, -0.14), (0.88 * way, -0.14), (0.82 * way, -0.05), (0.76 * way, -0.13), (0.58 * way, -0.135)])), MATTE)
        s.hole([spot(x, z) for x, z in ((0.74 * way, -0.40), (0.80 * way, -0.42), (0.78 * way, -0.48), (0.72 * way, -0.45))], PATCH, 0.4)
        s.soot([spot(x, z) for x, z in ((0.20 * way, -0.60), (0.38 * way, -0.60), (0.38 * way, -0.80), (0.20 * way, -0.80))], 0.35, 0.12)
    s.plate(sweep([(-0.10, -0.66), (0.10, -0.66), (0.14, -0.78), (-0.14, -0.78)], 4), 0.5)
    s.soot(circle(0, 0, BALL * 0.66), 0.25, 0.12)
    return wear(lids(s), flow=(0.5, 4), grime=0.16, streaks=0.10)


def rear():
    s = Sheet((-5, 5), (-5, 5), 112, BLUE, seed=83)
    ball_marks(s)
    s.blend(s.area([spot(x, z) for x, z in ((-0.30, 0.86), (0.30, 0.86), (0.30, 0.815), (0.10, 0.78), (0.09, 0.735), (-0.09, 0.735), (-0.10, 0.78), (-0.30, 0.815))]), PATCH)
    for way in (1, -1):
        s.groove(sweep([(0.09 * way, 0.735), (0.09 * way, 0.62)]), sweep([(0.33 * way, 0.56), (0.52 * way, 0.50)]), dark=0.5)
        s.blend(s.area(sweep([(0.58 * way, 0.12), (0.72 * way, 0.14), (0.83 * way, 0.05), (0.88 * way, 0.14), (0.93 * way, 0.14), (0.93 * way, -0.14), (0.88 * way, -0.14), (0.83 * way, -0.05), (0.72 * way, -0.14), (0.58 * way, -0.12)])), MATTE)
        s.hole([spot(x, z) for x, z in ((0.26 * way, -0.63), (0.32 * way, -0.62), (0.32 * way, -0.68), (0.26 * way, -0.69))], PATCH, 0.4)
        s.soot(sector(-12 if way > 0 else 168, 12 if way > 0 else 192, 0.62, 0.9), 0.18, 0.2)
    s.hole([spot(x, z) for x, z in ((-0.02, -0.66), (0.12, -0.66), (0.12, -0.80), (-0.02, -0.80))], PATCH, 0.3)
    s.soot(circle(0, 0, BALL * 0.69), 0.15, 0.12)
    return wear(lids(s), flow=(0.5, 4), grime=0.16, streaks=0.10)


def hatch():
    s = Sheet((-1.9, 1.9), (-1.9, 1.9), 170, BLUE, seed=91)
    r = 1.74
    s.groove([(math.sin(math.tau * i / 60) * r * 0.90, math.cos(math.tau * i / 60) * r * 0.90) for i in range(61)], dark=0.6)
    for way in (1, -1):
        s.groove([(0.22 * way, 0.40), (0.22 * way, 0.52), (0.62 * way, 0.52), (0.62 * way, 0.0), (1.2 * way, 0.0), (1.2 * way, -0.9)], [(0.255 * way, -1.45), (0.255 * way, 0.25)], [(0.62 * way, -1.3), (0.62 * way, 0.0)], dark=0.7)
        s.outline([(0.84 * way, 0.40), (1.28 * way, 0.40), (1.02 * way, 0.90), (0.84 * way, 0.90)], width=0.03, dark=0.6)
        s.hole(box(0.41 * way - 0.05, 0.24, 0.41 * way + 0.05, 0.34), PATCH, 0.4)
        s.hole(box(0.98 * way - 0.06, 0.12, 0.98 * way + 0.06, 0.24), PATCH, 0.4)
    s.hole(box(-0.52, 0.72, -0.38, 0.86), PATCH, 0.5)
    s.hole(box(0.42, 1.2, 0.54, 1.32), PATCH, 0.5)
    s.groove(*[[(x, 0.88), (x, 1.20)] for x in (-0.1, 0.1)], dark=0.4)
    for i in range(12):
        t = math.tau * (i + 0.5) / 12
        s.hole(circle(math.sin(t) * 1.65, math.cos(t) * 1.65, 0.035), PATCH, 0.5)
    stain(s, [(math.sin(math.tau * i / 40) * 1.8, math.cos(math.tau * i / 40) * 1.8) for i in range(40)], DUST, 0.10, 0.2)
    stain(s, box(-1.15, -1.45, 1.15, 0.35), DUST, 0.32, 0.12)
    stain(s, [(math.sin(math.tau * i / 40) * k, math.cos(math.tau * i / 40) * k) for k, turns in ((1.8, range(41)), (1.62, range(40, -1, -1))) for i in turns], DUST, 0.35, 0.06)
    return wear(s, flow=(0.8, 0.8))


def belly():
    s = Sheet((-1.9, 1.9), (-1.9, 1.9), 170, BLUE, seed=93)
    s.groove([(math.sin(math.tau * i / 60) * 1.42, math.cos(math.tau * i / 60) * 1.42) for i in range(61)], dark=0.6)
    s.groove([(-1.7, 0), (-0.6, 0)], [(0.6, 0), (1.7, 0)], [(0.45, -0.45), (1.0, -1.0)], [(-0.45, -0.45), (-1.0, -1.0)], dark=0.65)
    s.outline([(-0.42, 1.38), (0.42, 1.38), (0.42, 0.62), (0.20, 0.42), (-0.20, 0.42), (-0.42, 0.62)], dark=0.6)
    s.groove([(0, 1.38), (0, 0.42)], dark=0.5)
    s.outline([(0.70, 0.72), (1.12, 0.72), (1.22, 0.30), (0.85, 0.30), (0.78, 0.45), (0.70, 0.45)], [(-0.45, -0.80), (0.45, -0.80), (0.32, -1.20), (-0.32, -1.20)], dark=0.6)
    s.hole(box(-0.26, -1.36, 0.10, -1.24), PATCH, 0.4)
    s.soot(box(-0.8, -0.8, 0.8, 0.8), 0.08, 0.4)
    return wear(s, flow=(0.6, 3))


def window():
    s = Sheet((-2, 2), (-2, 2), 170, RING, seed=95)
    for a in (0, 45, 90, 135, 180, 225, 270, 315):
        c, d = math.sin(math.radians(a)), math.cos(math.radians(a))
        for shift in (-0.10, 0.10):
            s.groove([(c * 1.62 + d * shift, d * 1.62 - c * shift), (c * 1.92 + d * shift, d * 1.92 - c * shift)], width=0.03, dark=0.9)
        for shift in (-0.32, -0.22, 0.22, 0.32):
            s.hole(circle(c * 1.76 + d * shift, d * 1.76 - c * shift, 0.028), (0.16, 0.15, 0.14), -0.5)
    stain(s, box(-2, -2, 2, 2), (0.13, 0.112, 0.095), 0.3, 0.1)
    s.rough[:] = 0.48
    return wear(s, grime=0.35)


def stern():
    s = Sheet((-2.1, 2.1), (-2.1, 2.1), 170, BLUE, seed=97)
    for a in (28, 36, 44, 136, 144, 152, 208, 216, 224, 316, 324, 332):
        c, d = math.cos(math.radians(a)), math.sin(math.radians(a))
        s.groove([(c * 1.46, d * 1.46), (c * 1.88, d * 1.88)], width=0.035, dark=0.55)
    s.hole([(0.62, 1.44), (0.80, 1.36), (0.88, 1.52), (0.70, 1.60)], PATCH, 0.4)
    for way in (1, -1):
        s.outline([(1.50 * way, 0.25), (1.75 * way, 0.25), (1.75 * way, -0.25), (1.50 * way, -0.25)], dark=0.45)
    s.groove([(math.sin(math.tau * i / 60) * 1.94, math.cos(math.tau * i / 60) * 1.94) for i in range(61)], dark=0.6)
    s.soot(circle(0, 0, 1.22), 0.2, 0.1)
    return wear(s, flow=(0.5, 3))


SHEETS = {
    "front": front, "rear": rear, "hatch": hatch, "belly": belly, "window": window, "stern": stern, "mid_out": lambda: mid(0), "mid_in": lambda: mid(1),
    "slant_out": lambda: slant(0), "slant_in": lambda: slant(1), "cells": cells, "rim": rim, "skin": skin,
}


if __name__ == "__main__":
    draw(SHEETS)
