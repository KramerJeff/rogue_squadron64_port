import numpy as np

from paint import Sheet, box, circle, draw, smudge, stain

DENSITY = 100
FLAT = ((-8.4, 8.4), (-7.1, 8.9))
SIDE = ((-7.1, 8.9), (-1.8, 3.1))
BACK = ((-7.4, 7.4), (-1.8, 2.4))
SKIRT = ((-7.1, 8.9), (-1.8, 0.4))
BLADE = ((-7.1, -4.4), (-1.8, 1.7))
DECK = ((-2.0, 2.0), (-5.6, -3.4))
CANNON = ((0.0, 3.6), (-6.7, 11.1))

BASE = (0.43, 0.415, 0.385)
PALE = (0.56, 0.565, 0.58)
TAN = (0.36, 0.34, 0.305)
ORANGE = (0.56, 0.072, 0.025)
RED = (0.52, 0.06, 0.03)
SOOT = (0.035, 0.033, 0.032)
CHIP = (0.62, 0.59, 0.50)
METAL = (0.13, 0.13, 0.135)


def flip(points):
    return [(-x, y) for x, y in points]


def sides(*points):
    return [list(points), flip(points)]


def many(s, shapes, colour, soft=0.4):
    def draw(pen, at):
        for points, strength in shapes:
            pen.polygon([at(p) for p in points], fill=round(255 * strength))
    s.blend(s.mask(draw, soft), colour)


def flecks(s, count, region, colour=CHIP, size=0.05, long=(1, 1)):
    (x0, y0), (x1, y1) = region
    shapes = []
    for _ in range(count):
        x, y, r = s.random.uniform(x0, x1), s.random.uniform(y0, y1), s.random.uniform(0.25, 1.0) ** 2 * size
        wide, high = s.random.uniform(0.4, 1.7) * long[0], s.random.uniform(0.4, 1.7) * long[1]
        shapes.append(([(x + dx * r * wide * s.random.uniform(0.4, 1.6), y + dy * r * high * s.random.uniform(0.4, 1.6)) for dx, dy in ((1, 0), (0.6, 0.8), (-0.5, 0.9), (-1, 0.1), (-0.6, -0.8), (0.5, -0.9))], 1.0))
    many(s, shapes, colour)


def drips(s, *starts, way=(0, -1), long=0.7, colour=SOOT, strength=0.75):
    shapes = []
    for x, y, wide in starts:
        for _ in range(7):
            a = x + s.random.uniform(-wide, wide)
            reach = long * s.random.uniform(0.3, 1.0)
            r = s.random.uniform(0.012, 0.03)
            shapes.append(([(a + way[1] * r, y - way[0] * r), (a - way[1] * r, y + way[0] * r), (a + way[0] * reach, y + way[1] * reach)], strength * s.random.uniform(0.5, 1.0)))
    many(s, shapes, colour, 0.8)


def burst(s, x, y, reach, turn=(0, 360), count=26, strength=0.8):
    shapes = []
    for _ in range(count * 2):
        angle = np.radians(s.random.uniform(*turn))
        far = reach * s.random.uniform(0.3, 1.0)
        dx, dy = np.cos(angle), np.sin(angle)
        r = reach * s.random.uniform(0.01, 0.025)
        shapes.append(([(x - dy * r, y + dx * r), (x + dy * r, y - dx * r), (x + dx * far, y + dy * far)], strength * s.random.uniform(0.35, 0.9)))
    many(s, shapes, SOOT, 1.8)
    middle = np.radians(sum(turn) / 2)
    push = 0 if turn[1] - turn[0] > 200 else reach * 0.2
    stain(s, circle(x + np.cos(middle) * push, y + np.sin(middle) * push, reach * 0.34), SOOT, strength * 1.2, reach * 0.16)
    stain(s, circle(x, y, reach * 0.16), SOOT, strength * 1.4, reach * 0.07)


def flake(s, points, amount=0.5, colour=CHIP, grain=0.35):
    fine, broad = s.noise(grain, octaves=5), s.noise(1.6, octaves=2)
    s.blend(np.clip((fine * 0.6 + broad * 0.4 - 0.72 + amount * 0.2) * 40, 0, 1) * s.area(points, 0.4), colour)


def bars(s, corner, size, rows, colour=RED, along=1):
    (x, y), (wide, high) = corner, size
    shapes = []
    for i in range(rows):
        spot, end = 0.0, high if along else wide
        while spot < end - 0.05:
            step = min(s.random.uniform(0.07, 0.2), end - spot)
            if along:
                a = x + wide * (i + 0.2) / rows
                shapes.append((box(a, y + spot, a + wide * 0.55 / rows, y + spot + step - 0.03), 0.85))
            else:
                b = y + high * (i + 0.2) / rows
                shapes.append((box(x + spot, b, x + spot + step - 0.03, b + high * 0.55 / rows), 0.85))
            spot += step
    many(s, shapes, colour)


def on_back(*points):
    return [(3.327 + 0.907 * a + 0.421 * h, 0.728 - 0.421 * a + 0.907 * h) for a, h in points]


def hatched(s, a, h, wide, high, lean):
    for way in (list, flip):
        cell = lambda *points: way(on_back(*[(a + u * wide, h + v * high) for u, v in points]))
        s.blend(s.area(cell((-0.5, -0.5), (0.5, -0.5), (0.5, 0.5), (-0.5, 0.5))), RED)
        mask = s.area(cell((-0.42, -0.46), (0.42, -0.46), (0.42, 0.46), (-0.42, 0.46)), 0.3)
        s.blend(mask, (0.60, 0.58, 0.54))
        for i in range(-2, 6):
            v = -0.5 + i * 0.19
            s.blend(s.area(cell((-0.5 * lean, v), (0.5 * lean, v + 0.40), (0.5 * lean, v + 0.50), (-0.5 * lean, v + 0.10)), 0.3) * mask, RED)


def placard(s, x, y, wide, high):
    outer = box(x - wide / 2, y - high / 2, x + wide / 2, y + high / 2)
    s.blend(s.area(outer), RED)
    mask = s.area(box(x - wide * 0.41, y - high * 0.41, x + wide * 0.41, y + high * 0.41), 0.3)
    s.blend(mask, (0.60, 0.58, 0.54))
    step = (wide + high) / 5
    for i in range(-1, 5):
        a = x - wide / 2 - high / 2 + i * step
        s.blend(s.area([(a, y - high / 2), (a + step * 0.5, y - high / 2), (a + step * 0.5 + high, y + high / 2), (a + high, y + high / 2)], 0.3) * mask, RED)


def mark(s, x, y, size=0.055, way=1):
    s.blend(s.area([(x - size, y - size * way), (x + size, y - size * way), (x, y + size * way)], 0.4), RED)


def top():
    s = Sheet(*FLAT, DENSITY, BASE, seed=101)
    s.blend(np.clip((s.noise(4.0) - 0.45) * 2.2, 0, 1) * 0.6, TAN)
    for points in ([(-1.52, 5.79), (-1.68, 3.08), (-2.36, 3.08), (-2.33, 3.95), (-2.62, 3.95), (-2.55, 4.79), (-2.29, 4.83), (-2.21, 6.01)],
                   [(-1.74, 0.79), (-1.92, -2.25), (-2.36, -2.26), (-2.34, -1.34), (-2.54, -1.35), (-2.42, 0.89)],
                   [(-6.56, 1.66), (-6.60, 0.70), (-7.64, -1.36), (-8.02, -1.30)], [(3.48, 7.4), (3.66, 7.33), (4.32, 4.13), (4.13, 3.99)],
                   box(-0.76, -1.47, 0.76, 0.0), *sides((5.35, -0.20), (5.85, -0.22), (5.86, -0.76), (5.36, -0.73))):
        s.marking(points, PALE, 0.25)
        s.outline(points, width=0.02, dark=0.3)
    s.groove(*sides((2.60, -2.72), (2.46, 1.2)), *sides((2.42, 2.4), (3.22, 8.0)), *sides((4.2, 6.75), (4.66, 3.6), (5.0, 2.7), (5.72, 2.5)), width=0.024, dark=0.75)
    s.groove(*sides((3.75, 7.75), (7.55, -1.25), (7.90, -6.15)), *sides((5.75, 1.0), (5.92, -2.6)), *sides((4.95, 1.0), (6.62, 0.95)), *sides((6.48, 0.95), (6.50, -2.46), (7.10, -1.25), (7.55, -1.25)), width=0.024, dark=0.7)
    s.groove(*sides((4.7, -1.12), (5.05, -1.12), (5.36, -0.78)), *sides((5.36, -0.18), (5.05, 0.18), (4.7, 0.18)), *sides((5.02, -1.95), (5.90, -1.97)), *sides((5.36, 0.98), (5.36, -0.2)), dark=0.6)
    s.outline(*sides(*circle(4.95, 0.62, 0.19)), dark=0.55)
    for side in (1, -1):
        s.outline(circle(5.18 * side, -0.95, 0.07), circle(5.18 * side, 0.02, 0.07), dark=0.6)
        bars(s, (min(4.34 * side, 4.66 * side), 4.05), (0.32, 1.1), 3)
        for x, y in ((5.95, -0.35), (2.75, 5.2), (4.9, -3.2), (2.2, -3.1)):
            mark(s, x * side, y)
    stripe = [(1.6, -4.10), (3.93, -4.08), (5.95, -4.06), (5.95, -5.12), (3.93, -5.12), (1.6, -5.12)]
    for points in sides(*stripe):
        s.marking(points, ORANGE, 0.55)
    s.groove(*sides((3.95, -2.7), (3.95, -5.2)), *sides((1.5, -2.95), (5.95, -2.95)), *sides((1.7, -5.12), (5.95, -5.12)), width=0.024, dark=0.7)
    s.groove(*sides((4.15, -3.45), (4.15, -4.05)), *sides((5.0, -3.6), (5.9, -3.6)), *sides((2.7, -2.95), (2.7, -4.08)), dark=0.35)
    flake(s, stripe, 0.62)
    flake(s, flip(stripe), 0.72)
    burst(s, -4.75, -2.95, 1.25, (250, 290), 30)
    burst(s, 4.9, -2.95, 1.2, (255, 285), 26, 0.7)
    drips(s, (-2.6, -2.8, 0.5), (2.5, -2.8, 0.5), (-5.4, -2.8, 0.3), (5.4, -2.8, 0.3), (3.6, -2.8, 0.2), (-3.5, -2.8, 0.2), long=0.8)
    s.marking([(-0.50, 4.50), (0.50, 4.50), (0.52, 5.0), (-0.52, 5.0)], ORANGE, 0.45)
    s.marking([(-0.53, 5.84), (0.53, 5.84), (0.53, 7.6), (-0.53, 7.6)], ORANGE, 0.6)
    s.groove([(-1.5, 5.03), (1.5, 5.03)], [(-1.2, 3.12), (1.2, 3.12)], [(-1.2, -1.58), (1.2, -1.58)], [(-1.3, -2.47), (1.3, -2.47)], width=0.03, dark=0.65)
    flake(s, box(-0.55, 6.2, 0.55, 7.6), 0.72, PALE)
    flecks(s, 16, ((-1.4, 4.8), (1.4, 5.15)), PALE, 0.07)
    s.groove(*sides((1.70, 1.38), (3.72, 1.38), (3.72, 2.26), (1.70, 2.26), (1.70, 1.38)), dark=0.65)
    s.outline(*sides(*circle(4.36, 1.82, 0.36)), dark=0.6)
    s.groove(*sides((3.93, 1.2), (3.93, 2.4)), *sides((4.88, 1.2), (4.88, 2.4)), dark=0.45)
    s.outline(*sides((2.45, 1.55), (3.3, 1.55), (3.3, 1.85), (2.6, 1.85)), dark=0.35)
    s.tone(box(1.62, 2.62, 2.28, 3.86), 0.08)
    placard(s, 1.96, 3.24, 0.34, 0.52)
    for side in (1, -1):
        red = [(5.0 * side, -6.05), (5.42 * side, -6.0), (5.42 * side, -7.0), (5.0 * side, -7.0)]
        s.marking(red, RED, 0.6)
        for i in range(3):
            x = (5.52 + i * 0.22) * side
            s.marking(box(min(x, x + 0.17 * side), -6.9, max(x, x + 0.17 * side), -6.08), PALE, 0.2)
        s.groove([(5.0 * side, -6.03), (6.22 * side, -6.03), (6.22 * side, -6.7)], dark=0.5)
    flake(s, box(-5.45, -7.0, -4.98, -6.0), 1.0)
    burst(s, -6.2, 2.15, 1.3, (60, 150), 26, 1.0)
    burst(s, -6.35, 1.75, 1.7, (250, 285), 24, 0.6)
    burst(s, 5.45, 4.1, 1.4, (190, 280), 30, 1.0)
    burst(s, 5.7, 3.2, 1.0, (200, 300), 22, 0.7)
    stain(s, [(-6.7, 1.0), (-5.8, 3.2), (-5.4, 3.0), (-6.1, 0.8)], SOOT, 1.3, 0.16)
    stain(s, [(6.0, 2.4), (4.8, 5.2), (4.6, 4.8), (5.5, 2.4)], SOOT, 1.3, 0.16)
    smudge(s, (5.0, -2.2, 0.35, 0.3), (5.0, 0.95, 0.3, 0.22), (5.88, 0.98, 0.18, 0.3), (6.55, 0.9, 0.35, 0.16), (2.55, 3.35, 0.4, 0.2), (2.45, 3.05, 0.25, 0.14), (3.9, -2.3, 0.7, 0.25), (6.4, -2.35, 0.3, 0.25), (5.9, -0.85, 0.12, 0.2))
    smudge(s, (-3.05, -0.35, 0.16, 0.35), (-2.95, -1.75, 0.18, 0.16), (-3.05, 4.05, 0.16, 0.1), (-5.0, 0.9, 0.2, 0.3), (-5.85, 1.0, 0.35, 0.18), (-5.7, -1.95, 0.35, 0.18), (-5.2, -2.1, 0.5, 0.2), (-3.9, -2.3, 0.7, 0.25), (-3.55, 4.6, 0.14, 0.14))
    smudge(s, (-6.32, 2.0, 0.22, 0.9), (-6.05, 2.7, 0.18, 0.5), (-6.5, 1.35, 0.35, 0.3), (5.2, 4.35, 0.2, 0.7), (5.6, 3.4, 0.3, 0.5), (-5.9, 1.7, 0.4, 0.5))
    drips(s, (4.5, 1.2, 0.5), (-4.5, 1.2, 0.5), (3.0, 1.2, 0.8), (-3.0, 1.2, 0.8), long=0.45, strength=0.55)
    flecks(s, 90, ((-7.8, -5.8), (7.8, 7.0)), (0.10, 0.095, 0.09), 0.035, (0.6, 2.2))
    flecks(s, 40, ((-6.5, 0.0), (6.5, 6.0)), CHIP, 0.045)
    for x in (-1.0, 1.0):
        drips(s, (x, -2.4, 0.1), long=0.4, strength=0.4)
    s.soot(box(-6.9, -3.0, -1.6, -2.4), 0.5, 0.22)
    s.soot(box(1.6, -3.0, 6.9, -2.4), 0.5, 0.22)
    s.weather(flow=(0.4, 4), streaks=0.42, grime=0.5)
    return s


def bottom():
    s = Sheet(*FLAT, DENSITY, BASE, seed=103)
    s.blend(np.clip((s.noise(4.0) - 0.45) * 2.2, 0, 1) * 0.5, TAN)
    s.marking(box(-0.42, 1.35, 0.42, 6.95), ORANGE, 0.5)
    flake(s, box(-0.42, 4.6, 0.42, 6.95), 0.85, PALE)
    flake(s, box(-0.42, 1.35, 0.42, 4.6), 0.55, PALE)
    for points in sides((3.9, -4.42), (7.35, -4.42), (7.42, -5.08), (3.9, -5.08)):
        s.marking(points, ORANGE, 0.65)
    for points in sides((2.45, -4.05), (3.7, -4.05), (3.9, -4.65), (2.45, -4.65)):
        s.marking(points, METAL, 0.4)
    s.groove(*sides((3.2, 5.2), (3.45, -0.9), (2.35, -1.45)), *sides((3.45, -0.9), (7.3, -1.6)), *sides((3.65, 7.6), (7.3, -1.3), (7.55, -6.1)), *sides((0.95, 6.25), (3.05, 7.45)), width=0.024, dark=0.7)
    s.groove(*sides((1.15, 3.35), (1.45, 1.6), (2.0, 1.6), (2.0, 2.9), (2.9, 3.6), (3.2, 3.2)), *sides((2.4, -4.0), (7.4, -4.36)), *sides((2.4, -5.14), (7.5, -5.14)), *sides((3.6, -1.0), (3.9, -3.95)), dark=0.6)
    s.outline(*sides((4.7, -0.1), (5.1, -0.15), (5.1, -0.6), (4.7, -0.55)), dark=0.6)
    for points in sides((4.72, -0.13), (5.08, -0.18), (5.08, -0.57), (4.72, -0.52)):
        s.blend(s.area(points) * 0.8, METAL)
    s.groove([(-1.7, -1.05), (1.7, -1.05)], [(-1.8, -2.85), (1.8, -2.85)], [(-0.78, -1.05), (-0.78, -2.85)], [(0.78, -1.05), (0.78, -2.85)], width=0.04, dark=0.7)
    s.outline([(-0.62, 0.95), (0.62, 0.95), (0.95, 0.35), (0.95, -0.85), (-0.95, -0.85), (-0.95, 0.35)], [(-0.45, 0.1), (-0.12, -0.35), (0.12, -0.35), (0.45, 0.1), (0.2, 0.42), (-0.2, 0.42)], dark=0.7)
    bars(s, (-0.38, 0.66), (0.76, 0.1), 1, along=0)
    s.outline(*sides((0.95, -3.1), (1.6, -3.1), (1.6, -3.5), (1.4, -3.75), (0.95, -3.75)), *sides((0.35, -3.1), (0.8, -3.1), (0.8, -3.75), (0.35, -3.75)), *sides((0.2, -4.0), (1.7, -4.0), (1.7, -4.55), (0.2, -4.55)), dark=0.55)
    s.groove(*sides((3.49, -5.62), (5.35, -5.62)), *sides((4.36, -6.98), (4.36, -6.0)), dark=0.45)
    for side in (1, -1):
        mark(s, 1.75 * side, 2.6)
        mark(s, 3.0 * side, -2.4)
        for x, y in ((2.72, 7.42), (2.38, 7.22), (2.02, 7.02), (1.66, 6.80), (1.28, 6.56)):
            stain(s, box(x * side - 0.10, y - 0.95, x * side + 0.10, y + 0.45), SOOT, 0.95, 0.09)
    drips(s, *[(x * side, 5.0 - (3.2 - x) * 0.72, 0.15) for side in (1, -1) for x in (1.4, 2.0, 2.6, 3.0)], long=0.5, strength=0.5)
    smudge(s, (-5.2, 2.0, 0.9, 1.2), (5.4, 1.0, 0.8, 0.8), (3.0, -3.0, 0.6, 0.6), (-4.4, -3.2, 0.8, 0.5), (1.4, -1.9, 0.5, 0.6), (-6.4, -3.0, 0.5, 0.8), (4.0, -5.9, 0.3, 0.6), (-4.0, -5.9, 0.3, 0.6))
    flecks(s, 60, ((-6.8, -6.0), (6.8, 6.6)), (0.12, 0.115, 0.11), 0.035, (0.6, 2.0))
    s.soot(box(-2.1, -5.7, 2.1, -4.7), 0.6, 0.25)
    s.weather(flow=(0.4, 4), streaks=0.32, grime=0.42)
    return s


def side(seed, mirror):
    s = Sheet(*SIDE, DENSITY, BASE, seed=seed)
    s.blend(np.clip((s.noise(3.0) - 0.45) * 2.2, 0, 1) * 0.4, TAN)
    s.marking(box(-5.12, -0.74, -4.04, 1.3), ORANGE, 0.6)
    flake(s, box(-5.12, -0.74, -4.04, 1.3), 0.68)
    flake(s, box(-5.0, -0.2, -4.2, 0.15), 1.1)
    s.marking(box(-3.95, -1.0, -2.85, -0.25), PALE, 0.3)
    s.groove([(-2.95, 1.12), (-3.40, 0.30), (-4.85, 0.30), (-5.08, 1.12)], width=0.03, dark=0.8)
    s.groove([(-2.95, 1.2), (-2.95, -1.2)], [(-5.12, 1.2), (-5.12, -1.1)], [(-4.0, 0.30), (-4.0, -1.1)], [(-3.95, 0.02), (-3.0, 0.02)], [(-3.95, -0.24), (-2.85, -0.24)], width=0.024, dark=0.75)
    s.hole([(-3.72, 0.16), (-3.40, 0.16), (-3.40, -0.12), (-3.72, -0.12)], SOOT, 3)
    s.outline(box(-3.80, -0.18, -3.32, 0.24), dark=0.5)
    s.hole([(-4.60, -0.32), (-4.22, -0.32), (-4.20, -0.60), (-4.60, -0.60)], SOOT, 3)
    burst(s, -2.95, -0.78, 1.3, (130, 200), 30)
    burst(s, -2.8, 0.2, 1.0, (160, 215), 18, 0.6)
    s.hole([(1.62, 0.34), (2.02, 0.34), (2.02, 0.05), (1.62, 0.05)], SOOT, 3)
    s.outline(box(1.54, -0.02, 2.10, 0.42), dark=0.45)
    bars(s, (1.52, -0.50), (0.64, 0.42), 4, along=0)
    s.groove([(1.2, 0.02), (2.4, 0.02)], [(1.36, 0.62), (1.36, -0.85)], dark=0.4)
    for start in (-2.36, -2.04):
        letter = [(start, 2.13), (start + 0.25, 2.13), (start, 1.90), (start + 0.25, 1.90)]
        if mirror:
            letter = [(2 * start + 0.25 - x, y) for x, y in letter]
        s.blend(s.mask(lambda pen, at, line=letter: pen.line([at(p) for p in line], fill=255, width=round(0.05 * s.density * 2)), 0.4) * 0.9, RED)
    s.groove([(-1.56, 1.4), (-1.56, 2.9)], [(-3.4, 1.42), (4.9, 1.34)], dark=0.4)
    s.blend(s.area([(-3.5, 1.5), (-2.4, 1.46), (-2.6, 1.85), (-3.5, 2.1)], 3) * 0.35, SOOT)
    drips(s, *[(x, 1.62, 0.25) for x in (-1.2, 0.2, 1.4, 2.6, 3.6)], *[(x, 2.9 - (x + 2.4) * 0.068, 0.3) for x in (-1.6, -0.4, 0.6, 2.2)], long=0.16, strength=0.55)
    flecks(s, 70, ((-3.2, 1.35), (4.6, 1.62)), (0.10, 0.095, 0.09), 0.035, (2.0, 0.6))
    flecks(s, 30, ((0.4, 1.35), (4.6, 1.62)), PALE, 0.04, (2.0, 0.6))
    s.weather(flow=(0.5, 1.6), streaks=0.42, grime=0.5)
    return s


def back():
    s = Sheet(*BACK, 130, BASE, seed=109)
    seams = [
        [(-1.95, 0.62), (0.0, 1.40), (2.13, 1.36), (3.17, 0.62)],
        [(-1.82, 0.55), (-1.16, 0.10), (3.36, 0.10), (3.13, 0.66)],
        [(-0.54, 0.10), (-0.54, 1.18)],
        [(2.26, 0.10), (2.26, 1.27)],
    ]
    lines = [on_back(*seam) for seam in seams]
    s.groove(*lines, *[flip(line) for line in lines], width=0.024, dark=0.6)
    hatched(s, 0.10, 0.70, 0.27, 0.56, -1)
    hatched(s, 1.93, 0.73, 0.26, 0.58, 1)
    for way in (list, flip):
        s.soot(way(on_back((-0.5, 0.0), (2.2, 0.0), (2.2, 1.4), (-0.5, 1.2))), 0.4, 0.22)
    scuffs = [
        ([(-1.40, 0.80), (-1.29, 0.78), (-1.24, 0.32), (-1.30, 0.50)], 0.8),
        ([(-0.56, 1.16), (-0.46, 1.12), (-0.50, 0.70), (-0.55, 0.85)], 0.85),
        ([(2.23, 1.28), (2.29, 1.26), (2.27, 0.85), (2.25, 0.95)], 0.8),
        ([(2.50, 0.52), (2.58, 0.54), (2.54, 0.44)], 0.5),
    ]
    many(s, [(way(on_back(*points)), strength) for points, strength in scuffs for way in (list, flip)], SOOT, 1.6)
    s.soot(box(-2.8, 0.4, 2.8, 1.6), 0.5, 0.3)
    s.weather(flow=(0.4, 1.6), streaks=0.36, grime=0.44)
    return s


def skirt():
    s = Sheet(*SKIRT, DENSITY, BASE, seed=113)
    for i in range(4):
        y = -2.55 + i * 0.30
        s.hole([(y, -0.98), (y + 0.15, -0.98), (y + 0.10, -1.20), (y - 0.05, -1.20)], SOOT, 3)
        s.outline([(y, -0.98), (y + 0.15, -0.98), (y + 0.10, -1.20), (y - 0.05, -1.20)], dark=0.5)
    s.groove([(-2.9, -1.3), (-2.9, -0.8)], [(-1.25, -1.3), (-1.25, -0.8)], [(-5.4, -0.92), (-1.25, -0.90), (7.2, -0.42)], dark=0.6)
    s.soot(box(-1.0, -1.4, 5.0, -0.4), 0.55, 0.3)
    s.soot(box(-5.6, -1.4, -4.6, -0.7), 0.5, 0.25)
    s.weather(flow=(4, 0.4), streaks=0.35, grime=0.45)
    return s


def deck():
    s = Sheet(*DECK, 160, BASE, seed=137)
    for side in (1, -1):
        mark(s, 0.55 * side, -3.66)
        smudge(s, (1.6 * side, -4.6, 0.3, 1.0), (1.04 * side, -5.3, 0.6, 0.12))
    stain(s, circle(0.03, -4.78, 0.62), SOOT, 0.55, 0.14)
    s.soot(box(-2.0, -5.6, 2.0, -5.32), 0.6, 0.12)
    drips(s, (-0.6, -3.5, 0.6), (0.7, -3.5, 0.6), long=0.35, strength=0.4)
    s.weather(flow=(0.4, 2), streaks=0.36, grime=0.45)
    return s


def blade():
    s = Sheet(*BLADE, 150, (0.055, 0.053, 0.052), seed=127)
    s.groove([(-5.6, 1.18), (-6.55, 1.18), (-6.68, 1.05), (-6.68, -1.2), (-6.5, -1.36), (-5.6, -1.36)], width=0.05, dark=0.7)
    s.groove([(-5.75, 1.05), (-6.5, 1.05), (-6.57, 0.98), (-6.57, -1.1)], width=0.02, dark=0.5)
    s.blend(s.area([(-6.78, 1.44), (-7.0, 1.44), (-7.0, -1.65), (-6.83, -1.5)], 2) * (0.35 + 0.65 * s.noise(0.3)), (0.19, 0.18, 0.17))
    s.blend(s.area(box(-6.8, 1.38, -5.4, 1.5), 2) * (0.3 + 0.7 * s.noise(0.3)) * 0.9, (0.19, 0.18, 0.17))
    s.blend(np.clip((s.noise(0.8, (0.3, 3)) - 0.52) * 4, 0, 1) * 0.35, (0.21, 0.19, 0.165))
    flecks(s, 60, ((-6.9, -1.5), (-5.5, 1.4)), (0.22, 0.21, 0.195), 0.03, (0.6, 2.5))
    s.weather(flow=(0.3, 2), streaks=0.3, grime=0.3)
    return s


def cannon():
    s = Sheet(*CANNON, DENSITY, BASE, seed=131, repeat=True)
    across = CANNON[0][1]
    ring = lambda *ys, **how: s.groove(*[[(0, y), (across, y)] for y in ys], **how)
    ring(-5.35, -5.9, -1.76, -1.18, -0.44, 0.60, 2.45, 3.03, 3.70, 8.94, 9.35, 10.36, dark=0.7)
    ring(6.9, 9.0, 10.15, width=0.02, dark=0.5)
    s.groove(*[[(across * k, a), (across * k, b)] for k, a, b in ((0.08, -3.2, -1.78), (0.33, -3.2, -1.78), (0.7, -3.2, -1.78), (0.2, 9.35, 10.3), (0.8, 9.35, 10.3))], dark=0.55)
    bars(s, (across * 0.13, -2.75), (0.42, 0.62), 4)
    s.soot(box(-1, -1.2, across + 1, -0.40), 0.75, 0.15)
    s.soot(box(-1, 0.62, across + 1, 1.3), 0.7, 0.12)
    s.soot(box(-1, 2.3, across + 1, 3.1), 0.5, 0.2)
    s.soot(box(-1, 3.6, across + 1, 3.95), 0.55, 0.12)
    s.soot(box(-1, 8.6, across + 1, 8.95), 0.5, 0.15)
    s.soot(box(-1, -5.4, across + 1, -4.9), 0.6, 0.15)
    for y in (3.75, 9.0, -1.75):
        drips(s, *[(across * k, y, 0.2) for k in (0.1, 0.4, 0.65, 0.9)], way=(0, 1), long=1.1, strength=0.55)
    s.blend(s.area(box(-1, 10.85, across + 1, 11.2)) * 0.5, METAL)
    flecks(s, 70, ((0, -6.4), (across, 10.8)), (0.12, 0.115, 0.11), 0.035, (0.5, 2.4))
    flecks(s, 20, ((0, 5.0), (across, 10.8)), PALE, 0.05, (0.6, 1.8))
    s.weather(flow=(0.35, 2.5), streaks=0.42, grime=0.42)
    n = s.wide // 6
    fade = np.linspace(0, 1, n)[None, :, None]
    s.colour[:, -n:] = s.colour[:, -n:] * (1 - fade) + s.colour[:, :n][:, ::-1] * fade
    return s


SHEETS = {"top": top, "bottom": bottom, "side_r": lambda: side(105, False), "side_l": lambda: side(107, True), "back": back, "skirt": skirt, "deck": deck, "blade": blade, "cannon": cannon}


if __name__ == "__main__":
    draw(SHEETS)
