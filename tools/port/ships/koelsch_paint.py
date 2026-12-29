import math

import numpy as np

from paint import Sheet, box, draw

FLAT = ((-4.8, 4.8), (-30.4, 12.3))
WING = ((0.0, 9.2), (2.4, 11.8))
HOOD = ((-14.0, 1.0), (1.0, 3.6))
NACELLE = ((0.0, 9.0), (-8.2, 13.3))
SOCKET = ((0.0, 6.16), (1.0, 3.5))
DOME = ((0.0, 5.65), (0.0, 0.9))

YELLOW = (0.78, 0.47, 0.012)
CHROME = (0.80, 0.80, 0.79)
RED = (0.42, 0.022, 0.012)
BLACK = (0.012, 0.012, 0.012)
BLUE = (0.012, 0.028, 0.13)
SILVER = (0.60, 0.61, 0.62)


def page(place, density, seed):
    s = Sheet(*place, density, YELLOW, seed=seed)
    s.rough[:] = 0.27
    return s


def chrome(s, mask, colour=CHROME, rough=0.07, leafy=0.10):
    leaf = np.clip((s.noise(0.8, (0.8, 2.6), octaves=2) - 0.5) * 3, -1, 1)
    s.blend(mask, colour)
    s.colour *= 1 + (mask * leaf * 0.05)[..., None]
    s.metal = np.maximum(s.metal * (1 - mask), mask)
    s.rough = s.rough * (1 - mask) + mask * (rough + 0.04 * np.clip(leaf, 0, 1))
    s.height += mask * leaf * leafy


def clean(s, flow=(0.4, 5)):
    rough = s.rough.copy()
    s.weather(flow=flow, grime=0.05, streaks=0.04)
    s.rough = rough + (s.rough - rough) * 0.25
    return s


def bent(points, steps=8):
    ends = [np.array(p, float) for p in points]
    ends = [2 * ends[0] - ends[1]] + ends + [2 * ends[-1] - ends[-2]]
    out = []
    for a, b, c, d in zip(ends, ends[1:], ends[2:], ends[3:]):
        for t in np.linspace(0, 1, steps, endpoint=False):
            out.append(tuple(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3)))
    return out + [tuple(ends[-2])]


def sides(*paths):
    return [p for path in paths for p in (path, [(-x, y) for x, y in path])]


def ellipse(x, y, a, b, count=32):
    return [(x + math.cos(math.tau * i / count) * a, y + math.sin(math.tau * i / count) * b) for i in range(count)]


def deck():
    s = page(FLAT, 88, 11)
    front = bent([(-4.8, 7.4), (-3.0, 6.3), (-2.2, 5.75), (-1.2, 5.2), (0, 5.0), (1.2, 5.2), (2.2, 5.75), (3.0, 6.3), (4.8, 7.4)])
    chrome(s, s.area([(-4.8, 12.3)] + front + [(4.8, 12.3)]), rough=0.16)
    s.groove(front, width=0.03, dark=0.5)
    s.groove(*sides(bent([(1.6, -4.7), (2.6, -3.3), (3.55, -1.8)]), [(3.35, -0.75), (3.95, 1.3), (4.5, 1.45)], [(0.7, -8.3), (0.95, -8.6), (1.7, -9.0)]), width=0.026, dark=0.45)
    s.blend(s.area([(-1.30, -2.45), (-1.36, -3.0), (-1.33, -3.9), (-1.42, -3.0), (-1.52, -2.95)]), RED)
    return clean(s)


def belly():
    s = page(FLAT, 88, 13)
    chrome(s, np.ones_like(s.metal), leafy=0.7)
    s.groove(*sides(bent([(1.0, 11.0), (2.6, 9.45), (3.7, 7.1), (4.12, 4.93), (4.08, 2.4)]), [(2.05, 3.7), (3.9, 3.7)], [(2.6, 0.3), (4.4, 0.3)], bent([(3.9, 0.2), (2.2, -2.4), (1.3, -4.6)]), [(0.0, -4.7), (1.3, -4.6), (2.3, -4.9)], [(0.5, -7.2), (1.0, -7.35), (1.55, -7.1)], [(0.0, -9.4), (0.9, -9.3), (1.6, -9.0)]), width=0.03, dark=0.6)
    for way in (1, -1):
        s.hole(ellipse(1.7 * way, 3.7, 0.23, 0.23), BLACK, 0.4)
        s.hole(ellipse(1.28 * way, -8.25, 0.12, 0.23), BLACK, 0.4)
        for x, y, a, b in ((1.7 * way, 3.7, 0.27, 0.27), (1.28 * way, -8.25, 0.15, 0.27)):
            dark = s.area(ellipse(x, y, a, b))
            s.metal *= 1 - dark
            s.outline(ellipse(x, y, a, b), width=0.02, dark=0.5)
    return clean(s)


def wing(top):
    s = page(WING, 90, 21 + top)
    line = bent([(0.0, 6.4), (2.9, 6.22), (4.6, 5.86), (9.2, 5.3)])
    chrome(s, s.area([(0.0, 11.8)] + line + [(9.2, 11.8)]), rough=0.16 if top else 0.07, leafy=0.10 if top else 0.6)
    s.groove(line, width=0.02, dark=0.35)
    if not top:
        s.groove([(4.3, 4.76), (9.2, 4.76)], width=0.03, dark=0.5)
    return clean(s)


def hood(way):
    s = page(HOOD, 130, 31 + (way > 0))
    s.groove([(-8.15, 3.6), (-8.3, 2.4), (-8.45, 1.0)], width=0.022, dark=0.6)
    at = -3.38
    for shape in ("bar", "ring", "open", "bars", "open", "ring"):
        if shape in ("ring", "bar"):
            s.blend(s.area(ellipse(at, 1.85, 0.068, 0.058)), BLACK)
            s.blend(s.area(ellipse(at, 1.85, 0.048, 0.038)), YELLOW)
            if shape == "bar":
                s.blend(s.area(box(at - 0.012, 1.80, at + 0.012, 1.90)), BLACK)
        elif shape == "open":
            s.blend(s.area(ellipse(at, 1.85, 0.045, 0.055)), BLACK)
            s.blend(s.area(ellipse(at + 0.035, 1.85, 0.045, 0.045)), YELLOW)
        else:
            s.blend(s.area(box(at - 0.07, 1.838, at + 0.07, 1.862)), BLACK)
            for x in (-0.06, 0.0, 0.06):
                s.blend(s.area(box(at + x - 0.012, 1.81, at + x + 0.012, 1.89)), BLACK)
        at -= 0.20
    s.blend(s.area(ellipse(-5.72, 2.02, 0.26, 0.11)), RED)
    s.blend(s.area(ellipse(-5.66, 2.02, 0.17, 0.065)), YELLOW)
    for x in (-5.76, -5.70, -5.64, -5.58):
        s.blend(s.area(box(x - 0.014, 1.985, x + 0.014, 2.055)), RED)
    if way < 0:
        for x, z in ((-5.70, 2.56), (-5.90, 2.54), (-5.64, 2.44), (-5.80, 2.42), (-5.98, 2.40), (-5.84, 2.29), (-6.03, 2.27)):
            s.hole(ellipse(x, z, 0.055, 0.055), BLACK, 0.5)
    return clean(s, (5, 0.4))


def nacelle():
    s = page(NACELLE, 100, 41)
    chrome(s, s.area(box(0, 5.36, 9, 13.3)))
    s.groove([(0, 5.36), (9, 5.36)], width=0.03, dark=0.5)
    s.groove(*[[(u, 1.85), (u, 10.6)] for u in (2.25, 6.75)], width=0.02, dark=0.4)
    across = (np.arange(s.wide) + 0.5) / s.density
    up = s.up[1] - (np.arange(s.high) + 0.5) / s.density
    ragged = 0.25 + 0.42 * s.noise(0.45, (0.5, 3), octaves=3)
    burnt = np.clip((up[:, None] - ragged) / 0.28, 0, 1) * (up[:, None] < 1.80)
    s.blend(burnt * 0.97, (0.014, 0.013, 0.012))
    s.rough += burnt * 0.25
    for u in (2.25, 6.75):
        s.blend(s.area([(u - 0.17, 2.62), (u - 0.05, 2.48), (u, 2.20), (u + 0.05, 2.48), (u + 0.17, 2.62)]), RED)
        for a, b in ((-0.78, -0.30), (0.30, 0.78)):
            s.blend(s.area(box(u + a, 2.52, u + b, 2.60)), RED)
    return clean(s, (0.3, 4))


def socket():
    s = page(SOCKET, 130, 51)
    for u in (6.16 * 72 / 360, 6.16 * 288 / 360):
        s.blend(s.area(box(u - 0.23, 3.17, u + 0.23, 3.26)), RED)
        s.blend(s.area([(u - 0.13, 3.11), (u + 0.13, 3.11), (u, 2.92)]), RED)
    s.groove([(0, 3.335), (6.16, 3.335)], width=0.03, dark=0.7)
    return clean(s, (0.4, 3))


def dome():
    s = Sheet(*DOME, 200, SILVER, seed=61)
    s.rough[:] = 0.27
    s.metal[:] = 0.55
    at = lambda degrees: 5.65 * degrees / 360

    def panel(a, b, low, high, colour=BLUE):
        mask = s.area(box(at(a), low, at(b), high), 0.5)
        s.blend(mask, colour)
        s.metal *= 1 - mask
        s.outline(box(at(a), low, at(b), high), width=0.012, dark=0.5)

    panel(0, 360, 0.0, 0.055, (0.02, 0.022, 0.03))
    for a in (4, 18, 32, 46, 78, 92, 106, 120, 226, 240, 254, 268, 300, 314, 328, 342):
        panel(a, a + 11, 0.10, 0.27)
    panel(136, 156, 0.10, 0.27)
    panel(204, 218, 0.10, 0.27)
    for a in range(0, 360, 60):
        panel(a + 6, a + 54, 0.60, 0.70)
    panel(0, 360, 0.755, 0.79)
    s.groove([(0, 0.32), (5.65, 0.32)], [(0, 0.56), (5.65, 0.56)], width=0.012, dark=0.5)
    s.groove(*[[(at(a), 0.32), (at(a), 0.56)] for a in (30, 75, 120, 150, 210, 240, 285, 330)], width=0.012, dark=0.4)
    return clean(s, (1, 1))


SHEETS = {
    "deck": deck, "belly": belly, "wing_top": lambda: wing(1), "wing_low": lambda: wing(0), "hood_right": lambda: hood(1), "hood_left": lambda: hood(-1),
    "nacelle": nacelle, "socket": socket, "dome": dome,
}


if __name__ == "__main__":
    draw(SHEETS)
