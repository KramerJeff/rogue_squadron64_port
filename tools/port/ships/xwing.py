import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from mathutils import Vector

import kit
from kit import Shape, ball, bar, block, disc, lathe, loft, moved, pane, rounded, scaled, turned, upright

NACELLE = (4.12, 1.65)
THRUST = (4.13, 2.43)
CANNON = (15.11, 1.12)
OPEN = 10.0

SHEETS = {
    "side": ((1, 2), (-17.0, 19.2), (-3.0, 3.0)),
    "top": ((1, 0), (-17.0, 19.2), (-2.7, 2.7)),
    "bottom": ((1, 0), (-17.0, 19.2), (-2.7, 2.7)),
    "wing_out": ((0, 1), (1.5, 16.2), (-15.0, -7.0)),
    "wing_in": ((0, 1), (1.5, 16.2), (-15.0, -7.0)),
    "back": ((0, 2), (-2.6, 2.6), (-2.8, 2.6)),
}
PAINTED = ("side", "top", "bottom", "wing_out", "wing_in", "nacelle", "thruster", "cannon", "back")

CLOSE = {
    "cockpit": ((-0.75, 0.85, 0.75), (0, 0, 1.4), 9), "deck": ((0.5, -0.75, 0.85), (0, -9, 1.8), 16), "engine": ((-0.5, 0.95, 0.35), (-4.3, -7, 1.6), 11),
    "stern": ((0.45, -1, 0.3), (0, -16, 0.3), 14), "tip": ((-0.7, 0.8, 0.5), (-14.5, -7, 2), 13), "side": ((-1, 0.15, 0.1), (0, 5, 0), 26),
}

HULL = [
    (18.80, 0.00, (0.30, -0.16), (0.44, -0.24), (0.52, -0.41), (0.38, -0.54), -0.57),
    (18.62, 0.02, (0.42, 0.02), (0.62, -0.10), (0.72, -0.41), (0.54, -0.68), -0.73),
    (18.10, 0.08, (0.53, 0.24), (0.80, 0.06), (0.91, -0.41), (0.69, -0.86), -0.93),
    (17.10, 0.20, (0.63, 0.48), (0.98, 0.18), (1.10, -0.41), (0.84, -1.03), -1.12),
    (15.60, 0.45, (0.72, 0.73), (1.13, 0.30), (1.30, -0.41), (1.00, -1.18), -1.29),
    (13.95, 0.70, (0.78, 0.92), (1.22, 0.38), (1.45, -0.41), (1.11, -1.27), -1.39),
    (13.90, 0.70, (0.66, 0.78), (1.10, 0.32), (1.37, -0.41), (1.04, -1.20), -1.32),
    (13.55, 0.70, (0.66, 0.80), (1.10, 0.34), (1.38, -0.41), (1.05, -1.20), -1.33),
    (9.00, 0.20, (0.76, 1.12), (1.22, 0.64), (1.66, -0.41), (1.32, -1.22), -1.36),
    (2.85, 0.00, (0.92, 1.62), (1.38, 1.10), (2.00, -0.41), (1.60, -1.27), -1.42),
    (2.75, 0.00, (0.92, 1.62), (1.38, 1.10), (2.01, -0.41), (1.60, -1.27), -1.42),
    (-2.75, 0.00, (1.72, 1.08), (1.84, 0.92), (2.27, -0.40), (1.78, -1.36), -1.52),
    (-4.40, 0.00, (1.14, 2.40), (1.56, 1.98), (2.32, -0.36), (1.82, -1.58), -1.78),
    (-4.45, 0.00, (1.14, 2.40), (1.56, 1.98), (2.32, -0.36), (1.82, -1.59), -1.79),
    (-6.35, 0.00, (1.20, 2.38), (1.60, 1.96), (2.38, -0.28), (1.86, -2.00), -2.30),
    (-6.40, 0.00, (1.20, 2.38), (1.60, 1.96), (2.38, -0.28), (1.86, -2.01), -2.31),
    (-7.40, 0.00, (1.20, 2.36), (1.60, 1.95), (2.41, -0.22), (1.87, -2.20), -2.52),
    (-15.65, 0.00, (1.20, 2.33), (1.60, 1.91), (2.38, 0.05), (1.85, -2.20), -2.54),
    (-15.70, 0.00, (1.20, 2.33), (1.60, 1.91), (2.38, 0.05), (1.85, -2.20), -2.54),
    (-16.50, 0.00, (1.16, 1.98), (1.58, 1.62), (2.35, 0.10), (1.82, -2.18), -2.50),
]
STRIP = 0.83


def hull_ring(y, slant, deck, shoulder, crease, base, keel):
    tub, trough = -4.42 < y < 2.8, -15.67 < y < -6.38
    inner = deck[0] - 0.1 if tub else STRIP if trough else deck[0] * 0.55
    floor = 0.2 if tub else 2.02 if trough else deck[1]
    size = min(1.0, crease[0])
    half = [(inner, floor), (inner, deck[1])]
    half += rounded((inner, deck[1]), deck, shoulder, 0.05 * size)
    half += rounded(deck, shoulder, crease, 0.06 * size)
    half += rounded(shoulder, crease, base, 0.04 * size)
    half += rounded(crease, base, (0, keel), 0.10 * size) + [(0, keel)]
    points = half + [(-x, z) for x, z in half[-2::-1]]
    return [(x, y + slant * (z + 0.41), z) for x, z in points]


def hull():
    rings = [hull_ring(*row) for row in HULL]
    count = len(rings[0])
    shape = loft(rings, "side", caps=(True, False))
    for i, (face, _, smooth, _) in enumerate(shape.faces):
        if len(face) != 4:
            continue
        row, spots = min(face) // count, {v % count for v in face}
        spots = {min(v, count - 1 - v) for v in spots}
        y = (HULL[row][0] + HULL[row + 1][0]) / 2
        first = min(spots)
        step = HULL[row][0] - HULL[row + 1][0] < 0.11
        if -4.43 < y < 2.8 and (first == 0 or step and max(spots) < 3):
            name = "cabin"
        elif max(spots) <= 6:
            name = "top"
        elif first >= 12:
            name = "bottom"
        else:
            name = "side"
        shape.faces[i] = (face, name, smooth, None)
    for side in (1, -1):
        shape.join(mount(side))
    return shape


def mount(side):
    outline = [(-5.15, -1.05), (-4.9, -0.72), (-4.9, 0.72), (-5.2, 1.05), (-6.9, 1.05), (-7.25, 0.72), (-7.25, -0.72), (-6.95, -1.05)]

    def skin(z):
        return 2.36 - max(0, z + 0.3) * 0.345 - max(0, -0.3 - z) * 0.31

    rings = [[((skin(z) + rise) * side, -6.07 + (y + 6.07) * grow, z * grow) for y, z in outline] for grow, rise in ((1.0, -0.1), (1.0, 0.1), (0.94, 0.15))]
    return loft(rings, "side", caps=(False, True), smooth=False)


def canopy():
    front, peak, back, rear, sill = (0.92, 2.77, 1.62), (1.0, -2.37, 2.80), (1.06, -3.76, 2.74), (1.12, -4.40, 2.42), (1.74, -2.75, 1.08)
    left = [(-x, y, z) for x, y, z in (front, peak, back, rear, sill)]
    shape = pane([front, peak, left[1], left[0]], (0.13, 0.14, 0.13, 0.14), "frame", "glass", inside=(0, -1.5, 0.8))
    shape.join(pane([peak, back, left[2], left[1]], 0.2, "frame", "frame", 0.04, inside=(0, -1.5, 0.8)))
    shape.join(pane([back, rear, left[3], left[2]], (0.14, 0.14, 0.14, 0.12), "frame", "glass", inside=(0, -1.5, 0.8)))
    ahead = pane([front, sill, peak], (0.24, 0.13, 0.11), "frame", "glass", inside=(0, -1.5, 0.8))
    behind = pane([peak, sill, rear, back], (0.13, 0.22, 0.12, 0.12), "frame", "glass", inside=(0, -1.5, 0.8))
    for part in (ahead, behind):
        shape.join(part).join(part, scaled(x=-1))
    return shape


def pilot():
    shape = Shape()
    at = moved(0, -1.75, 0.1)
    shape.join(block((-0.6, -4.2, 0.2), (0.6, -2.75, 2.0), "cabin", 0.08))
    shape.join(ball((0, -0.45, 0.82), (0.52, 0.34, 0.6), "suit", 10, 6), at)
    shape.join(block((-0.2, -0.2, 0.62), (0.2, -0.04, 1.06), "vest", 0.04), at)
    for side in (1, -1):
        shape.join(bar((0.44 * side, -0.42, 1.08), (0.6 * side, 0.1, 0.72), 0.27, "suit", 7, 0.22, smooth=True), at)
        shape.join(bar((0.6 * side, 0.1, 0.72), (0.3 * side, 0.85, 0.82), 0.22, "suit", 7, 0.16, smooth=True), at)
        shape.join(ball((0.28 * side, 0.92, 0.83), (0.11, 0.13, 0.1), "rubber", 7, 5), at)
        shape.join(ball((0.27 * side, -0.4, 1.7), (0.07, 0.16, 0.17), "helmet", 8, 5), at)
    shape.join(ball((0, -0.42, 1.74), (0.31, 0.36, 0.34), "helmet", 12, 7), at)
    shape.join(ball((0, -0.24, 1.70), (0.245, 0.23, 0.16), "visor", 10, 5), at)
    shape.join(loft([[(-0.6, y, 0.2), (0.6, y, 0.2), (0.72 - low, y, 1.42 + low), (0.5 - low, y, 1.56 + low), (-0.5 + low, y, 1.56 + low), (-0.72 + low, y, 1.42 + low)] for y, low in ((2.5, 0.0), (-0.55, 0.12))], "cabin", smooth=False))
    return shape


def droid():
    dome = [(0.18, 0.5)] + [(0.18 + 0.47 * math.sin(math.radians(a)), 0.5 * math.cos(math.radians(a))) for a in (18, 36, 54, 72, 90)]
    shape = lathe([(-0.35, 0.5), (0.05, 0.5)], 20, "helmet").join(lathe([(0.05, 0.51), (0.18, 0.51)], 20, "blue")).join(lathe(dome, 20, "silver"))
    for turn, wide in ((0, 40), (70, 26), (112, 26), (180, 40), (250, 26), (300, 26)):
        shape.join(lathe([(0.23 + 0.47 * math.sin(math.radians(a)) - 0.04, 0.515 * math.cos(math.radians(a))) for a in (12, 28, 44)], 4, "blue", start=turn, span=wide))
    shape = upright(shape)
    shape.join(ball((0, 0.44, 0.4), (0.09, 0.07, 0.09), "lens", 8, 6))
    return Shape().join(shape, moved(0, -6.0, 2.36))


def round_part(profile, sides, material, x, y, z=2.02, **how):
    return Shape().join(upright(lathe(profile, sides, material, **how)), moved(x, y, z))


def strip():
    shape = block((-0.76, -15.6, 2.0), (0.76, -14.45, 2.16), "strip")
    for i in range(9):
        shape.join(block((-0.72 + i * 0.165, -15.5, 2.14), (-0.62 + i * 0.165, -14.75, 2.3), "strip"))
    shape.join(block((-0.76, -14.62, 2.14), (0.76, -14.5, 2.32), "strip"))
    shape.join(block((-0.66, -13.95, 2.0), (0.66, -12.45, 2.22), "strip", 0.05))
    shape.join(block((-0.56, -13.85, 2.2), (0.56, -12.55, 2.27), "strip", 0.03))
    shape.join(round_part([(0.36, 0), (0.36, 0.12), (0.3, 0.16), (0.3, 0.24), (0.36, 0.26), (0.36, 0.34), (0.2, 0.36)][::-1], 16, "strip", 0, -13.55))
    shape.join(block((-0.3, -12.5, 2.0), (0.3, -11.2, 2.18), "strip", 0.05))
    for x in (-0.18, 0, 0.18):
        shape.join(bar((x, -12.45, 2.2), (x, -11.2, 2.2), 0.09, "strip", 6, smooth=True))
    shape.join(round_part([(0.0, 0.72), (0.22, 0.72), (0.3, 0.64), (0.3, 0.52), (0.18, 0.44), (0.12, 0.3), (0.12, 0.24), (0.26, 0.2), (0.26, 0.0)], 18, "strip", 0, -10.67))
    for turn in (45, 135):
        shape.join(block((-0.26, -0.04, 0.12), (0.26, 0.04, 0.3), "strip"), moved(0, -10.67, 2.02) @ turned(turn, "Z"))
    for side in (1, -1):
        shape.join(bar((0.5 * side, -10.1, 2.16), (0.16 * side, -9.55, 2.16), 0.14, "strip"))
        shape.join(bar((0.16 * side, -9.55, 2.16), (0.3 * side, -9.0, 2.16), 0.12, "strip"))
        for y in (-12.0, -9.2):
            shape.join(round_part([(0.0, 0.2), (0.16, 0.2), (0.2, 0.14), (0.2, 0.0)], 12, "strip", 0.58 * side, y))
    shape.join(round_part([(0.0, 0.36), (0.2, 0.36), (0.26, 0.28), (0.2, 0.2), (0.12, 0.16), (0.12, 0.0)], 14, "strip", 0, -8.55))
    shape.join(round_part([(0.0, 0.66), (0.2, 0.66), (0.26, 0.6), (0.26, 0.5), (0.14, 0.44), (0.1, 0.3), (0.2, 0.28), (0.24, 0.2), (0.24, 0.0)], 18, "strip", 0, -7.4))
    shape.join(bar((0.45, -8.6, 2.14), (0.62, -7.6, 2.14), 0.13, "strip", 6, smooth=True))
    return shape


def stern():
    last = hull_ring(*HULL[-1])
    rings = [last, [(x * 0.9, y, (z + 0.2) * 0.9 - 0.2) for x, y, z in last]]
    rings.append([(x, -15.95, z) for x, _, z in rings[1]])
    count = len(last)
    shape = Shape()
    corners = [c for ring in rings for c in ring]
    for r, name in ((0, "back"), (1, "back")):
        shape.add(corners, [(r * count + i, (r + 1) * count + i, (r + 1) * count + (i + 1) % count, r * count + (i + 1) % count) for i in range(count)], name, False)
    shape.add(rings[2], [tuple(range(count))[::-1]], "back", False)

    def put(low, high, y0=-15.95, y1=-16.2, cut=0.0):
        flat = block((low[0], low[1], 0), (high[0], high[1], y0 - y1), "back", cut)
        shape.join(flat, moved(0, y0, 0) @ turned(90, "X"))

    def drum(x, z, y, profile, sides=16):
        shape.join(Shape().join(lathe(profile, sides, "back"), moved(x, y, z) @ turned(180, "Z")))

    put((-1.14, -1.42), (1.14, 1.60), y1=-16.28, cut=0.04)
    put((-1.14, -1.72), (1.14, -1.40), y1=-16.18)
    for i in range(7):
        drum(-0.84 + i * 0.28, -1.56, -16.175, [(0.0, 0.07), (0.012, 0.07), (0.012, 0.0)], 8)
    drum(0.0, 0.16, -16.26, [(0.0, 0.92), (0.2, 0.9), (0.24, 0.84), (0.08, 0.76), (0.15, 0.68), (0.18, 0.0)], 22)
    put((-0.62, 0.9), (0.62, 1.36), -16.26, -16.44, 0.06)
    drum(0.0, 0.52, -16.4, [(0.0, 0.2), (0.08, 0.2), (0.1, 0.12), (0.16, 0.08), (0.16, 0.0)], 14)
    for a, b, wide in (((0, 0.52), (0.48, 0.66), 0.07), ((0, 0.52), (-0.42, 0.2), 0.07), ((-0.52, 0.12), (0.52, 0.12), 0.09), ((-0.42, 0.12), (-0.4, -0.4), 0.07),
                       ((0.42, 0.12), (0.4, -0.4), 0.07), ((-0.4, -0.4), (0.4, -0.4), 0.09), ((-0.06, 0.1), (-0.16, -0.4), 0.05), ((0.08, 0.1), (0.2, -0.4), 0.05)):
        shape.join(bar((a[0], -16.47, a[1]), (b[0], -16.47, b[1]), wide, "back"))
    for x, z in ((-0.42, 0.58), (-0.28, 0.72), (0.24, 0.74), (0.34, 0.44)):
        drum(x, z, -16.4, [(0.0, 0.08), (0.08, 0.07), (0.08, 0.0)], 8)
    for side in (1, -1):
        for z in (1.62, 1.50, 1.38):
            shape.join(Shape().join(lathe([(-0.05, 0.0), (-0.05, 0.15), (0.0, 0.22), (0.05, 0.15), (0.05, 0.0)], 10, "back"), moved(0.3 * side, -16.3, z) @ turned(90, "X")))
        for y0, y1 in ((0.95, 0.62), (0.42, 0.05), (-0.18, -0.45)):
            shape.join(bar((1.14 * side, -16.1, y0), (2.0 * side, -16.1, y1), 0.1, "back"))
        drum(1.38 * side, 0.72, -15.95, [(0.0, 0.14), (0.14, 0.12), (0.14, 0.0)], 6)
        drum(1.36 * side, 1.28, -15.95, [(0.0, 0.14), (0.14, 0.12), (0.14, 0.0)], 10)
        put((min(1.18 * side, 1.44 * side), -1.3), (max(1.18 * side, 1.44 * side), -0.8), y1=-16.15, cut=0.03)
        shape.join(Shape().join(lathe([(0.0, 0.24), (0.5, 0.24), (0.52, 0.3), (0.72, 0.3), (0.72, 0.0)], 10, "back"), moved(1.45 * side, -16.1, -1.88) @ turned(90 * side, "Z")))
        shape.join(bar((0.12 * side, -16.12, -2.18), (0.36 * side, -16.12, -1.82), 0.13, "back"))
        drum(0.36 * side, -1.82, -16.0, [(0.0, 0.12), (0.2, 0.12), (0.2, 0.0)], 8)
    put((-0.26, -2.05), (0.26, -1.74), y1=-16.16, cut=0.03)
    drum(0.0, -2.16, -16.0, [(0.0, 0.13), (0.2, 0.13), (0.2, 0.0)], 10)
    return shape


def engine():
    shape = lathe([(-11.87, 0.0), (-11.87, 1.38), (-11.82, 1.45), (-11.6, 1.48), (-6.05, 1.48), (-6.02, 1.45), (-5.80, 1.45), (-5.74, 1.36)], 26, "nacelle", (-12.0, -5.6))
    shape.join(lathe([(-5.74, 1.36), (-5.78, 1.31), (-6.5, 1.28), (-6.52, 1.18), (-7.7, 1.22)], 26, "inner"))
    shape.join(disc(-7.7, 1.22, 26, "dark"))
    shape.join(lathe([(-7.7, 0.62), (-7.1, 0.5), (-6.75, 0.24), (-6.2, 0.2), (-6.1, 0.0)], 10, "inner"))
    shape.join(block((-1.3, -7.0, -0.05), (1.3, -5.92, 0.05), "inner"))
    for angle in (0, 180):
        shape.join(block((-0.045, -6.5, 0.1), (0.045, -6.05, 1.3), "inner"), turned(angle))
    shape = Shape().join(shape, moved(NACELLE[0], 0, NACELLE[1]))
    rear = lathe([(-18.79, 0.80), (-18.77, 0.86), (-17.5, 0.92), (-17.46, 0.95), (-16.82, 0.95), (-16.72, 0.93), (-14.45, 0.95), (-14.42, 0.99), (-14.2, 0.99), (-14.17, 0.95),
                  (-12.55, 0.95), (-12.3, 0.86), (-12.15, 0.62), (-11.7, 0.58)], 20, "thruster", (-19.0, -11.6))
    rear.join(lathe([(-17.7, 0.70), (-18.5, 0.77), (-18.79, 0.80)], 20, "inner"))
    rear.join(disc(-17.7, 0.71, 20, "black", False))
    rear.join(lathe([(-17.72, 0.0), (-17.76, 0.0), (-17.76, 0.30)], 12, "burn")).join(lathe([(-17.76, 0.30), (-17.86, 0.34), (-17.7, 0.38)], 12, "inner"))
    for i in range(10):
        rear.join(block((-0.045, -17.9, 0.36), (0.045, -17.7, 0.70), "helmet"), turned(36 * i + 18))
    for i in range(10):
        rear.join(block((-0.05, -18.72, 0.84), (0.05, -17.52, 0.95), "thruster_plate"), turned(36 * i))
    for turn in (0,):
        for low, high in (((-0.42, -13.9), (-0.32, -12.7)), ((0.32, -13.9), (0.42, -12.7)), ((-0.05, -13.1), (0.05, -12.7)), ((-0.32, -13.45), (0.32, -13.36)),
                          ((-0.4, -15.3), (0.1, -15.2)), ((0.0, -16.2), (0.1, -15.2)), ((0.3, -16.1), (0.42, -14.9)), ((-0.42, -16.3), (0.3, -16.2))):
            rear.join(block((low[0], low[1], 0.82), (high[0], high[1], 1.02), "thruster_plate"), turned(turn))
    return shape.join(rear, moved(THRUST[0], 0, THRUST[1]))


def trailing(x):
    return -14.62 + (x - 5.5) * 0.264


LEAD, UNDER, OVER = -7.4, 0.16, 0.48


def wing_plate():
    xs = [5.5, 6.95, 9.1, 10.9, 12.4, 15.6]
    shape = Shape()
    rings = [[(x, LEAD, UNDER), (x, LEAD, OVER - 0.12), (x, LEAD - 0.14, OVER), (x, trailing(x) + 0.12, OVER), (x, trailing(x), OVER - 0.05), (x, trailing(x), UNDER)] for x in (xs[0], xs[-1])]
    skin = loft(rings, "wing_out", smooth=False)
    for i, (face, _, smooth, _) in enumerate(skin.faces):
        if all(abs(skin.corners[v].z - UNDER) < 1e-6 for v in face):
            under = i
    del skin.faces[under]
    shape.join(skin)
    windows = {1: (-8.9, -12.2), 3: (-9.0, -11.0)}
    for i, (a, b) in enumerate(zip(xs, xs[1:])):
        if i not in windows:
            shape.add([(a, LEAD, UNDER), (b, LEAD, UNDER), (b, trailing(b), UNDER), (a, trailing(a), UNDER)], [(0, 1, 2, 3)], "wing_in", False)
            continue
        near, far = windows[i]
        top = UNDER + 0.2
        shape.add([(a, LEAD, UNDER), (b, LEAD, UNDER), (b, near, UNDER), (a, near, UNDER), (a, far, UNDER), (b, far, UNDER), (b, trailing(b), UNDER), (a, trailing(a), UNDER)], [(0, 1, 2, 3), (4, 5, 6, 7)], "wing_in", False)
        shape.add([(a, near, UNDER), (b, near, UNDER), (b, far, UNDER), (a, far, UNDER), (a, near, top), (b, near, top), (b, far, top), (a, far, top)],
                  [(0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7), (4, 5, 6, 7)], "wing_in", False)
        middle, long = (near + far) / 2, near - far
        shape.join(block((a + 0.3, middle - long * 0.36, UNDER + 0.07), (b - 0.3, middle - long * 0.05, top), "steel"))
        shape.join(bar((a + 0.12, middle + long * 0.2, UNDER + 0.12), (b - 0.12, middle + long * 0.2, UNDER + 0.12), 0.13, "steel"))
    return shape


def greeble_plate(y, way):
    outline = [(2.6, 0.2), (3.5, 0.2), (3.8, 0.03), (5.0, 0.03), (5.35, 0.26), (7.2, 0.26), (7.2, 0.84), (5.8, 1.22), (2.6, 1.22)]
    shape = loft([[(x, y, z) for x, z in outline], [(x, y + 0.18 * way, z) for x, z in outline]], "wing_out", smooth=False)
    front = y + 0.18 * way

    def lump(low, high, out, material="steel"):
        shape.join(block((low[0], min(front, front + out * way), low[1]), (high[0], max(front, front + out * way), high[1]), material))

    lump((5.35, 0.42), (6.75, 0.5), 0.1)
    lump((5.35, 0.8), (6.75, 0.88), 0.1)
    lump((5.35, 0.5), (5.43, 0.8), 0.1)
    lump((6.67, 0.5), (6.75, 0.8), 0.1)
    for x in (5.72, 6.38):
        shape.join(Shape().join(lathe([(0.0, 0.14), (0.1, 0.14), (0.1, 0.08), (0.02, 0.0)], 8, "steel"), moved(x, front, 0.65) @ turned(0 if way > 0 else 180, "Z")))
    for x in (4.0, 4.4, 4.8):
        shape.join(Shape().join(lathe([(0.0, 0.13), (0.05, 0.13), (0.05, 0.0)], 8, "wing_out"), moved(x, front, 0.2) @ turned(0 if way > 0 else 180, "Z")))
    lump((3.0, 0.5), (3.7, 0.85), 0.07)
    lump((4.1, 0.55), (4.9, 0.8), 0.09, "wing_out")
    return shape


def wing_box():
    front, back, floor = -7.35, -13.55, 0.95
    top = [(2.55, 1.25), (5.75, 1.25), (7.32, 0.88), (7.32, 0.16)]
    shape = Shape()
    a, b = ([(x, y, z) for x, z in top] for y in (front, back))
    shape.add(a + b, [(i, i + 4, i + 5, i + 1) for i in range(3)], "wing_out", False)
    shape.add([(2.55, front, 0.16), (2.55, front, 1.25), (2.55, back, 1.25), (2.55, back, 0.16)], [(3, 2, 1, 0)], "wing_out", False)
    for y, flip in ((front, False), (back, True)):
        face = (0, 1, 2, 3, 4)
        shape.add([(2.55, y, 0.16), (7.32, y, 0.16), (7.32, y, 0.88), (5.75, y, 1.25), (2.55, y, 1.25)], [face if flip else face[::-1]], "wing_out", False)
    x0, x1, y0, y1 = 2.75, 5.5, -8.1, -12.9
    for p in ((2.55, front, x0, back), (x0, front, x1, y0), (x0, y1, x1, back), (x1, front, 7.32, back)):
        shape.add([(p[0], p[1], 0.16), (p[2], p[1], 0.16), (p[2], p[3], 0.16), (p[0], p[3], 0.16)], [(0, 1, 2, 3)], "wing_in", False)
    shape.add([(x, y, z) for z in (0.16, floor) for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))], [(0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7), (4, 5, 6, 7)], "inner", False)
    motor = lathe([(-12.85, 0.44), (-12.3, 0.5), (-12.25, 0.56), (-12.1, 0.56), (-12.05, 0.5), (-10.9, 0.52), (-10.85, 0.58), (-10.7, 0.58), (-10.65, 0.52), (-9.6, 0.52), (-9.55, 0.58), (-9.4, 0.58),
                   (-9.35, 0.5), (-9.0, 0.5), (-8.95, 0.56), (-8.8, 0.56), (-8.75, 0.48), (-8.15, 0.46)], 8, "steel", start=90, span=180)
    shape.join(motor, moved(4.55, 0, 0.8))
    for i in range(5):
        shape.join(lathe([(-11.95 + i * 0.17, 0.5), (-11.95 + i * 0.17, 0.555), (-11.87 + i * 0.17, 0.555), (-11.87 + i * 0.17, 0.5)], 6, "steel", start=100, span=160), moved(4.55, 0, 0.8))
    shape.join(ball((3.3, -10.4, 0.72), (0.3, 1.9, 0.28), "wing_out", 8, 6))
    for y in (-9.4, -11.4):
        shape.join(bar((2.95, y, 0.42), (3.7, y, 0.42), 0.1, "steel"))
    for i in range(3):
        shape.join(bar((3.7, -11.9 + i * 0.4, 0.62), (4.3, -12.1 + i * 0.4, 0.34), 0.13, "steel", 6, smooth=True))
    rib = Shape()
    for x, z in ((5.72, 1.27), (6.3, 1.13), (6.82, 1.0), (7.28, 0.9)):
        rib.join(block((x - 0.06, -13.62, z - 0.12), (x + 0.03, -11.75, z + 0.13), "wing_out"))
    shape.join(rib)
    shape.join(block((5.75, -13.62, 0.6), (7.36, -11.72, 0.86), "wing_out"))
    return shape.join(greeble_plate(front, 1)).join(greeble_plate(back, -1))


def hatch():
    shape, outline = Shape(), [(7.30, -12.35), (7.30, -9.6), (8.2, -9.8), (8.2, -12.15)]
    shape.join(loft([[(x, y, z) for x, y in outline] for z in (0.44, 0.58)], "wing_out", smooth=False))
    for i in range(4):
        shape.join(block((7.36, -11.75 + i * 0.42, 0.56), (7.72, -11.45 + i * 0.42, 0.70 - 0.04 * (i % 2)), "steel"))
    return shape


def crescent():
    rings = []
    for i in range(8):
        angle = math.radians(-98 + 28 * i)
        thick = 0.13 - 0.055 * abs(i - 3.5) / 3.5
        middle = Vector((0, 5.12 - math.cos(angle) * 0.66, math.sin(angle) * 0.72))
        out = Vector((0, -math.cos(angle), math.sin(angle)))
        rings.append([middle + out * a + Vector((b, 0, 0)) for a, b in ((-thick, -0.15), (thick, -0.15), (thick, 0.15), (-thick, 0.15))])
    return loft(rings, "paint", smooth=False)


def cannon():
    shape = lathe([(-13.12, 0.0), (-13.2, 0.38), (-13.2, 0.45), (-13.05, 0.45), (-13.0, 0.38), (-12.65, 0.38), (-12.62, 0.58), (-12.55, 0.64), (-7.45, 0.66), (-7.4, 0.62), (-7.15, 0.62), (-7.13, 0.48)], 14, "cannon", (-13.4, -5.4))
    shape.join(lathe([(-7.13, 0.48), (-6.6, 0.48)], 10, "dark"))
    for i in range(10):
        shape.join(block((-0.07, -7.15, 0.44), (0.07, -6.58, 0.64), "paint"), turned(36 * i))
    shape.join(lathe([(-6.6, 0.48), (-6.6, 0.77), (-6.04, 0.79), (-6.02, 0.62)], 16, "paint")).join(lathe([(-6.02, 0.62), (-6.2, 0.6), (-6.2, 0.26)], 16, "dark"))
    for i in range(10):
        shape.join(block((-0.045, -6.2, 0.24), (0.045, -6.04, 0.64), "paint"), turned(36 * i))
    shape.join(lathe([(-6.2, 0.32), (-5.8, 0.32), (-5.75, 0.26), (-0.32, 0.26), (-0.28, 0.18)], 9, "barrel")).join(lathe([(-0.28, 0.18), (3.9, 0.18)], 9, "paint"))
    shape.join(lathe([(3.86, 0.18), (3.9, 0.39), (4.32, 0.39), (4.36, 0.14), (4.6, 0.14), (4.6, 0.08), (7.6, 0.07), (7.68, 0.0)], 9, "paint"))
    shape.join(crescent())
    for turn, low, high in ((90, (-0.2, -11.9), (0.2, -8.6)), (62, (-0.08, -12.2), (0.08, -9.4)), (-60, (-0.12, -10.4), (0.12, -7.7))):
        shape.join(block((low[0], low[1], 0.55), (high[0], high[1], 0.73), "paint", 0.03), turned(turn))
    shape = Shape().join(shape, moved(CANNON[0], 0, CANNON[1]))
    return shape.join(block((14.6, -11.75, 0.44), (15.5, -7.7, 0.75), "paint", 0.1))


def quarter():
    return kit.sheet_uv(engine().join(wing_box()).join(hatch()).join(wing_plate()).join(cannon()), SHEETS)


def materials(folder):
    made = {name: kit.painted(name, folder, 112) for name in PAINTED}
    made.update(
        paint=kit.plain("paint", (0.60, 0.58, 0.52), 0.55), frame=kit.plain("frame", (0.25, 0.28, 0.31), 0.55), steel=kit.plain("steel", (0.36, 0.34, 0.31), 0.55), inner=kit.plain("inner", (0.24, 0.235, 0.22), 0.6),
        strip=kit.plain("strip", (0.40, 0.375, 0.32), 0.6), thruster_plate=kit.plain("thruster_plate", (0.25, 0.24, 0.22), 0.55), dark=kit.plain("dark", (0.035, 0.036, 0.04), 0.6), black=kit.plain("black", (0.006, 0.006, 0.007), 0.9),
        barrel=kit.plain("barrel", (0.46, 0.45, 0.42), 0.5), cabin=kit.plain("cabin", (0.03, 0.032, 0.035), 0.7), glass=kit.plain("glass", (0.05, 0.07, 0.09), 0.04, clear=0.16, coat=1),
        suit=kit.plain("suit", (0.62, 0.17, 0.035), 0.8), vest=kit.plain("vest", (0.55, 0.55, 0.50), 0.8), helmet=kit.plain("helmet", (0.70, 0.69, 0.65), 0.4), visor=kit.plain("visor", (0.35, 0.09, 0.01), 0.08, coat=1),
        rubber=kit.plain("rubber", (0.03, 0.03, 0.03), 0.7), silver=kit.plain("silver", (0.72, 0.73, 0.75), 0.25, 0.85), blue=kit.plain("blue", (0.015, 0.06, 0.42), 0.3, coat=0.5),
        lens=kit.plain("lens", (0.01, 0.01, 0.012), 0.05, coat=1), burn=kit.plain("burn", (0.75, 0.03, 0.012), 0.5, glow=0.7))
    return made


def shapes():
    body = Shape()
    for part in (hull, canopy, pilot, droid, strip, stern):
        body.join(part())
    side = quarter()
    pair = Shape().join(side).join(side, turned(180))
    return {"body": body, "wings_b": pair, "wings_a": Shape().join(pair, scaled(x=-1))}


def assemble(folder, opened=OPEN):
    paint = materials(folder)
    things = {}
    for name, shape in shapes().items():
        things[name] = kit.build(name, kit.sheet_uv(shape, SHEETS), paint)
        print(name, "triangles", shape.triangles())
    things["wings_b"].rotation_euler.y = math.radians(-opened)
    things["wings_a"].rotation_euler.y = math.radians(opened)
    return things
