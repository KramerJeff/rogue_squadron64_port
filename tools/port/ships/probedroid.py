import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from mathutils import Vector

import kit
from imperial import around, assembled, between, flipped, heading, lengths, out_from, turned_part, wrapped
from kit import Shape, ball, bar, block, disc, loft, moved, scaled, turned
from tieinter import pipe, tidy

HEAD = [(2.2, 4.18), (3.45, 4.20), (3.72, 4.32), (3.78, 4.52), (4.00, 4.62), (4.12, 4.95), (4.10, 5.35), (3.95, 5.80), (3.66, 6.28), (3.28, 6.68), (2.92, 6.94)]
CAP = [(2.92, 6.94), (2.88, 7.05), (2.70, 7.12), (1.80, 7.27), (0.90, 7.34), (0.0, 7.36)]
RING = [(1.95, 3.50), (3.3, 3.52), (4.25, 3.46), (4.75, 3.33), (5.05, 3.10), (5.15, 2.84), (5.08, 2.58), (4.88, 2.42), (4.55, 2.40)]
TOP, FOOT = (4.82, 2.42), (4.42, 0.82)
BIG = 145
EYES = [
    ("big", 0, 3.64, 5.52, 8, 1.14), ("small", 29, 3.85, 4.72, -10, 0.42), ("knob", 37, 3.72, 5.75, 12, 0.72), ("hood", 62, 3.45, 5.08, -4, 0.90),
    ("tapered", 120, 3.35, 5.20, -4, 1.02), ("knob", 151, 3.70, 5.62, 14, 0.74), ("small", 160, 3.90, 4.62, -12, 0.44), ("hood", 183, 3.45, 5.08, -4, 0.92),
    ("cones", 222, 3.62, 4.86, -8, 0.82), ("spout", 236, 3.55, 5.90, 22, 0.78), ("barrel", 249, 3.70, 5.35, 0, 0.84), ("ribbed", 303, 3.72, 5.20, 0, 0.60), ("cones", 330, 3.62, 4.95, -8, 0.90),
]
PLATES = [(4, 26, "vents"), (30, 52, "plain"), (56, 82, "tubes"), (87, 109, "plain"), (114, 140, "slots"), (146, 168, "plain"), (172, 200, "tubes"), (205, 226, "plain"), (230, 256, "slots"), (262, 284, "plain"), (290, 316, "box"), (322, 356, "plain")]
LEGS = [
    (180, [(3.35, 0.25), (5.00, -2.80), (5.18, -5.87), (6.18, -6.87)], 0.9, 1), (240, [(3.35, 0.25), (4.95, -2.75), (5.18, -5.82), (6.18, -6.82)], 0.85, -1),
    (300, [(2.9, -0.05), (4.9, -3.0), (4.1, -6.6), (6.0, -10.4), (6.85, -11.32)], 1.15, 1),
    (0, [(3.45, 0.25), (5.20, -2.80), (5.36, -5.82), (6.36, -6.82)], 0.9, -1), (60, [(3.45, 0.25), (5.10, -2.75), (5.29, -5.87), (6.29, -6.87)], 0.85, 1),
]
MASTS = [((0.60, 0.95), 14.05), ((1.30, 0.05), 14.55)]
SHEETS = {"cap": ((0, 1), (-3.0, 3.0), (-3.0, 3.0))}
PAINTED = ("head", "cap", "ring", "skirt", "skin", "lens")

CLOSE = {
    "film": ((-0.35, 1, -0.16), (0, 0, -1.0), 22),
    "eye": ((-0.8, 0.6, 0.1), (-3, 2, 5.4), 7.5), "cones": ((0.1, 1, 0.05), (0, 3, 5.3), 7.5), "hoods": ((0.9, 0.45, 0.1), (3, 1.5, 5.3), 7.5), "tail": ((0.2, -1, 0.15), (0, -3, 5.3), 7.5),
    "above": ((-0.2, 0.3, 1), (0, 0, 6), 11.5), "skirt": ((-0.5, 0.85, -0.1), (0, 0, 2), 12), "under": ((0.35, 0.5, -0.8), (0, 0, 0), 11), "foot": ((0.75, -0.2, 0.1), (3, -4.5, -8), 11), "arms": ((-0.2, 1, 0.0), (0, 0, -3), 14),
}


def lens(radius, along, reach=0.62):
    shape, sides, rows = Shape(), 16, 4
    corners, faces, uv = [(0, along + radius * reach, 0)], [], []
    spots = [(0.5, 0.5)]
    for r in range(1, rows + 1):
        t = math.radians(82 * r / rows)
        for i in range(sides):
            a = math.tau * i / sides
            corners.append((math.sin(a) * math.sin(t) * radius, along + math.cos(t) * radius * reach, math.cos(a) * math.sin(t) * radius))
            spots.append((0.5 - math.sin(a) * r / rows * 0.49, 0.5 + math.cos(a) * r / rows * 0.49))
    for i in range(sides):
        j = (i + 1) % sides
        faces.append((0, 1 + i, 1 + j))
        for r in range(rows - 1):
            a, b = 1 + r * sides, 1 + (r + 1) * sides
            faces.append((a + i, b + i, b + j, a + j))
    faces = kit.facing_out(corners, faces)
    for face in faces:
        spot = [spots[v] for v in face]
        uv.append(tuple(spot))
    return shape.add(corners, faces, "lens", True, uv)


def bolts(count, radius, along, size=0.045, start=0.0):
    shape = Shape()
    for i in range(count):
        a = math.tau * i / count + start
        shape.join(turned_part([(-0.02, size), (0.035, size * 0.5)], 4), moved(math.sin(a) * radius, along, math.cos(a) * radius))
    return shape


def eye(kind, size):
    s = size
    if kind == "big":
        shape = turned_part([(-0.35, s * 1.04), (0.30, s * 1.08), (0.36, s * 1.05), (0.36, s * 0.98), (0.2, s * 0.96)], 22)
        return shape.join(bolts(14, s * 1.05, 0.34)).join(lens(s * 0.97, 0.2, 0.72))
    if kind == "small":
        shape = turned_part([(-0.4, s * 1.02), (0.42, s), (0.46, s * 0.92), (0.46, s * 0.78), (0.3, s * 0.74)], 16)
        return shape.join(lens(s * 0.76, 0.28, 0.8))
    if kind == "knob":
        shape = ball((0, 0, 0), (s, s * 0.86, s), "skin", 14, 7)
        shape.join(turned_part([(s * 0.66, s * 0.52), (s * 0.84, s * 0.46), (s * 0.88, s * 0.30), (s * 1.18, s * 0.27), (s * 1.18, s * 0.17), (s * 0.95, s * 0.15)], 12))
        return shape.join(disc(s * 0.96, s * 0.16, 12, "pit"))
    if kind == "hood":
        shape = turned_part([(-0.5, s * 1.10), (0.0, s * 1.09), (0.04, s * 1.02), (0.86, s * 0.98), (0.92, s * 0.94), (0.92, s * 0.84), (0.42, s * 0.80)], 16)
        return shape.join(turned_part([(0.52, s * 0.82), (0.58, s * 0.78), (0.58, s * 0.72), (0.46, s * 0.70)], 20)).join(lens(s * 0.72, 0.42, 0.85))
    if kind == "tapered":
        shape = turned_part([(-0.6, s * 1.18), (0.0, s * 1.14), (0.04, s * 1.08), (1.34, s * 0.78), (1.36, s * 0.83), (1.52, s * 0.80), (1.56, s * 0.74), (1.50, s * 0.70)], 16)
        for i in range(3):
            shape.join(turned_part([(0.10 + i * 0.07, s * (1.075 - i * 0.016)), (0.12 + i * 0.07, s * (1.10 - i * 0.016)), (0.15 + i * 0.07, s * (1.065 - i * 0.016))], 16))
        return shape.join(lens(s * 0.71, 1.46, 0.95))
    if kind == "cones":
        shape = ball((0, 0, 0), (s, s * 0.82, s), "skin", 14, 7)
        cone = turned_part([(0.0, 0.42), (0.10, 0.40), (0.12, 0.30), (0.26, 0.27), (0.28, 0.19), (0.44, 0.16), (0.46, 0.08), (0.62, 0.05), (0.62, 0.0)], 12)
        shape.join(cone, moved(0.34, s * 0.62, -0.10) @ turned(-16, "Z") @ turned(-8, "X"))
        return shape.join(cone, moved(-0.30, s * 0.58, -0.36) @ turned(18, "Z") @ turned(-24, "X"))
    if kind == "spout":
        shape = ball((0, 0, 0), (s, s * 0.86, s), "skin", 14, 7)
        shape.join(turned_part([(s * 0.6, s * 0.56), (s * 0.80, s * 0.50), (s * 0.84, s * 0.34)], 14))
        shape.join(turned_part([(s * 0.8, s * 0.30), (s * 1.36, s * 0.28), (s * 1.36, s * 0.20), (s * 1.0, s * 0.18)], 12, "dark"))
        return shape.join(disc(s * 1.02, s * 0.19, 12, "pit"))
    if kind == "barrel":
        shape = turned_part([(-0.5, s * 1.04), (0.0, s * 1.03), (0.03, s * 0.94), (0.88, s * 0.94), (0.93, s * 0.89), (0.93, s * 0.78), (0.40, s * 0.74), (0.40, s * 0.60)], 16)
        shape.join(turned_part([(0.40, s * 0.60), (0.56, s * 0.56), (0.56, s * 0.44), (0.40, s * 0.40)], 18)).join(disc(0.38, s * 0.76, 20, "dark"))
        return shape.join(lens(s * 0.40, 0.38, 0.8))
    shape = turned_part([(-0.4, s * 1.24), (0.0, s * 1.22), (0.02, s * 1.12), (0.18, s * 1.12), (0.20, s * 1.02), (0.36, s * 1.02), (0.38, s * 0.92), (0.54, s * 0.92), (0.56, s * 0.84), (0.90, s * 0.84), (0.93, s * 0.78), (0.93, s * 0.64), (0.66, s * 0.60)], 20)
    shape.join(disc(0.66, s * 0.62, 16, "dark")).join(turned_part([(0.66, s * 0.30), (0.80, s * 0.26), (0.80, 0.0)], 12))
    return shape


def reach_at(profile, high):
    for (a, b), (c, d) in zip(profile, profile[1:]):
        if min(b, d) <= high <= max(b, d) and b != d:
            return a + (c - a) * (high - b) / (d - b)
    return profile[-1][0]


def on_head(turn, high, lift=0.0):
    r = reach_at(HEAD[3:], high)
    slope = math.degrees(math.atan2(reach_at(HEAD[3:], high - 0.15) - reach_at(HEAD[3:], high + 0.15), 0.3))
    return heading(BIG + turn, slope, out_from(BIG + turn, r + lift, high))


def shield(turn, wide, low, high, lift=0.05):
    rows, steps = 5, 6
    grid = []
    for k in range(rows + 1):
        z = low + (high - low) * k / rows
        r = reach_at(HEAD[3:], z) + lift
        grid.append([out_from(BIG + turn + wide * (i / steps - 0.5), r, z) for i in range(steps + 1)])
    total = lengths(HEAD)
    share = lambda z: next((total[i] + (total[i + 1] - total[i]) * (z - HEAD[i][1]) / (HEAD[i + 1][1] - HEAD[i][1])) / total[-1] for i in range(3, len(HEAD) - 1) if HEAD[i][1] <= z <= HEAD[i + 1][1] + 1e-6)
    corners = [c for row in grid for c in row]
    faces, uv = [], []
    first = (BIG + turn - wide / 2) % 360 / 360
    for k in range(rows):
        for i in range(steps):
            a = k * (steps + 1) + i
            faces.append((a, a + 1, a + steps + 2, a + steps + 1))
            u0, u1 = (min(first + wide / 360 * (i + d) / steps, 1.0) for d in (0, 1))
            v0, v1 = share(low + (high - low) * k / rows), share(low + (high - low) * (k + 1) / rows)
            uv.append(((u0, v0), (u1, v0), (u1, v1), (u0, v1)))
    shape = Shape().add(corners, faces, "head", True, uv)
    rim = [grid[0][i] for i in range(steps + 1)] + [row[-1] for row in grid[1:]] + grid[-1][-2::-1] + [row[0] for row in grid[-2:0:-1]]
    n = len(rim)
    inner = [tuple(v * (1 - 0.10 / math.hypot(p[0], p[1])) for v in p[:2]) + (p[2],) for p in rim]
    return shape.add(rim + inner, [(n + i, n + (i + 1) % n, (i + 1) % n, i) for i in range(n)], "skin", False)


def head():
    shape = around(HEAD, 48, "head")
    shape.join(kit.sheet_uv(around(CAP, 36, "cap"), {}))
    for i, (face, material, smooth, uv) in enumerate(shape.faces):
        if material == "cap":
            shape.faces[i] = (face, material, smooth, None)
    for turn, wide, low, high in ((-28, 40, 4.75, 6.60), (31, 30, 4.75, 6.75), (90, 34, 4.75, 6.70), (136, 24, 5.1, 6.6), (206, 26, 4.75, 6.70), (276, 40, 4.75, 6.65)):
        shape.join(shield(turn, wide, low, high))
    for kind, turn, reach, high, tilt, size in EYES:
        shape.join(wrapped(eye(kind, size), shift=(turn % 7 - 3, turn % 5 - 2)), heading(BIG + turn, tilt, out_from(BIG + turn, reach, high)))
    shape.join(wrapped(block((-0.24, -0.05, -0.16), (0.24, 0.16, 0.16), "skin")), on_head(92, 4.95))
    shape.join(wrapped(block((-0.12, 0.1, -0.08), (0.10, 0.24, 0.05), "skin")), on_head(92, 4.98))
    for turn, high in ((86, 5.75), (206, 6.0), (276, 5.9)):
        shape.join(wrapped(block((-0.20, -0.05, -0.14), (0.02, 0.09, 0.14), "skin")), on_head(turn, high)).join(wrapped(block((0.08, -0.05, -0.05), (0.26, 0.12, 0.08), "skin")), on_head(turn, high))
    for turn in (268, 276, 284, 100, 108):
        shape.join(wrapped(block((-0.13, -0.1, -0.06), (0.13, 0.08, 0.06), "skin")), heading(BIG + turn, 0, out_from(BIG + turn, 3.74, 4.42)))
    return shape.join(top())


def top():
    shape = Shape()
    dome = around([(1.30, 7.12), (1.30, 7.32), (1.24, 7.40), (0.95, 7.52), (0.5, 7.60), (0.0, 7.62)], 28, "cap")
    dome.faces = [(f, m, s, None) for f, m, s, _ in dome.faces]
    shape.join(dome, moved(-1.12, 0.35, 0))
    shape.join(wrapped(kit.upright(turned_part([(0, 0.26), (0.10, 0.24), (0.12, 0.0)][::1], 12)), shift=(1, 1)), moved(0.10, 1.70, 7.18))
    for (x, y), high in MASTS:
        base = kit.upright(turned_part([(7.10, 0.30), (7.38, 0.28), (7.42, 0.20), (7.60, 0.18), (7.64, 0.10)], 12))
        shape.join(wrapped(Shape().join(scale_up(base)), shift=(0, -7)), moved(x, y, 0))
        shape.join(bar((x, y, 7.5), (x, y, high), 0.17, "dark", 5, 0.11, smooth=True))
    for x, y, wide, long in ((0.2, -1.5, 0.34, 0.22), (1.3, -1.2, 0.22, 0.22), (-0.2, 2.35, 0.30, 0.2), (0.9, -0.55, 0.3, 0.5)):
        shape.join(wrapped(block((x - wide / 2, y - long / 2, 7.12), (x + wide / 2, y + long / 2, 7.40 - math.hypot(x, y) * 0.045), "skin", 0.03)))
    return shape


def scale_up(shape):
    return Shape().join(shape, scaled(y=-1)) if min(c.z for c in shape.corners) > 0 else Shape().join(shape, scaled(z=-1))




def ring():
    shape = flipped(around(RING, 56, "ring"))
    neck = around([(2.0, 3.45), (2.0, 3.72), (2.25, 3.78), (2.25, 4.0), (2.05, 4.05), (2.05, 4.25)], 32, "gap")
    neck.faces = [(f, m, s, None) for f, m, s, _ in neck.faces]
    shape.join(neck)
    for turn, wide, long, tall in ((100, 0.42, 0.24, 0.12), (182, 0.55, 0.40, 0.10), (222, 0.34, 0.18, 0.08), (262, 0.62, 0.36, 0.16), (330, 0.42, 0.24, 0.10), (20, 0.5, 0.3, 0.10)):
        shape.join(wrapped(block((-wide, -long, 0), (wide, long, tall), "skin", 0.04)), heading(turn, 0, out_from(turn, 3.95, 3.46)))
    for turn in (80, 205):
        dish = kit.upright(turned_part([(0, 0.36), (0.08, 0.34), (0.08, 0.27), (0.0, 0.25)], 16)).join(kit.upright(disc(0.02, 0.27, 16, "dark")))
        shape.join(wrapped(scale_up_to(dish)), moved(*out_from(turn, 4.2, 3.44)))
    return shape


def scale_up_to(shape):
    out = Shape().join(shape)
    if sum(c.z for c in out.corners) < 0:
        out = Shape().join(shape, scaled(z=-1))
    return out


def cone_at(share, lift=0.0):
    return TOP[0] + (FOOT[0] - TOP[0]) * share + lift, TOP[1] + (FOOT[1] - TOP[1]) * share


def plate(start, stop, lift=0.0, inset=0.30):
    steps = max(3, round((stop - start) / 6))
    rows = []
    for share, out in ((0.0, -inset), (0.02, lift), (0.92, lift), (1.0, lift - 0.08), (1.0, -inset)):
        r, z = cone_at(share, out)
        rows.append([out_from(start + (stop - start) * i / steps, r, z) for i in range(steps + 1)])
    corners = [c for row in rows for c in row]
    faces, uv = [], []
    n = steps + 1
    levels = (1.0, 0.97, 0.06, 0.02, 0.0)
    for k in range(len(rows) - 1):
        for i in range(steps):
            faces.append((k * n + i, (k + 1) * n + i, (k + 1) * n + i + 1, k * n + i + 1))
            u0, u1 = ((start + (stop - start) * (i + d) / steps) / 360 for d in (0, 1))
            uv.append(((u0, levels[k]), (u0, levels[k + 1]), (u1, levels[k + 1]), (u1, levels[k])))
    shape = Shape().add(corners, faces, "skirt", True, uv)
    for i, turn in ((0, start), (steps, stop)):
        side = [k * n + i for k in range(len(rows))]
        spot = tuple((turn / 360, v) for v in levels)
        shape.add(corners, [tuple(side if i else side[::-1])], "skirt", False, [spot if i else spot[::-1]])
    return shape


def on_skirt(turn, share, lift=0.0):
    r, z = cone_at(share, lift)
    slope = -math.degrees(math.atan2(TOP[0] - FOOT[0], TOP[1] - FOOT[1]))
    return heading(turn, slope, out_from(turn, r, z))


def skirt():
    inside = around([cone_at(0.0, -0.28), cone_at(1.0, -0.22)], 48, "skirt")
    shape = Shape().join(inside)
    shape.faces = [(f[::-1] if (shape.corners[f[1]] - shape.corners[f[0]]).cross(shape.corners[f[2]] - shape.corners[f[1]]).dot(shape.corners[f[0]]) < 0 else f, m, s, uv) for f, m, s, uv in shape.faces]
    for start, stop, kind in PLATES:
        shape.join(plate(start, stop))
        middle = (start + stop) / 2
        if kind == "tubes":
            for x in (-0.30, 0.30):
                tube = turned_part([(-0.55, 0.0), (-0.55, 0.14), (-0.45, 0.20), (0.42, 0.20), (0.54, 0.13), (0.56, 0.0)], 12)
                shape.join(wrapped(tube, shift=(x * 5, 1)), on_skirt(middle, 0.42, 0.12) @ moved(x, 0, 0) @ turned(90, "X"))
        if kind in ("vents", "box"):
            deep = 0.42 if kind == "box" else 0.18
            shape.join(wrapped(block((-0.62, -0.1, -0.62), (0.62, deep, 0.55), "skin"), shift=(2, 3)), on_skirt(middle, 0.48))
            for i in range(5):
                shape.join(wrapped(block((-0.52, deep - 0.02, -0.50 + i * 0.17), (0.08, deep + 0.08, -0.41 + i * 0.17), "skin")), on_skirt(middle, 0.48))
            shape.join(wrapped(block((0.18, deep - 0.02, -0.45), (0.50, deep + 0.10, 0.05), "skin", 0.03)), on_skirt(middle, 0.48))
            shape.join(block((0.20, deep - 0.01, 0.18), (0.48, deep + 0.015, 0.42), "pit"), on_skirt(middle, 0.48))
        if kind == "slots":
            for x in (-0.42, 0.0):
                shape.join(wrapped(block((x - 0.13, -0.05, -0.5), (x + 0.13, 0.05, 0.5), "skin")), on_skirt(middle, 0.45)).join(block((x - 0.08, 0.0, -0.44), (x + 0.08, 0.06, 0.44), "pit"), on_skirt(middle, 0.45))
            shape.join(wrapped(block((0.32, -0.05, -0.1), (0.56, 0.12, 0.28), "skin", 0.03)), on_skirt(middle, 0.45))
        if kind == "plain" and int(middle) % 2:
            shape.join(wrapped(block((-0.16, -0.05, 0.08), (0.18, 0.09, 0.26), "skin", 0.02)), on_skirt(middle, 0.45))
    for (_, a, _), (b, _, _) in zip(PLATES, PLATES[1:] + [(PLATES[0][0] + 360, 0, "")]):
        turn = (a + b) / 2
        shape.join(wrapped(block((-0.05, -0.32, -0.88), (0.05, -0.06, 0.88), "skin")), on_skirt(turn, 0.5))
    return shape


def underside():
    shape = around([(4.25, 0.95), (4.15, 0.74), (2.60, 0.62), (1.75, 0.60)], 40, "gap")
    shape.faces = [(f[::-1], m, s, None) for f, m, s, _ in shape.faces]
    drum = around([(0.0, -0.62), (0.7, -0.62), (0.75, -0.50), (1.55, -0.48), (1.72, -0.36), (1.72, -0.18), (1.60, -0.12), (1.60, 0.35), (1.85, 0.45), (1.85, 0.75)], 28, "skin")
    drum.faces = [(f, m, s, None) for f, m, s, _ in drum.faces]
    shape.join(wrapped(drum, shift=(-2, 2)))
    for turn in range(15, 360, 45):
        shape.join(wrapped(block((-0.18, -0.02, -0.02), (0.18, 0.16, 0.40), "skin", 0.03)), heading(turn, 0, out_from(turn, 1.58, 0.0)))
    for turn in (90, 210, 330):
        shape.join(wrapped(block((-0.35, -0.35, 0.40), (0.35, 0.35, 0.74), "skin")), heading(turn, 0, out_from(turn, 2.75, 0)))
    return shape


def joint(radius, thick):
    profile = [(-thick, 0.0), (-thick, radius * 0.38), (-thick * 0.68, radius * 0.44), (-thick * 0.62, radius), (thick * 0.62, radius), (thick * 0.68, radius * 0.44), (thick, radius * 0.38), (thick, 0.0)]
    return turned_part(profile, 12)


def beam(long, wide, end, thick, way):
    shape = Shape()
    for x in (-1, 1):
        rings = []
        for y, w in ((0.0, wide), (long, end)):
            a, b = x * w * 0.5, x * w * 0.18
            rings.append([(a, y, -thick), (b, y, -thick), (b, y, thick), (a, y, thick)])
        shape.join(loft(rings, "skin", smooth=False))
    shape.join(loft([[(-wide * 0.3, 0, -thick * 0.45), (wide * 0.3, 0, -thick * 0.45), (wide * 0.3, 0, thick * 0.45), (-wide * 0.3, 0, thick * 0.45)],
                     [(-end * 0.3, long, -thick * 0.45), (end * 0.3, long, -thick * 0.45), (end * 0.3, long, thick * 0.45), (-end * 0.3, long, thick * 0.45)]], "dark", smooth=False))
    for y in (0.18, 0.55, 0.86):
        half = (wide + (end - wide) * y) * 0.5
        shape.join(block((-half * 1.06, long * y - 0.10, -thick * 1.14), (half * 1.06, long * y + 0.10, thick * 1.14), "skin"))
    side = way * wide * 0.78
    shape.join(pipe([(side, long * 0.10, 0), (side * 0.92, long * 0.90, 0)], 0.10, 6))
    shape.join(pipe([(side, long * 0.10, 0), (side * 0.96, long * 0.52, 0)], 0.17, 8))
    for y in (0.10, 0.90):
        shape.join(block((min(0, side * 1.1), long * y - 0.06, -0.06), (max(0, side * 1.1), long * y + 0.06, 0.06), "skin"))
    return shape


def claw(size):
    shape = joint(0.30, 0.22).join(block((-0.17, 0.05, -0.16), (0.17, 0.42, 0.16), "skin"))
    for way in (1, -1):
        points = [(0.10 * way, 0.34, 0.15), (0.40 * way, 0.62, 0.13), (0.34 * way, 1.02, 0.10), (0.10 * way, 1.42, 0.05)]
        for (x0, y0, w0), (x1, y1, w1) in zip(points, points[1:]):
            place = between((x0, y0, 0), (x1, y1, 0))
            long = math.dist((x0, y0), (x1, y1))
            shape.join(loft([[(-w0 * 0.8, -0.03, -w0), (w0 * 0.8, -0.03, -w0), (w0 * 0.8, -0.03, w0), (-w0 * 0.8, -0.03, w0)], [(-w1 * 0.8, long, -w1), (w1 * 0.8, long, -w1), (w1 * 0.8, long, w1), (-w1 * 0.8, long, w1)]], "skin", smooth=False), place)
        shape.join(turned_part([(-0.18, 0.0), (-0.18, 0.11), (0.18, 0.11), (0.18, 0.0)], 8), moved(0.40 * way, 0.62, 0) @ turned(90, "X"))
    return Shape().join(shape, scaled(size, size, size))


def leg(turn, points, size, way):
    spots = [Vector((0, r, z)) for r, z in points]
    shape = Shape()
    side = turned(90, "Z")
    shape.join(wrapped(ball((0, 0, 0), (0.62 * size, 0.62 * size, 0.62 * size), "skin", 12, 6), shift=(turn % 5 - 2, 2)), moved(*spots[0]))
    shape.join(wrapped(joint(0.56 * size, 0.62 * size)), moved(*spots[0]) @ side)
    shape.join(wrapped(kit.bar(spots[0], (0, spots[0].y - 0.15, 0.9), 0.62 * size, "skin", 10, smooth=True)))
    count = len(spots) - 1
    for k, (a, b) in enumerate(zip(spots, spots[1:])):
        long = (b - a).length
        wide = size * (0.62 - 0.11 * k)
        last = k == count - 1
        if last:
            break
        shape.join(wrapped(beam(long, wide, wide * 0.80, 0.17 * size, way if k % 2 else -way), shift=(k * 2 - 2, k - 4)), between(a, b, (1, 0, 0)))
        if k + 1 < count:
            shape.join(wrapped(joint(size * (0.44 - 0.05 * k), size * (0.34 - 0.03 * k)), shift=(k, 1)), moved(*b) @ side)
    a, b = spots[-2], spots[-1]
    long = (b - a).length
    if size > 1:
        shape.join(wrapped(beam(long, 0.42, 0.34, 0.15, way), shift=(-3, 2)), between(a, b, (1, 0, 0)))
        shape.join(wrapped(joint(0.34, 0.3)), moved(*b) @ side)
        for tilt in (-40, 40):
            shape.join(wrapped(Shape().join(toe(), turned(tilt, "Z") @ turned(-20, "X"))), moved(*b) @ turned(-28, "X"))
        shape.join(wrapped(Shape().join(toe(), turned(180, "Z") @ turned(-35, "X"))), moved(*b))
    else:
        shape.join(wrapped(claw(0.92), shift=(-3, 2)), between(a, a + (b - a).normalized(), (1, 0, 0)) @ turned(90 if way > 0 else 0, "Y"))
    return Shape().join(shape, turned(turn - 90, "Z"))


def toe():
    return loft([[(-0.16, 0.1, -0.10), (0.16, 0.1, -0.10), (0.16, 0.1, 0.12), (-0.16, 0.1, 0.12)], [(-0.20, 0.55, -0.10), (0.20, 0.55, -0.10), (0.20, 0.55, 0.08), (-0.20, 0.55, 0.08)], [(-0.02, 1.55, -0.03), (0.02, 1.55, -0.03), (0.02, 1.55, 0.0), (-0.02, 1.55, 0.0)]], "skin", smooth=False)


def small_arm(turn, reach, low):
    a, b, c = Vector((0, reach, 0.3)), Vector((0, reach + 0.55, (low + 0.3) * 0.45)), Vector((0, reach + 0.25, low))
    shape = joint(0.26, 0.2)
    shape = Shape().join(wrapped(shape), moved(*a) @ turned(90, "Z")).join(wrapped(joint(0.17, 0.16)), moved(*b) @ turned(90, "Z"))
    for p, q, wide in ((a, b, 0.17), (b, c, 0.13)):
        shape.join(wrapped(pipe([p, q], wide, 7), shift=(2, 3))).join(wrapped(pipe([p + Vector((0.14, 0, 0)), q + Vector((0.12, 0, 0))], 0.06, 5), shift=(2, 3)))
    shape.join(wrapped(claw(0.5)), between(c, c + Vector((0, 0.1, -1)), (1, 0, 0)))
    return Shape().join(shape, turned(turn - 90, "Z"))


def shapes():
    droid = Shape().join(head()).join(ring()).join(skirt()).join(underside())
    for each in LEGS:
        droid.join(leg(*each))
    droid.join(small_arm(120, 1.9, -3.6)).join(small_arm(210, 1.9, -3.2))
    return {"droid": tidy(kit.sheet_uv(wrapped(droid), SHEETS))}


def materials(folder):
    made = {name: kit.painted(name, folder, 80) for name in PAINTED}
    made.update(gap=kit.plain("gap", (0.022, 0.023, 0.025), 0.8), pit=kit.plain("pit", (0.012, 0.012, 0.012), 0.8), dark=kit.plain("dark", (0.035, 0.037, 0.041), 0.6))
    return made


def assemble(folder, opened=0):
    return assembled(shapes(), materials(folder))
