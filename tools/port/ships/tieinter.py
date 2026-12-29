import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from mathutils import Matrix, Vector

import kit
from kit import Shape, ball, bar, block, disc, lathe, loft, moved, scaled, turned

BALL = 3.1
PLANE, FOLD, LEAN, RISE = 7.46, 3.06, 3.09, 4.72
SPAN = math.hypot(LEAN, RISE)
FAR = Vector((-LEAN, 0, RISE)) / SPAN
OUT = Vector((RISE, 0, LEAN)) / SPAN
THICK, DEEP = 0.17, 0.10
MITRE = math.tan(math.atan2(LEAN, RISE) / 2)
TIP, CUT, REAR = 14.4, 2.55, -5.02
RAIL = 2.6

SHEETS = {
    "hatch": ((0, 1), (-1.9, 1.9), (-1.9, 1.9)), "belly": ((0, 1), (-1.9, 1.9), (-1.9, 1.9)),
    "window": ((0, 2), (-2.0, 2.0), (-2.0, 2.0)), "stern": ((0, 2), (-2.1, 2.1), (-2.1, 2.1)),
}
FLAT = {"mid_out": ((-5.1, 14.5), (-3.2, 3.2)), "mid_in": ((-5.1, 14.5), (-3.2, 3.2)), "slant_out": ((-5.1, 14.5), (-0.2, 5.8)), "slant_in": ((-5.1, 14.5), (-0.2, 5.8)), "cells": ((-5.1, 14.5), (-2.9, 5.6))}
PAINTED = ("front", "rear", "hatch", "belly", "window", "stern", "mid_out", "mid_in", "slant_out", "slant_in", "cells", "rim", "skin")
ROUND = 5.0

CLOSE = {
    "cockpit": ((-0.45, 1, 0.42), (0, 1.2, 0.3), 8.5), "hub": ((1, 0.25, 0.25), (7.6, -0.6, 0), 10), "stern": ((0.45, -1, 0.45), (0, -2, 0.2), 9),
    "pylon": ((-0.35, -0.75, 0.75), (5.6, -0.8, 0), 9), "tip": ((0.6, 0.8, 0.55), (7.3, 13.5, 3.1), 5), "hatch": ((0.1, -0.5, 1), (0, 0, 2.6), 6.5), "chin": ((0.5, 0.9, -0.75), (0, 0.6, -1), 8.5),
}


def frame(columns, place):
    return Matrix([[columns[0][i], columns[1][i], columns[2][i], place[i]] for i in range(3)] + [[0, 0, 0, 1]])


def plated(shape, outside, inside):
    for i, (face, material, smooth, uv) in enumerate(shape.faces):
        if uv is None and material in ("plate", "cells"):
            normal = (shape.corners[face[1]] - shape.corners[face[0]]).cross(shape.corners[face[2]] - shape.corners[face[1]])
            name = "cells" if material == "cells" else outside if normal.z > 0 else inside
            (u0, u1), (v0, v1) = FLAT[name]
            shape.faces[i] = (face, name, smooth, tuple(((shape.corners[v].x - u0) / (u1 - u0), (shape.corners[v].y - v0) / (v1 - v0)) for v in face))
    return shape


def edge(a, b, shape):
    a, b = Vector(a), Vector(b)
    corners = [(p.x, p.y, w) for w in (-THICK, THICK) for p in (a, b)]
    long = (b - a).length / 15
    shape.add(corners, [(0, 1, 3, 2)], "rim", False, [((0, 0), (long, 0), (long, 1), (0, 1))])


def cell(outer, hole, open_edges):
    shape, n = Shape(), len(outer)
    for w in (THICK, -THICK):
        low = w - DEEP * (1 if w > 0 else -1)
        corners = [(*p, w) for p in outer] + [(*p, w) for p in hole] + [(*p, low) for p in hole]
        rings = [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)]
        walls = [(n + i, n + (i + 1) % n, 2 * n + (i + 1) % n, 2 * n + i) for i in range(n)]
        bed = [tuple(range(2 * n, 3 * n))]
        if w < 0:
            rings, walls, bed = ([f[::-1] for f in faces] for faces in (rings, walls, bed))
        shape.add(corners, rings, "plate", False).add(corners, walls, "trim", False).add(corners, bed, "cells", False)
    for i in open_edges:
        edge(outer[i], outer[(i + 1) % n], shape)
    return shape


def slab(outer, open_edges):
    shape, n = Shape(), len(outer)
    shape.add([(*p, THICK) for p in outer], [tuple(range(n))], "plate", False)
    shape.add([(*p, -THICK) for p in outer], [tuple(range(n))[::-1]], "plate", False)
    for i in open_edges:
        edge(outer[i], outer[(i + 1) % n], shape)
    return shape


def lump(low, high, up=THICK, tall=0.1, cut=0.03, material="skin"):
    return block((low[0], low[1], up - 0.02), (high[0], high[1], up + tall), material, cut)


def stud(u, v, radius, up=THICK, tall=0.08, sides=10, material="skin"):
    knob = lathe([(-tall - 0.02, radius), (0, radius * 0.84)], sides, material).join(disc(0, radius * 0.84, sides, material))
    return Shape().join(knob, moved(u, v, up + tall) @ turned(90, "X"))


def pipe(points, wide, sides=6, material="skin"):
    shape = Shape()
    for a, b in zip(points, points[1:]):
        shape.join(bar(a, b, wide, material, sides, smooth=True))
    return shape


def wedge(points, low, high, shrink, material="skin"):
    middle = sum((Vector(p) for p in points), Vector((0, 0))) / len(points)
    rim = [middle + (Vector(p) - middle) * shrink for p in points]
    return loft([[(*p, low) for p in points], [(*p, high - (high - low) * 0.25) for p in points], [(*p, high) for p in rim]], material, caps=(False, True), smooth=False)


def pieces(boxes=(), studs=(), pipes=()):
    shape = Shape()
    for u0, v0, u1, v1, up, tall in boxes:
        shape.join(lump((u0, v0), (u1, v1), up, tall, 0.018))
    for u, v, radius, up, tall in studs:
        shape.join(stud(u, v, radius, up, tall, 8))
    for wide, *points in pipes:
        shape.join(pipe(points, wide, 6))
    return shape


BACK = scaled(z=-1)
STRUT = ((-0.2, 0.0), (0.62, SPAN))
HOLE_FRONT = [(0.45, 0.60), (11.9, 0.58), (11.7, 0.70), (1.75, 5.18), (1.12, 5.22)]
HOLE_REAR = [(-4.42, 0.45), (-0.80, 0.45), (0.05, 5.25), (-2.72, 5.25)]


def strut_side():
    a, b = Vector((*STRUT[0], 0)), Vector((*STRUT[1], 0))
    way = (b - a).normalized()
    side = Vector((way.y, -way.x, 0))
    shape = Shape()

    def beam(start, stop, wide, end, low, high, shift=0.0):
        rings = []
        for at, half in ((start, wide / 2), (stop, end / 2)):
            middle = a + way * at + side * shift
            rings.append([middle + side * s + Vector((0, 0, w)) for s, w in ((-half, low), (-half, high - 0.03), (-half + 0.03, high), (half - 0.03, high), (half, high - 0.03), (half, low))])
        return loft(rings, "skin", caps=(True, True), smooth=False)

    shape.join(beam(0.05, 5.50, 0.84, 0.70, THICK - 0.02, THICK + 0.12))
    shape.join(beam(0.05, 5.42, 0.54, 0.38, THICK + 0.10, THICK + 0.25))
    shape.join(beam(0.05, 5.2, 0.07, 0.06, THICK + 0.23, THICK + 0.28, 0.13))
    shape.join(beam(0.05, 5.2, 0.07, 0.06, THICK + 0.23, THICK + 0.28, -0.13))
    for at, wide in ((1.5, 0.11), (4.4, 0.15)):
        spot = a + way * at + side * 0.12
        shape.join(lump((spot.x - 0.07, spot.y - wide), (spot.x + 0.09, spot.y + wide), THICK + 0.24, 0.07, 0.02))
    end = a + way * 5.25
    return shape.join(stud(end.x, end.y, 0.15, THICK + 0.24, 0.05))


def clips(points):
    shape = Shape()
    for u, v, long, wide, turn in points:
        c, s = math.cos(math.radians(turn)), math.sin(math.radians(turn))
        shape.join(lump((-long / 2, -wide / 2), (long / 2, wide / 2), THICK, 0.08, 0.02), frame(((c, s, 0), (-s, c, 0), (0, 0, 1)), (u, v, 0)))
    return shape


SLOPE = math.degrees(math.atan2(SPAN - 0.35, 1.32 - TIP))


def slanted():
    front = [STRUT[0], (TIP, 0.0), (TIP, 0.35), (1.32, SPAN), STRUT[1]]
    back = [(REAR, 0.0), STRUT[0], STRUT[1], (-3.14, SPAN)]
    shape = cell(front, HOLE_FRONT, (1, 2, 3)).join(cell(back, HOLE_REAR, (2, 3)))
    face = strut_side()
    face.join(clips([(8.0, 2.72, 0.3, 0.14, SLOPE), (4.6, 4.12, 0.18, 0.12, SLOPE), (11.2, 1.42, 0.24, 0.12, SLOPE), (-4.35, 1.6, 0.26, 0.12, 71.8), (-3.95, 2.85, 0.16, 0.12, 71.8), (-1.5, 5.5, 0.5, 0.1, 0), (-0.6, 5.5, 0.18, 0.12, 0)]))
    shape.join(face).join(face, BACK)
    shape.join(pipe([(-2.8, 5.48, -THICK - 0.02), (-1.6, 5.48, -THICK - 0.02)], 0.07)).join(stud(-2.8, 5.48, 0.11), BACK).join(stud(-1.6, 5.48, 0.08), BACK)
    plated(shape, "slant_out", "slant_in")
    for corner in shape.corners:
        if abs(corner.y) < 1e-6:
            corner.y -= corner.z * MITRE
    return Shape().join(shape, frame(((0, 1, 0), FAR, OUT), (PLANE, 0, FOLD)))


def middle():
    shape = cell([(REAR, -FOLD), (-0.9, -FOLD), (-0.9, FOLD), (REAR, FOLD)], [(-4.52, -2.5), (-1.35, -2.5), (-1.35, 2.5), (-4.52, 2.5)], (3,))
    shape.join(slab([(-0.9, -FOLD), (CUT, -FOLD), (CUT, -RAIL), (CUT, RAIL), (CUT, FOLD), (-0.9, FOLD)], (2,)))
    shape.join(slab([(CUT, -FOLD), (TIP, -FOLD), (TIP, -RAIL), (CUT, -RAIL)], (1, 2))).join(slab([(CUT, RAIL), (TIP, RAIL), (TIP, FOLD), (CUT, FOLD)], (0, 1)))
    shape.join(outside()).join(inside(), BACK)
    plated(shape, "mid_out", "mid_in")
    for corner in shape.corners:
        if abs(abs(corner.y) - FOLD) < 1e-6:
            corner.y += math.copysign(corner.z * MITRE, corner.y)
    return Shape().join(shape, frame(((0, 1, 0), (0, 0, 1), (1, 0, 0)), (PLANE, 0, 0)))


def both(part):
    return Shape().join(part).join(part, scaled(y=-1))


def outside():
    hexagon = [(-1.42, -1.02), (-0.62, -1.72), (0.95, -0.84), (1.15, -0.7), (1.15, 0.7), (0.95, 0.84), (-0.62, 1.72), (-1.42, 1.02)]
    shape = wedge(hexagon, THICK - 0.02, 0.32, 0.95)
    shape.join(wedge([(-1.32, -0.62), (-0.6, -1.12), (0.3, -0.62), (0.3, 0.62), (-0.6, 1.12), (-1.32, 0.62)], 0.3, 0.42, 0.93))
    shape.join(lump((1.0, -0.66), (CUT - 0.05, 0.66), THICK, 0.2, 0.05)).join(lump((0.3, -0.3), (0.72, 0.3), 0.3, 0.14)).join(lump((0.4, -0.2), (0.62, 0.2), 0.43, 0.06, 0.02))
    wheel = lathe([(0.0, 0.58), (0.09, 0.58), (0.13, 0.62), (0.13, 0.69), (0.09, 0.73), (0.0, 0.73)][::-1], 24, "skin")
    wheel.join(disc(0.02, 0.6, 24, "trim", True))
    for i in range(6):
        wheel.join(block((-0.045, 0.02, 0.1), (0.045, 0.1, 0.62), "skin"), turned(60 * i))
    wheel.join(lathe([(0.13, 0.0), (0.13, 0.1), (0.1, 0.14), (0.0, 0.14)][::-1], 10, "skin"))
    shape.join(Shape().join(wheel, frame(((0, 1, 0), (0, 0, 1), (1, 0, 0)), (-0.6, 0, 0.41))))
    side = Shape()
    for v in (1.12, 1.62, 2.12):
        side.join(lump((1.36, v - 0.05), (2.4, v + 0.41), THICK, 0.07, 0.02))
        side.join(block((1.52, v + 0.10, THICK), (2.24, v + 0.25, THICK + 0.075), "gap"))
        for u in (1.42, 2.34):
            side.join(stud(u, v + 0.36, 0.028, THICK + 0.07, 0.02, 5))
    side.join(bar((0.62, 1.25, 0.26), (0.62, 1.78, 0.26), 0.26, "skin", 10, smooth=True)).join(lump((0.4, 1.9), (0.9, 2.5), THICK, 0.06))
    side.join(pipe([(0.1, 1.45, 0.25), (0.1, 2.6, 0.25)], 0.13, 8)).join(pipe([(-0.12, 1.55, 0.24), (-0.12, 2.6, 0.24)], 0.08))
    side.join(lump((-0.6, 1.7), (-0.32, 2.25), THICK, 0.13)).join(lump((-1.05, 1.62), (-0.85, 2.3), THICK, 0.05)).join(stud(-0.95, 2.4, 0.09, THICK, 0.1))
    side.join(stud(-0.75, 1.42, 0.09, 0.3, 0.05))
    side.join(lump((0.95, 0.8), (1.5, 0.95), THICK, 0.1, 0.02)).join(lump((0.9, 0.98), (1.08, 1.12), THICK, 0.16, 0.02))
    side.join(clips([(4.4, 2.83, 0.2, 0.12, 0), (8.6, 2.83, 0.24, 0.12, 0), (6.2, 2.8, 0.7, 0.06, 0), (-3.0, 2.78, 0.3, 0.1, 0)]))
    for i in range(5):
        side.join(lump((-4.86, 0.1 + i * 0.16), (-4.72, 0.18 + i * 0.16), THICK, 0.03, 0.01))
    return shape.join(both(side))


def inside():
    shape = wedge([(-1.5, -1.12), (-0.5, -1.8), (0.95, -1.05), (0.95, 1.05), (-0.5, 1.8), (-1.5, 1.12)], THICK - 0.02, 0.42, 0.95)
    shape.join(wedge([(-1.05, -0.95), (-0.35, -1.25), (0.85, -0.9), (0.85, 0.9), (-0.35, 1.25), (-1.05, 0.95)], 0.4, 0.56, 0.96))
    shape.join(lump((0.85, -0.62), (CUT + 0.3, 0.62), THICK, 0.36, 0.06))
    shape.join(wedge([(-4.62, -1.0), (-1.4, -1.0), (-1.4, 1.0), (-4.62, 1.0)], THICK - DEEP, 0.24, 0.96))
    shape.join(lump((-4.5, -0.96), (-1.45, -0.62), 0.22, 0.07))
    shape.join(pipe([(-4.5, -0.56, 0.27), (-1.5, -0.56, 0.27)], 0.06))
    for v in (0.50, 0.62, 0.74, 0.86):
        shape.join(pipe([(-4.45, v, 0.27), (-1.75, v, 0.27)], 0.075))
    bends = [(-4.0, -0.30), (-3.55, -0.30), (-3.4, 0.10), (-2.95, 0.20), (-2.8, -0.25), (-2.2, -0.35), (-2.05, 0.05), (-1.75, 0.10)]
    shape.join(pipe([(u, v, 0.32) for u, v in bends], 0.15, 8))
    for u, v in bends[1:-1]:
        shape.join(ball((u, v, 0.32), (0.074, 0.074, 0.074), "skin", 6, 4))
    shape.join(pieces(
        [(-4.5, -0.42, -4.15, 0.02, 0.23, 0.16), (-3.35, -0.42, -3.05, -0.12, 0.23, 0.13), (-2.65, 0.0, -2.3, 0.36, 0.23, 0.12), (-3.95, 0.08, -3.68, 0.36, 0.23, 0.12)],
        [(-3.2, 0.02, 0.07, 0.24, 0.16), (-2.55, -0.08, 0.08, 0.24, 0.14), (-1.95, -0.36, 0.08, 0.24, 0.15), (-3.15, 0.36, 0.06, 0.24, 0.1), (-4.0, 0.0, 0.06, 0.24, 0.1)]))
    shape.join(lump((-1.72, -0.42), (-1.42, 0.62), 0.22, 0.24, 0.03))
    for i in range(8):
        shape.join(lump((-1.70, -0.37 + i * 0.12), (-1.46, -0.31 + i * 0.12), 0.45, 0.03, 0.01))
    side = Shape()
    side.join(lump((1.0, 0.85), (2.5, 2.5), THICK, 0.04, 0.02))
    for i in range(4):
        side.join(lump((1.08 + i * 0.35, 1.22), (1.35 + i * 0.35, 2.44), THICK + 0.03, 0.05 + 0.035 * i, 0.03))
    side.join(bar((1.15, 0.80, 0.50), (2.75, 0.80, 0.50), 0.23, "skin", 10, smooth=True)).join(bar((1.65, 0.33, 0.56), (2.85, 0.33, 0.56), 0.21, "skin", 10, smooth=True))
    for i in range(11):
        if i != 6:
            side.join(lump((0.62 + i * 0.15, 1.0), (0.69 + i * 0.15, 1.12), THICK + 0.02, 0.15, 0.015))
    side.join(pieces(
        [(-0.86, 1.62, -0.60, 2.44, THICK, 0.10), (-0.52, 1.72, -0.40, 2.40, THICK, 0.18), (-0.32, 1.66, -0.20, 2.40, THICK, 0.14), (-0.12, 1.60, 0.0, 2.36, THICK, 0.18), (0.10, 2.02, 0.44, 2.42, THICK, 0.20), (0.12, 1.50, 0.34, 1.86, THICK, 0.12), (0.56, 1.42, 0.92, 1.62, THICK, 0.20), (0.60, 2.0, 0.76, 2.2, THICK, 0.12), (-1.28, 1.30, -1.06, 1.60, THICK, 0.18), (-1.28, 1.72, -0.98, 1.98, THICK, 0.12), (-1.24, 2.10, -1.02, 2.40, THICK, 0.10)],
        [(-0.72, 1.80, 0.10, THICK + 0.08, 0.12), (-0.72, 2.12, 0.08, THICK + 0.08, 0.12), (0.27, 2.22, 0.10, THICK + 0.18, 0.08), (0.72, 1.80, 0.07, THICK, 0.14), (0.86, 1.88, 0.06, THICK, 0.12), (-1.12, 1.85, 0.07, THICK + 0.10, 0.10)],
        [(0.08, (0.50, 2.42, 0.32), (0.50, 1.74, 0.32), (0.86, 1.70, 0.32)), (0.08, (-1.1, 1.12, 0.46), (-0.45, 1.55, 0.46), (0.8, 1.02, 0.46))]))
    side.join(clips([(4.4, 2.83, 0.2, 0.12, 0), (8.6, 2.83, 0.24, 0.12, 0), (-3.4, 2.78, 0.3, 0.1, 0)]))
    return shape.join(both(side))


def gun():
    shape = lathe([(12.75, 0.0), (12.75, 0.10), (12.8, 0.13), (13.3, 0.13), (13.32, 0.17), (13.5, 0.17), (13.52, 0.13), (14.05, 0.13), (14.07, 0.18), (14.3, 0.18), (14.32, 0.15), (14.95, 0.15), (14.98, 0.12),
                   (15.0, 0.075), (15.28, 0.075), (15.3, 0.10), (15.44, 0.10)], 10, "skin")
    shape.join(lathe([(15.44, 0.10), (15.44, 0.05), (15.3, 0.05), (15.3, 0.0)], 10, "gap"))
    shape.join(lathe([(13.6, 0.0), (13.6, 0.1), (14.75, 0.1), (14.78, 0.06), (14.78, 0.0)], 9, "skin"), moved(-0.05, 0, -0.27))
    for y in (13.05, 13.75, 14.2):
        shape.join(block((-0.16, y - 0.07, -0.34), (0.1, y + 0.07, 0.17), "skin"))
    return shape.join(block((-0.12, 12.95, -0.12), (0.14, 13.2, 0.24), "skin"))


def front_guns():
    shape = loft([[(x, y, z) for x, z in ((7.02 + c, -0.66 + c), (7.98 - c, -0.66 + c), (7.98 - c, 0.66 - c), (7.02 + c, 0.66 - c))] for y, c in ((2.0, 0.06), (2.3, 0.0), (3.2, 0.0), (3.28, 0.07))], "skin", smooth=False)
    for z in (-0.38, 0.38):
        shape.join(lathe([(3.24, 0.18), (3.36, 0.17), (3.36, 0.11), (3.50, 0.10), (3.50, 0.05), (3.4, 0.0)], 12, "skin"), moved(7.5, 0, z))
    for x in (7.2, 7.8):
        for z in (-0.5, -0.17, 0.17, 0.5):
            shape.join(lathe([(3.26, 0.05), (3.31, 0.05)], 6, "skin").join(disc(3.31, 0.05, 6, "skin")), moved(x, 0, z))
    for way in (1, -1):
        shape.join(loft([[(x, y, z * way) for y, z in ((2.35, 0.62), (3.30, 0.70), (3.12, 0.92), (2.35, 0.98))] for x in (7.32, 7.66)], "skin", smooth=False))
    for x in (6.96, 8.04):
        shape.join(block((x - 0.05, 2.35, -0.3), (x + 0.05, 3.0, 0.3), "skin"))
    return shape


def wing():
    side = slanted().join(gun(), moved(PLANE, 0, 3.03))
    shape = Shape().join(side).join(side, scaled(z=-1))
    return shape.join(middle()).join(front_guns())


def pylon():
    along = turned(-90, "Z")
    shape = Shape().join(lathe([(2.6, 0.72), (4.75, 0.72), (4.77, 0.81), (5.18, 0.81), (5.2, 0.75), (5.75, 0.77), (5.77, 0.86), (6.12, 0.86), (6.14, 0.75), (7.1, 0.82)], 20, "skin"), along)
    shape.join(Shape().join(lathe([(2.55, 1.42), (2.62, 1.47), (2.72, 1.40), (2.74, 1.2), (2.74, 0.7)], 28, "skin"), along))
    half = Shape()
    outline = [(2.45, -0.88), (3.8, -0.74), (4.12, -0.22), (4.12, 0.22), (3.95, 0.84), (2.45, 0.98)]
    centre = (3.1, 0.03)
    half.join(loft([[(centre[0] + (x - centre[0]) * grow, y, centre[1] + (z - centre[1]) * grow) for x, z in outline] for y, grow in ((0.2, 1.0), (0.80, 0.98), (0.90, 0.90))], "skin", caps=(False, True), smooth=False))
    for z0, z1 in ((0.42, 0.34), (-0.34, -0.28)):
        half.join(bar((2.75, 0.89, z0), (3.7, 0.89, z1), 0.06, "skin"))
    half.join(bar((2.82, 0.92, 0.70), (3.16, 0.92, 0.70), 0.14, "skin", 8, smooth=True))
    half.join(loft([[(x, y, z) for y, z in ((0.6, -r), (0.88, -r), (0.98, -r * 0.5), (0.98, r * 0.5), (0.88, r), (0.6, r))] for x, r in ((5.35, 0.05), (5.52, 0.13), (7.22, 0.15))], "skin", smooth=False))
    half.join(block((5.22, 0.6, -0.33), (5.72, 0.83, 0.33), "skin"))
    for z in (-0.62, 0.62):
        half.join(block((6.3, 0.35, z - 0.05), (7.15, 0.72, z + 0.05), "skin"))
    shape.join(half).join(half, scaled(y=-1))
    top = Shape()

    def ramp(rows):
        return loft([[(x, y, z) for y, z in ((-w, 0.3), (w, 0.3), (w, t - 0.07), (w - 0.07, t), (-w + 0.07, t), (-w, t - 0.07))] for x, w, t in rows], "skin", smooth=False)

    top.join(ramp([(1.9, 0.66, 1.88), (3.48, 0.60, 1.66)])).join(ramp([(3.40, 0.54, 1.46), (5.15, 0.46, 1.10), (5.40, 0.36, 0.88)]))
    for x in (3.0, 3.22):
        top.join(bar((x, 0.22, 1.76), (x - 0.1, -0.22, 1.76), 0.07, "skin"))
    top.join(bar((2.95, 0.24, 1.75), (3.28, 0.24, 1.71), 0.07, "skin")).join(bar((3.85, 0.3, 1.40), (4.3, 0.05, 1.31), 0.07, "skin")).join(bar((3.85, 0.02, 1.40), (3.85, 0.3, 1.40), 0.07, "skin"))
    top.join(bar((4.95, 0.54, 0.7), (4.95, 0.36, 0.86), 0.09, "skin")).join(block((4.86, -0.2, 0.76), (5.1, 0.2, 0.92), "skin"))
    top.join(loft([[(x, y, z) for y, z in ((-w, 0.55), (w, 0.55), (w, t - 0.05), (w - 0.05, t), (-w + 0.05, t), (-w, t - 0.05))] for x, w, t in ((6.05, 0.34, 0.93), (6.5, 0.44, 1.0), (7.22, 0.80, 1.06))], "skin", smooth=False))
    top.join(stud(6.85, 0.0, 0.17, 1.03, 0.05, 14))
    return shape.join(top).join(top, scaled(z=-1))


def on_ball(x, z, way=1, lift=0.0, turn=0.0):
    out = Vector((x, way * math.sqrt(max(0.0, 1 - x * x - z * z)), z))
    right = Vector((0, 0, 1)).cross(out).normalized()
    return frame((right, out.cross(right), out), out * (BALL + lift)) @ turned(turn, "Z")


def round_uv(shape):
    for i, (face, material, smooth, uv) in enumerate(shape.faces):
        if uv is None and material in ("front", "rear"):
            spots = []
            for v in face:
                c = shape.corners[v].normalized()
                far, flat = math.acos(max(-1, min(1, c.y if material == "front" else -c.y))) * BALL, math.hypot(c.x, c.z) or 1
                spots.append(((c.x / flat * far / ROUND + 1) / 2, (c.z / flat * far / ROUND + 1) / 2))
            shape.faces[i] = (face, material, smooth, tuple(spots))
    return shape


def shell():
    def rows(a, b, count):
        return [(math.cos(math.radians(a + (b - a) * i / count)) * BALL, math.sin(math.radians(a + (b - a) * i / count)) * BALL) for i in range(count + 1)][::-1]

    shape = lathe(rows(37.3, 90, 8), 44, "front").join(lathe(rows(90, 141.2, 8), 44, "rear"))
    return round_uv(shape)


LINES = [0.0, 0.15, 0.32, 0.47, 0.63, 0.80, 0.93, 1.0]
LID = 1.74


def lid_height(x, y):
    return math.sqrt(max(0.0, (BALL + 0.11) ** 2 - x * x - y * y))


def draped(x0, y0, x1, y1, rise, across=6, along=4):
    spots = [(x0 + (x1 - x0) * i / across, y0 + (y1 - y0) * j / along) for j in range(along + 1) for i in range(across + 1)]
    top = [(x, y, lid_height(x, y) + rise) for x, y in spots]
    wide = across + 1
    shape = Shape().add(top, [(j * wide + i, j * wide + i + 1, (j + 1) * wide + i + 1, (j + 1) * wide + i) for j in range(along) for i in range(across)], "hatch")
    rim = list(range(wide)) + [j * wide + across for j in range(1, along + 1)] + [along * wide + i for i in range(across - 1, -1, -1)] + [j * wide for j in range(along - 1, 0, -1)]
    n = len(rim)
    edge = [top[k] for k in rim] + [(top[k][0], top[k][1], top[k][2] - rise - 0.03) for k in rim]
    return shape.add(edge, [(n + i, n + (i + 1) % n, (i + 1) % n, i) for i in range(n)], "trim", False)


def lid():
    counts, rows = 14, {}
    for q in sorted({s * v for v in LINES for s in (1, -1)}):
        half = math.sqrt(max(0.0, 1 - q * q))
        span = [-half + 2 * half * i / counts for i in range(counts + 1)]
        if abs(q) in (0.15, 0.32, 0.47, 0.63):
            rear, front = -math.sqrt(0.84 ** 2 - q * q), 0.12 if abs(q) < 0.4 else -0.14
            span = [-half + (rear + half) * i / 2 for i in range(2)] + [rear + (front - rear) * i / 6 for i in range(6)] + [front + (half - front) * i / 6 for i in range(7)]
        rows[q] = span
    lines = sorted(rows)
    shape = Shape()
    for a, b in zip(lines, lines[1:]):
        window = {abs(a), abs(b)} in ({0.15, 0.32}, {0.47, 0.63})
        for j in range(counts):
            flat = [(b, rows[b][j]), (b, rows[b][j + 1]), (a, rows[a][j + 1]), (a, rows[a][j])]
            points = [(q * LID, p * LID, lid_height(q * LID, p * LID)) for q, p in flat]
            if not window or not 2 <= j < 8:
                shape.add(points, [(0, 1, 2, 3)], "hatch")
                continue
            low = [(x, y, z - 0.09) for x, y, z in points]
            shape.add(low, [(0, 1, 2, 3)], "pit")
            walls = [(1, 0, 4, 5), (3, 2, 6, 7)] + ([(0, 3, 7, 4)] if j == 2 else []) + ([(2, 1, 5, 6)] if j == 7 else [])
            shape.add(points + low, [w[::-1] for w in walls], "trim", False)
    rim = [(math.sin(math.tau * i / 48) * LID, math.cos(math.tau * i / 48) * LID) for i in range(48)]
    top = lid_height(LID, 0)
    shape.join(loft([[(x * 1.012, y * 1.012, top - 0.25) for x, y in rim], [(x * 1.012, y * 1.012, top - 0.02) for x, y in rim], [(x, y, top + 0.004) for x, y in rim], [(x * 0.95, y * 0.95, lid_height(x * 0.95, y * 0.95) + 0.012) for x, y in rim]], "trim", caps=(False, False)))
    for i in range(9):
        y = -1.26 + i * 0.155
        shape.join(block((-0.2, y, lid_height(0, y) - 0.03), (0.2, y + 0.11, lid_height(0, y) + 0.035), "skin"))
    shape.join(stud(0, 0.32, 0.2, 3.17, 0.10, 14)).join(stud(0, 0.32, 0.1, 3.27, 0.05, 10)).join(block((-0.07, 0.05, 3.15), (0.07, 0.2, 3.26), "skin"))
    shape.join(draped(-0.66, 0.62, 0.66, 1.36, 0.035))
    for x in (-0.2, 0.0, 0.2):
        shape.join(block((x - 0.05, 0.86, lid_height(0.2, 0.9) - 0.02), (x + 0.05, 1.2, lid_height(0.2, 0.9) + 0.035), "skin"))
    return shape


def belly():
    rows = [(0.0, BALL + 0.09)] + [(r, math.sqrt((BALL + 0.09) ** 2 - r * r)) for r in (0.5, 0.95, 1.35, 1.66)] + [(1.71, 2.48)]
    shape = Shape().join(lathe([(z, r) for r, z in rows][::-1], 36, "belly"), turned(-90, "X"))
    for x in (-0.13, 0.13):
        shape.join(block((x - 0.05, 0.85, -3.16), (x + 0.05, 1.1, -2.98), "skin"))
    return shape


SPOKES = (0, 46, 88, 131, 180, 229, 272, 314)
INNER = (0.95, 0.90, 0.84, 0.78, 0.72, 0.78, 0.84, 0.90)
GLASS, NOSE = 2.52, 2.72


def window():
    shape = lathe([(2.36, 1.885), (2.52, 1.88), (2.585, 1.82), (2.62, 1.68), (2.60, 1.62), (2.40, 1.60)], 48, "window")
    rim = [Vector((math.sin(math.radians(a)) * 1.64, GLASS, math.cos(math.radians(a)) * 1.64)) for a in SPOKES]
    inner = [Vector((math.sin(math.radians(a)) * r, NOSE, math.cos(math.radians(a)) * r)) for a, r in zip(SPOKES, INNER)]
    for i in range(8):
        shape.join(bar(rim[i], inner[i], 0.095, "window")).join(bar(inner[i - 1], inner[i], 0.10, "window"))
        sweep = (SPOKES[(i + 1) % 8] - SPOKES[i]) % 360
        arc = [Vector((math.sin(math.radians(SPOKES[i] + sweep * k / 5)) * 1.64, GLASS, math.cos(math.radians(SPOKES[i] + sweep * k / 5)) * 1.64)) for k in range(6)]
        points = [inner[i]] + arc + [inner[(i + 1) % 8]]
        shape.add(points, [tuple(range(8))], "glass", False)
    return shape.add(inner, [tuple(range(8))], "glass", False)


def cabin():
    shape = lathe([(-1.6, 0.0), (-1.2, 1.7), (0.0, 2.55), (1.4, 2.45), (2.42, 1.76)][::-1], 10, "cabin", start=18, smooth=False)
    for x in (-0.42, 0.42):
        shape.add([(x - 0.36, 1.9, 1.35), (x + 0.36, 1.9, 1.35), (x * 0.85, 1.7, 0.92)], [(0, 1, 2)], "panel", False)
        shape.add([(x * 3.5 - 0.28, 1.7, 0.45), (x * 3.5 + 0.28, 1.7, 0.45), (x * 3.0, 1.6, 0.05)], [(0, 1, 2)], "panel", False)
    board = [(-1.45, 2.3, -0.72), (1.45, 2.3, -0.72), (1.2, 1.5, -0.35), (-1.2, 1.5, -0.35)]
    shape.add(board + [(-1.1, 2.4, -1.35), (1.1, 2.4, -1.35)], [(3, 2, 1, 0), (0, 1, 5, 4)], "panel", False)
    for i in range(7):
        x = -0.9 + i * 0.3
        shape.join(block((x - 0.1, 2.25, -1.2), (x + 0.1, 2.5, -0.85), "cabin"))
    shape.join(ball((0, 1.95, -0.62), (0.42, 0.3, 0.14), "cabin", 12, 6))
    return shape


def cap():
    shape = lathe([(-2.78, 0.88), (-3.24, 1.30), (-3.27, 1.35), (-3.21, 1.42), (-2.38, 1.99)], 40, "stern")
    n = 48
    corners = [(math.sin(math.tau * i / n) * 0.90, -2.78, math.cos(math.tau * i / n) * 0.90) for i in range(n)]
    points = [Vector((math.sin(math.radians(60 * i)) * 0.80, math.cos(math.radians(60 * i)) * 0.80)) for i in range(6)]
    inner = [points[i // 8].lerp(points[(i // 8 + 1) % 6], (i % 8) / 8) for i in range(n)]
    corners += [(p.x, -2.78, p.y) for p in inner] + [(p.x, -2.45, p.y) for p in inner]
    shape.add(corners, [(n + i, n + (i + 1) % n, (i + 1) % n, i) for i in range(n)], "stern", False)
    shape.add(corners, [(2 * n + i, 2 * n + (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)], "trim", False)
    shape.add([(p.x, -2.5, p.y) for p in points], [tuple(range(6))[::-1]], "pit", False)
    for i in range(16):
        turn = turned(22.5 * i + 11.25)
        rib = loft([[(x, y, z) for x, y, z in ((-w, y0, r), (w, y0, r), (w, y0 - 0.07, r - 0.07), (-w, y0 - 0.07, r - 0.07))] for r, y0, w in ((0.95, -2.84, 0.07), (1.24, -3.14, 0.10))], "skin", smooth=False)
        shape.join(rib, turn)
    box = loft([[(x, -2.9 - (1.80 - z) * 0.62 + y, z) for x, z in ((-0.34, 1.78), (0.34, 1.78), (0.34, 1.58), (0.16, 1.40), (-0.16, 1.40), (-0.34, 1.58))] for y in (0.15, -0.03)], "skin", smooth=False)
    return shape.join(box).join(bar((0, -3.12, 1.5), (0, -3.30, 1.36), 0.18, "skin", 8, smooth=True)).join(ball((0.24, -3.1, 1.52), (0.06, 0.06, 0.06), "skin", 8, 5))


def engines():
    side = Shape()
    base = on_ball(0.73, 0.0, -1)
    place = base.translation
    side.join(wedge([(-0.42, -0.30), (0.12, -0.34), (0.42, -0.16), (0.42, 0.16), (0.12, 0.34), (-0.42, 0.30)], -0.06, 0.07, 0.9, "dark"), base)
    nozzle = lathe([(-0.62, 0.17), (-0.64, 0.23), (-0.60, 0.26), (-0.40, 0.26), (-0.38, 0.29), (0.25, 0.30)], 16, "skin")
    nozzle.join(lathe([(-0.62, 0.17), (-0.45, 0.17)][::-1], 16, "dark")).join(lathe([(-0.44, 0.18), (-0.50, 0.10), (-0.52, 0.0)][::-1], 16, "burn"))
    side.join(nozzle, moved(*place))
    for z in (-0.42, 0.42):
        side.join(bar(place + Vector((0.12, 0, z * 0.4)), place + Vector((0.42, 0.42, z)), 0.11, "skin", 6, smooth=True))
    return Shape().join(side).join(side, scaled(x=-1))


def chin():
    side = Shape()
    side.join(loft([[(0.9 + math.sin(t) * r, y, -2.04 + math.cos(t) * r - drop) for t in (math.tau * i / 14 for i in range(14))] for y, r, drop in ((1.55, 0.10, 0.0), (2.15, 0.20, 0.0), (2.45, 0.19, 0.0))][::-1], "skin", caps=(True, True)))
    side.join(lathe([(2.4, 0.13), (2.7, 0.13), (2.72, 0.17), (2.9, 0.17), (2.92, 0.13), (3.02, 0.13)], 12, "skin"), moved(0.9, 0, -2.04))
    side.join(lathe([(3.02, 0.13), (3.02, 0.08), (2.85, 0.08), (2.85, 0.0)], 12, "gap"), moved(0.9, 0, -2.04))
    return Shape().join(side).join(side, scaled(x=-1))


def fittings():
    shape = Shape()
    shape.join(block((-0.26, -0.24, -0.05), (0.26, 0.22, 0.2), "skin", 0.05), on_ball(0, 0.775)).join(block((-0.2, -0.24, 0.02), (0.2, -0.2, 0.18), "dark"), on_ball(0, 0.775))
    for x in (-1, 1):
        shape.join(bar((0.26 * x, 0.0, 0.03), (0.46 * x, -0.2, 0.03), 0.1, "skin"), on_ball(0, 0.775)).join(bar((0.46 * x, -0.2, 0.03), (0.5 * x, -0.42, 0.03), 0.1, "skin"), on_ball(0, 0.775))
        for way in (1, -1):
            pad = on_ball(0.43 * x, 0.785, way)
            shape.join(block((-0.17, -0.19, -0.05), (0.17, 0.19, 0.06), "skin", 0.03), pad)
            for u, v in ((-0.08, -0.1), (0.08, -0.1), (-0.08, 0.1), (0.08, 0.1)):
                shape.join(stud(u, v, 0.045, 0.05, 0.03, 6), pad)
            pod = on_ball(0.77 * x, 0.55, way)
            shape.join(block((-0.2, -0.34, -0.06), (0.22, 0.34, 0.07), "skin", 0.04), pod).join(stud(-0.02, 0.12, 0.12, 0.06, 0.16, 12), pod).join(stud(0.04, -0.17, 0.09, 0.06, 0.12, 10), pod)
            shape.join(bar((-0.16, -0.3, 0.09), (-0.16, 0.28, 0.09), 0.07, "skin", 6, smooth=True), pod)
            low = on_ball(0.80 * x, -0.46, way)
            shape.join(block((-0.07, -0.2, -0.04), (0.07, 0.2, 0.06), "skin", 0.02), low)
        clamp = on_ball(0.70 * x, 0.0)
        shape.join(wedge([(-0.26, -0.40), (0.26, -0.40), (0.26, 0.40), (-0.26, 0.40)], -0.08, 0.07, 0.86, "dark"), clamp).join(block((-0.12, -0.24, 0.05), (0.12, 0.24, 0.13), "dark", 0.03), clamp)
        joint = on_ball(0.87 * x, 0.0)
        shape.join(block((-0.3, -0.07, -0.02), (0.3, 0.07, 0.12), "dark", 0.02), joint).join(block((-0.09, -0.36, -0.04), (0.09, 0.36, 0.1), "dark", 0.02), joint)
    dimple = on_ball(-0.70, 0.40)
    shape.join(ball((0, 0, 0), (0.08, 0.2, 0.06), "skin", 10, 6), dimple)
    for v in (-0.09, 0, 0.09):
        shape.join(stud(0, v, 0.025, 0.05, 0.02, 6, "dark"), dimple)
    handle = on_ball(0, 0.73, -1)
    for x in (-0.44, 0.44):
        shape.join(block((x - 0.1, -0.2, -0.04), (x + 0.1, 0.2, 0.16), "skin", 0.04), handle)
    for v in (-0.05, 0.09):
        shape.join(bar((-0.38, v, 0.11), (0.38, v, 0.11), 0.06, "skin", 6, smooth=True), handle)
    for x in (-0.24, 0.24):
        shape.join(block((-0.08, -0.14, -0.03), (0.08, 0.14, 0.05), "skin", 0.02), on_ball(x, 0.70, -1, turn=20 * x / 0.24))
        shape.join(block((-0.12, -0.12, -0.03), (0.12, 0.12, 0.02), "dark"), on_ball(x * 1.04, 0.625, -1))
    return shape


def wrapped(shape):
    for i, (face, material, smooth, uv) in enumerate(shape.faces):
        if material == "skin" and uv is None:
            points = [shape.corners[v] for v in face]
            normal = sum(((a - points[0]).cross(b - points[0]) for a, b in zip(points[1:], points[2:])), Vector())
            axis = max(range(3), key=lambda k: abs(normal[k]))
            u, v = ((1, 2), (0, 2), (1, 0))[axis]
            lift = 5.5 if u == 1 else 9.0
            shape.faces[i] = (face, material, smooth, tuple(((c[u] + lift) / 22, (c[v] + 8.5) / 17) for c in points))
    return shape


def tidy(shape):
    kept = []
    for face, material, smooth, uv in shape.faces:
        spots = [i for i in range(len(face)) if (shape.corners[face[i]] - shape.corners[face[i - 1]]).length > 1e-5]
        if len(spots) > 2:
            kept.append(([face[i] for i in spots], material, smooth, tuple(uv[i] for i in spots) if uv else None))
    shape.faces = kept
    return shape


def shapes():
    side = wing().join(pylon())
    ship = Shape().join(wrapped(side))
    ship.join(side, scaled(x=-1))
    for part in (shell, lid, belly, window, cabin, cap, engines, chin, fittings):
        ship.join(part())
    return {"tie_inter": tidy(kit.sheet_uv(wrapped(ship), SHEETS))}


BLUE = (0.335, 0.425, 0.485)


def materials(folder, names=PAINTED):
    made = {name: kit.painted(name, folder, 112) for name in names}
    made.update(
        trim=kit.plain("trim", (0.27, 0.34, 0.385), 0.6), gap=kit.plain("gap", (0.03, 0.034, 0.037), 0.8), pit=kit.plain("pit", (0.006, 0.007, 0.008), 0.7), dark=kit.plain("dark", (0.105, 0.115, 0.125), 0.6),
        cabin=kit.plain("cabin", (0.062, 0.056, 0.050), 0.7), panel=kit.plain("panel", (0.15, 0.135, 0.122), 0.6), glass=kit.plain("glass", (0.03, 0.04, 0.05), 0.05, clear=0.14, coat=1),
        burn=kit.plain("burn", (0.20, 0.035, 0.022), 0.6, glow=0.25))
    made["pit"].node_tree.nodes["Principled BSDF"].inputs["Specular IOR Level"].default_value = 0.08
    return made


def assemble(folder, opened=0):
    paint = materials(folder)
    things = {}
    for name, shape in shapes().items():
        things[name] = kit.build(name, shape, paint)
        print(name, "triangles", shape.triangles())
    return things
