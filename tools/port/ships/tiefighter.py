import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from mathutils import Vector

import kit
import tieinter
from kit import Shape, bar, disc, lathe, loft, moved, scaled
from tieinter import BALL, frame, pipe, stud, tidy, wedge

PLANE, THICK, DEEP = 7.66, 0.20, 0.10
POINT, TOP, HIGH = 8.83, 6.05, 10.94
RIM = 0.32
HUB, MIDDLE, CENTRE = 3.6, 2.5, 1.3
WING = [(POINT, 0.0), (TOP, HIGH), (-TOP, HIGH), (-POINT, 0.0), (-TOP, -HIGH), (TOP, -HIGH)]
CELLS = ((-6.4, 6.4), (0.0, 9.0))
SKIN = ((-9.2, 9.2), (-11.2, 11.2))
BACK = scaled(z=-1)

SHEETS = {
    "hatch": tieinter.SHEETS["hatch"], "belly": ((0, 1), (-1.9, 1.9), (-1.9, 1.9)),
    "window": tieinter.SHEETS["window"], "stern": tieinter.SHEETS["stern"],
}
PAINTED = ("front", "rear", "hatch", "belly", "window", "stern", "cells", "rim", "skin")

CLOSE = {
    "cockpit": ((-0.45, 1, 0.42), (0, 1.2, 0.3), 8.5), "hub": ((1, 0.25, 0.25), (7.6, 0, 0), 9.5), "side": ((1, 0, 0), (7.6, 0, 0), 24),
    "stern": ((0.45, -1, 0.45), (0, -2, 0.2), 9), "pylon": ((-0.45, 0.75, 0.45), (5.8, 0.4, 0), 9), "hatch": ((0.1, -0.5, 1), (0, 0, 2.6), 6.5),
    "chin": ((0.5, 0.9, -0.75), (0, 0.6, -1), 8.5), "under": ((0.05, 0.25, -1), (0, 0, -1), 12), "corner": ((0.8, 0.5, 0.6), (7.6, 6.0, 10.2), 5),
}


def lump(low, high, up=THICK, tall=0.1, cut=0.03):
    (x0, y0), (x1, y1) = low, high
    corners = [(x0, y0, up - 0.02), (x1, y0, up - 0.02), (x1, y1, up - 0.02), (x0, y1, up - 0.02), (x0 + cut, y0 + cut, up + tall), (x1 - cut, y0 + cut, up + tall), (x1 - cut, y1 - cut, up + tall), (x0 + cut, y1 - cut, up + tall)]
    return Shape().add(corners, [(4, 5, 6, 7)] + [(i, (i + 1) % 4, (i + 1) % 4 + 4, i + 4) for i in range(4)], "skin", False)


def hexagon(radius, turn=0.0):
    return [Vector((math.cos(math.radians(60 * i + turn)) * radius, math.sin(math.radians(60 * i + turn)) * radius)) for i in range(6)]


def inset(points, wide):
    out = []
    for i, corner in enumerate(points):
        a = (corner - points[i - 1]).normalized()
        b = (points[(i + 1) % len(points)] - corner).normalized()
        na, nb = Vector((-a.y, a.x)), Vector((-b.y, b.x))
        out.append(corner + (na + nb) * (wide / (1 + na.dot(nb))))
    return out


def sheeted(points, start, stop):
    way = (stop - start).normalized()
    side, middle = Vector((-way.y, way.x)), (start + stop) / 2
    (u0, u1), (v0, v1) = CELLS
    return tuple((((p - middle).dot(way) - u0) / (u1 - u0), ((p - middle).dot(side) - v0) / (v1 - v0)) for p in points)


def sheet():
    shape = Shape()
    outer = [Vector(p) for p in WING]
    inner, core = inset(outer, RIM), hexagon(HUB - 0.4)
    for w in (THICK, -THICK):
        low = w - math.copysign(DEEP, w)
        for i in range(6):
            j = (i + 1) % 6
            ring = [(*outer[i], w), (*outer[j], w), (*inner[j], w), (*inner[i], w)]
            wall = [(*inner[i], w), (*inner[j], w), (*inner[j], low), (*inner[i], low)]
            bed = [inner[i], inner[j], core[j], core[i]]
            spots = sheeted(bed, outer[i], outer[j])
            order = slice(None) if w > 0 else slice(None, None, -1)
            shape.add(ring[order], [(0, 1, 2, 3)], "skin", False)
            shape.add(wall[order], [(0, 1, 2, 3)], "trim", False)
            shape.add([(*p, low) for p in bed][order], [(0, 1, 2, 3)], "cells", False, [spots[order]])
    for i in range(6):
        a, b = outer[i], outer[(i + 1) % 6]
        long = (b - a).length / 15
        shape.add([(*a, -THICK), (*b, -THICK), (*b, THICK), (*a, THICK)], [(0, 1, 2, 3)], "rim", False, [((0, 0), (long, 0), (long, 1), (0, 1))])
    return shape


def beam(start, stop, wide, end, low, high, shift=0.0, cut=0.03):
    if not cut:
        return loft([[(at, shift + s, w) for s, w in ((-half, low), (-half, high), (half, high), (half, low))] for at, half in ((start, wide / 2), (stop, end / 2))], "skin", smooth=False)
    rings = [[(at, shift + s, w) for s, w in ((-half, low), (-half, high - cut), (-half + cut, high), (half - cut, high), (half, high - cut), (half, low))]
             for at, half in ((start, wide / 2), (stop, end / 2))]
    return loft(rings, "skin", smooth=False)


def strut(long, kind):
    top = THICK + 0.10
    shape = beam(2.3, long - 0.02, 1.14, 0.60, THICK - DEEP - 0.02, top)
    shape.join(beam(1.95, long - 0.16, 0.44, 0.32, top - 0.02, top + 0.10))
    for way in (1, -1):
        shape.join(beam(1.95, long - 0.2, 0.11, 0.09, top + 0.08, top + 0.17, 0.12 * way, 0))
    shape.join(lump((long - 0.42, -0.19), (long - 0.1, 0.19), top, 0.17, 0.03))
    shape.join(lump((1.86, -0.17), (2.06, 0.17), top, 0.22, 0.03))
    way = 1 if kind % 2 else -1
    side = Shape()
    side.join(bar((2.65, 0.37, top + 0.08), (3.55, 0.37, top + 0.08), 0.23, "skin", 8, smooth=True))
    side.join(pipe([(3.5, 0.36, top + 0.06), (4.7, 0.34, top + 0.06)], 0.07, 4))
    side.join(lump((4.55, 0.25), (4.95, 0.43), top, 0.12)).join(stud(4.63, 0.34, 0.07, top + 0.10, 0.05, 8))
    side.join(pipe([(4.9, 0.32, top + 0.04), (long * 0.80, 0.27, top + 0.04)], 0.05, 4))
    side.join(lump((long * 0.80, 0.20), (long * 0.80 + 0.22, 0.34), top, 0.12))
    side.join(pipe([(3.0, -0.38, top + 0.03), (4.1, -0.36, top + 0.03)], 0.07, 4))
    side.join(lump((4.1, -0.45), (4.32, -0.27), top, 0.09))
    side.join(lump((long * 0.62, -0.36), (long * 0.62 + 0.18, -0.24), top, 0.08))
    if kind in (1, 4, 5):
        side.join(lump((4.6, -0.42), (5.4, -0.27), top, 0.06, 0.02)).join(stud(5.65, -0.33, 0.05, top, 0.06, 8))
    return shape.join(side, scaled(y=way))


def spoke(angle):
    c, s = math.cos(math.radians(angle)), math.sin(math.radians(angle))
    return frame(((c, s, 0), (-s, c, 0), (0, 0, 1)), (0, 0, 0))


def sector(angle):
    c, s = math.cos(math.radians(angle)), math.sin(math.radians(angle))
    return frame(((s, -c, 0), (c, s, 0), (0, 0, 1)), (0, 0, 0))


LEVEL, STEP = THICK + 0.10, THICK + 0.26


def rounds(t, r, radius, tall=0.12):
    ring = lathe([(-tall - 0.02, radius), (0.0, radius * 0.88), (0.0, radius * 0.56), (-0.05, radius * 0.5)], 9, "skin").join(disc(-0.05, radius * 0.5, 9, "trim"))
    return Shape().join(ring, moved(t, r, LEVEL + tall) @ kit.turned(90, "X"))


def ribs(t0, t1, r0, r1, count, tall=0.05):
    shape = lump((t0, r0), (t1, r1), LEVEL, 0.06, 0.02)
    step = (r1 - r0 - 0.08) / count
    for i in range(count):
        shape.join(lump((t0 + 0.05, r0 + 0.05 + i * step), (t1 - 0.05, r0 + 0.05 + (i + 0.55) * step), LEVEL + 0.05, tall, 0.012))
    return shape


def row(spots, r0, r1):
    shape = Shape()
    for t0, t1, tall in spots:
        shape.join(lump((t0, r0), (t1, r1), LEVEL, tall * 1.5, 0.02))
    return shape


def greebles(index):
    shape = Shape()
    if index == 0:
        shape.join(bar((-0.62, 2.84, LEVEL + 0.1), (0.62, 2.84, LEVEL + 0.1), 0.3, "skin", 10, smooth=True)).join(row([(-0.62, 0.62, 0.12)], 2.70, 3.02))
        shape.join(ribs(-0.56, 0.56, 2.26, 2.62, 4)).join(rounds(-0.86, 2.72, 0.17)).join(rounds(-0.98, 3.0, 0.11)).join(rounds(0.84, 2.62, 0.13)).join(rounds(0.92, 2.9, 0.13))
    if index == 1:
        shape.join(lump((-0.72, 2.28), (0.52, 2.70), LEVEL, 0.1, 0.03)).join(row([(-0.60, -0.10, 0.12), (0.0, 0.22, 0.18), (0.32, 0.86, 0.10)], 2.80, 3.02))
        shape.join(row([(0.66, 0.92, 0.18)], 2.36, 2.70)).join(rounds(-0.92, 2.86, 0.12)).join(pipe([(-0.6, 2.75, LEVEL + 0.08), (0.8, 2.75, LEVEL + 0.08)], 0.06))
    if index == 2:
        shape.join(row([(-0.8, 0.8, 0.07)], 2.28, 2.52)).join(row([(-0.74, 0.74, 0.12)], 2.36, 2.44)).join(row([(-0.86, -0.42, 0.10), (-0.30, 0.02, 0.15), (0.14, 0.70, 0.10)], 2.62, 3.02))
        shape.join(row([(-0.74, -0.54, 0.16), (0.30, 0.54, 0.16)], 2.72, 2.92)).join(rounds(0.92, 2.80, 0.12))
    if index == 3:
        shape.join(row([(-0.66, 0.66, 0.09)], 2.82, 3.02)).join(row([(-0.55, -0.20, 0.15), (-0.08, 0.30, 0.12), (0.40, 0.58, 0.17)], 2.58, 2.78))
        shape.join(row([(-0.6, 0.6, 0.05)], 2.26, 2.52)).join(rounds(-0.86, 2.66, 0.13)).join(rounds(-0.92, 2.94, 0.13)).join(rounds(0.84, 2.70, 0.12)).join(rounds(0.92, 2.96, 0.10))
    if index == 4:
        shape.join(ribs(-0.76, 0.10, 2.28, 2.60, 3)).join(row([(0.22, 0.50, 0.14), (0.58, 0.82, 0.09)], 2.30, 2.62)).join(row([(-0.90, -0.60, 0.12), (-0.5, -0.1, 0.08), (0.02, 0.24, 0.16), (0.34, 0.90, 0.08)], 2.74, 3.0))
        shape.join(pipe([(-0.8, 2.67, LEVEL + 0.06), (0.85, 2.67, LEVEL + 0.06)], 0.06))
    if index == 5:
        shape.join(rounds(-0.30, 2.80, 0.21)).join(row([(-0.95, -0.62, 0.15), (0.02, 0.26, 0.12), (0.36, 0.56, 0.18), (0.66, 0.92, 0.09)], 2.70, 3.0))
        shape.join(row([(-0.8, 0.8, 0.10)], 2.28, 2.38)).join(row([(-0.7, 0.5, 0.07)], 2.44, 2.52)).join(rounds(0.74, 2.54, 0.08))
    return shape


def hub(outer):
    shape = wedge(hexagon(HUB), THICK - 0.02, LEVEL, 0.985)
    shape.join(wedge(hexagon(MIDDLE), LEVEL - 0.02, STEP, 0.91))
    for i in range(6):
        shape.join(greebles(i), sector(90 - 60 * i))
        shape.join(lump((-0.5, 1.60), (0.5, 1.92), STEP, 0.05, 0.02), sector(90 - 60 * i))
        if outer:
            knot = lump((1.42, -0.17), (1.70, 0.05), STEP, 0.16, 0.03).join(stud(1.60, 0.14, 0.10, STEP, 0.13, 10)).join(stud(1.80, -0.10, 0.07, STEP, 0.10, 8))
            shape.join(knot, spoke(60 * i + (6 if i % 2 else -6)))
    if not outer:
        return shape
    shape.join(wedge(hexagon(CENTRE, 30), STEP - 0.02, STEP + 0.12, 0.93))
    for i in range(6):
        for side in (-0.07, 0.07):
            shape.join(lump((0.74, side - 0.035), (1.08, side + 0.035), STEP + 0.11, 0.05, 0.015), spoke(60 * i + 30))
    for way in (1, -1):
        shape.join(lump((1.12, -0.24), (1.98, 0.24), STEP, 0.12, 0.03), scaled(x=way)).join(lump((1.22, -0.15), (1.52, 0.15), STEP + 0.1, 0.10, 0.03), scaled(x=way))
        shape.join(bar((1.62, -0.2, STEP + 0.16), (1.62, 0.2, STEP + 0.16), 0.15, "skin", 8, smooth=True), scaled(x=way))
        shape.join(lump((1.44, 0.42 * way - 0.13), (1.72, 0.42 * way + 0.13), STEP, 0.14, 0.03))
    wheel = lathe([(0.0, 0.58), (0.06, 0.58), (0.09, 0.62), (0.09, 0.69), (0.06, 0.73), (0.0, 0.73)][::-1], 28, "skin").join(disc(0.01, 0.6, 28, "gap", True))
    for i in range(6):
        wheel.join(kit.block((-0.05, 0.015, 0.1), (0.05, 0.075, 0.62), "skin"), kit.turned(60 * i))
    wheel.join(lathe([(0.11, 0.0), (0.11, 0.1), (0.08, 0.15), (0.0, 0.15)][::-1], 12, "skin"))
    return shape.join(wheel, frame(((0, 1, 0), (0, 0, 1), (1, 0, 0)), (0, 0, STEP + 0.115)))


def wing():
    shape = sheet()
    for i, (u, v) in enumerate(WING):
        arm = strut(math.hypot(u, v), i)
        place = spoke(math.degrees(math.atan2(v, u)))
        shape.join(arm, place).join(arm, BACK @ place)
    shape.join(hub(True)).join(hub(False), BACK)
    return Shape().join(shape, frame(((0, 1, 0), (0, 0, 1), (1, 0, 0)), (PLANE, 0, 0)))


def guns():
    side = loft([[(math.sin(t) * r, y, math.cos(t) * r) for t in (math.tau * i / 14 for i in range(14))] for y, r in ((1.35, 0.08), (2.0, 0.21), (2.5, 0.23), (2.62, 0.19))][::-1], "skin", caps=(True, True))
    side.join(lathe([(2.6, 0.13), (3.04, 0.13), (3.06, 0.18), (3.26, 0.18), (3.28, 0.15), (3.40, 0.15)], 14, "skin"))
    side.join(lathe([(3.40, 0.15), (3.40, 0.09), (3.2, 0.09), (3.2, 0.0)], 14, "gap"))
    shape = Shape()
    for x in (0.82, -0.82):
        shape.join(side, moved(x, 0, -2.14))
    return shape


def belly():
    rows = [(r, math.sqrt((BALL + 0.09) ** 2 - r * r)) for r in (0.70, 0.95, 1.2, 1.45, 1.66)] + [(1.71, 2.48)]
    shape = Shape().join(lathe([(z, r) for r, z in rows][::-1], 40, "belly"), kit.turned(-90, "X"))
    port = lathe([(3.0, 0.72), (3.17, 0.72), (3.20, 0.68), (3.20, 0.60), (3.13, 0.57), (3.13, 0.46), (3.18, 0.42), (3.20, 0.0)], 32, "belly")
    return shape.join(port, kit.turned(-90, "X"))


def wrapped(shape):
    (u0, u1), (v0, v1) = SKIN
    for i, (face, material, smooth, uv) in enumerate(shape.faces):
        if material == "skin" and uv is None:
            points = [shape.corners[v] for v in face]
            normal = sum(((a - points[0]).cross(b - points[0]) for a, b in zip(points[1:], points[2:])), Vector())
            axis = max(range(3), key=lambda k: abs(normal[k]))
            u, v = ((1, 2), (0, 2), (1, 0))[axis]
            shape.faces[i] = (face, material, smooth, tuple(((c[u] - u0) / (u1 - u0), (c[v] - v0) / (v1 - v0)) for c in points))
    return shape


def shapes():
    side = wing().join(tieinter.pylon())
    ship = Shape().join(side).join(side, scaled(x=-1))
    for part in (tieinter.shell, tieinter.lid, belly, tieinter.window, tieinter.cabin, tieinter.cap, tieinter.engines, guns, tieinter.fittings):
        ship.join(part())
    return {"tie_fighter": tidy(kit.sheet_uv(wrapped(ship), SHEETS))}


def materials(folder):
    return tieinter.materials(folder, PAINTED)


def assemble(folder, opened=0):
    paint = materials(folder)
    things = {}
    for name, shape in shapes().items():
        things[name] = kit.build(name, shape, paint)
        print(name, "triangles", shape.triangles())
    return things
