import numpy as np

from paint import Sheet, box, draw, stain

DENSITY = 100
PLAN = ((-5.1, 5.1), (-6.9, 11.6))
WING = ((4.7, 16.3), (-6.9, 4.0))
SIDE = ((4.4, 11.6), (-2.4, 1.4))
SPINE = ((-1.5, 1.5), (-4.5, 8.6))
WIDE = ((-8.4, 16.4), (-8.4, 11.8))
POD = ((0.0, 6.6), (-5.4, 5.0))
NOZZLE = ((0.0, 5.6), (-7.7, -5.9))

BASE = (0.42, 0.408, 0.385)
PALE = (0.53, 0.52, 0.50)
GREY = (0.24, 0.238, 0.232)
RED = (0.49, 0.082, 0.030)
SOOT = (0.05, 0.047, 0.044)
IRON = (0.215, 0.218, 0.215)


def flip(points):
    return [(-x, y) for x, y in points]


def sides(*points):
    return [list(points), flip(points)]


def nose_lines(s):
    for points in sides((0.72, 10.55), (2.40, 10.55), (2.33, 11.05), (0.72, 11.05)):
        s.hole(points, (0.055, 0.055, 0.058), 3)
        s.outline(points, dark=0.5)
    s.outline(box(-0.52, 10.30, 0.52, 11.12), width=0.03, dark=0.7)
    s.blend(s.area(box(-0.48, 10.34, 0.48, 11.08)) * 0.6, PALE)
    s.groove([(-2.73, 9.94), (2.73, 9.94)], [(-1.76, 9.94), (-1.76, 5.15)], [(1.76, 9.94), (1.76, 5.15)], width=0.034, dark=0.75)
    s.groove(*sides((0.93, 9.94), (0.93, 8.70)), *sides((1.76, 8.60), (0.4, 8.60)), *sides((1.76, 6.50), (0.7, 6.50)), dark=0.65)
    s.blend(s.area(box(-0.9, 8.75, 0.9, 9.9)) * 0.55, PALE)
    for points in sides((1.80, 5.15), (2.40, 5.15), (2.40, 9.42), (1.80, 9.42)):
        s.plate(points, 0.6, 0.06)
        s.outline(points, width=0.03, dark=0.6)
    s.groove(*sides((2.40, 9.42), (2.62, 9.42), (2.62, 8.3), (2.84, 7.9), (2.84, 7.05), (2.40, 7.05)), dark=0.6)


def body_lines(s):
    s.groove(*sides((4.55, 4.02), (4.12, 3.55), (4.12, -3.55)), *sides((4.95, 0.30), (4.12, 0.30)), width=0.034, dark=0.75)
    s.groove(*sides((4.40, -3.9), (4.40, -5.15)), *sides((3.95, -3.30), (4.95, -3.30)), *sides((0.8, -3.9), (4.2, -3.9), (4.2, -4.6)), dark=0.6)
    s.groove([(-3.71, 4.6), (3.71, 4.6)], width=0.034, dark=0.7)
    for points in [*sides((3.86, -5.2), (4.95, -5.2), (4.95, -6.74), (3.86, -6.74)), *sides((0.98, -6.16), (3.86, -6.16), (3.86, -6.74), (0.98, -6.74)), *sides((0.78, -5.2), (1.13, -5.2), (1.13, -6.74), (0.78, -6.74))]:
        s.marking(points, RED, 0.45)
    s.outline(*sides((3.86, -5.2), (4.95, -5.2), (4.95, -6.72), (3.86, -6.72)), dark=0.4)


def smoke(s, *spots):
    for x, y, wide, high, much in spots:
        stain(s, box(x - wide / 2, y - high / 2, x + wide / 2, y + high / 2), SOOT, much * 1.6, min(wide, high) * 0.36)


def deck():
    s = Sheet(*PLAN, DENSITY, BASE, seed=201)
    nose_lines(s)
    body_lines(s)
    s.groove([(-0.10, -4.75), (0.10, -4.75), (0.10, -2.62), (-0.10, -2.62), (-0.10, -4.75)], dark=0.7)
    s.groove(*sides((1.24, 0.36), (3.71, 0.36)), *sides((1.24, -2.78), (1.36, -2.78)), *sides((2.36, -2.78), (3.71, -2.78)), width=0.034, dark=0.75)
    s.outline(*sides((1.32, -3.36), (2.40, -3.36), (2.40, -0.58), (1.32, -0.58)), dark=0.6)
    for points in sides((1.24, -0.55), (2.45, -0.55), (2.45, 2.98), (1.24, 2.98)):
        s.blend(s.area(points) * 0.45, PALE)
    smoke(s, (1.85, -0.35, 1.1, 0.5, 0.75), (-1.85, -0.35, 1.1, 0.5, 0.75), (2.9, -3.3, 0.9, 0.7, 0.4), (-2.9, -3.3, 0.9, 0.7, 0.4), (2.1, 2.4, 1.2, 0.8, 0.28), (-2.3, 1.7, 1.0, 1.0, 0.28))
    smoke(s, (3.05, 7.9, 0.8, 1.5, 0.75), (-3.05, 7.9, 0.8, 1.6, 0.8), (3.0, 5.5, 0.7, 0.9, 0.35), (-2.9, 5.6, 0.7, 0.9, 0.35), (-1.0, 9.0, 0.5, 0.9, 0.3), (0.2, 7.0, 1.6, 0.6, 0.3))
    smoke(s, (4.5, 1.6, 0.4, 2.0, 0.35), (-4.5, 1.6, 0.4, 2.0, 0.35), (4.4, -2.0, 0.6, 1.6, 0.35), (-4.4, -2.0, 0.6, 1.6, 0.35), (2.4, -6.3, 1.6, 0.5, 0.6), (-2.4, -6.3, 1.6, 0.5, 0.6), (0, -4.6, 1.2, 0.8, 0.4))
    s.weather(flow=(0.4, 4), streaks=0.36, grime=0.42)
    return s


def belly():
    s = Sheet(*PLAN, DENSITY, (0.34, 0.333, 0.32), seed=203)
    nose_lines(s)
    body_lines(s)
    smoke(s, (3.0, 7.9, 0.9, 1.6, 0.8), (-3.0, 7.9, 0.9, 1.6, 0.8), (1.0, 3.2, 1.6, 1.4, 0.5), (-1.2, 3.0, 1.6, 1.2, 0.5), (3.1, -1.0, 1.2, 4.0, 0.6), (-3.1, -1.0, 1.2, 4.0, 0.6), (0, -5.6, 2.5, 0.8, 0.6))
    s.weather(flow=(0.4, 4), streaks=0.34, grime=0.42)
    return s


def rear_edge(x):
    return np.interp(x, [4.95, 12.76, 16.10], [-6.73, -3.80, -2.49])


def band_edge(x):
    return np.interp(x, [4.95, 6.3, 10.0, 13.3, 16.10], [-4.75, -4.3, -3.15, -2.05, -1.32])


def wing(seed, base, plates):
    def make():
        s = Sheet(*WING, DENSITY, base, seed=seed)
        for a, b in ((4.95, 5.95), (6.98, 8.30), (8.72, 9.62), (10.02, 12.88), (13.42, 15.08), (15.28, 16.12)):
            strip = [(a, band_edge(a)), (b, band_edge(b)), (b, rear_edge(b) - 0.1), (a, rear_edge(a) - 0.1)]
            s.marking(strip, RED, 0.6)
            s.outline(strip, width=0.026, dark=0.45)
        s.marking([(5.98, -1.45), (6.92, -1.45), (6.92, -5.75), (5.98, -6.15)], GREY, 0.15)
        s.groove([(15.34, 2.6), (15.34, band_edge(15.34))], [(12.90, 2.9), (12.90, band_edge(12.9))], [(12.62, 2.9), (12.62, band_edge(12.62))], [(8.36, 3.6), (8.36, 1.0), (9.45, 0.68)], [(8.36, 1.0), (7.35, 0.72), (6.87, 0.72)],
                 [(7.35, 3.7), (7.35, 0.72)], [(16.1, -0.55), (12.0, -1.35), (11.95, -0.72), (11.25, -0.72)], [(9.8, -0.72), (9.45, -0.72), (7.05, -3.15)], [(9.45, 0.68), (9.45, -0.72)], [(6.02, -0.55), (4.95, -0.55)], width=0.034, dark=0.75)
        s.groove([(16.1, 2.10), (11.25, 2.10)], [(5.45, -0.55), (5.45, -4.55)], dark=0.5)
        if plates:
            s.blend(s.area(box(6.02, -1.40, 6.86, 3.30)) * 0.6, PALE)
            s.outline(box(6.02, -1.40, 6.86, 3.30), box(9.85, -0.05, 11.20, 2.20), box(9.80, -0.95, 11.25, -0.50), box(14.80, 1.35, 15.45, 1.95), box(14.80, 0.55, 15.45, 1.15), box(5.98, -4.35, 6.92, -2.90), width=0.05, dark=0.55)
            s.blend(s.area(box(10.32, 0.37, 10.78, 0.93)) * 0.6, PALE)
        smoke(s, (14.6, 2.0, 1.2, 2.4, 0.75), (9.6, 3.0, 2.4, 0.9, 0.45), (7.8, 0.5, 0.7, 1.4, 0.75), (10.6, -1.3, 2.0, 0.9, 0.55), (14.5, -0.6, 0.7, 1.2, 0.35), (11.9, 1.0, 0.8, 1.6, 0.3), (8.4, -2.4, 0.9, 1.0, 0.3), (5.4, 1.6, 0.6, 1.4, 0.4))
        stain(s, [(11.4, -2.6), (10.9, -2.5), (9.6, -4.4), (10.0, -4.8), (11.0, -3.9)], SOOT, 1.0, 0.18)
        s.weather(flow=(0.4, 4), streaks=0.36, grime=0.42)
        return s
    return make


def side(seed):
    def make():
        s = Sheet(*SIDE, 120, BASE, seed=seed)
        s.blend(s.area([(11.6, -1.60), (5.3, 0.62), (5.3, 0.16), (11.6, -1.98)], 2) * 0.55, PALE)
        s.groove([(11.6, -1.90), (5.24, 0.12), (4.4, 0.12)], [(5.42, 1.2), (5.42, -1.35)], [(11.6, -1.60), (5.42, 0.60)], width=0.034, dark=0.78)
        s.outline([(7.15, -0.52), (6.20, -0.22), (6.28, -0.50), (7.00, -0.74)], box(4.80, -1.08, 5.38, 1.0), width=0.034, dark=0.7)
        smoke(s, (8.0, -1.25, 2.2, 0.5, 0.8), (6.3, -1.0, 1.4, 0.45, 0.55), (7.2, 0.25, 1.6, 0.35, 0.5), (9.8, -1.7, 1.2, 0.3, 0.4))
        s.weather(flow=(5, 0.4), streaks=0.32, grime=0.34)
        return s
    return make


def spine():
    s = Sheet(*SPINE, 130, (0.115, 0.117, 0.122), seed=219)
    s.groove(*[[(-1.5, y), (1.5, y)] for y in (3.2, 1.9, -0.9, -2.3)], *sides((0.42, 4.6), (0.13, -3.2)), dark=0.7)
    s.tone(box(-1.5, 1.9, 1.5, 3.2), 0.18)
    s.tone(box(-1.5, -2.3, 1.5, -0.9), -0.12)
    s.weather(flow=(0.3, 3), streaks=0.4, grime=0.35)
    return s


def trim():
    s = Sheet(*WIDE, 45, (0.385, 0.375, 0.355), seed=221)
    s.weather(flow=(1.2, 1.2), streaks=0.34, grime=0.45)
    return s


def metal():
    s = Sheet(*WIDE, 55, IRON, seed=223)
    s.blend(np.clip((s.noise(0.7, (0.5, 5), 5) - 0.50) * 4, 0, 1) * 0.42, (0.40, 0.40, 0.385))
    s.blend(np.clip((s.noise(0.9, (0.5, 4), 5) - 0.53) * 5, 0, 1) * 0.55, (0.085, 0.09, 0.09))
    s.metal += 0.2
    s.weather(flow=(0.4, 3), streaks=0.35, grime=0.3)
    return s


def pod():
    s = Sheet(*POD, DENSITY, IRON, seed=227, repeat=True)
    across = POD[0][1]
    s.blend(s.area(box(-1, -3.30, across + 1, 1.55)) * 0.75, (0.36, 0.36, 0.345))
    s.blend(np.clip((s.noise(0.7, (0.5, 5), 5) - 0.50) * 4, 0, 1) * 0.40, (0.46, 0.46, 0.44))
    s.blend(np.clip((s.noise(0.9, (0.4, 4), 5) - 0.53) * 5, 0, 1) * 0.60, (0.095, 0.10, 0.10))
    s.marking(box(-1, 3.68, across + 1, 4.42), RED, 0.5)
    for y0, y1 in ((-3.42, -3.26), (1.50, 1.66), (3.44, 3.58)):
        s.blend(s.area(box(-1, y0, across + 1, y1)) * 0.75, SOOT)
    s.blend(s.area(box(-1, 4.46, across + 1, 5.1)) * 0.7, PALE)
    s.groove([(0, 3.68), (across, 3.68)], [(0, 4.42), (across, 4.42)], dark=0.6)
    s.metal += 0.15
    s.weather(flow=(0.35, 2.5), streaks=0.35, grime=0.34)
    n = s.wide // 6
    fade = np.linspace(0, 1, n)[None, :, None]
    s.colour[:, -n:] = s.colour[:, -n:] * (1 - fade) + s.colour[:, :n][:, ::-1] * fade
    return s


def nozzle():
    s = Sheet(*NOZZLE, 130, IRON, seed=229, repeat=True)
    across = NOZZLE[0][1]
    s.marking(box(-1, -7.26, across + 1, -6.70), RED, 0.5)
    s.blend(s.area(box(-1, -6.66, across + 1, -5.0)) * 0.7, (0.09, 0.09, 0.092))
    s.soot(box(-1, -7.8, across + 1, -7.40), 0.75, 0.1)
    s.metal += 0.15
    s.weather(flow=(0.35, 2), streaks=0.35, grime=0.34)
    return s


SHEETS = {
    "deck": deck, "belly": belly, "wing_r": wing(205, BASE, True), "wing_l": wing(207, BASE, True), "low_r": wing(209, (0.34, 0.333, 0.32), False), "low_l": wing(211, (0.34, 0.333, 0.32), False),
    "side_r": side(213), "side_l": side(217), "spine": spine, "trim": trim, "metal": metal, "pod": pod, "nozzle": nozzle,
}


if __name__ == "__main__":
    draw(SHEETS)
