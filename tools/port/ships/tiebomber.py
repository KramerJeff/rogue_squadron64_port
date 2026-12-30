import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from mathutils import Vector

import kit
import tieinter
from kit import Shape, bar, block, disc, lathe, loft, moved, scaled, turned
from tiefighter import beam, lump, wrapped
from tieinter import edge, frame, pipe, stud, tidy, wedge

POD, SIDE = 3.1, 4.2
PLANE, THICK, DEEP = 12.42, tieinter.THICK, tieinter.DEEP
FOLD, LEAN, RISE = 3.36, 3.30, 5.40
SPAN = math.hypot(LEAN, RISE)
FAR = Vector((-LEAN, 0, RISE)) / SPAN
OUT = Vector((RISE, 0, LEAN)) / SPAN
MITRE = math.tan(math.atan2(LEAN, RISE) / 2)
NOSE, TOP, STRUT = 10.6, 7.5, 3.73
WAIST = 10.05
BACK = scaled(z=-1)

FLAT = {"mid_out": ((-10.7, 10.7), (-3.5, 3.5)), "mid_in": ((-10.7, 10.7), (-3.5, 3.5)), "slant_out": ((-10.7, 10.7), (-0.2, 6.5)), "slant_in": ((-10.7, 10.7), (-0.2, 6.5)), "cells": ((-10.7, 10.7), (-2.4, 5.0))}
SHEETS = {"dish": ((0, 2), (-2.9, 2.9), (-2.9, 2.9)), "window": ((0, 2), (-2.5, 2.5), (-2.5, 2.5)), "dome": ((0, 2), (-3.2, 3.2), (-3.2, 3.2))}
ALONG = (-3.7, 8.7)
PAINTED = ("cabin_pod", "bomb_pod", "knurl", "dish", "dome", "window", "mid_out", "mid_in", "slant_out", "slant_in", "cells", "rim", "skin")

CLOSE = {
    "cockpit": ((-0.35, 1, 0.45), (3.4, 6.5, 0.2), 9.5), "bombs": ((0.35, 1, 0.45), (-3.6, 6.5, 0.2), 9.5), "deck": ((0.1, -0.55, 1), (1.4, 1.2, 1), 14),
    "stern": ((0.25, -1, 0.4), (0, -3, 0), 15), "side": ((1, 0, 0), (12, 0, 0), 25), "hub": ((1, 0.3, 0.3), (12.5, 3.7, 0), 9), "root": ((-0.55, 0.75, 0.5), (10.8, 4.4, 0), 9),
    "under": ((0.05, 0.12, -1), (0, 1, 0), 24), "middle": ((0.0, 1, 0.55), (0, 4, 0), 7.5),
}


def cell(outer, hole, open_edges, inner=True):
    shape, n = Shape(), len(outer)
    for w in (THICK, -THICK):
        if w < 0 and not inner:
            shape.add([(*p, w) for p in outer], [tuple(range(n))[::-1]], "plate", False)
            continue
        low = w - math.copysign(DEEP, w)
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


def plated(shape, outside, inside):
    for i, (face, material, smooth, uv) in enumerate(shape.faces):
        if uv is None and material in ("plate", "cells"):
            normal = (shape.corners[face[1]] - shape.corners[face[0]]).cross(shape.corners[face[2]] - shape.corners[face[1]])
            name = "cells" if material == "cells" else outside if normal.z > 0 else inside
            (u0, u1), (v0, v1) = FLAT[name]
            shape.faces[i] = (face, name, smooth, tuple(((shape.corners[v].x - u0) / (u1 - u0), (shape.corners[v].y - v0) / (v1 - v0)) for v in face))
    return shape


def lumps(rows):
    shape = Shape()
    for u0, v0, u1, v1, up, tall in rows:
        shape.join(lump((u0, v0), (u1, v1), up, tall, 0.018))
    return shape


UPWARD = frame(((0, 1, 0), (-1, 0, 0), (0, 0, 1)), (STRUT, 0, 0))


def slant_strut():
    shape = loft([[(at, s, w) for s, w in ((-wide, THICK - 0.05), (-0.42, THICK + 0.17), (0.42, THICK + 0.17), (wide, THICK - 0.05))] for at, wide in ((0.02, 0.84), (SPAN - 1.42, 0.74))], "skin", smooth=False)
    for way in (1, -1):
        shape.join(beam(0.05, SPAN - 1.5, 0.12, 0.12, THICK + 0.15, THICK + 0.23, 0.13 * way, 0)).join(beam(0.05, SPAN - 1.5, 0.08, 0.08, THICK + 0.15, THICK + 0.21, 0.36 * way, 0))
    for at in (1.4, 3.6):
        shape.join(lump((at, -0.09), (at + 0.22, 0.09), THICK + 0.16, 0.1, 0.02))
    return Shape().join(shape, UPWARD)


def slanted():
    high = SPAN
    front = [(STRUT, 0.0), (NOSE, 0.0), (TOP, high), (STRUT, high)]
    rear = [(-NOSE, 0.0), (STRUT, 0.0), (STRUT, high), (-TOP, high)]
    shape = cell(front, [(4.55, 0.50), (8.75, 0.50), (6.72, 4.85), (4.42, 4.85)], (1, 2)).join(cell(rear, [(-8.75, 0.50), (2.88, 0.50), (3.02, 4.85), (-6.72, 4.85)], (2, 3)))
    face = slant_strut()
    for u in (5.6, 1.2, -3.6):
        face.join(lumps([(u - 0.16, 4.98, u + 0.16, 5.12, THICK, 0.05), (u - 0.09, 5.10, u - 0.02, 5.30, THICK, 0.07), (u + 0.05, 5.10, u + 0.12, 5.30, THICK, 0.07)]))
    shape.join(face).join(face, BACK)
    outer = Shape().join(pipe([(-6.4, high - 0.42, THICK), (6.3, high - 0.42, THICK)], 0.07, 4))
    way = Vector((TOP - NOSE, high)).normalized()
    side = Vector((-way.y, way.x))
    for flip in (1, -1):
        a, b = (Vector((NOSE, 0.0)) + way * t + side * 0.46 for t in (0.5, 5.6))
        outer.join(pipe([(a.x * flip, a.y, THICK), (b.x * flip, b.y, THICK)], 0.07, 4))
        for t in (1.3, 4.4):
            c = Vector((NOSE, 0.0)) + way * t + side * 0.46
            outer.join(lump((c.x * flip - 0.1, c.y - 0.1), (c.x * flip + 0.1, c.y + 0.1), THICK, 0.08))
    shape.join(outer)
    plated(shape, "slant_out", "slant_in")
    for corner in shape.corners:
        if abs(corner.y) < 1e-6:
            corner.y -= corner.z * MITRE
    return Shape().join(shape, frame(((0, 1, 0), FAR, OUT), (PLANE, 0, FOLD)))


def hub():
    half = 1.12
    shape = Shape()
    outline = [(STRUT - half, -2.25), (STRUT - 0.62, -FOLD + 0.02), (STRUT + 0.62, -FOLD + 0.02), (STRUT + half, -2.25), (STRUT + half, 2.25), (STRUT + 0.62, FOLD - 0.02), (STRUT - 0.62, FOLD - 0.02), (STRUT - half, 2.25)]
    shape.join(wedge(outline, THICK - DEEP, THICK + 0.18, 0.95))
    shape.join(wedge([(STRUT - 0.86, -1.6), (STRUT - 0.5, -2.2), (STRUT + 0.5, -2.2), (STRUT + 0.86, -1.6), (STRUT + 0.86, 1.6), (STRUT + 0.5, 2.2), (STRUT - 0.5, 2.2), (STRUT - 0.86, 1.6)], THICK + 0.16, THICK + 0.22, 0.97))
    wheel = lathe([(0.0, 0.62), (0.05, 0.62), (0.05, 0.76), (0.0, 0.76)][::-1], 24, "skin")
    for i in range(6):
        wheel.join(block((-0.05, 0.0, 0.14), (0.05, 0.05, 0.62), "skin"), turned(60 * i))
    wheel.join(lathe([(0.07, 0.0), (0.07, 0.12), (0.0, 0.17)][::-1], 12, "skin"))
    shape.join(wheel, moved(STRUT, 0, THICK + 0.215) @ turned(90, "X"))
    for way in (1, -1):
        shape.join(disc(0, 0.09, 10, "gap"), moved(STRUT, 1.85 * way, THICK + 0.232) @ turned(90, "X"))
        shape.join(lumps([(STRUT - 0.3, 2.0 * way - 0.03, STRUT + 0.3, 2.0 * way + 0.03, THICK + 0.21, 0.03)]))
        for v in (-1.95, -1.55, -0.55, 0.05, 0.65, 1.35, 1.8):
            shape.join(lump((STRUT + way * 1.12 - 0.12, v), (STRUT + way * 1.12 + 0.12, v + 0.26), THICK - 0.02, 0.13, 0.02))
    return shape


def cannon():
    shape = lumps([(0.0, -0.55, 0.42, 0.55, 0.0, 0.32), (-0.35, -0.32, 0.1, 0.32, 0.0, 0.42), (0.35, -0.2, 0.75, 0.2, 0.0, 0.25), (0.02, 0.55, 0.32, 0.85, 0.0, 0.18), (0.02, -0.85, 0.32, -0.55, 0.0, 0.18)])
    gun = lathe([(-0.2, 0.0), (-0.2, 0.18), (0.55, 0.18), (0.57, 0.14), (1.15, 0.14), (1.17, 0.09), (1.55, 0.09), (1.57, 0.12), (1.7, 0.12), (1.7, 0.0)], 10, "skin")
    way = Vector((-0.72, 0, 0.69)).normalized()
    return shape.join(gun, frame((Vector((0, 1, 0)).cross(way) * -1, way, Vector((0, 1, 0)).cross(way).cross(way) * -1), (0.1, 0, 0.35)))


def inside():
    shape = Shape()
    for way in (1, -1):
        for start, count in ((-8.6, 26), (5.6, 9)):
            for i in range(count):
                u = start + i * 0.36
                shape.join(lump((u, 2.93 * way - 0.09), (u + 0.19, 2.93 * way + 0.09), THICK, 0.05, 0.03))
        shape.join(pipe([(-8.9, 2.5 * way, THICK), (0.6, 2.5 * way, THICK)], 0.07, 4))
    shape.join(cannon(), moved(6.3, 0, THICK)).join(Shape().join(cannon(), scaled(x=-1)), moved(1.05, 0, THICK))
    shape.join(lumps([
        (7.3, 0.5, 8.9, 0.62, THICK, 0.06), (7.3, -0.62, 8.9, -0.5, THICK, 0.06), (7.6, 1.2, 8.5, 1.75, THICK, 0.07), (7.6, -1.75, 8.5, -1.2, THICK, 0.07), (6.9, 1.2, 7.3, 1.9, THICK, 0.12), (6.9, -1.9, 7.3, -1.2, THICK, 0.12),
        (-1.8, 0.9, -0.4, 1.9, THICK, 0.06), (-1.8, -1.9, -0.4, -0.9, THICK, 0.06), (-4.6, 0.7, -2.2, 1.9, THICK, 0.05), (-4.6, -1.9, -2.2, -0.7, THICK, 0.05), (-7.9, -1.6, -5.2, 1.6, THICK, 0.05), (-2.6, -0.3, -0.6, 0.3, THICK, 0.09),
    ]))
    for v in (-1.2, 1.2):
        shape.join(pipe([(-7.6, v, THICK + 0.05), (-5.5, v, THICK + 0.05)], 0.09, 4))
    return shape


def middle():
    shape = cell([(STRUT, -FOLD), (NOSE, -FOLD), (NOSE, FOLD), (STRUT, FOLD)], [(4.75, -2.2), (9.15, -2.2), (9.15, 2.2), (4.75, 2.2)], (1,), False)
    shape.join(cell([(-NOSE, -FOLD), (STRUT, -FOLD), (STRUT, FOLD), (-NOSE, FOLD)], [(-9.15, -2.2), (2.66, -2.2), (2.66, 2.2), (-9.15, 2.2)], (3,), False))
    shape.join(hub()).join(inside(), BACK)
    for way in (1, -1):
        shape.join(pipe([(9.9 * way, -2.7, THICK), (9.9 * way, 2.7, THICK)], 0.07, 4)).join(lumps([(9.9 * way - 0.12, 1.3, 9.9 * way + 0.12, 1.75, THICK, 0.08)]))
        shape.join(lumps([(u, 2.72 * way - 0.06, u + long, 2.72 * way + 0.06, THICK, 0.05) for u, long in ((-7.4, 0.7), (-1.6, 1.2), (0.9, 0.3), (6.6, 0.6))]))
    plated(shape, "mid_out", "mid_in")
    for corner in shape.corners:
        if abs(abs(corner.y) - FOLD) < 1e-6:
            corner.y += math.copysign(corner.z * MITRE, corner.y)
    return Shape().join(shape, frame(((0, 1, 0), (0, 0, 1), (1, 0, 0)), (PLANE, 0, 0)))


def root():
    along = turned(-90, "Z")
    shape = Shape().join(lathe([(WAIST - 0.08, 1.50), (10.2, 1.62), (10.75, 1.68), (10.77, 1.74), (11.3, 1.98), (11.32, 2.05), (11.9, 2.52), (12.3, 2.95)], 28, "skin"), moved(0, STRUT, 0) @ along)
    for i in range(12):
        angle = 30 * i + 15
        if i % 3 == 1:
            continue
        spot = frame(((1, 0, 0), (0, math.cos(math.radians(angle)), math.sin(math.radians(angle))), (0, -math.sin(math.radians(angle)), math.cos(math.radians(angle)))), (0, STRUT, 0))
        shape.join(block((10.85, -0.2, 1.6), (11.28, 0.2, 2.03), "skin"), spot).join(block((10.4, -0.13, 1.5), (10.66, 0.13, 1.75), "skin"), spot)
    for way in (1, -1):
        strap = loft([[(x, STRUT + s, z * way) for s, z in ((-w, r - 0.3), (-w * 0.55, r), (w * 0.55, r), (w, r - 0.3))] for x, w, r in ((10.15, 0.52, 1.72), (11.1, 0.62, 2.12), (12.1, 0.78, 3.10))], "skin", smooth=False)
        shape.join(strap)
        for s in (-0.14, 0.14):
            shape.join(bar((10.2, STRUT + s, 1.74 * way), (11.1, STRUT + s, 2.14 * way), 0.08, "skin")).join(bar((11.1, STRUT + s, 2.14 * way), (12.05, STRUT + s, 3.08 * way), 0.08, "skin"))
    return shape


def pane(points, width, inside_point):
    return kit.pane(points, width, "skin", "trim", 0.16, inside_point)


def pylon():
    near, far = SIDE + 2.2, WAIST
    shape = Shape()
    core = (near, STRUT, 0)
    half = Shape()
    front, slope, top, high, mid = 1.38, 1.18, 0.66, 1.52, 0.64
    y0 = STRUT
    x1, x2, x3 = SIDE + 3.05, 8.62, far
    half.add([(near, y0 + front, -mid), (far, y0 + front, -mid), (far, y0 + front, mid), (near, y0 + front, mid)], [(3, 2, 1, 0)], "skin", False)
    half.join(pane([(x1, y0 + front + 0.02, -0.52), (8.15 + 1.2, y0 + front + 0.02, -0.52), (9.35, y0 + front + 0.02, 0.52), (x1, y0 + front + 0.02, 0.52)], 0.15, core))
    half.join(pane([(9.5, y0 + front + 0.02, -0.52), (9.95, y0 + front + 0.02, -0.52), (9.95, y0 + front + 0.02, 0.52), (9.5, y0 + front + 0.02, 0.52)], 0.09, core))
    for way in (1, -1):
        low = [(near, y0 + front, mid * way), (far, y0 + front, mid * way), (far, y0 + slope, (mid + 0.16) * way), (near, y0 + slope, (mid + 0.16) * way)]
        half.add(low, [(0, 1, 2, 3)[::-1] if way > 0 else (0, 1, 2, 3)], "skin", False)
        for a, b in ((near, x2), (x2, far)):
            half.join(pane([(a, y0 + slope, (mid + 0.16) * way), (b, y0 + slope, (mid + 0.16) * way), (b, y0 + top, high * way), (a, y0 + top, high * way)], 0.1, core))
    shape.join(half).join(half, moved(0, 2 * y0, 0) @ scaled(y=-1))
    for way in (1, -1):
        shape.join(loft([[(x, y0 + s, z * way) for s, z in ((-w, 1.3), (w, 1.3), (w, t - 0.05), (w - 0.05, t), (-w + 0.05, t), (-w, t - 0.05))] for x, w, t in ((SIDE + 1.6, 0.86, 2.86), (far, 0.68, 1.56))], "skin", smooth=False))
    return shape


def strake():
    shape = loft([[(x, y, z) for x, y in ((SIDE + 2.9, 2.6), (SIDE + 3.62, 2.6), (SIDE + 3.62, -2.75), (SIDE + 3.50, -3.15), (SIDE + 3.2, -3.35), (SIDE + 2.9, -3.35))] for z in (-0.5, 0.5)], "skin", smooth=False)
    for way in (1, -1):
        shape.join(block((SIDE + 3.2, -2.6, 0.47), (SIDE + 3.5, 2.4, 0.56), "skin"), scaled(z=way)).join(block((SIDE + 3.29, -2.45, 0.5), (SIDE + 3.41, 2.4, 0.585), "trim"), scaled(z=way))
    return shape


def on_pod(angle, y, lift=0.0):
    c, s = math.cos(math.radians(angle)), math.sin(math.radians(angle))
    return frame(((c, 0, -s), (0, 1, 0), (s, 0, c)), (s * (POD + lift), y, c * (POD + lift)))


RIBS = (1.95, 5.45)


def tube(name, front):
    first, last = RIBS
    rows = [(ALONG[0], POD - 0.06), (ALONG[0] + 0.06, POD), (first, POD)]
    count = 8
    step = (last - first) / count
    for i in range(count):
        at = first + i * step
        rows += [(at + step * 0.15, POD + 0.01), (at + step * 0.35, POD + 0.075), (at + step * 0.75, POD + 0.075), (at + step * 0.95, POD + 0.01)]
    return lathe(rows + front, 36, name, ALONG)


def rear():
    shape = lathe([(-4.5, 2.90), (-4.42, 2.96), (-3.72, 3.02), (-3.70, 3.06)], 40, "knurl", (-4.6, -3.6))
    shape.join(lathe([(-3.55, 2.30), (-3.6, 2.62), (-4.5, 2.78), (-4.56, 2.84), (-4.5, 2.90)], 40, "dish")).join(lathe([(-4.42, 0.26), (-3.55, 2.30)], 40, "dish", smooth=True))
    shape.join(disc(-4.42, 0.28, 12, "dish", False)).join(lathe([(-4.78, 0.0), (-4.78, 0.13), (-4.3, 0.13)], 10, "skin"))
    for x in (-0.38, 0.38):
        shape.join(lathe([(-4.62, 0.17), (-4.2, 0.17)], 10, "skin"), moved(x, 0, 0)).join(lathe([(-4.98, 0.0), (-4.96, 0.07), (-4.88, 0.12), (-4.70, 0.13), (-4.70, 0.16), (-4.62, 0.16)], 10, "burn"), moved(x, 0, 0))
    return shape


def deck(knob):
    shape = Shape()
    top = 3.22
    shape.join(loft([[(u, v, w) for u, w in ((-1.78, 2.45), (-1.70, top - 0.05), (-1.62, top), (1.62, top), (1.70, top - 0.05), (1.78, 2.45))] for v in (5.95, -2.75)], "skin", smooth=False))
    shape.join(loft([[(u, v, w) for u, w in ((-1.5, 3.0), (-1.5, top + 0.04), (1.5, top + 0.04), (1.5, 3.0))] for v in (5.6, -2.5)], "skin", smooth=False))
    high = top + 0.04
    shape.join(loft([[(-0.62, v, high - 0.03), (-0.5, v + a, high + t), (0.5, v + a, high + t), (0.62, v, high - 0.03)] for v, a, t in ((3.2, -0.22, 0.34), (0.95, 0.0, 0.34))], "skin", smooth=False))
    for u in (-0.36, -0.12, 0.12, 0.36):
        shape.join(lump((u - 0.05, 3.02), (u + 0.05, 3.28), high, 0.24, 0.02))
    shape.join(lumps([(-0.62, -0.55, -0.42, 0.98, high, 0.3), (0.42, -0.55, 0.62, 0.98, high, 0.3), (-0.42, 0.62, 0.42, 0.72, high, 0.26), (-0.42, -0.5, 0.42, -0.38, high, 0.26)]))
    shape.join(block((-0.42, -0.4, high - 0.02), (0.42, 0.95, high + 0.05), "trim"))
    shape.join(lumps([(-0.22, -0.15, 0.22, 0.4, high + 0.04, 0.2), (-0.36, 0.08, 0.36, 0.2, high + 0.04, 0.14), (-0.1, -0.3, 0.1, 0.52, high + 0.04, 0.12)])).join(stud(0, 0.14, 0.1, high + 0.23, 0.05, 8))
    shape.join(lumps([(-0.55, -2.35, 0.55, -0.55, high, 0.2), (-0.26, -3.15, 0.26, -0.8, high - 0.12, 0.42)])).join(block((-0.12, -2.9, high + 0.1), (0.12, -1.0, high + 0.32), "trim"))
    shape.join(lumps([(-0.1, -2.2, 0.1, -1.7, high + 0.25, 0.12)]))
    for way in (1, -1):
        for v in (0.72, -0.62, 2.05):
            if v < 2:
                shape.add([(0.6 * way, v - 0.06, high), (1.12 * way, v - 0.06, high), (0.6 * way, v - 0.06, high + 0.28), (0.6 * way, v + 0.06, high), (1.12 * way, v + 0.06, high), (0.6 * way, v + 0.06, high + 0.28)],
                          [f if way > 0 else f[::-1] for f in ((0, 1, 2), (3, 5, 4), (1, 4, 5, 2))], "skin", False)
        shape.join(lumps([(1.02 * way - 0.1, -2.15, 1.02 * way + 0.1, -0.85, high, 0.08), (1.02 * way - 0.1, -0.45, 1.02 * way + 0.1, 0.45, high, 0.08)]))
        for v in (5.3, 4.2, 3.2, 2.3, 1.2, 0.1, -0.9, -1.8, -2.55):
            shape.join(block((1.52, v - 0.07, top - 0.16), (1.90, v + 0.07, top + 0.07), "skin"), scaled(x=way))
        for v in (4.55, 1.75, -1.35):
            shape.join(lumps([(1.32 * way - 0.12, v - 0.06, 1.32 * way + 0.12, v + 0.06, high, 0.1)]))
        shape.join(bar((0.32 * way, 5.7, high + 0.05), (0.32 * way, 6.08, high - 0.02), 0.2, "skin", 8, smooth=True)).join(lumps([(0.26 * way - 0.05, 4.75, 0.26 * way + 0.05, 5.15, high, 0.1)]))
        shape.join(stud(1.62 * way, 5.85, 0.12, top, 0.09, 8))
    shape.join(lumps([(-0.46, 4.65, 0.46, 4.78, high, 0.09), (-0.9, 3.75, -0.78, 4.05, high, 0.1), (0.72, 3.6, 0.84, 3.95, high, 0.1)]))
    if knob:
        shape.join(lumps([(-1.28, 2.1, -0.76, 2.62, high, 0.16)])).join(stud(-1.02, 2.36, 0.17, high + 0.14, 0.2, 12)).join(bar((-0.7, 2.7, high + 0.1), (-0.7, 1.9, high + 0.1), 0.1, "skin"))
    return shape


def brackets(angle):
    shape = Shape()
    for flip in (1, -1):
        place = on_pod(angle * flip, 0, 0.08)
        shape.join(pipe([(-0.7 * flip, 5.4, 0), (-0.25 * flip, 5.1, 0.05), (-0.25 * flip, 4.2, 0.05), (0.15 * flip, 3.9, 0.02), (-0.1 * flip, 3.4, 0.05), (-0.1 * flip, 2.4, 0.05), (-0.6 * flip, 2.05, 0)], 0.13, 5), place)
    return shape


SPOKE = [22.5 * 2 * i for i in range(8)]


def cockpit():
    front = [(RIBS[1] + 0.12, POD), (6.1, 3.09), (6.7, 3.04), (7.3, 2.94), (7.8, 2.80), (8.2, 2.65), (8.58, 2.46)]
    shape = tube("cabin_pod", front).join(rear()).join(deck(True)).join(deck(False), BACK)
    shape.join(brackets(52)).join(brackets(52), BACK)
    shape.join(lathe([(8.56, 2.46), (8.84, 2.44), (8.93, 2.38), (8.94, 2.26), (8.84, 2.17), (8.5, 2.16)], 44, "window"))
    shape.join(lathe([(8.55, 2.18), (6.9, 2.18), (6.2, 1.9), (5.8, 1.1), (5.7, 0.0)], 24, "cup"))
    shape.join(disc(5.76, 0.8, 20, "panel"))
    turns = [math.radians(a) for a in SPOKE]
    ring = [Vector((math.sin(t) * 2.2, 8.72, math.cos(t) * 2.2)) for t in turns]
    inner = [Vector((math.sin(t) * 1.09, 9.0, math.cos(t) * 1.09)) for t in turns]
    for i in range(8):
        shape.join(bar(ring[i], inner[i], 0.15, "skin")).join(bar(inner[i - 1], inner[i], 0.16, "skin"))
    return shape


def claw():
    shape = lumps([(-0.42, -0.34, 0.12, 0.34, 0.0, 0.10)])
    shape.join(block((-0.36, -0.1, 0.04), (0.42, 0.1, 0.18), "dark"))
    hook = [(0.38, 0.12), (0.62, 0.20), (0.74, 0.40), (0.62, 0.58), (0.44, 0.60)]
    for a, b in zip(hook, hook[1:]):
        shape.join(bar((a[0], 0, a[1]), (b[0], 0, b[1]), 0.17, "dark"))
    return shape


def dome_y(radius):
    return 6.62 + 1.95 * math.sqrt(max(0.0, 1 - (radius / 3.06) ** 2))


def ordnance():
    front = [(RIBS[1] + 0.12, POD), (6.55, POD), (6.62, 3.06)]
    shape = tube("bomb_pod", front).join(rear())
    n, points = 48, [Vector((math.sin(math.radians(60 * i)), math.cos(math.radians(60 * i)))) * 1.02 for i in range(6)]
    hexagon = [points[i // 8].lerp(points[(i // 8 + 1) % 6], (i % 8) / 8) for i in range(n)]
    rings = [[(math.sin(math.tau * i / n) * r, dome_y(r), math.cos(math.tau * i / n) * r) for i in range(n)] for r in (3.06, 3.03, 2.95, 2.78, 2.5, 2.05, 1.55)]
    rings.append([(p.x, dome_y(p.length), p.y) for p in hexagon])
    corners = [c for ring in rings for c in ring]
    shape.add(corners, [(r * n + i, r * n + (i + 1) % n, (r + 1) * n + (i + 1) % n, (r + 1) * n + i) for r in range(len(rings) - 1) for i in range(n)], "dome")
    lip = [(p.x, dome_y(p.length), p.y) for p in points]
    deep = [(p.x, 7.2, p.y) for p in points]
    shape.add(lip + deep, [(i, (i + 1) % 6, 6 + (i + 1) % 6, 6 + i) for i in range(6)], "trim", False).add(deep, [tuple(range(6))], "pit", False)
    for a in (14, 62, 107, 160, 200, 253, 298, 346):
        rows = []
        for r, wide, lift in ((2.88, 0.36, 0.02), (2.80, 0.35, 0.10), (2.15, 0.27, 0.10), (2.05, 0.26, 0.02)):
            rows.append([(-wide, dome_y(r) - 0.06, r), (-wide, dome_y(r) + lift, r), (wide, dome_y(r) + lift, r), (wide, dome_y(r) - 0.06, r)])
        shape.join(loft(rows, "skin", smooth=False), turned(a))
    for a in (30, 90, 150, 210, 270, 330):
        clamp = Shape().join(block((-0.3, 6.38, -0.06), (0.3, 6.80, 0.10), "dark")).join(block((-0.16, 5.95, -0.02), (0.16, 6.5, 0.13), "dark")).join(block((-0.09, 6.1, 0.12), (0.09, 6.6, 0.17), "dark"))
        shape.join(clamp, on_pod(a, 0))
    for way in (1, -1):
        out = Vector((0.55, 0.83, 0)).normalized()
        place = frame((Vector((out.y, -out.x, 0)), Vector((0, 0, 1)), Vector((out.x, out.y, 0))), (1.28, dome_y(1.28) - 0.02, 0))
        grab = Shape().join(claw(), place)
        shape.join(grab, scaled(x=way))
    ridge = on_pod(28, 0)
    shape.join(lumps([(-0.13, -2.4, 0.13, 5.5, 0.0, 0.14), (-0.07, -2.3, 0.07, 5.4, 0.13, 0.05)]), ridge)
    for v in (5.45, 3.9, 0.4, -1.7):
        shape.join(stud(0.05, v, 0.12, 0.12, 0.10, 8), ridge)
    shape.join(lumps([(-0.3, -2.55, 0.25, -2.05, 0.0, 0.17), (-0.32, -1.25, -0.1, -0.7, 0.0, 0.14)]), ridge)
    for a, count, wide in ((-3, 5, 0.75), (47, 5, 0.42)):
        for i in range(count):
            slat = lump((-wide, 3.05 + i * 0.42), (wide, 3.33 + i * 0.42), 0.0, 0.14, 0.05)
            for corner in slat.corners:
                turn = corner.x / POD
                corner.x, corner.z = math.sin(turn) * (POD + corner.z), math.cos(turn) * (POD + corner.z) - POD
            shape.join(slat, on_pod(a, 0, 0.02))
    under = on_pod(205, 0)
    shape.join(lumps([(-0.5, 4.75, 0.5, 5.5, 0.05, 0.16), (-0.32, 3.7, 0.2, 4.75, 0.05, 0.22), (-0.62, 3.1, 0.55, 3.75, 0.05, 0.14), (-0.95, 2.95, -0.45, 3.45, 0.05, 0.2), (0.35, 3.6, 0.85, 4.05, 0.05, 0.2)]), under)
    return shape.join(brackets(118))


def chute():
    x, y = -3.53, 4.74
    shape = loft([[(x + dx - 0.3, y - 0.85, z), (x + dx + 0.3, y - 0.85, z), (x + dx + 0.3, y + 0.55, z), (x + dx - 0.3, y + 0.55, z)] for dx, z in ((-0.62, -2.75), (0.0, -4.12))], "skin", smooth=False)
    for way in (0.57, -0.87):
        shape.join(bar((x - 0.5, y + way, -2.95), (x + 0.1, y + way, -4.1), 0.12, "skin"))
    outline = [(-0.95, -4.02), (0.95, -4.02), (0.95, -4.42), (0.62, -4.82), (0.62, -5.32), (0.42, -5.72), (-0.42, -5.72), (-0.62, -5.32), (-0.62, -4.82), (-0.95, -4.42)]
    for y0, y1 in ((0.62, 0.95), (-0.95, -0.62)):
        shape.join(loft([[(x + u, y + v, z) for u, z in outline] for v in (y0, y1)], "skin", smooth=False))
    shape.join(block((x - 0.6, y - 0.7, -4.55), (x + 0.6, y + 0.7, -4.02), "skin")).join(block((x - 0.62, y - 0.7, -5.5), (x - 0.42, y + 0.7, -4.4), "skin")).join(block((x + 0.42, y - 0.7, -5.5), (x + 0.62, y + 0.7, -4.4), "skin"))
    shape.add([(x - 0.42, y - 0.62, -5.0), (x + 0.42, y - 0.62, -5.0), (x + 0.42, y + 0.62, -5.0), (x - 0.42, y + 0.62, -5.0)], [(0, 3, 2, 1)], "pit", False)
    for way in (1, -1):
        for u in (-0.34, 0.34):
            shape.join(block((x + u - 0.12, 0.93, -5.3), (x + u + 0.12, 1.02, -4.3), "skin"), moved(0, y, 0) @ scaled(y=way))
        for i in range(7):
            shape.join(block((x - 0.16, 0.93, -5.4 + i * 0.17), (x + 0.16, 0.99, -5.31 + i * 0.17), "skin"), moved(0, y, 0) @ scaled(y=way))
        for i in range(4):
            shape.join(block((0.6, y - 0.5 + i * 0.28, -5.25), (0.7, y - 0.36 + i * 0.28, -4.6), "skin"), moved(x, 0, 0) @ scaled(x=way))
    return shape


def bridge():
    y0, y1, top = 2.15, 5.15, 1.98
    shape = Shape().join(block((-1.75, y0, -1.7), (1.75, y1, top), "skin"))
    face = Shape()
    face.join(lumps([(-1.42, y0 + 0.1, 1.42, y1 - 0.1, top, 0.08)]))
    for way in (1, -1):
        face.join(lumps([(1.0 * way - 0.26, 2.5, 1.0 * way + 0.26, 4.85, top + 0.07, 0.05)]))
        for i in range(11):
            face.join(lump((1.0 * way - 0.17, 2.62 + i * 0.2), (1.0 * way + 0.17, 2.73 + i * 0.2), top + 0.11, 0.06, 0.02))
        for i in range(8):
            face.join(lump((0.42 * way - 0.06, 2.75 + i * 0.22), (0.42 * way + 0.06, 2.89 + i * 0.22), top + 0.07, 0.13, 0.02))
        for v in (2.42, 4.88):
            face.join(block((1.32 * way - 0.16, v - 0.1, top + 0.06), (1.32 * way + 0.16, v + 0.1, top + 0.13), "dark"))
        face.join(block((0.72 * way - 0.68, y0 - 0.1, top - 0.1), (0.72 * way + 0.68, y0 + 0.14, top + 0.16), "skin", 0.04))
    face.join(lumps([(-0.27, 3.15, 0.27, 3.95, top + 0.07, 0.05)]))
    for i in range(4):
        face.join(lump((-0.22, 3.21 + i * 0.18), (0.22, 3.30 + i * 0.18), top + 0.11, 0.04, 0.012))
    shape.join(face)
    front = Shape()
    front.join(lumps([
        (-0.62, -1.95, 0.78, 1.5, 0.0, 0.18), (-1.4, 1.55, 1.4, 1.95, 0.0, 0.12), (-1.2, -0.2, -0.75, 0.6, 0.0, 0.2), (-1.25, 0.75, -0.8, 1.25, 0.0, 0.14), (1.0, 0.3, 1.3, 1.35, 0.0, 0.22), (0.95, -0.85, 1.35, 0.1, 0.0, 0.16),
        (-0.1, -0.55, 0.62, 0.35, 0.17, 0.22), (0.0, -0.5, 0.3, -0.05, 0.38, 0.12), (-0.5, -0.25, -0.18, 0.35, 0.17, 0.12), (-0.5, 0.6, -0.1, 1.05, 0.17, 0.10), (0.12, -1.0, 0.6, -0.65, 0.17, 0.10), (-1.3, -1.25, -0.75, -0.35, 0.0, 0.14),
    ]))
    for u in (-0.55, 0.45):
        front.join(loft([[(u + s, v, w) for s in (-0.16, 0.16) for v, w in (((2.12, 0.0), (2.12, 0.28)) if s < 0 else ((2.12, 0.28), (2.12, 0.0)))], [(u + s, 1.55, w) for s in (-0.16, 0.16) for w in ((0.1, 0.44) if s < 0 else (0.44, 0.1))], [(u + s * 0.8, 1.02, w) for s in (-0.16, 0.16) for w in ((0.1, 0.32) if s < 0 else (0.32, 0.1))]], "skin", smooth=False))
        front.join(stud(u, 1.18, 0.07, 0.36, 0.05, 8))
    for v in (-0.35, 0.1):
        front.join(bar((0.6, v, 0.3), (0.92, v, 0.3), 0.2, "skin", 8, smooth=True))
    front.join(disc(0, 0.1, 10, "gap"), moved(0.1, -1.45, 0.185) @ turned(90, "X")).join(disc(0, 0.07, 8, "gap"), moved(0.1, -0.82, 0.275) @ turned(90, "X"))
    shape.join(front, frame(((-1, 0, 0), (0, 0, 1), (0, 1, 0)), (0, y1, 0)))
    for way in (1, -1):
        leg = loft([[(x, y, z) for x, z in ((0.92, -1.5), (1.72, -1.5), (1.66, -2.3), (1.0, -2.45))] for y in (y0 + 0.1, y1 + 0.18)], "skin", smooth=False)
        shape.join(leg, scaled(x=way)).join(block((1.1, y1 + 0.16, -2.2), (1.55, y1 + 0.28, -1.7), "skin", 0.0), scaled(x=way))
        shape.join(bar((1.0, y1 - 0.05, -2.35), (0.62, y1 - 0.05, -2.92), 0.16, "skin"), scaled(x=way))
    shape.join(bar((-0.66, y1 - 0.05, -2.92), (0.66, y1 - 0.05, -2.92), 0.16, "skin")).join(block((-0.95, y0 + 0.2, -2.2), (0.95, y1 - 0.05, -1.6), "skin"))
    for i in range(3):
        shape.join(bar((-1.4, y0 - 0.02, 1.55 - i * 0.2), (1.4, y0 - 0.02, 1.55 - i * 0.2), 0.12, "skin"))
    return shape


def shapes():
    arm = wing().join(root()).join(pylon()).join(strake())
    ship = Shape().join(arm).join(arm, scaled(x=-1))
    for part, side in ((cockpit(), SIDE), (ordnance(), -SIDE)):
        ship.join(kit.sheet_uv(wrapped(part), SHEETS), moved(side, 0, 0))
    ship.join(bridge()).join(chute())
    return {"tie_bomber": tidy(wrapped(ship))}


def wing():
    side = slanted()
    return Shape().join(side).join(side, BACK).join(middle())


def materials(folder):
    made = tieinter.materials(folder, PAINTED)
    made["cup"] = kit.plain("cup", (0.17, 0.175, 0.175), 0.8)
    made["burn"] = kit.plain("lamp", (0.20, 0.008, 0.014), 0.3, glow=0.08, coat=0.5)
    return made


def assemble(folder, opened=0):
    paint = materials(folder)
    things = {}
    for name, shape in shapes().items():
        things[name] = kit.build(name, shape, paint)
        print(name, "triangles", shape.triangles())
    return things
