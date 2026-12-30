import math

import numpy as np

from paint import Sheet, box, circle, draw, stain

METAL = (0.068, 0.076, 0.088)
DUST = (0.13, 0.145, 0.168)
ORANGE = (0.115, 0.052, 0.038)
SOOT = (0.018, 0.019, 0.021)
BIG = 145
LONG = 25.0


def worn(s, flow=(1.0, 2.5), grime=0.42, streaks=0.36):
    s.colour *= (0.80 + 0.40 * s.noise(0.7) - 0.02)[..., None]
    stain(s, box(s.across[0], s.up[0], s.across[1], s.up[1]), DUST, 0.18, 0.2)
    s.weather(flow=flow, grime=grime, streaks=streaks)
    return s


def turn(angle):
    return (BIG + angle) % 360 / 360 * LONG


def head():
    s = Sheet((0, LONG), (0, 4.95), 80, METAL, seed=11)
    s.colour[-round(1.62 * 80):] *= 0.55
    s.groove([(-1, 1.62), (LONG + 1, 1.62)], [(-1, 1.86), (LONG + 1, 1.86)], width=0.05, dark=0.85)
    for angle in (18, 48, 76, 106, 136, 168, 200, 214, 262, 288, 316, 344):
        x = turn(angle)
        lean = 0.25 if angle % 4 else -0.25
        s.groove([(x, 1.86), (x, 3.0), (x + lean, 3.5), (x + lean, 4.95)], width=0.05, dark=0.85)
        s.rivets(*[(x + 0.14, 2.0 + 0.24 * i) for i in range(5)], *[(x - 0.14, 2.0 + 0.24 * i) for i in range(5)], radius=0.034)
    s.groove(*[[(turn(a), 4.3), (min(turn(a) + 2.0, LONG), 4.3)] for a in (20, 80, 140, 205, 265, 320)], width=0.04, dark=0.7)
    s.rivets(*[(x, 4.72) for x in np.arange(0.2, LONG, 0.42)], radius=0.03)
    for angle, high in ((68, 4.1), (108, 3.6), (196, 4.25), (290, 4.3)):
        x = turn(angle)
        s.outline(box(x, high, x + 0.55, high + 0.32), width=0.03, dark=0.6)
        s.hole(box(x + 0.7, high, x + 0.84, high + 0.36), SOOT, 0.8)
        s.hole(box(x + 0.92, high, x + 1.06, high + 0.36), SOOT, 0.8)
    for angle in (74, 200):
        s.marking(box(turn(angle), 4.45, turn(angle) + 0.24, 4.68), ORANGE, 0.4)
    s.soot(box(-1, 0.6, LONG + 1, 1.7), 0.45, 0.25)
    return worn(s)


def cap():
    s = Sheet((-3, 3), (-3, 3), 90, METAL, seed=13)
    ring = lambda r: [(math.cos(math.tau * i / 72) * r, math.sin(math.tau * i / 72) * r) for i in range(73)]
    s.groove(ring(2.80), ring(2.62), width=0.05, dark=0.8)
    s.rivets(*[(math.cos(a) * 2.71, math.sin(a) * 2.71) for a in np.arange(0, math.tau, 0.13)], radius=0.026)
    for angle in (30, 110, 200, 285):
        a, b = math.radians(angle), math.radians(angle + 5)
        for k, colour in ((0, ORANGE), (1, SOOT)):
            p, q = a + (b - a) * k * 1.4, a + (b - a) * (k * 1.4 + 1)
            s.marking([(math.cos(p) * 2.35, math.sin(p) * 2.35), (math.cos(p) * 2.6, math.sin(p) * 2.6), (math.cos(q) * 2.6, math.sin(q) * 2.6), (math.cos(q) * 2.35, math.sin(q) * 2.35)], colour, 0.3)
    s.outline([(-0.35, 1.2), (0.1, 1.45), (0.35, 0.7), (0.1, 0.25)], width=0.035, dark=0.6)
    s.outline(box(0.6, -1.1, 1.0, -0.7), box(1.4, 0.6, 1.8, 1.0), box(-0.6, -1.9, -0.2, -1.6), box(0.35, 1.7, 0.8, 2.0), width=0.03, dark=0.6)
    s.rivets(*[(math.cos(a) * 1.42 - 1.12, math.sin(a) * 1.42 + 0.35) for a in np.arange(0, math.tau, 0.35)], radius=0.022)
    return worn(s, (1, 1))


def ring():
    s = Sheet((0, 32), (0, 4.52), 62, METAL, seed=17)
    for x in np.arange(1.2, 32, 2.65):
        s.groove([(x, 0), (x, 4.0)], width=0.05, dark=0.85)
        s.rivets(*[(x + 0.16, 0.5 + 0.4 * i) for i in range(7)], *[(x - 0.16, 0.5 + 0.4 * i) for i in range(7)], radius=0.034)
    s.groove([(-1, 1.45), (33, 1.45)], width=0.04, dark=0.7)
    s.groove([(-1, 3.72), (33, 3.72)], width=0.06, dark=0.9)
    for x in (3.4, 9.6, 14.2, 21.0, 27.8):
        s.outline(box(x, 0.55, x + 1.2, 1.3), width=0.035, dark=0.6)
        s.grille((x + 1.5, 0.7), (0.5, 0.4), 3)
    for x in (6.1, 18.4, 26.0):
        s.marking([(x, 3.1), (x + 0.28, 3.1), (x + 0.14, 3.42)], ORANGE, 0.3)
    s.soot(box(-1, -0.5, 33, 1.0), 0.55, 0.45)
    s.soot(box(-1, 3.8, 33, 4.6), 0.5, 0.2)
    return worn(s)


def skirt():
    s = Sheet((0, 27), (0, 2.1), 74, np.array(METAL) * 0.86, seed=19)
    for angle in (15, 41, 69, 98, 127, 157, 186, 215, 243, 273, 303, 339):
        x = angle / 360 * 27
        s.outline(box(x - 0.72, 0.18, x + 0.72, 1.92), width=0.035, dark=0.6)
        s.rivets(*[(x + dx, y) for dx in (-0.62, 0.62) for y in (0.32, 0.75, 1.2, 1.76)], radius=0.03)
        s.groove([(x - 0.72, 1.5), (x + 0.72, 1.5)], width=0.03, dark=0.5)
    for angle in (92, 210, 268, 345):
        x = angle / 360 * 27
        s.marking(box(x, 1.55, x + 0.2, 1.82), ORANGE, 0.4)
    s.soot(box(-1, 1.85, 28, 2.4), 0.6, 0.2)
    s.soot(box(-1, -0.4, 28, 0.2), 0.4, 0.2)
    return worn(s, (0.5, 3))


def skin():
    s = Sheet((-6, 6), (-6, 6), 72, METAL, seed=23)
    s.patches(60, ((-6, -6), (6, 6)), amount=0.12)
    return worn(s, (0.8, 1.6), 0.28, 0.2)


def lens():
    s = Sheet((-1, 1), (-1, 1), 90, (0.018, 0.018, 0.022), seed=29)
    x, y = np.meshgrid((np.arange(s.wide) + 0.5) / 90 - 1, 1 - (np.arange(s.high) + 0.5) / 90)
    r = np.hypot(x, y)
    s.blend(np.clip((r - 0.35) * 1.3, 0, 1) * np.clip(y + 0.25, 0, 1) * 0.5, (0.20, 0.215, 0.24))
    s.blend(np.clip(1.25 - np.hypot((x + 0.30) / 0.20, (y - 0.42) / 0.13), 0, 1) * 0.9, (0.75, 0.78, 0.82))
    s.blend(np.clip(1 - np.hypot((x - 0.35) / 0.22, (y + 0.5) / 0.10), 0, 1) * 0.35, (0.25, 0.26, 0.28))
    s.blend(np.clip((r - 0.93) * 14, 0, 1), (0.02, 0.02, 0.02))
    s.rough[:] = 0.08
    return s


SHEETS = {"head": head, "cap": cap, "ring": ring, "skirt": skirt, "skin": skin, "lens": lens}


if __name__ == "__main__":
    draw(SHEETS)
