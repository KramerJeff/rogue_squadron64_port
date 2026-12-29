import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from mathutils import Vector

import kit
from kit import Shape, ball, bar, block, disc, lathe, loft, moved, scaled, turned, upright

ENGINE = 9.98
GUN = (1.66, 6.95, 1.20)
SOCKET = -6.25
RIM = 3.36
HINGE = 4.75
FLAP_IN, FLAP_OUT = 4.29, 8.93

SHEETS = {
    "deck": ((0, 1), (-4.8, 4.8), (-30.4, 12.3)),
    "belly": ((0, 1), (-4.8, 4.8), (-30.4, 12.3)),
    "wing_top": ((0, 1), (0.0, 9.2), (2.4, 11.8)),
    "wing_low": ((0, 1), (0.0, 9.2), (2.4, 11.8)),
    "hood_right": ((1, 2), (-14.0, 1.0), (1.0, 3.6)),
    "hood_left": ((1, 2), (-14.0, 1.0), (1.0, 3.6)),
}
NACELLE_LONG = (-8.2, 13.3)
SOCKET_LONG = (1.0, 3.5)
DOME_LONG = (0.0, 0.9)
PAINTED = (*SHEETS, "nacelle", "socket", "dome")

CLOSE = {
    "cockpit": ((-0.85, 0.45, 0.45), (0, -4.2, 2.3), 10), "droid": ((-1, 0.1, 0.25), (0, -6.2, 2.6), 7), "engine": ((0.75, 0.85, 0.3), (9.9, 7, 0), 16),
    "nose": ((-0.5, 0.75, 0.6), (0, 7.2, 0.8), 14), "spike": ((1, -0.7, 0.3), (9.9, 1.5, 0), 13), "hollow": ((-0.9, -0.55, 0.12), (0, -6.5, 1), 15),
    "keel": ((0.25, 0.4, -1), (0, 3, -1), 24), "root": ((0.75, -0.55, 0.5), (4.6, 3, 0.4), 12), "side": ((-1, 0.02, 0.1), (0, -6, 1), 30), "wings": ((0.001, -0.01, 1), (0, 5, 0), 26),
}


def curve(knots, at):
    knots = sorted(knots)
    if at <= knots[0][0]:
        return knots[0][1]
    if at >= knots[-1][0]:
        return knots[-1][1]
    k = next(i for i in range(len(knots) - 1) if knots[i + 1][0] >= at)
    steps = [(b[1] - a[1]) / (b[0] - a[0]) for a, b in zip(knots, knots[1:])]

    def lean(i):
        if i == 0 or i == len(knots) - 1:
            return steps[0] if i == 0 else steps[-1]
        a, b = steps[i - 1], steps[i]
        return 0.0 if a * b <= 0 else 2 * a * b / (a + b)

    (x0, y0), (x1, y1) = knots[k], knots[k + 1]
    wide = x1 - x0
    t = (at - x0) / wide
    return (y0 * (1 + 2 * t) * (1 - t) ** 2 + lean(k) * wide * t * (1 - t) ** 2 + y1 * t * t * (3 - 2 * t) + lean(k + 1) * wide * t * t * (t - 1))


WIDE = [(12.03, 0.0), (11.9, 0.24), (11.6, 0.78), (11.08, 1.66), (9.73, 2.95), (7.11, 4.12), (4.93, 4.52), (1.05, 4.42), (-1.5, 4.08), (-3.2, 3.60), (-4.1, 3.22), (-4.6, 2.92),
        (-4.9, 2.62), (-5.2, 2.37), (-5.6, 2.15), (-6.4, 1.92), (-7.5, 1.70), (-10.34, 1.25), (-15, 0.92), (-22, 0.52), (-27, 0.24), (-29.6, 0.09), (-30.15, 0.02)]
EDGE = [(12.03, 1.18), (11.08, 0.92), (9.73, 0.49), (7.11, -0.09), (4.93, -0.40), (1.05, -0.51), (-2.0, -0.35), (-4.1, -0.06), (-4.6, 0.08), (-5.2, 0.33), (-6.0, 0.58), (-7.5, 0.84), (-10.34, 1.09), (-16, 1.32), (-30.15, 1.62)]
TOP = [(12.03, 1.19), (11.08, 1.26), (10.2, 1.39), (9.0, 1.55), (4.93, 1.83), (0.56, 1.95), (-0.8, 1.88), (-5.0, 1.83), (-7.0, 1.86), (-10.34, 1.89), (-16, 1.80), (-30.15, 1.64)]
KEEL = [(12.03, 1.17), (11.08, 0.72), (9.39, 0.16), (7.0, -0.72), (4.82, -1.31), (0.92, -1.63), (-2.5, -1.18), (-5.56, -0.38), (-9.95, 0.42), (-16, 0.92), (-30.15, 1.60)]
SILL = [(0.5, 0.0), (0.35, 0.14), (0.0, 0.33), (-1.01, 0.71), (-2.1, 0.94), (-3.1, 1.05), (-4.57, 1.10), (-5.0, 1.10)]
SLOT = [(5.55, 0.0), (5.7, 0.13), (6.05, 0.21), (6.8, 0.23), (7.7, 0.16), (8.6, 0.06), (9.1, 0.0)]
SUNK = [(5.55, 0.0), (5.7, 0.42), (6.05, 0.50), (7.0, 0.46), (8.0, 0.24), (9.1, 0.0)]
BAY = [(5.2, 0.0), (6.0, 0.05), (7.5, 0.13), (8.8, 0.21), (9.5, 0.20), (9.9, 0.10), (10.05, 0.0)]
HOLLOW = [(-3.0, 1.4), (-5.4, 2.3), (-7.5, 2.0), (-10.5, 1.4)]
BROW = [(4.0, 0.8), (7.5, 0.95), (9.5, 1.25), (11.5, 1.5)]
HOOK = [(-3.0, 0.0), (-4.1, -0.32), (-4.6, -0.44), (-4.9, -0.32), (-5.2, -0.08), (-5.6, 0.0)]

ROWS = [12.03, 11.97, 11.85, 11.6, 11.25, 10.85, 10.45, 10.05, 9.9, 9.7, 9.4, 9.1, 8.6, 8.1, 7.6, 7.1, 6.6, 6.05, 5.85, 5.7, 5.55, 5.2, 4.6, 3.8, 3.0, 2.1, 1.2, 0.5, 0.35, 0.15, -0.15, -0.55, -1.05, -1.6,
        -2.2, -2.8, -3.4, -3.8, -4.1, -4.35, -4.6, -4.75, -4.9, -5.0, -5.2, -5.4, -5.65, -5.95, -6.4, -7.0, -7.8, -8.8, -10.2, -12, -14.5, -17.5, -21, -24.5, -27.5, -29.3, -30.0, -30.15]


def deck_height(x, y):
    wide = curve(WIDE, y)
    share = min(1.0, abs(x) / wide) if wide else 1.0
    return curve(EDGE, y) + (curve(TOP, y) - curve(EDGE, y)) * (1 - share ** 2) ** curve(BROW, y)


def keel_height(x, y):
    wide = curve(WIDE, y)
    share = min(1.0, abs(x) / wide) if wide else 1.0
    return curve(EDGE, y) - (curve(EDGE, y) - curve(KEEL, y)) * (1 - share ** 1.6) ** curve(HOLLOW, y)


def shifted(x, y):
    wide = curve(WIDE, y)
    return y + curve(HOOK, y) * (min(1.0, abs(x) / wide) ** 9 if wide else 0)


def facing(shape, start, way):
    way = Vector(way)
    total = 0.0
    for face, *_ in shape.faces[start:]:
        corners = [shape.corners[v] for v in face]
        for b, c in zip(corners[1:], corners[2:]):
            total += (b - corners[0]).cross(c - corners[0]).dot(way)
    if total < 0:
        for i in range(start, len(shape.faces)):
            face, material, smooth, uv = shape.faces[i]
            shape.faces[i] = (face[::-1], material, smooth, uv[::-1] if uv else None)
    return shape


def grid(rows, material, way, skip=lambda r, i: False, smooth=True):
    count = len(rows[0])
    corners = [c for row in rows for c in row]
    faces = []
    for r in range(len(rows) - 1):
        for i in range(count - 1):
            if skip(r, i):
                continue
            face = [r * count + i, r * count + i + 1, (r + 1) * count + i + 1, (r + 1) * count + i]
            kept = [v for k, v in enumerate(face) if (Vector(corners[v]) - Vector(corners[face[k - 1]])).length > 1e-5]
            if len(kept) > 2:
                faces.append(tuple(kept))
    return facing(Shape().add(corners, faces, material, smooth), 0, way)


def whole(row):
    return [(-x, y, z) for x, y, z in row[:0:-1]] + row


def both(shape):
    return Shape().join(shape).join(shape, scaled(x=-1))


def deck_shares(y):
    wide = max(curve(WIDE, y), 0.01)
    seat = curve(SILL, y) / wide if -5.0 <= y <= 0.5 else 0.09 * min(1, (y - 0.5) / 2) if y > 0.5 else 0.45
    middle = GUN[0] / wide if 5.55 <= y <= 9.1 else GUN[0] / curve(WIDE, 9.1) if y > 9.1 else GUN[0] / curve(WIDE, 5.55) + 0.24 * min(1, (5.55 - y) / 8)
    half = curve(SLOT, y) / wide if 5.55 <= y <= 9.1 else 0.045 * min(1, (y - 9.1 if y > 9.1 else 5.55 - y) / 1.5)
    inner, outer = middle - half, middle + half
    span = [0.0, seat, seat + (inner - seat) * 0.33, seat + (inner - seat) * 0.67, inner, outer]
    return span + [outer + (1 - outer) * math.sin(math.pi / 2 * i / 7) ** 0.9 for i in range(1, 8)]


def hull():
    rows = []
    for y in ROWS:
        wide = curve(WIDE, y)
        rows.append([(s * wide, shifted(s * wide, y), deck_height(s * wide, y)) for s in deck_shares(y)])
    seat = lambda r: ROWS[r] <= 0.5 and ROWS[r + 1] >= -5.0
    gun = lambda r: ROWS[r] <= 9.1 and ROWS[r + 1] >= 5.55
    last = len(rows[0]) - 1
    shape = grid([whole(row) for row in rows], "deck", (0, 0, 1), lambda r, i: i in (last - 1, last) and seat(r) or i in (last - 5, last + 4) and gun(r))
    trough = []
    for y, row in zip(ROWS, rows):
        if 5.55 <= y <= 9.1:
            a, b, down = Vector(row[4]), Vector(row[5]), curve(SUNK, y)
            floor = (a.z + b.z) / 2 - down
            side = (b.x - a.x) * 0.12
            trough.append([a, (a.x + side, y, floor + down * 0.25), ((a.x * 3 + b.x) / 4, y, floor), ((a.x + b.x * 3) / 4, y, floor), (b.x - side, y, floor + down * 0.25), b])
    shape.join(both(grid(trough, "slot", (0, 0, 1))))
    rows = []
    for y in ROWS:
        wide = max(curve(WIDE, y), 0.01)
        bay = curve(BAY, y) / wide if 5.2 <= y <= 10.05 else 0.05 * min(1, abs(y - (10.05 if y > 9 else 5.2)) / 1.2)
        shares = [0.0, bay] + [bay + (1 - bay) * math.sin(math.pi / 2 * i / 9) for i in range(1, 10)]
        rows.append([(s * curve(WIDE, y), shifted(s * curve(WIDE, y), y), keel_height(s * curve(WIDE, y), y)) for s in shares])
    under = lambda r: ROWS[r] <= 10.05 and ROWS[r + 1] >= 5.2
    last = len(rows[0]) - 1
    shape.join(grid([whole(row) for row in rows], "belly", (0, 0, -1), lambda r, i: i in (last - 1, last) and under(r)))
    trough = []
    for y, row in zip(ROWS, rows):
        if 5.2 <= y <= 10.05:
            x, z = row[1][0], row[1][2]
            deep = min(0.42, x * 2.4)
            trough.append([(-x, y, z), (-x * 0.85, y, z + deep * 0.8), (0, y, z + deep), (x * 0.85, y, z + deep * 0.8), (x, y, z)])
    return shape.join(grid(trough, "slot", (0, 0, -1)))


def guns():
    tube = lathe([(5.62, 0.0), (5.62, 0.13), (6.6, 0.13), (6.62, 0.155), (6.93, 0.155), (6.95, 0.14), (6.95, 0.08)], 12, "steel")
    tube.join(lathe([(6.95, 0.08), (6.6, 0.075), (6.6, 0.0)], 12, "dark"))
    return Shape().join(tube, moved(GUN[0], 0, GUN[2])).join(tube, moved(-GUN[0], 0, GUN[2]))


def lead(x):
    return 11.08 - (x - 1.73) * (11.08 - 7.45) / (8.76 - 1.73)


def wing_level(x):
    return curve([(0.0, 1.17), (1.73, 0.90), (4.3, 0.62), (6.5, 0.403), (9.0, 0.156)], x)


FAT_TOP = [(0.0, 0.01), (0.9, 0.09), (1.7, 0.05), (2.0, 0.11), (2.5, 0.23), (3.0, 0.25), (3.6, 0.17), (4.3, 0.12), (9.0, 0.09)]
FAT_LOW = [(0.0, 0.01), (0.9, 0.05), (2.4, 0.16), (3.4, 0.20), (3.9, 0.15), (4.6, 0.11), (9.0, 0.08)]
FOIL = [(0.0, 0.0), (0.01, 0.20), (0.035, 0.38), (0.09, 0.60), (0.19, 0.82), (0.34, 0.97), (0.5, 1.0), (0.68, 0.94), (0.85, 0.82), (1.0, 0.72)]


REAR = [(4.72, 0.72), (4.35, 0.62), (3.9, 0.36), (3.55, 0.08), (3.52, 0.0)]


def wing():
    top, low, back = [], [], []
    for x in (0.12, 0.5, 1.0, 1.5, 2.0, 2.5, 3.0, 3.2, 3.4, 3.6, 3.8, 3.95, 4.1, 4.28, 4.29, 5.0, 6.0, 7.0, 8.0, 8.55, 8.95):
        start, level = lead(x), wing_level(x)
        stretch = curve([(0.9, 1.9), (3.2, 1.75), (3.5, 1.42), (3.8, 1.17), (4.05, 1.04), (4.28, 1.0)], x)
        rear = [(HINGE - (HINGE - y) * stretch, f) for y, f in REAR] if x < FLAP_IN else []
        for out, fat, way in ((top, FAT_TOP, 1), (low, FAT_LOW, -1)):
            row = [(x, start + (HINGE - start) * t, level + way * curve(fat, x) * f) for t, f in FOIL] + [(x, y, level + way * curve(fat, x) * f) for y, f in rear]
            out.append(row)
        back.append([top[-1][-1], low[-1][-1]])
    inner, count = 14, len(FOIL)
    shape = Shape()
    for rows, material, way in ((top, "wing_top", 1), (low, "wing_low", -1)):
        shape.join(grid(rows[:inner], material, (0, 0, way)))
        shape.join(grid([rows[inner - 1][:count]] + rows[inner:], material, (0, 0, way)))
    shape.join(grid(back[inner:], "yellow", (0, -1, 0), smooth=False))
    side = top[inner - 1][count - 1:] + low[inner - 1][-2:count - 2:-1]
    return shape.join(facing(Shape().add(side, [tuple(range(len(side)))], "yellow", False), 0, (1, 0, 0)))


def flap():
    top, low = [], []
    for x in (FLAP_IN, 5.5, 7.0, 8.2, FLAP_OUT):
        level = wing_level(x)
        for out, fat, way in ((top, FAT_TOP, 1), (low, FAT_LOW, -1)):
            out.append([(x, 4.77, level)] + [(x, y, level + way * curve(fat, x) * f) for y, f in REAR])
    shape = grid(top, "wing_top", (0, 0, 1)).join(grid(low, "wing_low", (0, 0, -1)))
    for row, other, way in ((top[0], low[0], -1), (top[-1], low[-1], 1)):
        ring = row + other[-2:0:-1]
        shape.join(facing(Shape().add(ring, [tuple(range(len(ring)))], "yellow", False), 0, (way, 0, 0)))
    return shape


def engine():
    sides = 36
    barrel = [(1.78, 1.10), (1.78, 1.28), (1.83, 1.30), (2.6, 1.345), (3.6, 1.385), (4.5, 1.405), (5.36, 1.41), (6.2, 1.405), (7.1, 1.38), (8.0, 1.335), (8.9, 1.27), (9.8, 1.18), (10.45, 1.10), (10.62, 1.075)]
    spike = [(-7.96, 0.0), (-7.93, 0.022), (-7.0, 0.075), (-5.6, 0.155), (-4.2, 0.24), (-2.9, 0.33), (-1.8, 0.425), (-0.9, 0.53), (-0.2, 0.655), (0.35, 0.79), (0.8, 0.93), (1.15, 1.04), (1.45, 1.115), (1.66, 1.14), (1.80, 1.14)]
    cone = [(10.1, 0.90), (10.5, 0.905), (10.93, 0.885), (11.35, 0.81), (11.8, 0.685), (12.2, 0.53), (12.55, 0.365), (12.85, 0.20), (13.05, 0.075), (13.13, 0.0)]
    shape = Shape()
    for line in (spike, barrel, cone):
        shape.join(lathe(line, sides, "nacelle", NACELLE_LONG, start=180))
    lip = lathe([(10.62, 1.075), (10.70, 1.055), (10.72, 1.02), (10.66, 0.985), (10.1, 0.95), (10.1, 0.88)], sides, "black")
    return shape.join(lip)


def arch(y, half, sill, top, count, power=2.0, bend=0.0):
    out = []
    for i in range(count + 1):
        t = math.pi * i / count
        c, s = math.cos(t), math.sin(t)
        out.append((math.copysign(abs(c) ** (2 / power), c) * half, y + bend * (1 - s), sill + s ** (2 / power) * (top - sill)))
    return out


CROWN = [(0.5, 1.97), (0.1, 2.10), (-0.5, 2.31), (-1.4, 2.58), (-2.4, 2.80), (-3.5, 2.96), (-4.5, 3.04), (-5.0, 3.06)]


def sill_height(y):
    return curve([(-5.0, 1.93), (0.5, 1.95)], y)


def canopy():
    nose = [0.5, 0.42, 0.28, 0.08, -0.15]
    rest = [-0.15, -0.5, -0.95, -1.5, -2.1, -2.8, -3.5, -4.2, -4.85]
    line = lambda ys: [arch(y, max(0.01, curve(SILL, y)), sill_height(y), curve(CROWN, y), 22, 2.15, 0.16 * max(0, -y - 3) / 1.9) for y in ys]
    shape = grid(line(nose), "yellow", (0, 0, 1)).join(grid(line(rest), "glass", (0, 0, 1)))
    lining = [[(x * 0.96, y, 1.94 + (z - 1.94) * 0.94) for x, y, z in row] for row in line(nose)]
    shape.join(grid(lining, "cabin", (0, 0, -1))).join(grid([line(nose)[-1], lining[-1]], "yellow", (0, -1, 0), smooth=False))
    rows = []
    for y in (0.5, 0.35, 0.15, -0.15, -0.55, -1.05, -1.6, -2.2, -2.8, -3.4, -4.0, -4.6, -5.0):
        x, z = curve(SILL, y), sill_height(y)
        rows.append([(max(0.0, x - 0.05), y, z - 0.10), (max(0.0, x - 0.02), y, z + 0.05), (x + 0.05, y, z + 0.05), (x + 0.075, y, z + 0.02), (x + 0.11, y, deck_height(x + 0.11, y) - 0.05)])
    rail = grid(rows, "hood_right", (1, 0, 0.6), smooth=False)
    left = Shape().join(rail, scaled(x=-1))
    left.faces = [(f, "hood_left", s, uv) for f, _, s, uv in left.faces]
    shape.join(rail).join(left)
    for side in (1, -1):
        for y in (-0.6, -1.2, -1.8, -2.4, -3.0, -3.6, -4.2, -4.7):
            shape.join(ball(((curve(SILL, y) + 0.02) * side, y, sill_height(y) + 0.05), (0.025, 0.025, 0.018), "steel", 6, 3, bottom=90))
    return shape


HOOD_WIDE = [(-4.8, 1.225), (-5.4, 1.28), (-6.3, 1.22), (-7.2, 0.98), (-8.4, 0.72), (-10.0, 0.45), (-12.0, 0.18), (-13.63, 0.03)]
HOOD_TOP = [(-4.8, 3.12), (-5.2, 3.18), (-6.25, 3.34), (-7.3, RIM), (-8.0, 3.33), (-8.8, 3.08), (-9.8, 2.70), (-11.0, 2.31), (-12.3, 2.02), (-13.63, 1.82)]


def hood_ring(y, bend=0.0):
    half = curve(HOOD_WIDE, y)
    return arch(y, half, deck_height(half, y) - 0.06, curve(HOOD_TOP, y), 24, 2.0, bend)


def hood():
    rows = []
    for y in (-4.8, -5.2, -5.8, -6.4, -7.0, -7.34, -7.60, -7.86, -8.2, -8.7, -9.3, -10.0, -10.9, -11.9, -12.8, -13.4, -13.63):
        cut = RIM - 0.22 if y == -7.60 else 9
        rows.append([(x, along, min(z, cut)) for x, along, z in hood_ring(y, 0.16 if y == -4.8 else 0)])
    shape = grid(rows, "hood_right", (0, 0, 1))
    for i, (face, _, smooth, uv) in enumerate(shape.faces):
        middle = sum(shape.corners[v].x for v in face)
        shape.faces[i] = (face, "hood_right" if middle > 0 else "hood_left", smooth, uv)
    inner = [(x * 0.90, y, 1.84 + (z - 1.84) * 0.90) for x, y, z in rows[0]]
    shape.join(grid([rows[0], inner], "yellow", (0, 1, 0), smooth=False))
    deep = [(x, y - 0.25, z) for x, y, z in inner]
    shape.join(facing(Shape().add(deep, [tuple(range(len(deep)))], "cabin", False), 0, (0, 1, 0)))
    lining = grid([inner, deep], "cabin", (0, 0, -1))
    can = lathe([(1.2, 0.98), (3.24, 0.98), (3.33, 0.98), (RIM, 0.955), (RIM, 0.80)], 36, "socket", SOCKET_LONG)
    can.join(lathe([(RIM, 0.80), (RIM + 0.005, 0.0)], 36, "dark"))
    return shape.join(lining).join(upright(can), moved(0, SOCKET, 0))


def droid():
    round_ = [(0.0, 0.90), (0.03, 0.905), (0.06, 0.89)] + [(0.06 + math.sin(math.radians(a)) * 0.72, math.cos(math.radians(a)) * 0.89) for a in (8, 17, 26, 35, 45, 55, 65, 75, 83, 90)]
    head = lathe(round_, 32, "dome", DOME_LONG)
    shape = Shape().join(upright(head), moved(0, SOCKET, RIM))
    here = moved(0, SOCKET, RIM)
    eye = loft([[(x, y + (z - 0.33) * slope, z) for x, z in ((-0.17, 0.33), (0.17, 0.33), (0.17, 0.60), (-0.17, 0.60))] for y, slope in ((0.45, 0), (0.88, -0.42))], "blue", smooth=False)
    shape.join(eye, here)
    shape.join(ball((0, 0.82, 0.46), (0.095, 0.06, 0.095), "lens", 12, 6), here)
    for x, y, z in ((0.32, 0.76, 0.26), (0.18, -0.30, 0.68)):
        shape.join(ball((x, y, z), (0.085, 0.085, 0.085), "silver", 10, 6), here)
    return shape


def cabin():
    rows = []
    for y in (0.52, 0.35, 0.15, -0.15, -0.55, -1.05, -1.6, -2.2, -2.8, -3.4, -4.0, -4.6, -5.0):
        x, z = curve(SILL, y) + 0.01, sill_height(y)
        rows.append([(-x, y, z), (-x * 0.92, y, 0.75), (x * 0.92, y, 0.75), (x, y, z)])
    shape = grid(rows, "cabin", (0, 0, 1), smooth=False)
    x = 1.15
    shape.join(facing(Shape().add([(-x, -4.95, 0.7), (x, -4.95, 0.7), (x, -4.95, 2.1), (-x, -4.95, 2.1)], [(0, 1, 2, 3)], "cabin", False), 0, (0, 1, 0)))
    shape.join(block((-0.46, -1.55, 1.3), (0.46, -0.95, 2.0), "panel", 0.08))
    shape.join(block((-0.30, -1.0, 1.4), (0.30, -0.45, 1.93), "panel", 0.06))
    for side in (1, -1):
        shape.join(block((0.66 * side - 0.12, -3.3, 1.3), (0.66 * side + 0.12, -1.7, 1.74), "panel", 0.03))
    shape.join(block((-0.46, -4.75, 0.9), (0.46, -4.40, 2.25), "panel", 0.06)).join(block((-0.27, -4.72, 2.2), (0.27, -4.42, 2.68), "panel", 0.05))
    for side in (1, -1):
        shape.join(bar((0.40 * side, -4.6, 1.8), (0.34 * side, -4.62, 2.62), 0.09, "steel", 8, smooth=True))
    return shape.join(pilot())


def pilot():
    shape = loft([[(math.cos(t) * a, y + math.sin(t) * b, z) for t in (math.tau * i / 14 for i in range(14))] for z, a, b, y in
                  ((0.9, 0.30, 0.22, -4.1), (1.4, 0.34, 0.23, -4.12), (1.78, 0.40, 0.22, -4.12), (1.93, 0.30, 0.18, -4.1), (2.02, 0.14, 0.13, -4.08), (2.15, 0.12, 0.12, -4.06))], "suit")
    shape.join(ball((0, -3.98, 2.33), (0.20, 0.23, 0.25), "face", 14, 10))
    shape.join(ball((0, -4.05, 2.41), (0.265, 0.29, 0.27), "helmet", 18, 8, bottom=100))
    shape.join(loft([[(x, y, z) for x, z in ((-0.21, 2.30), (0.21, 2.30), (0.21, 2.41), (-0.21, 2.41))] for y in (-3.95, -3.73)], "lens", smooth=False))
    for side in (1, -1):
        shape.join(ball((0.255 * side, -4.03, 2.33), (0.05, 0.09, 0.10), "panel", 10, 6))
        shape.join(bar((0.36 * side, -4.08, 1.80), (0.43 * side, -3.55, 1.48), 0.20, "suit", 9, smooth=True))
        shape.join(bar((0.43 * side, -3.55, 1.48), (0.26 * side, -2.95, 1.62), 0.17, "suit", 9, smooth=True))
        shape.join(ball((0.25 * side, -2.9, 1.64), (0.10, 0.11, 0.09), "strap", 9, 6))
    return shape


def chromed(material, tint=1.2):
    nodes, links = material.node_tree.nodes, material.node_tree.links
    shader, output = nodes["Principled BSDF"], nodes["Material Output"]
    place, bounce, split = nodes.new("ShaderNodeNewGeometry"), nodes.new("ShaderNodeVectorMath"), nodes.new("ShaderNodeSeparateXYZ")
    back = nodes.new("ShaderNodeVectorMath")
    back.operation = "SCALE"
    back.inputs["Scale"].default_value = -1
    links.new(place.outputs["Incoming"], back.inputs[0])
    bounce.operation = "REFLECT"
    links.new(back.outputs["Vector"], bounce.inputs[0])
    bent = next((l.from_socket for l in links if l.to_socket == shader.inputs["Normal"]), place.outputs["Normal"])
    links.new(bent, bounce.inputs[1])
    links.new(bounce.outputs["Vector"], split.inputs["Vector"])
    shift = nodes.new("ShaderNodeMapRange")
    shift.inputs["From Min"].default_value, shift.inputs["From Max"].default_value = -1, 1
    links.new(split.outputs["Z"], shift.inputs["Value"])
    ramp = nodes.new("ShaderNodeValToRGB")
    stops = ((0.0, (0.028, 0.026, 0.026)), (0.03, (0.05, 0.047, 0.045)), (0.065, (0.74, 0.66, 0.54)), (0.10, (0.06, 0.055, 0.05)), (0.17, (0.16, 0.145, 0.13)), (0.215, (0.80, 0.74, 0.64)), (0.27, (0.07, 0.065, 0.06)), (0.36, (0.30, 0.27, 0.23)), (0.44, (0.05, 0.047, 0.045)), (0.51, (0.03, 0.03, 0.035)), (0.56, (0.95, 0.96, 0.97)), (0.70, (0.52, 0.60, 0.70)), (1.0, (0.24, 0.32, 0.44)))
    while len(ramp.color_ramp.elements) < len(stops):
        ramp.color_ramp.elements.new(0.5)
    for element, (at, colour) in zip(ramp.color_ramp.elements, stops):
        element.position, element.color = at, (*colour, 1)
    links.new(shift.outputs["Result"], ramp.inputs["Fac"])
    shine, mix, share = nodes.new("ShaderNodeEmission"), nodes.new("ShaderNodeMixShader"), nodes.new("ShaderNodeMath")
    shine.inputs["Strength"].default_value = tint
    painted = next((l.from_socket for l in links if l.to_socket == shader.inputs["Base Color"]), None)
    if painted:
        tone = nodes.new("ShaderNodeVectorMath")
        tone.operation = "MULTIPLY"
        links.new(ramp.outputs["Color"], tone.inputs[0])
        links.new(painted, tone.inputs[1])
        links.new(tone.outputs["Vector"], shine.inputs["Color"])
    else:
        links.new(ramp.outputs["Color"], shine.inputs["Color"])
    share.operation = "MULTIPLY"
    metal = next((l.from_socket for l in links if l.to_socket == shader.inputs["Metallic"]), None)
    share.inputs[0].default_value, share.inputs[1].default_value = 1.0, 0.80
    if metal:
        links.new(metal, share.inputs[0])
    links.new(share.outputs["Value"], mix.inputs["Fac"])
    links.new(shader.outputs["BSDF"], mix.inputs[1])
    links.new(shine.outputs["Emission"], mix.inputs[2])
    links.new(mix.outputs["Shader"], output.inputs["Surface"])
    return material


def materials(folder):
    made = {name: chromed(kit.painted(name, folder, 100)) for name in PAINTED}
    made.update(
        yellow=kit.plain("yellow", (0.78, 0.47, 0.012), 0.3), slot=kit.plain("slot", (0.018, 0.018, 0.02), 0.6), black=kit.plain("black", (0.008, 0.008, 0.009), 0.55), dark=kit.plain("dark", (0.02, 0.021, 0.024), 0.55),
        steel=kit.plain("steel", (0.20, 0.20, 0.20), 0.35, 0.6), silver=chromed(kit.plain("silver", (0.62, 0.63, 0.64), 0.25, 1.0)), blue=kit.plain("blue", (0.012, 0.028, 0.13), 0.25), lens=kit.plain("lens", (0.01, 0.01, 0.013), 0.08, coat=1),
        cabin=kit.plain("cabin", (0.045, 0.045, 0.045), 0.7), panel=kit.plain("panel", (0.42, 0.42, 0.40), 0.55), glass=kit.plain("glass", (0.30, 0.32, 0.33), 0.04, clear=0.30, coat=1),
        suit=kit.plain("suit", (0.13, 0.055, 0.025), 0.8), strap=kit.plain("strap", (0.05, 0.035, 0.025), 0.8), helmet=kit.plain("helmet", (0.16, 0.030, 0.018), 0.4), face=kit.plain("face", (0.50, 0.27, 0.18), 0.6))
    return made


def shapes():
    body = Shape()
    for part in (hull, guns, canopy, hood, droid, cabin):
        body.join(part())
    side = kit.sheet_uv(Shape().join(wing()).join(engine(), moved(ENGINE, 0, 0)), SHEETS)
    right = kit.sheet_uv(flap(), SHEETS)
    return {"body": body.join(both(side)), "part_1": right, "part_2": Shape().join(right, scaled(x=-1))}


def assemble(folder, opened=None):
    paint = materials(folder)
    things = {}
    for name, shape in shapes().items():
        things[name] = kit.build(name, kit.sheet_uv(shape, SHEETS), paint)
        print(name, "triangles", shape.triangles())
    return things
