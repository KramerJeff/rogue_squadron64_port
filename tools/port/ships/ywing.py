import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from mathutils import Vector
from mathutils.bvhtree import BVHTree

import kit
from kit import Shape, ball, bar, block, disc, lathe, loft, moved, pane, scaled, turned

ENGINE = (9.45, -0.23)
ROUND = 2.02
LONG = (-13.0, 5.0)

SHEETS = {
    "top": ((1, 0), (9.0, 22.0), (-4.6, 4.6)),
    "bottom": ((1, 0), (9.0, 22.0), (-4.6, 4.6)),
    "side": ((1, 2), (9.0, 22.0), (-2.3, 1.7)),
    "hood_top": ((1, 0), (9.0, 19.0), (-2.0, 2.0)),
    "hood_side": ((1, 2), (9.0, 19.0), (0.4, 2.4)),
    "works_top": ((1, 0), (-9.8, 10.4), (-8.5, 8.5)),
    "deck": ((1, 0), (-9.8, 10.4), (-8.5, 8.5)),
    "works_under": ((1, 0), (-9.8, 10.4), (-8.5, 8.5)),
    "works_side": ((1, 2), (-9.8, 10.6), (-3.0, 2.4)),
    "stern": ((0, 2), (-3.2, 3.2), (-3.0, 2.4)),
}
WRAPPED = {"nacelle": LONG, "nozzle": LONG, "vectral": (-23.2, -20.7)}
BANDS = ("machine", "pipe", "copper", "olive", "strut", "turret", "handle", "tank", "vane", "nozzle_fin")
RUN = (-30.0, 24.0)
PAINTED = tuple(SHEETS) + tuple(WRAPPED) + ("fittings",)

CLOSE = {
    "cockpit": ((-0.75, 0.85, 0.75), (0, 14, 0.6), 14), "neck": ((-0.55, -0.35, 0.8), (0, 5, 0.8), 11), "machinery": ((0.35, -0.75, 0.9), (0, -4, 1), 13),
    "engine": ((-0.9, 0.55, 0.35), (-9.5, -2.5, 0), 15), "stern": ((0.4, -1, 0.35), (0, -8, -0.3), 11), "ring": ((-0.6, -0.8, 0.3), (-9.5, -18, 0), 13),
    "turret": ((-0.8, 0.5, 0.5), (0, 11.5, 2.2), 6), "nose": ((-0.45, 1, 0.1), (0, 21, -0.4), 9), "under": ((-0.7, 0.4, -0.7), (0, 0, -1), 22),
}


def around(radius, sides):
    for limit, most in ((0.10, 5), (0.19, 6), (0.27, 8), (0.36, 10), (0.55, 12)):
        if radius < limit:
            return min(sides, most)
    return sides


def pipe(points, radius, material, sides=6, bend=0.3, steps=2):
    sides = 9 if radius >= 0.1 else around(radius, sides)
    steps = 1 if radius < 0.055 else steps
    points = [Vector(p) for p in points]
    path = [points[0]]
    for before, corner, after in zip(points, points[1:], points[2:]):
        a, b = before - corner, after - corner
        first = corner + a.normalized() * min(bend, a.length * 0.45)
        last = corner + b.normalized() * min(bend, b.length * 0.45)
        for i in range(steps + 1):
            t = i / steps
            path.append(first * (1 - t) ** 2 + corner * 2 * t * (1 - t) + last * t ** 2)
    path.append(points[-1])
    way = (path[1] - path[0]).normalized()
    side = way.cross(Vector((0, 0, 1)) if abs(way.z) < 0.9 else Vector((1, 0, 0))).normalized()
    rings = []
    for i, place in enumerate(path):
        way = (path[min(i + 1, len(path) - 1)] - path[max(i - 1, 0)]).normalized()
        side = (side - way * side.dot(way)).normalized()
        up = side.cross(way)
        rings.append([place + (side * math.cos(t) + up * math.sin(t)) * radius for t in (math.tau * k / sides for k in range(sides))])
    corners = [c for ring in rings for c in ring]
    faces = [(r * sides + k, (r + 1) * sides + k, (r + 1) * sides + (k + 1) % sides, r * sides + (k + 1) % sides) for r in range(len(rings) - 1) for k in range(sides)]
    faces += [tuple(range(sides)), tuple((len(rings) - 1) * sides + k for k in range(sides))[::-1]]
    a, b, c = (corners[v] for v in faces[0][:3])
    if (b - a).cross(c - b).dot(a - path[0]) < 0:
        faces = [f[::-1] for f in faces]
    return Shape().add(corners, faces, material)


FACING = {"y": turned(0), "-y": turned(180, "Z"), "z": turned(90, "X"), "-z": turned(-90, "X"), "x": turned(-90, "Z"), "-x": turned(90, "Z")}


def can(place, way, profile, material="works", sides=12):
    sides = around(max(radius for _, radius in profile), sides)
    return Shape().join(lathe(profile, sides, material), moved(*place) @ FACING[way])


def plug(place, way, radius, long, material="works", sides=12, soft=0.04):
    if radius < 0.3:
        return can(place, way, [(0.0, radius), (long, radius), (long, 0.0)], material, sides)
    return can(place, way, [(0.0, radius), (long - soft, radius), (long, radius - soft), (long, 0.0)], material, sides)


def roller(a, b, radius, material="works", sides=12, soft=0.05):
    a, b = Vector(a), Vector(b)
    way = max(range(3), key=lambda i: abs(b[i] - a[i]))
    name = ("-" if b[way] < a[way] else "") + "xyz"[way]
    long = (b - a).length
    if radius < 0.3:
        return can(a, name, [(0.0, 0.0), (0.0, radius), (long, radius), (long, 0.0)], material, sides)
    return can(a, name, [(0.0, 0.0), (0.0, radius - soft), (soft, radius), (long - soft, radius), (long, radius - soft), (long, 0.0)], material, sides)


def both(shape):
    return Shape().join(shape).join(shape, scaled(x=-1))


def along(t):
    return 1.0144 * t + 0.33


def across(v):
    return 0.15 - v


def slab(t0, t1, v0, v1, z0, z1, material="works", cut=0.0):
    return block((across(v1), along(t0), z0), (across(v0), along(t1), z1), material, cut)


def run(points, radius, material="copper", sides=6, bend=0.25, steps=2):
    return pipe([(across(v), along(t), z) for t, v, z in points], radius, material, sides, bend, steps)


def stud(t, v, z, profile, material="works", sides=12):
    return can((across(v), along(t), z), "z", profile, material, sides)


def pot(radius, tall, deep=0.12):
    return [(0.0, radius), (tall, radius), (tall, radius * 0.72), (tall - deep, radius * 0.66), (tall - deep, 0.0)]


def drum_y(t0, t1, v, z, radius, material="works", sides=14, soft=0.05):
    return roller((across(v), along(t0), z), (across(v), along(t1), z), radius, material, sides, soft)


def drum_x(t, v0, v1, z, radius, material="works", sides=12, soft=0.05):
    return roller((across(v1), along(t), z), (across(v0), along(t), z), radius, material, sides, soft)


HEAD = [
    (21.43, 0.50, (0.40, -0.10), (1.00, -0.11), (2.10, -0.15), -0.93, (1.90, -0.96), -0.98),
    (20.70, 0.00, (0.50, 0.10), (1.12, 0.09), (2.33, 0.04), -0.90, (1.90, -1.03), -1.06),
    (18.20, 0.00, (0.78, 0.56), (1.60, 0.52), (2.95, 0.36), -0.74, (2.00, -1.16), -1.21),
    (16.25, 0.00, (1.50, 0.86), (2.25, 0.76), (3.42, 0.55), -0.61, (2.10, -1.26), -1.33),
    (13.50, 0.00, (1.75, 1.10), (2.75, 0.97), (3.95, 0.70), -0.50, (2.30, -1.29), -1.39),
    (10.22, 0.00, (1.53, 1.38), (2.90, 1.18), (4.40, 0.78), -0.37, (2.40, -1.24), -1.36),
    (9.40, 0.00, (1.20, 1.41), (2.60, 1.22), (3.20, 1.05), -0.80, (2.40, -1.24), -1.36),
]


def head_row(y, shear, sill, ridge, edge, low, belly, keel):
    points = [(0.0, sill[1]), sill, ridge, edge, (edge[0] - 0.04, low), belly, (0.0, keel)]
    return [(x, y - shear * (edge[1] - z) / (edge[1] - low), z) for x, z in points]


def head():
    half = Shape()
    rows = [head_row(*row) for row in HEAD]
    names = ("top", "top", "top", "side", "bottom", "bottom")
    for r in range(len(rows) - 1):
        for i, name in enumerate(names):
            if i == 0 and r >= 2:
                continue
            quad = [rows[r][i], rows[r][i + 1], rows[r + 1][i + 1], rows[r + 1][i]]
            if r == 5 and i == 3:
                half.join(cheek(quad))
                continue
            half.add(quad, [(3, 2, 1, 0)], name, False)
    end = rows[-1] + [(0, 9.40, 1.41)]
    half.add(end, facing(end, [(0, 1, 2, 3, 4, 5, 6, 7)], (0, -50, 0)), "machine", False)
    half.join(mouth(rows[0]))
    tub = [rows[r][1] for r in range(2, 7)]
    floor = [(x * 0.92, y, -0.45) for x, y, z in tub]
    seat = (0, 14, 0.8)
    strips = [(i, i + 1, i + 6, i + 5) for i in range(4)]
    half.add(tub + floor, facing(tub + floor, strips, seat), "cabin", False)
    lower = floor + [(0, y, -0.45) for x, y, z in floor]
    half.add(lower, facing(lower, strips, seat), "cabin", False)
    for y, x, z in ((18.20, 0.78, 0.56), (9.52, 1.20, 1.40)):
        wall = [(0, y, -0.45), (x * 0.92, y, -0.45), (x, y, z), (0, y, z)]
        half.add(wall, facing(wall, [(0, 1, 2, 3)], seat), "cabin", False)
    shape = both(half)
    for side in (1, -1):
        shape.join(can((0.96 * side, 20.55, -0.67), "y", GUN, "barrel", 12))
    return shape


def facing(corners, faces, target):
    corners = [Vector(c) for c in corners]
    turned_faces = []
    for face in faces:
        spots = [corners[v] for v in face]
        normal = sum(((b - spots[0]).cross(c - spots[0]) for b, c in zip(spots[1:], spots[2:])), Vector())
        middle = sum(spots, Vector()) / len(spots)
        turned_faces.append(face if normal.dot(Vector(target) - middle) > 0 else face[::-1])
    return turned_faces


def cheek(quad):
    a, b, c, d = (Vector(p) for p in quad)
    out = Vector((0.42, -0.9, 0)).normalized()

    def spot(u, v, deep=0.0):
        return a * (1 - u) * (1 - v) + d * u * (1 - v) + b * (1 - u) * v + c * u * v + out * deep

    shape = Shape()
    rim, hole = 0.09, -0.16
    outer = [spot(u, v) for u, v in ((0, 0), (1, 0), (1, 1), (0, 1))]
    inner = [spot(u, v) for u, v in ((rim, rim), (1 - rim, rim), (1 - rim, 1 - rim), (rim, 1 - rim))]
    deep = [p + out * hole for p in inner]
    strips = [(i, i + 4, (i + 1) % 4 + 4, (i + 1) % 4) for i in range(4)]
    shape.add(outer + inner, facing(outer + inner, strips, spot(0.5, 0.5, 20)), "blue", False)
    shape.add(inner + deep, facing(inner + deep, strips + [(7, 6, 5, 4)], spot(0.5, 0.5)), "machine", False)

    def lump(u0, v0, u1, v1, rise):
        low = [spot(u, v, hole) for u, v in ((u0, v0), (u1, v0), (u1, v1), (u0, v1))]
        lumped = low + [p + out * rise for p in low]
        shape.add(lumped, [face[::-1] for face in facing(lumped, [(4, 7, 6, 5)] + strips, sum(lumped, Vector()) / 8)], "machine", False)

    for spots in ((0.14, 0.14, 0.40, 0.30, 0.10), (0.16, 0.38, 0.27, 0.52, 0.09), (0.31, 0.38, 0.42, 0.52, 0.09), (0.14, 0.60, 0.42, 0.84, 0.07), (0.50, 0.14, 0.56, 0.86, 0.12), (0.64, 0.20, 0.86, 0.32, 0.11), (0.64, 0.66, 0.86, 0.84, 0.09)):
        lump(*spots)
    ring = Shape().join(lathe([(0.0, 0.16), (0.1, 0.16), (0.1, 0.10), (0.04, 0.08), (0.04, 0.0)], 10, "machine"), moved(*spot(0.75, 0.48, hole)) @ turned(180 + math.degrees(math.atan2(out.x, -out.y)), "Z"))
    return shape.join(ring)


def mouth(row):
    ridge, edge, low, belly = (Vector(row[i]) for i in (2, 3, 4, 5))
    top, base = Vector(row[0]), Vector(row[6])
    outer = [top, ridge, edge, low, belly, base]
    inner = [top + Vector((0, 0, -0.10)), Vector((1.0, ridge.y, -0.21)), Vector((1.70, edge.y - 0.02, -0.24)), Vector((1.95, low.y + 0.03, -0.80)), Vector((1.85, belly.y, -0.86)), base + Vector((0, 0, 0.10))]
    n = len(outer)
    strips = [(i, i + 1, n + i + 1, n + i) for i in range(n - 1)]
    shape = Shape().add(outer + inner, facing(outer + inner, strips, (0, 60, 0)), "lip", False)
    deep = [Vector((p.x * 0.97, 20.15, p.z)) for p in inner]
    shape.add(inner + deep, facing(inner + deep, strips, (0, 20.9, -0.55)), "black", False)
    return shape.add(deep, facing(deep, [tuple(range(n))], (0, 60, 0)), "black", False)


GUN = [(0.0, 0.27), (0.12, 0.27)]
for ridge in range(4):
    GUN += [(0.14 + ridge * 0.17, 0.215 - ridge * 0.03), (0.20 + ridge * 0.17, 0.25 - ridge * 0.03)]
GUN += [(0.86, 0.13), (1.25, 0.12), (1.27, 0.09), (1.72, 0.065), (2.25, 0.06), (2.25, 0.035), (2.15, 0.0)]


def slope_ring(points, z):
    return [(x, y, z) for x, y in points] + [(-x, y, z) for x, y in points[::-1] if x > 0]


def chin():
    base = [(0.80, 14.9), (1.60, 12.7), (1.65, 11.0)]
    foot = [(0.62, 13.2), (1.05, 12.4), (1.08, 11.0)]
    shape = loft([slope_ring(base, -1.28), slope_ring(foot, -2.10)], "bottom", smooth=False)
    shape.join(block((-1.15, 9.2, -1.75), (1.15, 11.0, -1.25), "works", 0.0)).join(block((-0.85, 9.9, -1.98), (0.85, 10.9, -1.7), "works"))
    for x in (-0.75, 0.75):
        shape.join(roller((x, 9.3, -1.72), (x, 10.8, -1.72), 0.16, "works", 9))
    for side in (1, -1):
        shape.join(can((1.66 * side, 9.72, -1.20), "-z", pot(0.12, 0.10, 0.08), "works", 10))
        low = ball((2.05 * side, 15.75, -1.17), (0.27, 1.25, 0.05), "black", 10, 3)
        shape.join(low)
    return shape


def canopy():
    inside = (0, 14, 0.9)
    front, peak = (0.72, 18.12, 0.62), (0.90, 16.05, 1.62)
    foot, post, stem = (1.47, 16.25, 0.90), (1.13, 13.55, 1.95), (1.74, 13.45, 1.13)
    back, heel, waist = (0.86, 9.55, 2.22), (1.24, 9.38, 1.43), (1.56, 10.30, 1.40)
    flip = lambda p: (-p[0], p[1], p[2])
    shape = pane([front, peak, flip(peak), flip(front)], (0.13, 0.20, 0.13, 0.22), "hood_top", "glass", inside=inside)
    sides = pane([front, foot, peak], (0.20, 0.15, 0.13), "hood_side", "glass", 0.10, inside=inside)
    sides.join(pane([peak, foot, stem, post], (0.14, 0.24, 0.13, 0.17), "hood_side", "glass", 0.14, inside=inside))
    sides.join(pane([post, stem, waist, heel, back], (0.13, 0.24, 0.24, 0.40, 0.18), "hood_side", "glass", 0.14, inside=inside))
    shape.join(sides).join(sides, scaled(x=-1))
    middle = [(0, y, z + 0.05) for _, y, z in (peak, post, back)]
    for i, (a, b) in enumerate(((peak, post), (post, back))):
        shape.add([a, b, middle[i + 1], middle[i], flip(b), flip(a)], [(0, 3, 2, 1), (3, 5, 4, 2)], "hood_top", False)
        shape.add([(x, y, z - 0.09) for x, y, z in (a, b, flip(b), flip(a))], [(0, 1, 2, 3)], "cabin", False)
    shape.join(pane([back, heel, flip(heel), flip(back)], (0.14, 0.10, 0.14, 0.16), "frame", "cabin", 0.2, inside=inside))
    for tip, reach in ((peak, 60), (back, -60)):
        gable = [tip, (0, tip[1], tip[2] + 0.05), flip(tip), (-tip[0], tip[1], tip[2] - 0.10), (tip[0], tip[1], tip[2] - 0.10)]
        shape.add(gable, facing(gable, [(0, 1, 2, 3, 4)], (0, reach, tip[2])), "cabin", False)
    lining = [(p[0], p[1] + 0.24, p[2]) for p in (back, heel, flip(heel), flip(back))]
    shape.add(lining, facing(lining, [(0, 1, 2, 3)], inside), "cabin", False)
    return shape


def pilot():
    shape = Shape()
    at = moved(0, 15.3, -0.38)
    shape.join(block((-0.55, 13.85, -0.4), (0.55, 14.55, 1.25), "cabin", 0.08))
    shape.join(ball((0, -0.45, 0.82), (0.52, 0.34, 0.6), "suit", 8, 4), at)
    shape.join(block((-0.2, -0.2, 0.62), (0.2, -0.04, 1.06), "vest", 0.04), at)
    for side in (1, -1):
        shape.join(bar((0.44 * side, -0.42, 1.08), (0.6 * side, 0.1, 0.72), 0.27, "suit", 5, 0.22, smooth=True), at)
        shape.join(bar((0.6 * side, 0.1, 0.72), (0.3 * side, 0.85, 0.82), 0.22, "suit", 5, 0.16, smooth=True), at)
        shape.join(ball((0.27 * side, -0.4, 1.62), (0.07, 0.16, 0.17), "helmet", 5, 4), at)
    shape.join(ball((0, -0.42, 1.64), (0.29, 0.34, 0.32), "helmet", 9, 5), at)
    shape.join(ball((0, -0.24, 1.60), (0.235, 0.22, 0.15), "visor", 8, 4), at)
    shape.join(block((-0.8, 16.6, -0.4), (0.8, 17.6, 0.42), "cabin", 0.12))
    shape.join(block((-1.0, 11.7, -0.4), (1.0, 13.0, 0.95), "cabin", 0.08)).join(block((-0.9, 9.9, -0.4), (0.9, 11.6, 1.05), "cabin", 0.12))
    return shape


def droid():
    at = moved(0, along(4.95), 1.32) @ turned(90, "X")
    arch = [(0.12 + 0.60 * math.sin(math.radians(a)), 0.66 * math.cos(math.radians(a))) for a in (0, 18, 36, 54, 72, 90)]
    shape = Shape().join(lathe([(-0.1, 0.68), (0.06, 0.68), (0.07, 0.66), (0.12, 0.66)], 16, "blackened"), at).join(lathe(arch, 16, "blackened"), at)
    lift = lambda a, grow: (0.12 + 0.60 * grow * math.sin(math.radians(a)), 0.66 * grow * math.cos(math.radians(a)))
    shape.join(lathe([(0.03, 0.688), (0.075, 0.688), (0.085, 0.66)], 16, "droid"), at)
    for i in range(6):
        shape.join(lathe([lift(a, 1.012) for a in (40, 50, 60)], 4, "droid", start=60 * i + 10, span=40), at)
    for start, span in ((20, 24), (110, 14), (150, 14), (200, 24), (290, 24)):
        shape.join(lathe([lift(a, 1.012) for a in (14, 24, 33)], 3, "droid", start=start, span=span), at)
    shape.join(lathe([lift(a, 1.02) for a in (68, 90)], 10, "droid"), at)
    shape.join(plug((0, along(4.95) + 0.60, 1.60), "y", 0.09, 0.07, "blackened", 9, 0.02))
    for side in (1, -1):
        shape.join(block((min(0.6 * side, 0.92 * side), along(4.95) - 0.22, 1.2), (max(0.6 * side, 0.92 * side), along(4.95) + 0.22, 1.44), "blackened", 0.05))
    return shape


def neck():
    shape = block((-1.62, along(2.9), -1.0), (1.62, 9.45, 0.62), "deck")
    shape.join(block((-0.85, 7.1, 0.6), (0.85, 9.4, 0.66), "deck"))
    rails = Shape()
    rails.join(block((1.58, along(3.0), 0.80), (2.12, 9.42, 1.02), "works")).join(block((1.60, along(3.0), 0.38), (2.16, 9.42, 0.58), "works"))
    rails.join(block((1.60, along(3.0), -0.55), (2.16, 9.38, -0.36), "works")).join(block((1.60, along(3.0), -0.98), (2.08, 9.30, -0.78), "works"))
    for y in (4.4, 5.8, 7.2, 8.6):
        rails.join(plug((2.16, y, 0.48), "x", 0.07, 0.04, "works", 8, 0.01)).join(plug((2.16, y, -0.45), "x", 0.07, 0.04, "works", 8, 0.01))
    for y0, y1 in ((4.7, 5.3), (6.0, 6.35), (7.3, 7.9)):
        rails.join(block((2.10, y0, 0.84), (2.24, y1, 1.0), "works", 0.03)).join(block((2.14, y0 + 0.3, -0.66), (2.24, y1 + 0.5, -0.56), "works"))
    pod = [[(1.62 + x * grow, y, -0.0 + z * grow) for x, z in ((0.0, -0.30), (0.34, -0.26), (0.42, -0.12), (0.42, 0.12), (0.34, 0.26), (0.0, 0.30))] for y, grow in ((6.1, 0.55), (6.35, 0.92), (6.7, 1.0), (8.35, 1.0), (8.42, 0.9))]
    rails.join(loft(pod, "works", smooth=False)).join(block((1.98, 6.62, -0.33), (2.08, 6.74, 0.33), "works"))
    for y in (7.0, 7.45, 7.9):
        rails.join(plug((2.02, y, 0.0), "x", 0.07, 0.04, "works", 7, 0.01))
    rails.join(roller((1.84, 4.0, 0.0), (1.84, 5.7, 0.0), 0.17, "works", 10)).join(can((1.84, 5.7, 0.0), "y", [(0.0, 0.0), (0.0, 0.23), (0.14, 0.23), (0.14, 0.12), (0.42, 0.10), (0.42, 0.0)], "works", 10))
    rails.join(pipe([(2.02, 9.36, 0.9), (2.02, 9.36, -0.6), (2.02, 9.1, -0.72)], 0.07, "pipe", 7, 0.2, 2))
    rails.join(pipe([(1.72, 3.2, 1.16), (1.72, 9.6, 1.16)], 0.13, "pipe", 9)).join(pipe([(1.48, along(3.0), -1.52), (1.48, 9.2, -1.52), (1.10, 9.35, -1.30)], 0.085, "copper", 7))
    rails.join(pipe([(1.16, along(3.0), -1.66), (1.16, 9.0, -1.66), (0.8, 9.3, -1.40)], 0.085, "pipe", 7))
    rails.join(pipe([(1.08, 6.42, 1.12), (1.08, 9.6, 1.12)], 0.20, "pipe", 10))
    rails.join(block((1.16, 4.5, 0.6), (1.42, 6.15, 0.98), "works"))
    for i in range(5):
        rails.join(block((1.18, 4.58 + i * 0.30, 0.96), (1.40, 4.74 + i * 0.30, 1.03), "works"))
    shape.join(both(rails))
    shape.join(run([(2.6, 2.18, 1.40), (3.4, 2.18, 1.40), (3.9, 2.08, 1.22), (8.9, 2.08, 1.22)], 0.055, "copper", 6))

    shape.join(slab(4.0, 5.95, -0.92, 1.35, 0.6, 1.26, "works", 0.05)).join(slab(5.6, 6.0, -0.78, 1.0, 1.2, 1.34, "works", 0.03))
    shape.join(slab(3.65, 4.3, -0.38, 0.75, 0.6, 1.36, "works", 0.04)).join(slab(3.68, 4.42, -0.86, -0.42, 0.6, 1.42, "works", 0.04)).join(slab(4.12, 4.45, 1.1, 1.38, 1.1, 1.38, "works", 0.03))
    shape.join(stud(3.95, 1.02, 1.0, [(0.0, 0.24), (0.42, 0.24), (0.42, 0.17), (0.38, 0.16), (0.38, 0.06), (0.44, 0.05), (0.44, 0.0)], sides=14))
    shape.join(stud(5.6, 1.08, 1.0, [(0.0, 0.34), (0.40, 0.34), (0.44, 0.29), (0.44, 0.0)], sides=8)).join(stud(5.6, 1.5, 1.0, [(0.0, 0.17), (0.28, 0.17), (0.32, 0.12), (0.32, 0.0)], sides=10))
    for i in range(5):
        a = math.tau * i / 5
        shape.join(stud(5.6 + 0.18 * math.cos(a), 1.08 + 0.18 * math.sin(a), 1.43, [(0.0, 0.045), (0.05, 0.045), (0.05, 0.0)], sides=6))
    shape.join(slab(6.25, 6.92, 0.26, 0.86, 0.62, 1.16, "works", 0.05)).join(stud(6.6, 0.48, 1.14, [(0.0, 0.17), (0.08, 0.17), (0.1, 0.09), (0.14, 0.08), (0.14, 0.0)]))
    shape.join(slab(6.48, 6.8, -0.02, 0.22, 0.62, 1.12, "works", 0.04)).join(slab(6.25, 6.75, -0.48, -0.08, 0.62, 1.14, "works", 0.06)).join(stud(6.55, -0.28, 1.12, pot(0.15, 0.10, 0.07), sides=8))
    shape.join(slab(6.78, 7.2, -0.58, -0.26, 0.62, 1.05, "works", 0.04)).join(slab(6.65, 7.25, -0.72, -0.6, 0.62, 0.98, "works")).join(stud(7.03, -0.02, 0.62, [(0.0, 0.1), (0.36, 0.1), (0.36, 0.0)], sides=9))
    shape.join(slab(7.35, 8.0, -0.9, 0.9, 0.6, 0.76, "works", 0.03)).join(stud(8.75, 0.1, 0.62, pot(0.42, 0.16), "works", 16))
    shape.join(run([(6.95, 0.56, 1.06), (9.35, 0.56, 1.06)], 0.06, "copper", 7)).join(run([(6.95, 0.33, 1.02), (7.55, 0.30, 1.02), (8.15, -0.44, 0.98), (9.2, -0.46, 0.98)], 0.045, "pipe", 6))
    shape.join(slab(5.95, 6.95, 1.6, 1.76, 0.95, 1.08, "olive")).join(slab(7.35, 7.65, 1.6, 1.78, 0.95, 1.08, "olive"))
    shape.join(stud(6.6, -1.24, 0.9, [(0.0, 0.18), (0.22, 0.18), (0.25, 0.14), (0.25, 0.0)], sides=12)).join(drum_x(7.45, -1.42, -1.1, 1.0, 0.13, sides=9)).join(run([(6.0, -1.24, 1.0), (8.0, -1.24, 1.0)], 0.05, "works", 6))

    shape.join(slab(3.05, 3.65, -0.95, 1.0, 0.6, 0.9, "deck"))
    for v in (0.95, 0.55, -0.2, -0.45):
        shape.join(run([(3.05, v, 1.36), (3.32, v, 1.36)], 0.045, "copper", 6))
    shape.join(run([(3.16, 1.0, 1.36), (3.16, -0.66, 1.36)], 0.05, "copper", 6)).join(run([(3.1, 1.05, 1.0), (3.4, 1.12, 1.2), (3.56, 1.45, 1.3), (3.56, 1.75, 1.2)], 0.075, "pipe", 7))

    shape.join(block((-1.2, 4.0, -1.42), (1.2, 6.75, -0.95), "works", 0.0)).join(block((-0.95, 3.9, -1.62), (0.95, 5.35, -1.4), "works")).join(block((-0.95, 7.45, -1.55), (0.95, 8.35, -0.95), "works"))
    shape.join(block((-1.0, 8.35, -1.62), (1.0, 9.9, -0.95), "works"))
    for i in range(9):
        shape.join(block((-0.92 + i * 0.21, 8.42, -1.69), (-0.81 + i * 0.21, 9.75, -1.60), "works"))
    for y in (6.55, 6.95):
        shape.join(block((-1.15, y, -1.5), (1.15, y + 0.13, -0.95), "works"))
    shape.join(can((-0.45, 5.75, -1.42), "-z", pot(0.33, 0.14, 0.05), sides=14)).join(block((0.15, 5.6, -1.6), (0.85, 6.4, -1.4), "works")).join(roller((0.55, 5.6, -1.52), (0.55, 6.3, -1.52), 0.15, sides=9)).join(roller((-0.2, 4.1, -1.62), (-0.2, 5.3, -1.62), 0.2, sides=10))
    return shape


def outline(half, y, grow=1.0, middle=0.0):
    points = [(x * grow, y, middle + (z - middle) * grow) for x, z in half]
    return points + [(-x, y, z) for x, y, z in points[::-1] if x > 1e-6]


COLLAR = [(1.60, 1.50), (2.35, 1.36), (2.86, 0.85), (2.90, -1.10), (2.25, -1.95), (0.0, -2.15)]


def pair(low, high, material="works", cut=0.0):
    shape = block(low, high, material, cut)
    return Shape().join(shape).join(shape, scaled(x=-1))


def collar():
    shape = loft([outline(COLLAR, along(t), grow, -0.3) for t, grow in ((0.75, 0.95), (0.95, 1.0), (2.35, 1.0), (3.05, 0.80))], "works", smooth=False)
    shape.join(slab(1.95, 2.98, -0.95, 1.38, 1.3, 1.62, "works", 0.08)).join(slab(2.06, 2.6, -0.80, 1.18, 1.6, 1.70, "works", 0.03))
    for t in (2.14, 2.27, 2.40, 2.53):
        shape.join(drum_x(t, -0.70, 1.06, 1.70, 0.045, sides=6, soft=0.01))
    for v0, v1, material in ((1.52, 2.36, "olive"), (-1.88, -1.05, "works")):
        shape.join(slab(1.72, 2.62, v0, v1, 1.2, 1.66, material, 0.10)).join(slab(1.86, 2.3, (v0 + v1) / 2 - 0.16, (v0 + v1) / 2 + 0.16, 1.64, 1.72, "works", 0.02))
        for t in (1.98, 2.14):
            shape.join(stud(t, (v0 + v1) / 2, 1.70, [(0.0, 0.10), (0.06, 0.10), (0.10, 0.06), (0.10, 0.0)], sides=8))
    for v in (1.86, 1.62, -1.14, -1.36):
        shape.join(stud(2.88, v, 1.2, [(0.0, 0.17), (0.40, 0.17), (0.40, 0.11), (0.50, 0.10), (0.50, 0.0)], sides=10))
    for side in (1, -1):
        flank = Shape()
        flank.join(block((2.84, 1.35, -0.75), (3.06, 2.75, 0.55), "works", 0.0)).join(block((3.0, 1.50, -0.05), (3.16, 2.45, 0.42), "works")).join(block((2.84, 1.7, 0.5), (3.10, 2.55, 0.78), "works"))
        flank.join(block((3.0, 1.55, -0.62), (3.12, 2.0, -0.18), "works")).join(roller((3.06, 2.28, -0.65), (3.06, 2.28, -0.15), 0.14, sides=9)).join(plug((3.05, 2.58, 0.25), "x", 0.12, 0.10, sides=8))
        flank.join(bar((2.92, along(2.15), 0.72), (2.18, along(3.35), 0.72), 0.24, "works")).join(bar((2.92, along(2.15), -0.75), (2.18, along(3.35), -0.75), 0.2, "works"))
        flank.join(block((2.0, 1.45, 1.22), (2.75, 1.95, 1.36), "works", 0.04)).join(can((1.92, along(2.2), -1.98), "-z", pot(0.24, 0.16), sides=14))
        shape.join(flank, scaled(x=side))
    shape.join(pair((1.15, 1.2, -2.32), (2.05, 2.55, -1.95))).join(pair((0.25, 2.95, -2.30), (1.05, along(2.6), -2.05)))
    shape.join(block((-1.1, 1.25, -2.34), (1.1, 2.9, -2.08), "works")).join(roller((0.0, 1.0, -2.30), (0.0, 2.75, -2.30), 0.24, sides=10)).join(block((-0.95, 2.95, -2.44), (0.95, 3.3, -2.05), "works", 0.0))
    return shape


BAY = [(1.86, 0.92), (1.92, 0.85), (1.95, 0.60), (1.95, -1.45), (1.50, -2.05), (0.0, -2.15)]
CORE = [(1.86, 1.20), (1.92, 0.90), (2.60, 0.86), (2.66, -1.35), (1.95, -2.10), (0.0, -2.20)]


def front_bay():
    shape = loft([outline(BAY, along(t)) for t in (-2.1, 1.0)], "deck", smooth=False)
    shape.join(slab(-2.0, -1.05, -1.62, 1.98, 0.8, 1.26, "works", 0.05)).join(slab(-1.95, -1.8, -1.6, 1.9, 1.2, 1.36, "works"))
    shape.join(slab(-1.95, -1.6, 1.25, 1.92, 1.2, 1.46, "works", 0.06)).join(stud(-1.78, 1.76, 1.4, pot(0.13, 0.12), sides=9)).join(drum_y(-1.6, -0.75, 1.36, 1.38, 0.05, sides=6))
    for i in range(4):
        shape.join(stud(-1.32, -0.72 - i * 0.24, 1.22, [(0.0, 0.10), (0.10, 0.14), (0.22, 0.12), (0.26, 0.0)], "blackened", 8))
    shape.join(stud(-1.12, 0.18, 1.22, pot(0.12, 0.12), sides=9)).join(slab(-1.2, -0.86, -0.18, -0.10, 1.25, 1.33, "copper"))
    shape.join(loft([[(across(v), along(t), z) for t, v in corners] for corners, z in (([(-0.9, 1.0), (-0.12, 1.0), (-0.12, 1.86), (-0.9, 1.86)], 0.85), ([(-0.72, 1.12), (-0.28, 1.12), (-0.28, 1.78), (-0.72, 1.78)], 1.45))], "works", smooth=False))
    for t in (-0.6, -0.38):
        for v in (1.2, 1.38):
            shape.join(stud(t, v, 1.40, [(0.0, 0.08), (0.12, 0.08), (0.12, 0.03), (0.08, 0.02), (0.08, 0.0)], "copper", 8))
    for t in (-0.78, -0.5, -0.22):
        shape.join(slab(t - 0.03, t + 0.03, 1.5, 1.95, 1.1, 1.52, "works"))
    shape.join(slab(-0.82, -0.3, 0.0, 0.42, 0.85, 1.32, "olive", 0.05)).join(slab(-0.72, -0.36, 0.17, 0.25, 1.3, 1.36, "works")).join(slab(-0.78, -0.34, -0.36, -0.10, 0.85, 1.25, "olive", 0.04)).join(stud(-0.62, -0.5, 0.9, [(0.0, 0.16), (0.3, 0.16), (0.34, 0.1), (0.34, 0.0)], sides=10)).join(slab(-0.85, -0.3, 0.5, 0.95, 0.85, 1.22, "works", 0.05))
    shape.join(slab(-0.9, -0.14, -1.64, -0.75, 0.85, 1.28, "works", 0.06)).join(stud(-0.38, -1.3, 1.26, [(0.0, 0.23), (0.10, 0.23), (0.12, 0.16), (0.2, 0.15), (0.2, 0.0)], sides=14)).join(stud(-0.62, -1.02, 1.26, [(0.0, 0.11), (0.14, 0.09), (0.14, 0.0)], sides=8)).join(stud(-0.62, -1.42, 1.26, [(0.0, 0.10), (0.12, 0.08), (0.12, 0.0)], sides=8))
    shape.join(drum_y(0.12, 0.92, 0.78, 1.10, 0.48, "tank", 14, 0.06))
    for t in (0.3, 0.52, 0.74):
        shape.join(can((across(0.78), along(t), 1.10), "y", [(-0.03, 0.48), (0.0, 0.51), (0.03, 0.48)], "tank", 14))
    shape.join(slab(0.35, 0.7, 1.42, 1.62, 0.9, 1.25, "works", 0.03)).join(stud(1.05, 1.66, 0.95, pot(0.19, 0.36, 0.2), sides=14)).join(drum_x(1.38, 0.72, 1.48, 1.12, 0.13, sides=10)).join(drum_x(1.38, 0.95, 1.05, 1.12, 0.16, sides=10)).join(stud(1.15, 0.45, 0.9, [(0.0, 0.17), (0.32, 0.17), (0.36, 0.1), (0.36, 0.0)], sides=10)).join(slab(1.05, 1.28, 0.55, 1.0, 0.9, 1.2, "works", 0.03))
    for v in (-0.12, -0.42):
        shape.join(drum_y(-0.1, 1.7, v, 1.0, 0.15, sides=10))
    shape.join(slab(0.3, 0.74, -1.2, -0.7, 0.85, 1.26, "olive", 0.04)).join(drum_y(0.86, 1.62, -0.98, 1.08, 0.23, "olive", 12)).join(stud(1.05, -1.25, 1.0, [(0.0, 0.14), (0.28, 0.14), (0.28, 0.0)], sides=9))
    for i in range(5):
        shape.join(can((across(2.30), along(-1.15 + i * 0.19), 1.0), "y", [(0.0, 0.05), (0.0, 0.09), (0.06, 0.09), (0.06, 0.05)], "works", 8))
    shape.join(drum_y(-1.3, 0.25, 2.30, 1.0, 0.05, sides=6)).join(drum_y(-0.95, 0.45, -2.08, 1.02, 0.09, "works", 8))
    for t in (-0.7, -0.35, 0.05):
        shape.join(can((across(-2.08), along(t), 1.02), "y", [(0.0, 0.08), (0.0, 0.14), (0.14, 0.14), (0.14, 0.08)], "works", 8))
    for side in (1, -1):
        for y, z, wide, tall in ((-1.2, 0.35, 0.5, 0.35), (-0.5, 0.3, 0.45, 0.5), (0.2, 0.35, 0.5, 0.3), (-0.9, -0.6, 0.6, 0.5), (0.0, -0.65, 0.6, 0.6)):
            shape.join(block((min(1.9 * side, 2.14 * side), y, z - tall / 2), (max(1.9 * side, 2.14 * side), y + wide, z + tall / 2), "works"))
        shape.join(roller((2.1 * side, -1.75, -1.25), (2.1 * side, 1.1, -1.25), 0.22, sides=10))
    return shape


def main_deck():
    shape = loft([outline(CORE, along(t)) for t in (-7.2, -1.95)], "deck", smooth=False)
    shape.join(drum_y(-7.1, -6.12, 0.22, 1.18, 0.68, sides=16, soft=0.06))
    for t in (-6.98, -6.42, -6.22):
        shape.join(can((across(0.22), along(t), 1.18), "y", [(-0.04, 0.68), (0.0, 0.73), (0.04, 0.68)], "works", 16))
    shape.join(drum_y(-6.15, -5.5, 0.22, 1.18, 0.40, "blackened", 12)).join(slab(-7.52, -7.12, -0.12, 0.42, 1.4, 1.86, "works", 0.05)).join(slab(-7.40, -7.2, -0.34, 0.68, 1.4, 1.74, "works", 0.04))
    shape.join(slab(-7.85, -7.28, 0.75, 1.2, 1.7, 2.04, "works", 0.04)).join(slab(-7.85, -7.32, -0.85, -0.38, 1.7, 2.02, "works", 0.04))
    yoke = [(-5.62, 0.55), (-5.5, 0.98), (-4.95, 1.02), (-4.95, 0.6), (-5.12, 0.15), (-4.95, -0.35), (-5.15, -0.62), (-5.5, -0.62), (-5.62, -0.2)]
    shape.join(loft([[(across(v), along(t), z) for t, v in yoke] for z in (1.15, 1.66)], "works", smooth=False)).join(stud(-5.35, -0.76, 1.15, [(0.0, 0.17), (0.42, 0.17), (0.46, 0.13), (0.46, 0.0)], sides=12))
    shape.join(stud(-4.42, 0.16, 1.15, [(0.0, 0.66), (0.42, 0.66), (0.46, 0.60), (0.46, 0.52), (0.42, 0.50), (0.42, 0.0)], "metal", 18))
    for v in (0.30, 0.02):
        shape.join(stud(-4.46, v, 1.55, [(0.0, 0.14), (0.10, 0.14), (0.12, 0.11), (0.09, 0.09), (0.09, 0.0)], "blackened", 12))
        shape.join(slab(-4.54, -4.38, v - 0.025, v + 0.025, 1.62, 1.68, "works")).join(slab(-4.485, -4.435, v - 0.08, v + 0.08, 1.62, 1.68, "works"))
    for a in (30, 90, 150, 210, 270):
        shape.join(stud(-4.42 + 0.44 * math.cos(math.radians(a)), 0.16 + 0.44 * math.sin(math.radians(a)), 1.55, [(0.0, 0.075), (0.09, 0.075), (0.10, 0.05), (0.10, 0.0)], "metal", 8))

    for v0, v1 in ((1.22, 1.98), (-1.68, -0.90)):
        middle = (v0 + v1) / 2
        rings = [[(across(middle + a * grow), along(t), 1.15 + b * grow) for a, b in ((-0.39, 0.0), (-0.37, 0.26), (-0.25, 0.42), (0.25, 0.42), (0.37, 0.26), (0.39, 0.0))] for t, grow in ((-6.62, 0.86), (-6.52, 1.0), (-4.15, 1.0), (-3.98, 0.7))]
        shape.join(loft(rings, "works")).join(slab(-6.42, -6.05, middle - 0.12, middle + 0.28, 1.55, 1.70, "works", 0.04)).join(stud(-6.25, middle + 0.14, 1.68, pot(0.10, 0.10, 0.06), sides=9)).join(stud(-6.05, middle - 0.18, 1.55, [(0.0, 0.10), (0.14, 0.10), (0.17, 0.06), (0.17, 0.0)], sides=8))
        for shift in (-0.20, 0.24):
            shape.join(stud(-6.84, middle + shift, 1.15, [(0.0, 0.19), (0.44, 0.19), (0.44, 0.13), (0.2, 0.12), (0.2, 0.0)], "blackened", 14))
    shape.join(drum_y(-3.72, -2.42, 0.24, 1.34, 0.24, "olive", 12)).join(drum_y(-2.95, -2.8, 0.24, 1.34, 0.27, "works", 12))
    shape.join(slab(-3.4, -2.42, 0.62, 1.92, 1.1, 1.50, "works", 0.06))
    for i in range(6):
        shape.join(slab(-2.98 + i * 0.075, -2.94 + i * 0.075, 0.72, 1.86, 1.49, 1.55, "works"))
    shape.join(loft([[(across(v), along(t), z) for t, v in ((-3.9, 1.72), (-3.35, 1.72), (-3.05, 1.5), (-3.05, 1.36), (-3.35, 1.08), (-3.9, 1.12))] for z in (1.2, 1.66)], "works", smooth=False)).join(slab(-3.7, -3.42, 1.3, 1.52, 1.64, 1.69, "black"))
    shape.join(drum_x(-2.26, 0.62, 1.76, 1.36, 0.09, sides=9)).join(drum_x(-2.26, 1.0, 1.5, 1.36, 0.125, sides=9)).join(slab(-2.42, -2.08, 1.5, 1.64, 1.2, 1.42, "works"))
    housing = [(-3.35, -0.35), (-2.95, -0.18), (-2.3, -0.2), (-2.15, -0.45), (-2.15, -1.8), (-3.2, -1.8), (-3.4, -1.55)]
    shape.join(loft([[(across(v), along(t), z) for t, v in housing] for z in (1.1, 1.56)], "works", smooth=False))
    shape.join(Shape().join(lathe([(-0.02, 0.44), (0.05, 0.44), (0.05, 0.34), (-0.02, 0.34)], 18, "works"), moved(across(-1.20), along(-2.86), 1.56) @ turned(90, "X") @ scaled(x=1.45, z=1.0))).join(Shape().join(disc(0.01, 0.35, 18, "black"), moved(across(-1.20), along(-2.86), 1.56) @ turned(90, "X") @ scaled(x=1.45, z=1.0)))
    shape.join(ball((across(-1.05), along(-3.55), 1.32), (0.30, 0.22, 0.2), "works", 7, 4)).join(run([(-3.0, -0.35, 1.5), (-2.9, -0.05, 1.62), (-2.6, -0.05, 1.62), (-2.45, -0.3, 1.5)], 0.06, "pipe", 7))

    shape.join(slab(-6.12, -4.42, 2.45, 2.84, 0.8, 1.34, "olive", 0.03)).join(slab(-6.85, -5.95, 2.32, 3.06, 0.8, 1.40, "works", 0.05)).join(slab(-6.7, -6.35, 2.5, 2.84, 1.38, 1.44, "blackened"))
    shape.join(slab(-6.72, -4.42, -2.62, -2.24, 0.8, 1.34, "works", 0.03)).join(slab(-6.26, -4.45, -2.2, -1.76, 0.8, 1.42, "olive", 0.03)).join(slab(-8.05, -6.3, -2.16, -1.76, 0.8, 1.30, "works", 0.03))
    for t in (-5.72, -5.22, -4.72):
        shape.join(slab(t - 0.17, t + 0.17, 2.58, 2.68, 1.32, 1.365, "blackened")).join(slab(t - 0.17, t + 0.17, -2.48, -2.38, 1.32, 1.365, "blackened"))
    shape.join(run([(-7.7, -1.98, 1.40), (-6.3, -1.98, 1.40)], 0.035, "works", 6)).join(slab(-7.75, -7.6, -2.1, -1.86, 1.3, 1.5, "works", 0.03)).join(run([(-7.75, 2.32, 1.36), (-6.15, 2.36, 1.36)], 0.035, "blackened", 6)).join(slab(-7.9, -7.68, 2.18, 2.46, 0.9, 1.44, "blackened", 0.03))
    for side in (1, -1):
        shape.join(block((min(2.5 * side, 2.92 * side), -6.9, -1.3), (max(2.5 * side, 2.92 * side), -1.7, 0.2), "works"))
        for y0, y1, z0, z1, out in ((-6.6, -5.4, -1.15, -0.2, 3.02), (-5.2, -4.1, -1.1, 0.05, 2.99), (-3.9, -2.7, -1.2, -0.35, 3.04), (-2.6, -1.8, -0.9, 0.1, 3.0)):
            shape.join(block((min(2.9 * side, out * side), y0, z0), (max(2.9 * side, out * side), y1, z1), "works"))
        shape.join(roller((3.0 * side, -6.4, -1.28), (3.0 * side, -2.0, -1.28), 0.10, sides=8))

    for x in (-0.36, 0.36):
        shape.join(loft([[(x + a * 0.5, y, b) for a, b in ((-0.7, -2.1), (-0.55, -2.45), (0, -2.58), (0.55, -2.45), (0.7, -2.1))] for y in (-8.6, -6.95)], "works", smooth=False))
    for side in (1, -1):
        for y0, y1 in ((-7.95, -6.75), (-5.95, -4.55)):
            shape.join(loft([[(1.62 * side + a * side, y, z) for a, z in ((-0.55, -1.9), (-0.52, -2.36), (-0.36, -2.52), (0.30, -2.44), (0.62, -2.16), (0.66, -1.45))] for y in (y0, y1)], "works", smooth=False))
            for i in range(4):
                shape.join(block((min(1.45 * side, 1.62 * side), y0 + 0.12 + i * 0.09, -2.56), (max(1.45 * side, 1.62 * side), y0 + 0.165 + i * 0.09, -2.46), "blackened"))
        shape.join(roller((1.62 * side, -6.75, -2.2), (1.62 * side, -5.95, -2.2), 0.26, sides=10)).join(block((min(1.35 * side, 1.95 * side), -6.45, -2.4), (max(1.35 * side, 1.95 * side), -6.25, -1.9), "works"))
        shape.join(pipe([(0.95 * side, -7.8, -2.42), (0.95 * side, -5.0, -2.42)], 0.06, "pipe", 6))
    shape.join(block((-0.7, -6.9, -2.52), (0.7, -5.1, -2.1), "works")).join(block((-0.45, -6.6, -2.62), (0.2, -5.7, -2.5), "works", 0.0)).join(roller((0.42, -6.5, -2.54), (0.42, -5.3, -2.54), 0.13, sides=9))
    socket = [(-1.08, -4.45), (-0.92, -4.65), (0.92, -4.65), (1.08, -4.45), (1.08, -2.95), (0.92, -2.75), (-0.92, -2.75), (-1.08, -2.95)]
    shape.join(loft([[(x, y, -2.1) for x, y in socket], [(x, y, -2.64) for x, y in socket]], "works", smooth=False)).join(can((0.0, -3.72, -2.62), "-z", [(0.0, 0.66), (0.09, 0.64), (0.09, 0.44), (-0.1, 0.42), (-0.1, 0.0)], "metal", 16))
    shape.join(block((-1.0, -2.7, -2.46), (1.0, -0.2, -2.05), "works", 0.0)).join(block((-0.55, -2.4, -2.56), (0.35, -1.2, -2.44), "works")).join(pair((1.05, -1.65, -2.46), (1.92, 0.05, -1.9), "works")).join(can((-1.45, -1.3, -2.44), "-z", pot(0.32, 0.08, 0.05), "blackened", 16))
    shape.join(roller((0.0, 0.0, -2.28), (0.0, 1.25, -2.28), 0.42, sides=14)).join(block((-0.2, 0.35, -2.76), (0.2, 0.75, -2.6), "rust", 0.0))
    for y in (0.15, 0.95):
        shape.join(can((0, y, -2.28), "y", [(0.0, 0.42), (0.0, 0.46), (0.14, 0.46), (0.14, 0.42)], "works", 14))
    for side in (1, -1):
        shape.join(pipe([(0.72 * side, -2.8, -2.56), (0.72 * side, -0.6, -2.56), (1.30 * side, 0.35, -2.50), (1.30 * side, 3.3, -2.42), (1.18 * side, 4.1, -1.75)], 0.075, "pipe", 7, 0.3, 2))
    return shape


TAIL = [(1.30, 1.90), (1.62, 1.84), (2.80, 1.02), (2.92, -1.05), (1.60, -2.12), (0.0, -2.22)]
END = [(1.10, 0.98), (2.05, 0.94), (2.42, 0.80), (2.46, -1.25), (1.35, -1.92), (0.0, -1.95)]


def tail():
    back = along(-9.05)
    shape = loft([outline(TAIL, along(-7.2)), outline(TAIL, along(-8.05)), outline(END, back)], "works", caps=(True, False), smooth=False)
    rim = [(1.0, 0.76), (1.98, 0.74), (2.10, 0.68), (2.10, -1.12), (1.0, -1.58), (0.0, -1.60)]
    edge, inner, deep = outline(END, back), outline(rim, back), outline(rim, back + 0.22)
    n = len(edge)
    faces = [(r + i, r + (i + 1) % n, r + n + (i + 1) % n, r + n + i) for r in (0, n) for i in range(n)] + [tuple(2 * n + i for i in range(n))]
    spots = edge + inner + deep
    a, b, c = (Vector(spots[v]) for v in faces[-1][:3])
    way = sum(((Vector(spots[faces[-1][i]]) - a).cross(Vector(spots[faces[-1][i + 1]]) - a) for i in range(1, n - 1)), Vector())
    shape.add(spots, [f[::-1] for f in faces] if way.y > 0 else faces, "stern", False)

    shape.join(stud(-8.15, 0.2, 1.35, [(0.0, 0.66), (0.90, 0.63), (0.90, 0.55), (0.66, 0.53), (0.66, 0.0)], "works", 18))
    shape.join(slab(-8.45, -8.05, 0.1, 0.5, 2.0, 2.08, "works")).join(slab(-8.25, -7.9, -0.15, 0.05, 2.0, 2.10, "blackened"))
    slope = lambda t: 1.84 - (-8.05 - t) * 0.90
    shape.join(slab(-8.85, -8.62, -0.28, 0.25, 0.9, slope(-8.62) + 0.02, "works", 0.02))
    for i in range(5):
        shape.join(slab(-8.98, -8.80, -0.2 + i * 0.09, -0.15 + i * 0.09, 1.0, slope(-8.85) + 0.09, "blackened"))
    for v in (1.35, -1.05):
        shape.join(bar((across(v), along(-8.05), slope(-8.05) + 0.02), (across(v), along(-8.95), slope(-8.95) + 0.06), 0.06, "works"))
    for side in (1, -1):
        shape.join(block((min(2.6 * side, 3.0 * side), along(-8.95), -0.95), (max(2.6 * side, 3.0 * side), along(-7.9), 0.72), "works", 0.12))
        shape.join(block((min(2.6 * side, 3.0 * side), along(-8.95), -1.0), (max(2.6 * side, 3.0 * side), along(-7.9), -0.95), "works"))
        shape.join(block((min(2.9 * side, 3.06 * side), along(-8.7), -0.7), (max(2.9 * side, 3.06 * side), along(-8.1), 0.35), "works"))
        shape.join(block((min(1.2 * side, 2.2 * side), along(-8.6), -2.32), (max(1.2 * side, 2.2 * side), along(-7.6), -1.7), "works", 0.0))
        shape.join(pipe([(2.78 * side, back + 0.35, 0.52), (2.60 * side, back - 0.50, 0.52), (1.50 * side, back - 0.62, 0.52), (1.50 * side, back - 0.62, -0.42), (2.60 * side, back - 0.50, -0.42), (2.78 * side, back + 0.35, -0.42)], 0.095, "handle" if side < 0 else "olive", 6, 0.32, 1))
    face = back + 0.22

    def put(x0, z0, x1, z1, out, material="stern"):
        shape.join(block((x0, face - out, z0), (x1, face, z1), material))

    def drum(x, z, profile, sides=14, out=0.0, material="stern"):
        shape.join(can((x, face - out, z), "-y", profile, material, sides))

    put(-0.98, -1.52, 0.98, 0.72, 0.04)
    put(-0.68, -1.42, 0.68, 0.24, 0.10)
    put(-0.40, 0.36, 0.40, 0.62, 0.09)
    drum(0.0, -0.20, [(0.0, 0.40), (0.10, 0.38), (0.12, 0.30), (0.20, 0.28), (0.20, 0.16), (0.12, 0.14), (0.12, 0.0)], 20, 0.10)
    drum(0.0, -0.20, [(0.0, 0.13), (0.03, 0.12), (0.03, 0.0)], 12, 0.20, "rust")
    drum(0.0, -1.02, [(0.0, 0.41), (0.05, 0.41), (0.05, 0.36), (0.02, 0.35), (0.07, 0.24), (0.09, 0.0)], 20, 0.10)
    for x in (-0.12, 0.0, 0.12):
        put(x - 0.035, -1.18, x + 0.035, -0.86, 0.22, "rust")
    drum(-0.72, 0.60, [(0.0, 0.17), (0.08, 0.15), (0.12, 0.0)], 12, 0.04)
    for side in (1, -1):
        low, high = sorted((1.06 * side, 2.04 * side))
        put(low, -0.26, high, 0.56, 0.06)
        for i in range(5):
            put(low + 0.03, -0.19 + i * 0.16, high - 0.03, -0.12 + i * 0.16, 0.10)
        for i in range(4):
            x = low + (high - low) * (i + 0.0) / 3
            put(x - 0.025, -0.26, x + 0.025, 0.56, 0.11)
        centre = 1.55 * side
        drum(centre, -0.82, [(0.0, 0.53), (0.12, 0.53), (0.12, 0.47), (0.02, 0.46), (0.02, 0.0)], 18)
        drum(centre, -0.82, [(0.0, 0.34), (0.11, 0.34), (0.11, 0.30), (0.0, 0.30)], 11)
        drum(centre, -0.82, [(0.0, 0.18), (0.13, 0.18), (0.13, 0.0)], 14)
        for i in range(10):
            a = math.tau * i / 10
            shape.join(bar((centre + math.sin(a) * 0.17, face - 0.08, -0.82 + math.cos(a) * 0.17), (centre + math.sin(a) * 0.49, face - 0.08, -0.82 + math.cos(a) * 0.49), 0.05, "stern"))
    return shape


def pylon():
    x0, x1 = 2.55, 7.75
    at = lambda t: along(t)
    shape = block((x0, at(-7.0), 0.14), (x1, at(-2.05), 0.62), "deck")
    tube = lambda t, z, r, material, sides=9: shape.join(pipe([(x0, at(t), z), (x1, at(t), z)], r, material, sides))
    tube(-7.12, 0.34, 0.12, "copper")
    tube(-6.68, 0.52, 0.28, "olive", 12)
    tube(-6.22, 0.62, 0.17, "pipe", 10)
    tube(-2.14, 0.52, 0.20, "pipe", 12)
    tube(-5.24, 0.74, 0.065, "copper", 7)
    shape.join(pipe([(x1, at(-4.05), 0.98), (3.05, at(-4.05), 0.98), (2.85, at(-3.85), 0.98), (2.85, at(-3.0), 0.98)], 0.05, "copper", 7))
    put = lambda t0, t1, a, b, high, material="works", cut=0.03: shape.join(block((a, at(t0), 0.58), (b, at(t1), high), material, cut))
    put(-4.0, -2.36, 3.8, 6.25, 0.76)
    put(-4.3, -1.98, 2.7, 3.62, 0.90)
    put(-4.25, -2.02, 3.3, 3.75, 0.97, "works", 0.02)
    put(-3.75, -2.5, 5.1, 6.15, 0.86)
    shape.join(roller((5.82, at(-3.75), 0.98), (5.82, at(-2.55), 0.98), 0.29, "works", 10))
    for t in (-3.6, -2.7):
        shape.join(can((5.82, at(t), 0.98), "y", [(-0.05, 0.29), (-0.04, 0.32), (0.04, 0.32), (0.05, 0.29)], "works", 10))
    shape.join(roller((5.32, at(-3.6), 0.90), (5.32, at(-2.7), 0.90), 0.10, "works", 8))
    for t in (-3.42, -2.92):
        shape.join(bar((5.32, at(t), 0.94), (5.6, at(t), 1.05), 0.08, "works"))
    shape.join(ball((3.95, at(-3.05), 0.92), (0.18, 0.58, 0.18), "works", 8, 4))
    shape.join(can((4.45, at(-3.1), 0.74), "z", [(0.0, 0.42), (0.10, 0.42), (0.10, 0.30), (0.02, 0.28), (0.02, 0.0)], "works", 16)).join(bar((4.35, at(-3.0), 0.82), (4.95, at(-3.95), 0.80), 0.2, "works"))
    for x, t in ((4.75, -3.55), (4.68, -3.25)):
        shape.join(plug((x, at(t), 0.75), "z", 0.12, 0.05, "works", 10, 0.02))
    shape.join(bar((4.72, at(-2.9), 0.86), (4.98, at(-2.7), 0.86), 0.10, "works"))
    put(-3.65, -2.5, 6.85, 7.4, 0.72)
    shape.join(pipe([(7.55, at(-3.45), 0.9), (6.95, at(-3.42), 0.9), (6.78, at(-3.05), 0.9), (6.95, at(-2.68), 0.9), (7.55, at(-2.65), 0.9)], 0.10, "works", 8, 0.25, 3))
    for t in (-3.55, -3.18, -2.85):
        put(t, t + 0.26, 6.38, 6.55, 0.70, "works", 0.0)
    put(-4.6, -4.14, 4.15, 5.25, 0.82)
    for i in range(6):
        put(-4.56 + i * 0.07, -4.525 + i * 0.07, 4.18, 5.22, 0.88, "works", 0.0)
    put(-4.7, -4.2, 5.7, 6.12, 0.82)
    shape.join(plug((5.9, at(-4.4), 0.8), "z", 0.12, 0.10, "works", 9, 0.02))
    put(-5.9, -4.95, 2.95, 3.95, 0.67, "works", 0.0)
    put(-5.82, -5.38, 3.1, 3.82, 0.72, "works", 0.0)
    put(-6.0, -4.9, 4.4, 5.35, 0.66, "works", 0.0)
    under = lambda t0, t1, a, b, low: shape.join(block((a, at(t0), low), (b, at(t1), 0.16), "works"))
    for spots in ((-3.6, -2.45, 5.0, 5.75, 0.04), (-4.3, -3.7, 3.9, 5.0, 0.03), (-5.4, -4.6, 5.0, 5.9, 0.08), (-5.0, -4.4, 3.5, 4.2, 0.05), (-5.7, -5.2, 3.3, 3.75, 0.05), (-4.2, -1.85, 2.7, 3.7, -0.06), (-5.0, -4.7, 6.2, 7.0, 0.09)):
        under(*spots)
    shape.join(roller((5.4, at(-3.5), 0.03), (5.4, at(-2.5), 0.03), 0.18, "works", 9)).join(ball((3.95, at(-3.0), 0.12), (0.17, 0.5, 0.17), "works", 7, 4))
    return shape


def pipes():
    shape = Shape()
    shape.join(run([(-4.45, 2.72, 1.18), (0.85, 2.72, 1.18)], 0.115, "copper", 9)).join(run([(-4.45, -2.62, 1.16), (-1.65, -2.62, 1.16), (-1.0, -2.42, 1.16), (0.85, -2.42, 1.16)], 0.115, "copper", 9))
    shape.join(run([(-4.4, 2.30, 1.30), (-1.75, 2.30, 1.30), (-1.0, 2.04, 1.38), (1.75, 2.04, 1.38)], 0.075, "pipe", 8)).join(run([(-5.0, 2.12, 1.24), (-2.0, 2.12, 1.24)], 0.05, "copper", 6))
    shape.join(run([(-4.4, -2.10, 1.26), (-1.85, -2.10, 1.26), (-1.05, -1.70, 1.42), (1.75, -1.70, 1.42)], 0.07, "copper", 8)).join(run([(-0.9, -1.60, 1.50), (1.75, -1.60, 1.50)], 0.04, "copper", 6))
    shape.join(run([(-3.45, 0.52, 1.72), (-0.1, 0.50, 1.62), (0.12, 0.30, 1.62), (0.12, -1.10, 1.62), (0.38, -1.38, 1.60), (1.75, -1.38, 1.60)], 0.062, "pipe", 8))
    shape.join(run([(-0.35, 1.12, 1.56), (0.45, 1.12, 1.66), (0.70, 1.32, 1.66), (0.70, 1.70, 1.60), (0.95, 1.90, 1.56), (1.75, 1.92, 1.56)], 0.052, "copper", 7))
    shape.join(run([(-7.2, 1.12, 1.78), (-5.75, 1.14, 1.78), (-5.15, 1.78, 1.76), (-3.4, 1.80, 1.74)], 0.042, "pipe", 6)).join(run([(-6.05, 0.92, 1.72), (-5.5, 0.95, 1.80), (-5.0, 1.16, 1.70), (-3.5, 1.18, 1.68)], 0.035, "copper", 6))
    shape.join(run([(-7.2, -0.52, 1.72), (-6.15, -0.52, 1.72), (-6.05, -0.3, 1.74), (-6.02, 0.92, 1.72)], 0.04, "pipe", 6))
    shape.join(run([(0.35, 0.95, 1.5), (0.28, 1.2, 1.35)], 0.05, "copper", 6))
    return shape


def pad(angle, half, y0, y1, rise, sides=2, material="nacelle", radius=ROUND - 0.03):
    profile = [(y0, radius - 0.06), (y0, radius + rise), (y1, radius + rise), (y1, radius - 0.06)]
    return lathe(profile, sides, material, None, False, angle - half, half * 2, ends=True)


def plates(shape, turn, spots, material="nacelle"):
    for t0, t1, d0, d1, rise in spots:
        a, b = (math.degrees(math.asin(max(-0.98, min(0.98, d / ROUND)))) for d in (d0, d1))
        shape.join(pad(turn + (a + b) / 2, (b - a) / 2, along(t0), along(t1), rise, max(1, round((b - a) / 14)), material))


def nacelle():
    front = 1.83
    dome = [(front + 2.41 * math.sin(math.radians(t)), 2.05 * math.cos(math.radians(t)) ** 0.92) for t in (0, 12, 24, 36, 47, 58, 68, 77, 85)]
    shape = lathe([(-9.62, 1.90), (-9.62, 1.98), (front, 2.05)] + dome[1:] + [(front + 2.41, 0.0)], 32, "nacelle")
    shape.join(lathe([(-7.4, 1.70), (-9.60, 1.93)], 20, "dark")).join(disc(-7.4, 1.72, 20, "black", False))
    for i in range(8):
        shape.join(pad(22.5 + 45 * i, 3.5, -9.80, -9.2, 0.12, 1)).join(Shape().join(bar((1.45, -9.4, 0), (1.45, -7.3, 0), 0.20, "machine", 5, smooth=True), turned(45 * i + 11)))

    plates(shape, 0, ((-6.25, -1.05, -0.72, 0.28, 0.05), (-6.1, -5.85, -0.6, 0.15, 0.10), (-5.35, -2.95, -1.22, -0.72, 0.08), (-5.35, -2.95, 0.78, 1.18, 0.08), (-7.55, -6.45, -0.35, 0.10, 0.07), (-4.1, -2.95, -0.5, 0.08, 0.10), (-1.85, -1.1, -0.45, 0.42, 0.10), (-0.98, -0.66, -0.4, 0.38, 0.08),
                      (-6.2, -5.6, 0.7, 1.35, 0.13), (-5.85, -5.5, -1.45, -1.05, 0.14), (-2.85, -2.6, -0.42, 0.25, 0.12), (-2.55, -1.95, -0.32, -0.1, 0.10), (-2.55, -1.95, 0.02, 0.2, 0.10), (-5.5, -5.05, -0.55, -0.2, 0.11), (0.32, 0.76, -1.15, -0.2, 0.07), (-2.2, -1.7, 0.75, 0.98, 0.13), (-3.95, -3.75, 0.2, 0.5, 0.12)))
    for i in range(4):
        plates(shape, 0, ((-5.05 + i * 0.5, -4.72 + i * 0.5, -1.05, -0.88, 0.095), (-5.15 + i * 0.48, -4.85 + i * 0.48, 0.9, 1.06, 0.095)), "dark")
    for d in (0.72, -0.86, 0.45):
        shape.join(Shape().join(roller((0, along(-6.3), 0), (0, along(-1.1), 0), 0.05, "nacelle", 6, 0.01), turned(math.degrees(math.asin(d / 2))) @ moved(0, 0, 2.0)))
    shape.join(Shape().join(pipe([(-0.18, along(-5.1), 2.12), (-0.18, along(-4.5), 2.12), (0.10, along(-4.2), 2.12), (0.10, along(-3.0), 2.12)], 0.045, "nacelle", 6, 0.12, 2)))

    plates(shape, 90, ((-6.6, -3.25, -0.95, 1.18, 0.09), (-3.1, -0.45, -0.85, -0.12, 0.06), (-1.75, -1.1, 0.05, 1.32, 0.10), (-1.05, -0.5, 0.0, 0.28, 0.08), (-1.05, -0.5, 1.0, 1.44, 0.10), (-7.6, -7.05, -1.42, -0.55, 0.06), (-2.65, -1.75, 1.02, 1.42, 0.13), (-1.95, -0.55, -1.2, -0.95, 0.08), (-5.9, -5.25, -0.12, 0.3, 0.12), (-4.2, -3.7, -0.1, 0.2, 0.12), (-6.2, -4.0, 1.2, 1.44, 0.10), (0.4, 0.65, -1.35, -0.9, 0.12)))
    on = turned(90 + math.degrees(0.05)) @ moved(0, 0, 2.06)
    shape.join(Shape().join(can((0, along(-4.71), 0), "z", [(0.0, 0.25), (0.14, 0.25), (0.14, 0.17), (0.04, 0.16), (0.04, 0.0)], "nacelle", 16), on))
    shape.join(Shape().join(can((0, along(-5.11), 0), "z", [(0.0, 0.16), (0.10, 0.16), (0.10, 0.11), (0.05, 0.10), (0.05, 0.0)], "nacelle", 14), on))

    plates(shape, 180, ((-9.1, -6.15, -1.05, 0.2, 0.05), (-5.9, -3.6, -0.95, -0.55, 0.06), (-5.9, -5.5, -0.5, 0.2, 0.09), (-3.85, -2.5, -0.55, 0.05, 0.07), (-2.4, -0.7, -0.1, 0.0, 0.09), (-1.95, -0.7, 0.3, 0.78, 0.09), (-8.7, -8.3, 0.3, 0.95, 0.07), (-6.5, -5.6, 0.35, 0.6, 0.09), (-1.95, -0.4, 0.95, 1.25, 0.08), (-2.4, -1.4, -0.8, -0.3, 0.08)))
    plates(shape, 270, ((-6.35, -4.2, -1.0, -0.4, 0.08),))
    return shape


def strut():
    shape = Shape()
    for x in (-0.11, 0.11):
        shape.join(block((x - 0.075, -21.75, 2.06), (x + 0.075, along(-2.0), 2.24), "strut"))
    shape.join(block((-0.06, -21.75, 2.08), (0.06, along(-2.0), 2.15), "strut"))
    shape.join(block((-0.30, along(-2.12), 1.9), (0.30, along(-1.42), 2.42), "nacelle", 0.07)).join(block((-0.32, along(-1.52), 1.95), (0.32, along(-1.40), 2.36), "nacelle"))
    rib = [(0.0, 0.10)]
    rib += [(0.70, 0.10), (0.72, 0.13), (1.10, 0.13), (1.12, 0.10)]
    for x in (-0.155, 0.155):
        shape.join(can((x, along(-1.42), 2.22), "y", rib + [(2.55, 0.085)], "strut", 8))
    base = along(1.02)
    rings = [[(-wide, y, 1.7), (wide, y, 1.7), (wide * 0.8, y, high), (-wide * 0.8, y, high)] for y, wide, high in ((base, 0.20, 2.34), (base + 0.25, 0.27, 2.42), (base + 0.75, 0.27, 2.36), (base + 1.18, 0.22, 2.12))]
    shape.join(loft(rings, "nacelle", smooth=False)).join(block((-0.15, base + 1.17, 1.92), (0.15, base + 1.205, 2.08), "black"))
    shape.join(loft([[(x, y, z) for y, z in ((-9.65, 1.6), (-9.65, 2.05), (-10.7, 2.05), (-11.0, 1.95))] for x in (-0.10, 0.10)], "nozzle_fin", smooth=False))
    shape.join(block((-0.30, -22.1, 1.90), (0.30, -21.35, 2.12), "strut", 0.03))
    for x in (-0.27, 0.27):
        shape.join(block((x - 0.05, -22.95, 1.68), (x + 0.05, -21.3, 2.20), "strut"))
    shape.join(can((0.0, -22.85, 1.93), "y", [(0.0, 0.0), (0.0, 0.11), (0.5, 0.14), (0.52, 0.10), (0.9, 0.10)], "olive", 7))
    return shape


def thrust():
    shape = lathe([(-12.32, 1.02), (-12.28, 1.08), (-11.9, 1.17), (-11.2, 1.30), (-10.35, 1.42), (-10.33, 1.30), (-9.6, 1.10)], 22, "nozzle")
    shape.join(lathe([(-11.2, 0.92), (-12.32, 1.02)], 22, "nozzle")).join(disc(-11.2, 0.93, 22, "black", False))
    shape.join(can((0, -11.2, 0), "-y", [(0.0, 0.76), (0.36, 0.76), (0.36, 0.64), (0.05, 0.62)], "metal", 14)).join(can((0, -11.2, 0), "-y", [(0.0, 0.42), (0.20, 0.42), (0.26, 0.34), (0.28, 0.0)], "ember", 10))
    for i in range(12):
        shape.join(block((-0.025, -11.45, 0.28), (0.025, -11.2, 0.66), "blackened"), turned(30 * i))
    for i in range(4):
        fin = [(-9.45, 1.0), (-9.45, 1.86), (-10.3, 1.70), (-11.55, 1.30), (-11.6, 1.18), (-10.4, 1.25)]
        shape.join(loft([[(x, y, z) for y, z in fin] for x in (-0.09, 0.09)], "nozzle_fin", smooth=False), turned(90 * i))
        shape.join(roller((1.12, -10.4, 0), (1.12, -8.6, 0), 0.16, "machine", 5), turned(90 * i + 32)).join(block((-0.2, -10.2, 1.0), (0.2, -8.8, 1.35), "machine"), turned(90 * i + 62))
    return shape


def vectral():
    shape = lathe([(-23.0, 1.74), (-22.1, 1.95), (-21.4, 2.02), (-20.96, 2.0)], 28, "vectral")
    shape.join(lathe([(-20.96, 2.0), (-21.3, 1.94), (-23.0, 1.74)], 28, "vectral"))
    for i in range(4):
        shape.join(lathe([(-22.7, 1.80), (-22.7, 1.895), (-21.6, 2.04), (-21.6, 1.95)], 3, "vectral", None, False, 90 * i - 15, 30, ends=True))
    for side in (1, -1):
        plate = [(-21.05, 1.90), (-21.75, 1.85), (-23.0, 0.32), (-23.0, -0.32), (-21.75, -1.85), (-21.05, -1.90)]
        spread = lambda y: 0.07 + (y + 23.0) * 0.12
        rings = [[((spread(y) + thick) * side, y, z) for y, z in plate] for thick in (0.0, 0.05)]
        shape.join(loft(rings, "vane", smooth=False))
        for y, z, r in ((-21.5, 0.85, 0.19), (-21.5, -0.85, 0.19), (-21.55, 1.38, 0.12), (-21.55, -1.38, 0.12), (-22.1, 0.45, 0.12), (-22.1, -0.45, 0.12)):
            for thick, way in ((0.056, side), (-0.006, -side)):
                shape.join(Shape().join(disc(0, r, 7, "black"), moved((spread(y) + thick) * side, y, z) @ turned(-90 * way, "Z")))
        shape.join(loft([[(x * side, y, z) for x, y in ((0.1, -22.5), (1.88, -22.0), (1.88, -21.7), (0.1, -21.3))] for z in (-0.045, 0.045)], "vane", smooth=False))
    shape.join(roller((0, -23.02, 0), (0, -21.3, 0), 0.12, "vane", 9)).join(block((-0.16, -23.0, -0.2), (0.16, -22.6, 0.2), "vane", 0.03))
    shape.join(pipe([(1.05 * math.sin(math.radians(a)), -21.05 + 0.95 * math.cos(math.radians(a)), 0) for a in range(-90, 91, 45)], 0.03, "vane", 5, 0.2, 1)).join(bar((0, -21.3, 0), (0, -20.1, 0), 0.05, "vane", 6, smooth=True))
    hoop = lathe([(-21.95, 1.10), (-21.95, 1.17), (-21.82, 1.17), (-21.82, 1.10), (-21.95, 1.10)], 18, "vane")
    return shape.join(hoop)


def engine():
    shape = nacelle().join(thrust()).join(vectral())
    arm = strut()
    for i in range(4):
        shape.join(arm, turned(45 + 90 * i))
    return shape


def turret():
    shape = can((0, 11.0, 1.92), "z", [(0.0, 0.74), (0.34, 0.72), (0.57, 0.67), (0.54, 0.60), (0.54, 0.0)], "turret", 22)
    for x, y in ((0.42, 11.35), (-0.42, 11.35), (0.45, 10.75), (-0.45, 10.75)):
        shape.join(can((x, y, 2.44), "z", [(0.0, 0.10), (0.10, 0.09), (0.11, 0.0)], "turret", 7))
    shape.join(block((-0.2, 10.6, 2.36), (0.2, 11.15, 2.84), "gun", 0.03))
    shape.join(bar((-0.4, 10.85, 2.86), (0.4, 10.85, 2.86), 0.14, "gun", 8, smooth=True))
    for side in (1, -1):
        x = 0.24 * side
        shape.join(can((x, 9.72, 2.91), "y", [(0.0, 0.0), (0.0, 0.105), (0.12, 0.105), (0.13, 0.07), (0.2, 0.07), (0.21, 0.105), (0.36, 0.105), (0.37, 0.09), (2.05, 0.1), (2.06, 0.12), (2.2, 0.12), (2.21, 0.07), (2.76, 0.065), (2.77, 0.045), (3.68, 0.04), (3.68, 0.055), (3.77, 0.055), (3.77, 0.0)], "turret", 9))
        shape.join(block((x - 0.05, 10.5, 2.9), (x + 0.05, 11.7, 3.03), "turret"))
        shape.join(roller((x + 0.13 * side, 10.3, 2.86), (x + 0.13 * side, 12.2, 2.86), 0.045, "turret", 7, 0.01))
        shape.join(roller((x, 10.08, 2.72), (x, 10.08, 2.85), 0.07, "turret", 7, 0.02)).join(roller((x, 10.12, 2.91), (x + 0.2 * side, 10.12, 2.91), 0.06, "turret", 7, 0.02))
        shape.join(block((x - 0.09, 11.0, 2.76), (x + 0.09, 11.35, 2.84), "turret"))
    return shape


def sorted_works(shape):
    for i, (face, material, smooth, uv) in enumerate(shape.faces):
        if material in ("works", "deck"):
            spots = [shape.corners[v] for v in face]
            way = sum(((b - spots[0]).cross(c - spots[0]) for b, c in zip(spots[1:], spots[2:])), Vector())
            way = way.normalized() if way.length > 1e-9 else Vector((0, 0, 1))
            if abs(way.z) > 0.55:
                material = ("deck" if material == "deck" else "works_top") if way.z > 0 else "works_under"
            else:
                material = "works_side" if abs(way.x) > 0.6 else "machine"
            shape.faces[i] = (face, material, smooth, uv)
    return shape


def wrapped(shape):
    for i, (face, material, smooth, uv) in enumerate(shape.faces):
        if material in WRAPPED:
            low, high = WRAPPED[material]
            spots = [shape.corners[v] for v in face]
            turns = [math.atan2(p.x, p.z) / math.tau if math.hypot(p.x, p.z) > 0.02 else None for p in spots]
            first = next((t for t in turns if t is not None), 0.0)
            turns = [None if t is None else t - round(t - first) for t in turns]
            real = [t for t in turns if t is not None] or [0.0]
            shape.faces[i] = (face, material, smooth, tuple((sum(real) / len(real) if t is None else t, (p.y - low) / (high - low)) for t, p in zip(turns, spots)))
    return shape


def clean(shape):
    kept = []
    for face, material, smooth, uv in shape.faces:
        keep = [i for i in range(len(face)) if (shape.corners[face[i]] - shape.corners[face[i - 1]]).length > 1e-5]
        spots = [shape.corners[face[i]] for i in keep]
        if len(keep) < 3 or sum(((b - spots[0]).cross(c - spots[0]) for b, c in zip(spots[1:], spots[2:])), Vector()).length < 1e-7:
            continue
        kept.append(([face[i] for i in keep], material, smooth, tuple(uv[i] for i in keep) if uv else None))
    shape.faces = kept
    return shape


AROUND = [Vector((math.sin(t) * r, math.cos(t) * r, z)).normalized() for z, r, count, shift in ((0.98, 0.2, 4, 0.3), (0.75, 0.66, 8, 0.1), (0.35, 0.94, 12, 0.2), (0.08, 1.0, 14, 0.05), (-0.25, 0.97, 12, 0.3), (-0.7, 0.71, 8, 0.2), (-0.98, 0.2, 4, 0.1)) for t in (math.tau * (i + shift) / count for i in range(count))] + [Vector((x, -0.8, 0.3)).normalized() for x in (-0.6, 0.6)]


def seen(tree, spot, normal):
    start = spot + normal * 0.004
    return sum(1 for way in AROUND if way.dot(normal) > 0.03 and tree.ray_cast(start, way)[0] is None)


def enough(counts, wanted=1):
    total = 0
    for count in counts:
        total += count
        if total >= wanted:
            return True
    return False


def visible(shape):
    solid = [face for face, material, _, _ in shape.faces if material != "glass"]
    tree = BVHTree.FromPolygons(shape.corners, solid)
    kept = []
    for entry in shape.faces:
        spots = [shape.corners[v] for v in entry[0]]
        normal = sum(((b - spots[0]).cross(c - spots[0]) for b, c in zip(spots[1:], spots[2:])), Vector()).normalized()
        middle = sum(spots, Vector()) / len(spots)
        tries = [middle] + [middle.lerp(s, k) for k in (0.92, 0.5) for s in spots] + [a.lerp(b, k).lerp(middle, 0.06) for a, b in zip(spots, spots[1:] + spots[:1]) for k in (0.25, 0.5, 0.75)]
        if entry[1] == "glass" or enough(seen(tree, spot, normal) for spot in tries):
            kept.append(entry)
    shape.faces = kept
    return shape


def worn(shape):
    for i, (face, material, smooth, uv) in enumerate(shape.faces):
        if material in BANDS:
            places = []
            for p in (shape.corners[v] for v in face):
                turn = (p.z + 0.3 * p.x) % 2
                places.append(((p.y + 0.5 * p.x - RUN[0]) / (RUN[1] - RUN[0]), (BANDS.index(material) + 0.12 + 0.76 * abs(1 - turn)) / len(BANDS)))
            shape.faces[i] = (face, "fittings", smooth, tuple(places))
    return shape


def shapes():
    body = Shape()
    for part in (head, chin, canopy, pilot, droid, neck, collar, front_bay, main_deck, tail, pipes):
        body.join(part())
    body.join(both(pylon()))
    right = wrapped(engine())
    body.join(right, moved(ENGINE[0], 0, ENGINE[1])).join(right, moved(-ENGINE[0], 0, ENGINE[1]) @ scaled(x=-1))
    return {"body": worn(sorted_works(visible(clean(body)))), "part1": worn(visible(clean(turret())))}


COLOURS = {
    "frame": ((0.17, 0.235, 0.275), 0.55), "blue": ((0.40, 0.375, 0.31), 0.6), "lip": ((0.42, 0.40, 0.35), 0.6), "gun": ((0.15, 0.15, 0.145), 0.45),
    "barrel": ((0.36, 0.35, 0.32), 0.55), "rust": ((0.33, 0.13, 0.04), 0.7),
    "metal": ((0.22, 0.225, 0.22), 0.45), "blackened": ((0.045, 0.046, 0.05), 0.5),
    "ember": ((0.17, 0.02, 0.012), 0.35), "dark": ((0.03, 0.03, 0.03), 0.7), "black": ((0.006, 0.006, 0.007), 0.9), "cabin": ((0.03, 0.032, 0.035), 0.7), "suit": ((0.62, 0.17, 0.035), 0.8),
    "vest": ((0.55, 0.55, 0.50), 0.8), "helmet": ((0.70, 0.69, 0.65), 0.4), "droid": ((0.62, 0.59, 0.51), 0.45),
}


def materials(folder):
    made = {name: kit.painted(name, folder, 100) for name in PAINTED}
    made.update({name: kit.plain(name, colour, rough) for name, (colour, rough) in COLOURS.items() if name not in BANDS})
    made.update(glass=kit.plain("glass", (0.05, 0.07, 0.09), 0.04, clear=0.16, coat=1), visor=kit.plain("visor", (0.35, 0.09, 0.01), 0.08, coat=1))
    return made


def assemble(folder, opened=0):
    paint = materials(folder)
    things = {}
    for name, shape in shapes().items():
        things[name] = kit.build(name, kit.sheet_uv(shape, SHEETS), paint)
        print(name, "triangles", shape.triangles())
    return things
