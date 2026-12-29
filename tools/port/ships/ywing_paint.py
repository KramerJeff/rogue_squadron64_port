import numpy as np

from paint import Sheet, box, circle, draw, stain

DENSITY = 100
WORKS_DENSITY = 80
HEAD = ((9.0, 22.0), (-4.6, 4.6))
SIDE = ((9.0, 22.0), (-2.3, 1.7))
ROOF = ((9.0, 19.0), (-2.0, 2.0))
CAB = ((9.0, 19.0), (0.4, 2.4))
WORKS = ((-9.8, 10.4), (-8.5, 8.5))
FLANK = ((-9.8, 10.6), (-3.0, 2.4))
STERN = ((-3.2, 3.2), (-3.0, 2.4))
TURN = 12.7
NACELLE = ((0.0, TURN), (-13.0, 5.0))
RING = ((0.0, TURN), (-23.2, -20.7))

CREAM = (0.52, 0.49, 0.42)
WORN = (0.43, 0.395, 0.325)
FLOOR = (0.085, 0.076, 0.062)
YELLOW = (0.62, 0.44, 0.022)
BLUE = (0.175, 0.265, 0.325)
SOOT = (0.045, 0.043, 0.04)
CHIP = (0.10, 0.105, 0.115)
RUST = (0.40, 0.15, 0.035)
OCHRE = (0.43, 0.25, 0.085)
GRIME = (0.105, 0.093, 0.075)
OLIVE = (0.33, 0.325, 0.18)


def along(t):
    return 1.0144 * t + 0.33


def beneath(t):
    return 1.0304 * t + 0.70


def both(*points):
    return [list(points), [(x, -y) for x, y in points]]


def whole(edge):
    return edge + [(x, -y) for x, y in edge[::-1]]


def flakes(s, spots, colour=CHIP, strong=0.9):
    shapes = []
    for x, y, wide, high, count in spots:
        for _ in range(count * 3 // 2):
            a, b = s.random.normal(x, wide / 2), s.random.normal(y, high / 2)
            r = s.random.uniform(0.015, 0.075)
            long = s.random.uniform(0.9, 2.0)
            turns = np.sort(s.random.uniform(0, 2 * np.pi, 13))
            shapes.append([(a + np.cos(t) * r * long * s.random.uniform(0.75, 1.1), b + np.sin(t) * r * s.random.uniform(0.75, 1.1)) for t in turns])
    s.blend(many(s, shapes) * strong, colour)


def smear(s, region, amount, soft):
    s.blend(s.area(region, soft * s.density) * amount * (0.65 + 0.35 * s.noise(0.8)), SOOT)


def many(s, shapes, soft=0.4):
    def pen_all(pen, at):
        for points in shapes:
            pen.polygon([at(p) for p in points], fill=255)
    return s.mask(pen_all, soft)


def streaks(s, region, amount, stretch, soft=0.4, size=0.3, colour=GRIME, above=0.5):
    run = ((s.noise(size, stretch) - above) * 4.5).clip(0, 1)
    s.blend(run * s.area(region, soft * s.density) * amount, colour)


def grime(s, amount, size=0.8, colour=GRIME, above=0.48):
    s.blend(((s.noise(size) - above) * 4).clip(0, 1) * amount, colour)


def rivets(s, rows, radius=0.028):
    dots = [circle(x0 + (x1 - x0) * i / (count - 1), y0 + (y1 - y0) * i / (count - 1), radius) for x0, y0, x1, y1, count in rows for i in range(count)]
    mask = many(s, dots)
    s.height += mask * 0.8
    s.lines = np.maximum(s.lines, mask * 0.45)


def stains(s, count, region, colour, strong):
    (x0, y0), (x1, y1) = region
    shapes = []
    for _ in range(count):
        x, y, wide, high = s.random.uniform(x0, x1), s.random.uniform(y0, y1), s.random.uniform(0.15, 0.9), s.random.uniform(0.1, 0.5)
        shapes.append(box(x, y, x + wide, y + high))
    s.blend(many(s, shapes, 0.1 * s.density) * strong * (0.4 + 0.6 * s.noise(1.1)), colour)


def top():
    s = Sheet(*HEAD, DENSITY, CREAM, seed=101)
    outer = [(20.72, 0.60), (17.6, 1.30), (15.85, 1.88), (14.0, 2.22), (13.3, 2.42), (12.85, 2.72), (12.6, 3.2), (12.5, 4.5)]
    inner = [(10.45, 4.6), (10.5, 3.8), (10.65, 3.3), (11.0, 2.88), (11.6, 2.45), (12.3, 2.16), (13.2, 1.95), (14.6, 1.6), (14.6, 0.0)]
    s.marking(whole(outer + inner), YELLOW, 0.12)
    s.groove(*both((20.72, 0.0), (20.71, 1.4), (20.60, 2.4)), *both((18.0, 2.9), (17.95, 2.0), (17.9, 1.0)), *both((15.95, 3.55), (15.85, 1.7)), *both((13.45, 3.95), (13.5, 1.7)), dark=0.85)
    s.groove(*both((20.7, 1.32), (15.8, 2.68), (10.6, 3.55), (9.7, 3.1)), *both((20.7, 0.3), (17.7, 0.95)), *both((9.95, 4.2), (10.2, 3.2), (10.1, 1.5)), dark=0.6)
    s.outline(*both((13.3, 2.28), (13.3, 2.08), (14.2, 1.94), (14.2, 2.14)), box(20.45, -0.15, 20.72, 0.12), box(18.45, 0.45, 18.8, 0.65), dark=0.5)
    s.groove(*both((16.0, 2.35), (16.6, 2.3)), *both((18.6, 1.85), (19.1, 1.75), (19.1, 1.9)), *both((12.6, 3.2), (13.2, 3.28)), *both((9.8, 1.95), (10.6, 1.98)), dark=0.75)
    for x, y in ((10.15, 3.55), (13.4, 3.0), (15.9, 3.45), (18.0, 2.95), (18.1, 2.2), (15.95, -3.35), (13.3, -3.85), (10.35, -3.1), (17.95, -2.9), (20.4, -1.5), (18.75, -0.6)):
        s.hole(box(x, y, x + 0.16, y + 0.08), SOOT, 0.4)
    s.blend(np.maximum.reduce([s.area(box(21.13, -0.14, 21.16, 0.14)), s.area(box(21.23, -0.14, 21.26, 0.14)), s.area(box(21.13, -0.02, 21.26, 0.02)), s.round_area((21.195, 0.0), 0.045)]) * 0.85, SOOT)
    flakes(s, ((11.3, -3.6, 0.9, 0.45, 26), (10.1, -2.3, 0.6, 0.12, 12), (21.0, -1.75, 0.4, 0.35, 16), (19.0, -2.55, 0.8, 0.1, 12), (20.7, 1.75, 0.6, 0.35, 16), (19.5, 2.2, 0.5, 0.2, 10), (16.5, 1.6, 0.5, 0.25, 10), (13.8, 2.75, 0.5, 0.2, 10), (10.0, 2.8, 0.5, 0.15, 6), (18.4, 0.55, 0.3, 0.1, 5)))
    flakes(s, ((9.9, -1.9, 0.5, 0.6, 10), (13.5, -3.7, 0.7, 0.3, 14), (9.8, 1.2, 0.3, 0.3, 5)), RUST, 0.65)
    s.soot([(21.5, 0.5), (21.5, 1.9), (17.0, 2.1), (17.2, 0.9)], 0.95, 0.35)
    s.soot([(21.5, -1.2), (21.5, -2.0), (17.0, -2.6), (15.5, -2.4)], 0.42, 0.35)
    s.soot(box(10.0, -3.7, 14.5, -3.1), 0.4, 0.3)
    s.soot(box(9.2, 3.7, 12.4, 4.3), 0.45, 0.2)
    s.soot(box(21.3, -2.2, 21.7, 2.2), 0.5, 0.1)
    stain(s, box(13.3, -4.0, 13.55, -3.0), RUST, 0.8, 0.08)
    smear(s, [(20.9, 0.75), (20.9, 1.7), (17.2, 1.75), (15.9, 1.75), (17.4, 1.05)], 0.95, 0.25)
    smear(s, circle(13.4, 2.9, 0.3), 0.7, 0.22)
    smear(s, [(21.4, -1.3), (21.4, -2.1), (16.5, -2.9), (16.5, -2.2)], 0.6, 0.35)
    smear(s, box(20.85, -2.2, 21.6, 2.2), 0.6, 0.25)
    smear(s, box(9.2, -2.9, 10.6, -1.4), 0.4, 0.3)
    streaks(s, box(9, -4.6, 22, 4.6), 0.5, (9, 0.7), 0.1)
    grime(s, 0.3, 1.0)
    s.weather(flow=(5, 0.35), streaks=0.34, grime=0.34)
    return s


def bottom():
    s = Sheet(*HEAD, DENSITY, CREAM, seed=103)
    outer = [(20.64, 0.62), (17.7, 1.32), (14.6, 1.88), (12.95, 2.32), (12.55, 2.8), (12.35, 4.5)]
    inner = [(10.4, 4.6), (10.55, 3.4), (11.2, 2.5), (12.05, 1.95), (14.1, 1.56), (17.7, 0.98), (17.7, 0.0)]
    s.marking(whole(outer + inner), YELLOW, 0.12)
    s.groove(*both((20.62, 0.0), (20.6, 1.9)), *both((17.7, 0.98), (17.7, 1.5), (17.5, 3.1)), *both((12.3, 1.7), (12.2, 4.2)), *both((13.2, 1.6), (13.1, 4.0)), *both((10.35, 2.4), (12.2, 2.65), (12.25, 3.2), (20.3, 2.05)), [(14.8, 0), (17.6, 0)], *both((16.2, 0.05), (16.2, 0.9)), dark=0.7)
    s.outline(*both((9.7, 2.3), (10.3, 2.3), (10.3, 2.9), (9.7, 2.9)), box(14.4, 0.15, 14.9, 0.5), dark=0.5)
    for x, y in ((12.8, 3.1), (12.8, -3.1), (18.8, 2.3), (18.8, -2.3)):
        s.outline(circle(x, y, 0.13), dark=0.8)
        s.hole(circle(x, y, 0.06), SOOT, 0.5)
    for x, y in ((16.1, 0.1), (17.7, 0.0), (20.3, 1.55), (12.4, 4.15), (10.45, 4.1), (18.6, -1.0)):
        s.hole(box(x, y, x + 0.08, y + 0.14), SOOT, 0.4)
    for side in (1, -1):
        s.soot([(21.0, 1.7 * side), (21.0, 2.3 * side), (9.2, 2.7 * side), (9.2, 1.9 * side)], 0.75, 0.28)
        smear(s, [(16.6, 1.95 * side), (16.6, 2.2 * side), (9.4, 2.75 * side), (9.4, 2.15 * side)], 0.72, 0.2)
        smear(s, [(21.4, 1.8 * side), (21.4, 2.2 * side), (17.2, 2.3 * side), (17.2, 1.9 * side)], 0.45, 0.25)
    flakes(s, ((15.0, 1.75, 0.5, 0.15, 8), (17.2, 1.4, 0.5, 0.15, 10), (19.0, 2.3, 0.7, 0.2, 14), (16.2, 2.8, 0.7, 0.1, 9), (21.0, 1.2, 0.2, 0.7, 12), (13.5, 0.9, 1.2, 0.1, 18), (13.4, -0.55, 1.4, 0.12, 22), (12.9, -0.1, 0.5, 0.5, 12), (12.8, -2.9, 0.4, 0.3, 12), (18.9, -2.2, 0.5, 0.3, 12), (10.6, -3.3, 0.6, 0.3, 8)))
    flakes(s, ((11.6, -1.7, 1.4, 0.15, 12), (10.4, -3.9, 0.2, 0.4, 7)), RUST, 0.6)
    streaks(s, box(9, -4.6, 22, 4.6), 0.45, (9, 0.7), 0.1)
    grime(s, 0.25, 1.0)
    s.weather(flow=(5, 0.35), streaks=0.3, grime=0.26)
    return s


def side():
    s = Sheet(*SIDE, DENSITY, CREAM, seed=105)
    s.marking([(9.0, 0.02), (9.0, 0.36), (14.0, 0.30), (17.0, 0.10), (19.7, -0.14), (19.7, -0.33), (17.0, -0.16), (14.0, -0.02)], BLUE, 0.4)
    s.groove([(13.2, -2), (13.25, 1.6)], [(15.75, -2), (15.8, 1.6)], [(18.0, -2), (18.05, 1.6)], [(20.5, -2), (20.75, 1.6)], dark=0.85)
    s.groove([(10.2, -0.12), (15.7, -0.33), (20.4, -0.72)], [(10.6, 0.5), (15.6, 0.4)], dark=0.5)
    for x, z in ((13.1, 0.42), (15.6, 0.40), (17.95, 0.17), (17.95, -0.42), (20.3, -0.1), (15.7, -0.48), (13.0, -0.36)):
        s.hole(box(x, z, x + 0.14, z + 0.07), SOOT, 0.4)
    s.outline(box(12.2, -0.1, 12.45, 0.14), box(16.9, -0.35, 17.15, -0.1), dark=0.5)
    flakes(s, ((15.6, 0.42, 0.4, 0.08, 12), (11.3, -0.1, 0.6, 0.06, 12), (15.8, -0.46, 0.5, 0.04, 9), (20.0, -0.75, 0.6, 0.06, 12), (12.9, 0.45, 0.3, 0.04, 5)))
    s.soot(box(9.5, -1.6, 21.0, -0.95), 0.6, 0.12)
    s.soot(box(17.8, -0.6, 21.6, 0.1), 0.28, 0.3)
    stain(s, box(13.2, 0.2, 13.4, 0.8), RUST, 0.7, 0.06)
    streaks(s, box(9, -2.3, 22, 1.7), 0.55, (9, 0.6), 0.1)
    grime(s, 0.35, 0.9)
    s.weather(streaks=0.34, grime=0.34)
    return s


def hood(s, spots):
    s.blend((s.noise(1.6) - 0.42).clip(0, 0.4) * 1.1, (0.31, 0.41, 0.47))
    fine = s.noise(0.28, octaves=4)
    for x, y, wide, high in spots:
        near = s.area(box(x - wide / 2, y - high / 2, x + wide / 2, y + high / 2), 9)
        s.blend(((fine + near * 0.4 - 0.80) * 24).clip(0, 1) * 0.9, CREAM)


def hood_top():
    s = Sheet(*ROOF, DENSITY, BLUE, seed=107)
    hood(s, ((15.6, 0.0, 0.5, 1.6), (15.9, 0.7, 0.6, 0.6), (15.9, -0.9, 0.6, 0.4), (12.5, -0.95, 1.4, 0.2), (13.0, 0.95, 1.4, 0.2)))
    s.groove([(16.03, -2), (16.03, 2)], [(13.55, -1.4), (13.55, 1.4)], [(9.7, 0.55), (13.4, 0.62)], [(9.7, -0.55), (13.4, -0.62)], dark=0.6)
    s.outline(box(13.3, 0.35, 14.1, 0.45), box(13.3, -0.5, 14.1, -0.38), dark=0.5)
    flakes(s, ((14.2, 1.0, 0.5, 0.05, 9),), RUST, 0.8)
    s.soot(box(9.6, -0.6, 12.5, 0.6), 0.35, 0.4)
    s.weather(flow=(3, 0.35), streaks=0.3, grime=0.3)
    return s


def hood_side():
    s = Sheet(*CAB, DENSITY, BLUE, seed=109)
    hood(s, ((14.0, 1.15, 1.6, 0.2), (15.8, 1.0, 0.8, 0.3), (12.0, 1.45, 2.5, 0.12)))
    s.groove([(16.12, 0.4), (16.02, 2.3)], [(13.5, 0.4), (13.55, 2.3)], [(10.3, 0.9), (10.0, 2.4)], [(9.5, 2.12), (13.6, 1.88), (16.0, 1.55)], dark=0.8)
    s.soot([(9.0, 1.42), (13.5, 1.1), (18.5, 0.45), (18.5, 0.6), (13.5, 1.22), (9.0, 1.56)], 0.7, 0.05)
    s.weather(flow=(3, 0.35), streaks=0.3, grime=0.36)
    return s


def swap(region):
    (x0, x1), (y0, y1) = region
    return (x0, y0), (x1, y1)


def tinted(s, regions, colour, amount):
    s.blend(many(s, regions, 0.03 * s.density) * amount * (0.55 + 0.45 * s.noise(0.7)), colour)


def works(base, seed, dirt, flow):
    s = Sheet(*WORKS, WORKS_DENSITY, base, seed=seed)
    grime(s, 0.55)
    grime(s, 0.45, 0.35, GRIME, 0.52)
    grime(s, 0.55, 0.6, OCHRE, 0.58)
    grime(s, 0.6, 0.45, RUST, 0.66)
    return s


def arms(s):
    left, right = -1, 1
    s.outline(box(-5.45, left * 7.4, -5.15, left * 7.12), box(-4.8, left * 7.4, -4.4, left * 7.12), box(-5.66, left * 6.1, -4.85, left * 5.98), box(-5.66, left * 5.85, -4.85, left * 5.55), width=0.03, dark=0.6)
    s.groove(*[[(x0, -y), (x1, -y)] for x0, x1, low, high, count in ((-5.45, -5.15, 7.15, 7.4, 5), (-4.8, -4.4, 7.15, 7.4, 5), (-5.66, -4.85, 5.58, 5.84, 6)) for y in np.linspace(low, high, count)], width=0.026, dark=0.7)
    s.outline(box(-5.82, -5.45, -4.6, -5.08), box(-5.82, -4.95, -4.6, -4.55), width=0.03, dark=0.75)
    s.groove([(-5.8, -7.45), (-3.9, -7.45)], [(-5.8, -6.48), (-3.9, -6.48)], [(-4.82, -7.4), (-4.82, -6.0)], dark=0.5)
    s.outline(box(-5.72, right * 3.2, -4.65, right * 4.35), box(-5.55, right * 3.2, -5.1, right * 4.0), width=0.035, dark=0.8)
    s.groove([(-5.88, 5.25), (-4.4, 5.27)], [(-5.88, 5.68), (-4.45, 5.72)], [(-4.4, 5.27), (-4.45, 5.72)], dark=0.7)
    tinted(s, [box(-5.88, 5.85, -4.5, 6.3)], OLIVE, 0.75)
    tinted(s, [box(-5.35, 4.35, -4.95, 4.9), box(-5.15, 4.2, -4.8, 4.5)], OCHRE, 0.5)
    tinted(s, [box(-3.5, 5.2, -3.1, 5.5), box(-3.1, 5.05, -2.7, 5.3), box(-2.45, 5.1, -2.2, 5.4)], OCHRE, 0.7)
    tinted(s, [box(-3.4, 5.6, -2.45, 6.15)], OLIVE, 0.6)
    rivets(s, [(x, 3.33, x + 0.1, 3.33, 2) for x in (-3.72, -3.02, -2.62, -2.2)] + [(x, -3.33, x + 0.1, -3.33, 2) for x in (-3.72, -3.02, -2.62, -2.2)], 0.035)
    for side in (1, -1):
        smear(s, box(-4.0, min(4.1 * side, 6.6 * side), -3.7, max(4.1 * side, 6.6 * side)), 0.6, 0.2)
        smear(s, box(-5.9, min(2.5 * side, 3.1 * side), -1.8, max(2.5 * side, 3.1 * side)), 0.55, 0.25)
        smear(s, box(-6.1, min(6.9 * side, 8.0 * side), -1.8, max(6.9 * side, 8.0 * side)), 0.45, 0.35)


def works_top():
    s = works(WORN, 111, 0.42, (3, 0.4))
    s.groove([(-9.12, -2.3), (-8.2, -1.38)], [(-9.05, -1.75), (-8.5, -1.7)], [(-8.0, -1.35), (-8.0, -2.7)], [(-9.15, 0.6), (-8.3, 0.6)], [(-9.15, 1.5), (-8.6, 1.5)], [(-9.05, 2.1), (-8.2, 1.05)], [(-8.9, 1.93), (-8.0, 1.93)], [(-8.55, 2.4), (-7.7, 2.45)], [(-8.0, 1.05), (-8.0, 2.35)], dark=0.7)
    s.plate(box(-7.72, 1.15, -7.02, 1.72), 0.7)
    s.plate(box(-8.7, -2.8, -8.1, -2.4), 0.7)
    s.plate(box(-8.8, -0.99, -8.58, -0.76), 1.0)
    tinted(s, [box(-8.7, -2.8, -8.1, -2.4), box(-6.05, 1.8, -4.2, 2.3)], OLIVE, 0.8)
    s.blend(many(s, [[(x, -1.36), (x + 0.07, -1.36), (x + 0.13, -1.48), (x + 0.06, -1.48)] for x in (-7.33, -7.17, -7.02)]) * 0.8, (0.55, 0.2, 0.03))
    tinted(s, [box(-7.65, -1.2, -6.95, -0.8), box(-8.0, -2.3, -7.2, -1.3), box(-8.7, -1.0, -8.0, -0.4), box(-9.1, 0.6, -8.2, 1.1)], OCHRE, 0.6)
    flakes(s, ((-8.9, -1.7, 0.12, 0.2, 5), (-8.55, 1.7, 0.03, 0.03, 2)))
    s.hole(box(-8.16, 1.66, -8.07, 1.88), CHIP, 0.2)
    rivets(s, ((-6.3, -1.95, -4.0, -1.95, 17), (-6.3, 0.85, -4.0, 0.85, 17), (-6.3, 1.72, -4.0, 1.72, 17)))
    arms(s)
    s.soot(box(-5.9, -1.0, -4.0, 0.9), 0.75, 0.25)
    s.soot(box(-7.2, -2.0, -6.4, 2.0), 0.55, 0.2)
    s.soot(box(-2.0, -1.9, 1.0, 1.9), 0.5, 0.35)
    s.soot(box(3.0, -1.7, 9.6, 1.7), 0.4, 0.35)
    s.weather(flow=(1.6, 0.5), streaks=0.36, grime=0.42)
    return s


def deck():
    s = works(FLOOR, 113, 0.5, (2, 0.6))
    for side in (1, -1):
        s.blend(s.area(box(-6.0, min(2.9 * side, 7.9 * side), -3.9, max(2.9 * side, 7.9 * side)), 12) * 0.55, (0.30, 0.275, 0.225))
        s.blend(s.area(box(-4.0, min(2.9 * side, 7.9 * side), -1.7, max(2.9 * side, 7.9 * side)), 12) * 0.35, (0.30, 0.275, 0.225))
    arms(s)
    s.weather(flow=(2, 0.6), streaks=0.36, grime=0.5)
    return s


def works_under():
    s = works((0.46, 0.43, 0.36), 115, 0.34, (3, 0.4))
    for side in (1, -1):
        slots = [box(x + i * 0.09, y * side, x + 0.04 + i * 0.09, (y + 0.16) * side) for x in (-7.38, -6.22) for y in (1.72, 2.2) for i in range(4)]
        s.blend(many(s, slots) * 0.9, SOOT)
        s.blend(many(s, [box(-7.94, 1.68 * side, -7.3, 1.74 * side), box(-5.92, 1.68 * side, -5.28, 1.74 * side)]) * 0.85, SOOT)
        s.outline(box(-5.55, 3.45 * side, -5.2, 3.7 * side), box(-5.55, 3.88 * side, -5.2, 4.15 * side), box(-4.58, 3.25 * side, -4.2, 3.7 * side), dark=0.6)
        rivets(s, ((-3.95, 3.14 * side, -2.4, 3.14 * side, 10),))
    flakes(s, ((-9.2, 0.35, 0.2, 0.15, 5), (-8.1, 0.65, 0.4, 0.1, 5), (-7.3, -1.9, 0.1, 0.1, 3), (-5.8, -2.0, 0.2, 0.1, 5), (-2.7, 3.5, 0.9, 0.6, 14)))
    tinted(s, [box(-5.0, -1.1, -4.6, 1.0)], RUST, 0.8)
    s.soot(box(-9.5, -1.9, -4.8, 1.9), 0.75, 0.5)
    s.soot(box(-4.2, 1.2, -1.9, 2.9), 0.85, 0.25)
    s.weather(flow=(3, 0.4), streaks=0.36, grime=0.34)
    return s


def works_side():
    s = Sheet(*FLANK, DENSITY, WORN, seed=117)
    grime(s, 0.65)
    grime(s, 0.5, 0.35, GRIME, 0.52)
    grime(s, 0.6, 0.5, OCHRE, 0.6)
    stains(s, 14, swap(FLANK), RUST, 0.45)
    s.soot(box(-9.8, -3.0, 10.6, -1.3), 0.6, 0.4)
    s.weather(flow=(2, 0.6), streaks=0.36, grime=0.5)
    return s


def stern():
    s = Sheet(*STERN, DENSITY, (0.25, 0.24, 0.215), seed=119)
    for region in (box(-2.6, 0.70, 2.6, 2.4), box(-3.2, -3.0, -2.12, 1.0), box(2.12, -3.0, 3.2, 1.0), box(-1.6, -3.0, 1.6, -1.58)):
        s.blend(s.area(region), WORN)
    s.outline(box(-0.62, -1.38, 0.62, 0.2), box(-0.95, -1.5, 0.95, 0.7), dark=0.5)
    grime(s, 0.55, 0.5)
    for spot in (box(-1.0, 0.2, -0.8, 0.7), box(0.7, 0.0, 0.95, 0.65), box(-1.0, -1.5, -0.75, -0.2), box(-1.9, -0.45, -1.0, -0.25), box(-0.5, -1.85, 0.3, -1.65), box(2.2, -0.7, 2.4, 0.3)):
        stain(s, spot, RUST, 0.85, 0.08)
    s.soot(box(-1.4, -2.2, 1.9, -1.6), 0.7, 0.15)
    s.weather(flow=(0.5, 1.5), streaks=0.36, grime=0.5)
    return s


FITTINGS = ((0.27, 0.245, 0.20), (0.42, 0.385, 0.31), (0.40, 0.235, 0.105), (0.30, 0.29, 0.15), (0.44, 0.42, 0.365), (0.44, 0.375, 0.275), (0.40, 0.37, 0.28), (0.31, 0.25, 0.15), (0.31, 0.29, 0.245), (0.40, 0.375, 0.32))


def fittings():
    s = Sheet((-30.0, 24.0), (0.0, len(FITTINGS)), 48, WORN, seed=127)
    for i, colour in enumerate(FITTINGS):
        s.blend(s.area(box(-31, i, 25, i + 1), 0), colour)
    grime(s, 0.55, 0.9)
    streaks(s, box(-31, -1, 25, len(FITTINGS) + 1), 0.6, (6, 0.5))
    band = lambda i: s.area(box(-31, i, 25, i + 1), 0)
    s.blend(band(2) * ((s.noise(0.6, (2, 1)) - 0.5) * 6).clip(0, 1) * 0.75, (0.46, 0.41, 0.32))
    s.blend(band(2) * ((s.noise(0.5, (2, 1)) - 0.56) * 6).clip(0, 1) * 0.6, RUST)
    s.blend(band(1) * ((s.noise(0.7, (2, 1)) - 0.55) * 6).clip(0, 1) * 0.55, OCHRE)
    s.blend(band(3) * ((s.noise(0.7, (2, 1)) - 0.52) * 6).clip(0, 1) * 0.6, OCHRE)
    s.blend(band(5) * ((s.noise(0.35) - 0.50) * 7).clip(0, 1) * 0.75, (0.34, 0.16, 0.055))
    s.blend(band(5) * ((s.noise(0.25) - 0.56) * 8).clip(0, 1) * 0.7, (0.12, 0.085, 0.055))
    s.weather(flow=(3, 0.3), streaks=0.3, grime=0.35)
    return s


def round_to(degrees):
    return degrees / 360 * TURN


def ribs(s, y0, y1, spans, pitch=0.105, strong=0.5):
    for low, high in spans:
        count = int((high - low) / pitch)
        s.groove(*[[(low + (i + 0.5) * pitch, y0), (low + (i + 0.5) * pitch, y1)] for i in range(count)], width=0.032, dark=strong)


def spot(turn, d, y):
    return round_to(turn + np.degrees(np.arcsin(np.clip(d / 2.02, -0.995, 0.995)))), y


def tube(turn, *paths):
    placed = [[spot(turn, d, y) for d, y in path] for path in paths]
    return placed + [[(x + TURN, y) for x, y in path] for path in placed] if turn == 0 else placed


def cell(d0, d1, y0, y1):
    return [(d0, y0), ((d0 + d1) / 2, y0), (d1, y0), (d1, y1), ((d0 + d1) / 2, y1), (d0, y1)]


TOP_LINES = ([(-0.77, -9.4), (-0.77, -5.2)], [(-0.77, -5.2), (-0.5, -5.2)], [(0.6, -5.9), (0.6, -4.0)], [(0.95, -9.4), (0.95, -5.0)], [(1.35, -9.4), (1.35, -6.0)], [(0.95, -4.9), (0.95, -1.9)], [(0.62, -9.4), (0.62, -5.9)])
TOP_CELLS = ((-0.40, 0.35, -6.15, -0.25), (-0.30, 0.30, -5.92, -5.52), (-0.35, 0.05, -5.25, -4.8), (0.90, 1.55, -5.95, -5.35), (-1.2, -0.45, -3.1, -2.7), (-0.35, 0.65, -1.52, -0.82), (-0.25, 0.30, -1.45, -1.08), (-0.20, 0.55, -0.66, -0.40), (-1.1, -0.75, -5.0, -3.2))
SIDE_LINES = ([(0.0, -9.3), (1.4, -9.3)], [(-0.8, -3.6), (1.1, -3.6)], [(0.0, -5.2), (-0.8, -5.25)], [(-0.75, -5.3), (-0.85, -5.95)], [(1.33, -9.2), (1.33, -5.7)], [(-0.6, -8.6), (-0.6, -6.3)], [(-0.82, -8.6), (-0.82, -6.3)], [(1.27, -2.4), (1.27, -0.5)], [(1.14, -2.4), (1.14, -0.5)], [(0.3, -8.97), (-0.68, -8.97)], [(-0.9, -5.9), (-1.4, -5.9)])
SIDE_CELLS = ((0.2, 1.38, -2.7, -0.15), (0.3, 0.7, -1.27, -0.8), (-0.85, -0.5, -2.66, -2.28), (0.0, 0.4, -3.95, -3.27), (-0.35, 1.3, -6.86, -6.1), (0.8, 1.28, -6.86, -6.45), (0.78, 1.25, -9.1, -8.15), (-0.4, 0.3, -8.8, -8.2), (0.0, 0.27, -5.55, -5.05), (-0.85, -0.5, -2.0, -0.35))
UNDER_LINES = ([(0.62, -9.1), (0.62, -5.9)], [(-0.23, -9.2), (-0.23, -8.25), (-0.95, -8.25), (-0.95, -8.6), (-0.5, -8.6), (-0.5, -9.2)], [(0.28, -4.58), (0.28, -4.0), (0.67, -3.8), (0.67, -2.6)], [(0.05, -5.95), (0.05, -2.5)], [(1.13, -5.7), (1.13, -3.5)], [(0.93, -5.7), (0.93, -3.5)], [(-1.0, -9.4), (-1.0, -2.5)])
UNDER_CELLS = ((0.78, 1.38, -8.55, -6.15), (-0.08, 0.18, -8.5, -6.15), (0.38, 1.12, -8.95, -8.7), (-0.72, -0.32, -8.0, -6.3), (-0.98, -0.36, -6.32, -6.1), (0.12, 0.72, -5.7, -5.3), (0.12, 0.48, -5.05, -4.6), (0.12, 0.62, -3.5, -2.6), (-0.74, -0.06, -4.85, -2.95), (-0.74, -0.06, -2.9, -2.5))


def nacelle():
    s = Sheet(*NACELLE, DENSITY, CREAM, seed=121, repeat=True)
    blue, band, edge = along(-0.5), along(1.05), along(1.5)
    s.marking(box(-1, blue, TURN + 1, band), BLUE, 1.3)
    s.marking(box(-1, band, TURN + 1, edge), YELLOW, 0.35)
    ribs(s, blue, band, ((0, TURN),))
    ribs(s, -9.4, -6.2, ((round_to(322), TURN), (0, round_to(17)), (round_to(29), round_to(54)), (round_to(145), round_to(215)), (round_to(240), round_to(300))), 0.095, 0.5)
    ribs(s, -9.2, -6.9, ((round_to(50), round_to(106)),), 0.095, 0.5)
    s.groove([(0, -9.4), (TURN, -9.4)], [(0, band), (TURN, band)], [(0, edge), (TURN, edge)], width=0.03, dark=0.6)
    for turn, lines, cells in ((0, TOP_LINES, TOP_CELLS), (90, [[(-d, y) for d, y in path] for path in SIDE_LINES], [(-b, -a, c, d) for a, b, c, d in SIDE_CELLS]), (180, [[(-d, y) for d, y in path] for path in UNDER_LINES], [(-b, -a, c, d) for a, b, c, d in UNDER_CELLS])):
        s.groove(*tube(turn, *lines), width=0.034, dark=0.8)
        for shape in tube(turn, *[cell(*c) for c in cells]):
            s.plate(shape, 0.7)
            s.outline(shape, width=0.03, dark=0.65)
    s.groove(*tube(0, *[[(d, -5.9), (d, -5.52)] for d in (-0.13, 0.0)], *[[(d, -5.9), (d, -5.55)] for d in (1.1, 1.3)]), width=0.03, dark=0.7)
    s.groove(*tube(90, *[[(-z, -5.55), (-z, -5.05)] for z in (0.07, 0.14, 0.21)], *[[(0.0, y), (-0.27, y)] for y in (-5.15, -5.25, -5.35, -5.45)], *[[(-z, -8.55), (-z, -8.2)] for z in (0.08, -0.1)]), width=0.028, dark=0.7)
    s.height += many(s, tube(90, [(-0.32, -6.9), (-0.32, -7.82), (-1.22, -7.82), (-1.22, -7.68), (-0.18, -7.68), (-0.18, -6.9)])) * 1.2
    s.outline(*tube(90, [(-0.32, -6.9), (-0.32, -7.82), (-1.22, -7.82), (-1.22, -7.68), (-0.18, -7.68), (-0.18, -6.9)]), width=0.03, dark=0.7)
    for turn, spots in ((0, ((0.12, -6.7), (0.33, -9.12), (0.1, -0.05))), (90, ((0.3, -4.6), (0.6, -3.0), (-0.9, -5.8), (0.88, -7.88))), (180, ((-1.1, -8.25), (-1.05, -6.9), (-0.95, -6.98), (-0.95, -3.35)))):
        for d, y in spots:
            for shape in tube(turn, cell(d - 0.035, d + 0.035, y - 0.08, y + 0.08)):
                s.hole(shape, SOOT, 0.6)
    s.outline(*tube(0, [(-0.55, 1.5), (-0.55, 2.0), (-0.7, 2.5), (-0.85, 2.5), (-0.95, 1.5)]), width=0.024, dark=0.4)
    s.groove(*tube(0, [(1.15, 1.5), (1.05, 2.0), (1.15, 2.6)]), width=0.024, dark=0.4)
    tinted(s, tube(0, cell(-0.35, 0.65, -1.52, -0.82), cell(-0.4, 0.2, -3.6, -2.7)), OLIVE, 0.7)
    tinted(s, tube(0, cell(-0.20, 0.55, -0.66, -0.40)), OCHRE, 0.5)
    flakes(s, [(*spot(0, d, y), wide, high, n) for d, y, wide, high, n in ((0.1, -9.6, 0.1, 0.1, 5), (-0.2, -9.55, 0.1, 0.1, 5), (-0.4, -9.2, 0.05, 0.05, 2), (0.0, 1.8, 0.05, 0.05, 1))])
    flakes(s, [(TURN + spot(0, d, y)[0], y, wide, high, n) for d, y, wide, high, n in ((-0.55, -8.9, 0.15, 0.35, 12), (-0.4, -9.2, 0.05, 0.05, 3), (-0.2, -9.55, 0.1, 0.1, 5))])
    flakes(s, [(*spot(90, d, y), wide, high, n) for d, y, wide, high, n in ((-0.75, -4.75, 0.25, 0.4, 12), (0.68, -4.75, 0.06, 0.1, 4), (0.2, -4.6, 0.6, 0.8, 7))])
    flakes(s, [(*spot(180, d, y), wide, high, n) for d, y, wide, high, n in ((-0.95, -6.4, 0.1, 0.2, 7), (0.45, -3.95, 0.12, 0.35, 11))])
    tinted(s, tube(90, cell(-0.35, 0.05, -6.8, -6.45), cell(0.05, 0.3, -6.8, -6.3)) + tube(0, cell(1.3, 1.5, -9.1, -8.5), cell(1.2, 1.4, -6.1, -5.7)), RUST, 0.75)

    streaks(s, box(-1, -10, TURN + 1, blue), 0.8, (0.8, 14), 0.3, above=0.46)
    streaks(s, box(-1, -10, TURN + 1, -5.6), 0.6, (1.4, 9), 0.9, 0.35, GRIME, 0.42)
    streaks(s, box(round_to(225), -9.6, round_to(318), blue), 0.7, (1.6, 7), 0.5, 0.35, SOOT, 0.42)
    streaks(s, box(-1, blue, TURN + 1, band), 0.5, (1.2, 5), 0.2, 0.35, SOOT, 0.52)
    grime(s, 0.4, 0.9)
    s.blend(s.area(box(-1, -9.8, TURN + 1, -8.9), 0.45 * DENSITY) * 0.4, GRIME)
    for turn, smears in ((0, ((0.9, 1.6, -9.3, -5.2, 0.6), (-0.1, 0.35, -7.9, -7.2, 0.6), (0.35, 0.65, -7.6, -5.8, 0.7), (-1.4, -0.85, -7.8, -5.2, 0.75), (-1.35, -0.7, -2.6, 1.2, 0.7), (0.0, 0.5, 0.45, 1.3, 0.6), (0.6, 1.5, -2.6, -1.0, 0.6), (-1.3, -0.8, -4.6, -2.6, 0.45))),
                         (90, ((-1.6, -1.25, -5.8, -1.0, 0.75), (-1.2, -0.6, -2.0, -1.4, 0.5), (-0.1, 0.35, -2.7, 0.0, 0.5), (0.85, 1.25, -9.0, -5.9, 0.55), (-1.3, -0.4, -6.3, -5.9, 0.7), (0.3, 0.9, -6.1, -4.2, 0.45))),
                         (180, ((0.4, 0.65, -7.9, -3.4, 0.7), (-1.5, -1.0, -8.0, -4.0, 0.4), (1.3, 1.7, -8.6, -5.5, 0.8)))):
        for d0, d1, y0, y1, amount in smears:
            for shape in tube(turn, cell(d0, d1, y0, y1)):
                smear(s, shape, amount, 0.2)
    s.weather(flow=(0.28, 4.5), streaks=0.42, grime=0.34)
    nose = s.area(box(-1, edge + 0.02, TURN + 1, 6))
    s.blend(nose * 0.7, (0.56, 0.54, 0.475))
    s.blend(nose * ((s.noise(1.6) - 0.45) * 3).clip(0, 1) * 0.35, GRIME)
    s.blend(s.area(box(-1, 3.75, TURN + 1, 6), 0.4 * DENSITY), (0.52, 0.50, 0.435))
    s.blend(s.area(box(-1, edge + 0.05, TURN + 1, edge + 0.25), 0.3 * DENSITY) * 0.3, GRIME)
    flakes(s, [(round_to(a), y, 0.5 * wide, 0.16, n) for a, y, wide, n in ((25, 3.75, 2.2, 26), (60, 3.5, 1.4, 14), (5, 3.35, 1.0, 9), (110, 3.1, 1.0, 12), (185, 3.2, 1.2, 10), (300, 3.2, 1.2, 10))], (0.20, 0.165, 0.12))
    return s


def nozzle():
    s = Sheet(*NACELLE, DENSITY, (0.41, 0.38, 0.31), seed=123, repeat=True)
    s.groove(*[[(0, y), (TURN, y)] for y in (-11.4, -11.95)], *[[(TURN * i / 8 + 0.2, -11.4), (TURN * i / 8 + 0.2, -10.4)] for i in range(8)], *[[(TURN * i / 8 + 0.9, -12.3), (TURN * i / 8 + 0.9, -11.4)] for i in range(8)], width=0.045, dark=0.8)
    for i in (1, 4, 6):
        s.blend(s.area(box(TURN * i / 8 + 0.3, -11.9, TURN * i / 8 + 0.8, -11.0)) * 0.6, OLIVE)
    s.soot(box(-1, -13, TURN + 1, -11.7), 0.7, 0.35)
    s.weather(flow=(0.35, 3), streaks=0.44, grime=0.4)
    return s


def vectral():
    s = Sheet(*RING, DENSITY, CREAM, seed=125, repeat=True)
    for i in range(8):
        x = TURN * i / 8
        s.outline([(x + 0.25, -22.7), (x + 0.45, -21.8), (x + 1.1, -21.8), (x + 1.3, -22.7)], dark=0.6)
        s.hole(box(x + 0.7, -21.6, x + 0.76, -21.4), SOOT, 0.5)
    s.groove([(0, -21.4), (TURN, -21.4)], dark=0.6)
    flakes(s, ((2.4, -22.0, 0.5, 0.4, 14), (9.0, -22.1, 0.4, 0.4, 8)))
    s.soot(box(-1, -23.3, TURN + 1, -22.8), 0.5, 0.15)
    streaks(s, box(-1, -23.3, TURN + 1, -20.7), 0.55, (0.8, 5), 0.1)
    grime(s, 0.4, 0.8)
    s.weather(flow=(0.4, 2.5), streaks=0.4, grime=0.34)
    return s


SHEETS = {"top": top, "bottom": bottom, "side": side, "hood_top": hood_top, "hood_side": hood_side, "works_top": works_top, "deck": deck, "works_under": works_under, "works_side": works_side, "stern": stern, "nacelle": nacelle, "nozzle": nozzle, "fittings": fittings, "vectral": vectral}


if __name__ == "__main__":
    draw(SHEETS)
