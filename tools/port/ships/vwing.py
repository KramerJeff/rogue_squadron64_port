import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from mathutils import Vector

import kit
from awing import pilot, tidy
from kit import Shape, ball, bar, disc, lathe, loft, moved, pane, scaled, turned, upright

SHEETS = {
    "deck": ((0, 1), (-5.1, 5.1), (-6.9, 11.6)), "belly": ((0, 1), (-5.1, 5.1), (-6.9, 11.6)),
    "wing_r": ((0, 1), (4.7, 16.3), (-6.9, 4.0)), "wing_l": ((0, 1, -1), (4.7, 16.3), (-6.9, 4.0)),
    "low_r": ((0, 1), (4.7, 16.3), (-6.9, 4.0)), "low_l": ((0, 1, -1), (4.7, 16.3), (-6.9, 4.0)),
    "side_r": ((1, 2), (4.4, 11.6), (-2.4, 1.4)), "side_l": ((1, 2), (4.4, 11.6), (-2.4, 1.4)),
    "spine": ((0, 1), (-1.5, 1.5), (-4.5, 8.6)),
}
WIDE = ((-8.4, 16.4), (-8.4, 11.8))
POD_LONG, NOZZLE_LONG = (-5.4, 5.0), (-7.7, -5.9)
PAINTED = (*SHEETS, "trim", "metal", "pod", "nozzle")

CLOSE = {
    "cockpit": ((-0.62, 0.72, 0.5), (0, 7.4, 0.2), 9), "stern": ((0.4, -1, 0.35), (0, -6.4, 0.2), 13), "gun": ((-0.45, 1, 0.12), (-10.34, 4, -2), 7),
    "shoulder": ((-0.5, 1, 0.12), (-5.2, 3, -0.3), 9), "under": ((0.35, 0.5, -0.8), (0, -1, -2), 17), "wing": ((0.35, 0.1, 0.95), (10.5, -1, -1), 16),
    "fins": ((0.3, -0.75, 0.85), (0, -4.9, 1.3), 9), "flap": ((0.75, -0.8, 0.55), (6.4, -6.4, 0.6), 7), "nose": ((0.25, 1, 0.55), (0, 10, -1.2), 8),
    "pod": ((0.35, -1, -0.15), (10.34, -4, -2), 7), "drives": ((0.55, 0.25, 0.8), (1, -0.5, 1.5), 12), "belt": ((1, 0.35, 0.1), (4.5, 6, 0), 13),
}

SHOULDER, SIDE, REAR, NOTCH = 4.6, 3.82, -6.73, (0.98, -6.17)
TOP, LOW = 1.25, -1.16
WINGS = [(4.95, 3.82, -6.73, 1.07, 0.20), (12.76, 2.79, -3.80, -1.29, -1.65), (16.10, 2.29, -2.49, -3.09, -3.46)]
POD = (10.34, -2.12)
MUZZLE = (10.34, 5.94, -2.29)
ENGINE = (2.46, 0.18)
APEX = Vector((0.54, 7.36, 1.55))
BROW = Vector((1.43, 8.45, -0.42))
FACET = Vector((3.852, 0.0929, 1.7916))
HATCH = (1.25, 3.55, -5.75, -4.20)
BAY = (1.36, 2.36, -3.30, -0.65)
VENTS = [(0.60, 0.96, y - 0.19, y + 0.19) for y in (0.95, 0.17, -0.61, -1.39)]


def block(low, high, material, cut=0.0):
    low, high = zip(*(sorted(pair) for pair in zip(low, high)))
    shape = kit.block(low, high, material, cut)
    if cut:
        shape.faces.append(([3, 2, 1, 0], material, False, None))
    return shape


def rim(points, width, frame, fill, deep, inside=(0, 0, 0), way=None):
    shape = pane(points, width, frame, fill, deep, inside)
    count = len(points)
    if way:
        for i in range(count * 2, count * 5):
            back = i < count * 4
            shape.corners[i] = shape.corners[i - count * (2 if back else 3)] + Vector(way) * (1 if back else 0.5)
    shape.faces = [f for i, f in enumerate(shape.faces) if i >= count * 4 or i % 4 < 2]
    return shape


def between(table, x, k):
    a, b = next(((a, b) for a, b in zip(table, table[1:]) if x <= b[0]), table[-2:])
    return a[k] + (b[k] - a[k]) * (x - a[0]) / (b[0] - a[0])


def wing_top(x):
    return between(WINGS, x, 3)


def half_width(y):
    return 3.71 - (y - SHOULDER) * 1.24 / 6.82


def deck_at(y):
    return TOP - max(0, y - SHOULDER) * 2.96 / 6.82


def on_facet(y, z):
    return Vector((APEX.x - (FACET.y * (y - APEX.y) + FACET.z * (z - APEX.z)) / FACET.x, y, z))


def crown(y):
    return on_facet(y, APEX.z + (APEX.y - y) * 0.2)


def foot(y):
    return on_facet(y, deck_at(y))


def flip(p):
    return Vector((-p[0], p[1], p[2]))


def flat(points, material, way):
    return tidy(Shape().add(points, [tuple(range(len(points)))], material, False), way)


def port(shape):
    out = Shape().join(shape, scaled(x=-1))
    out.faces = [(f, m[:-2] + "_l" if m.endswith("_r") else m, s, uv) for f, m, s, uv in out.faces]
    return out


def both(shape):
    return Shape().join(shape).join(port(shape))


def grid(xs, ys, holes, z, material):
    shape = Shape()
    for a, b in zip(xs, xs[1:]):
        for c, d in zip(ys, ys[1:]):
            x, y = (a + b) / 2, (c + d) / 2
            if not any(h[0] < x < h[1] and h[2] < y < h[3] for h in holes):
                shape.add([(a, c, z), (b, c, z), (b, d, z), (a, d, z)], [(0, 1, 2, 3)], material, False)
    return shape


def cuts(low, high, holes, k):
    return sorted({low, high, *(v for h in holes for v in (h[k], h[k + 1]))})


def pocket(hole, top, deep, wall, floor):
    x0, x1, y0, y1 = hole
    z = top - deep
    shape = flat([(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)], floor, (0, 0, 1))
    for a, b, way in (((x0, y0), (x1, y0), (0, 1, 0)), ((x1, y0), (x1, y1), (-1, 0, 0)), ((x1, y1), (x0, y1), (0, -1, 0)), ((x0, y1), (x0, y0), (1, 0, 0))):
        shape.join(flat([(*a, z), (*b, z), (*b, top), (*a, top)], wall, way))
    return shape


def rod(a, b, r, material="steel", sides=12):
    return bar(a, b, r * 2, material, sides, None, 0, True)


def pipe(points, r, material="steel", sides=10):
    path = [Vector(points[0])]
    for a, b, c in zip(points, points[1:], points[2:]):
        path += kit.rounded(a, b, c, r * 3)
    path.append(Vector(points[-1]))
    rings, side = [], Vector((0, 1, 0))
    for i, here in enumerate(path):
        way = (path[min(i + 1, len(path) - 1)] - path[max(i - 1, 0)]).normalized()
        side = (side - way * side.dot(way)).normalized()
        up = side.cross(way)
        rings.append([here + (side * math.cos(t) + up * math.sin(t)) * r for t in (math.tau * k / sides for k in range(sides))])
    return loft(rings, material)


def nose():
    shape = Shape()
    w = half_width
    at = lambda x, y: Vector((x, y, deck_at(y)))
    shape.join(flat([at(-w(8.45), 8.45), at(w(8.45), 8.45), at(2.47, 11.42), at(-2.47, 11.42)], "deck", (0, 0, 1)))
    shape.join(flat([(-2.47, 11.09, -2.28), (2.47, 11.09, -2.28), (3.71, SHOULDER, LOW), (-3.71, SHOULDER, LOW)], "belly", (0, 0, -1)))
    lip = [Vector(p) for p in ((-2.47, 11.42, -1.71), (2.47, 11.42, -1.71), (2.47, 11.09, -2.28), (-2.47, 11.09, -2.28))]
    shape.join(rim(lip, (0.13, 0.30, 0.13, 0.30), "trim", "dark", 0.5))
    up, out = Vector((0, 0.33, 0.57)).normalized(), Vector((0, 0.57, -0.33)).normalized()
    for i in range(17):
        x = -2.04 + i * 0.255
        base = Vector((x, 11.09, -2.28))
        rows = [[base + Vector((dx, 0, 0)) + up * h - out * d for dx, d in ((-0.05, 0.05), (0.05, 0.05), (0.05, 0.23), (-0.05, 0.23))] for h in (0.12, 0.54)]
        shape.join(loft(rows, "steel", smooth=False))
    half = flat([at(3.71, SHOULDER), at(w(8.45), 8.45), at(BROW.x, 8.45), foot(SHOULDER)], "deck", (0, 0, 1))
    half.join(flat([(3.71, SHOULDER, TOP), (2.47, 11.42, -1.71), (2.47, 11.09, -2.28), (3.71, SHOULDER, LOW)], "side_r", (1, 0, 0)))
    lift = Vector((0, 2.96, 6.82)).normalized() * 0.04
    window = [at(x, y) + lift for x, y in ((0.72, 10.55), (2.40, 10.55), (2.33, 11.05), (0.72, 11.05))]
    half.join(pane(window, 0.05, "trim", "dark", 0.045))
    for z in (-0.06, -0.48, -1.00):
        a, b = Vector((half_width(5.28), 5.28, z)), Vector((half_width(4.90), 4.90, z))
        tall = Vector((0, 0, 0.28))
        half.join(pane([a, b, b + tall, a + tall], 0.05, "trim", "dark", 0.06, (0, 5, z)), moved(0.05, 0, 0))
    return shape.join(both(half))


def louvres():
    a, b = Vector((3.71, SHOULDER, 0)), Vector((4.95, SIDE, 0))
    along = (b - a).normalized()
    out = Vector((-along.y, along.x, 0))
    if out.y < 0:
        out = -out
    shape = rim([a + Vector((0, 0, TOP)), b + Vector((0, 0, TOP)), b + Vector((0, 0, LOW)), a + Vector((0, 0, LOW))], 0.21, "trim", "dark", 1.0)
    for i in range(5):
        z = LOW + 0.32 + i * 0.41
        rows = [[a + along * s - out * d + Vector((0, 0, z + h)) for d, h in ((0.04, 0.0), (0.46, 0.20), (0.46, 0.27), (0.04, 0.12))] for s in (0.2, 1.27)]
        shape.join(loft(rows, "slat", smooth=False))
    return shape


def hull():
    shape = Shape()
    holes = [HATCH, *VENTS]
    holes += [(-h[1], -h[0], h[2], h[3]) for h in holes]
    shape.join(grid(cuts(-4.95, 4.95, holes, 0), cuts(NOTCH[1], SIDE, holes, 2), holes, TOP, "deck"))
    shape.join(flat([(-4.95, SIDE, TOP), (4.95, SIDE, TOP), (3.71, SHOULDER, TOP), (-3.71, SHOULDER, TOP)], "deck", (0, 0, 1)))
    shape.join(flat([(-4.95, SIDE, LOW), (4.95, SIDE, LOW), (3.71, SHOULDER, LOW), (-3.71, SHOULDER, LOW)], "belly", (0, 0, -1)))
    shape.join(flat([(-4.95, SIDE, LOW), (4.95, SIDE, LOW), (4.95, NOTCH[1], LOW), (-4.95, NOTCH[1], LOW)], "belly", (0, 0, -1)))
    back = -5.70
    shape.join(flat([(-0.98, back, LOW), (0.98, back, LOW), (0.98, back, TOP), (-0.98, back, TOP)], "dark", (0, -1, 0)))
    shape.join(flat([(-0.98, back, TOP - 0.12), (0.98, back, TOP - 0.12), (0.98, NOTCH[1], TOP - 0.12), (-0.98, NOTCH[1], TOP - 0.12)], "gear", (0, 0, -1)))
    shape.join(flat([(-0.98, back, LOW + 0.12), (0.98, back, LOW + 0.12), (0.98, NOTCH[1], LOW + 0.12), (-0.98, NOTCH[1], LOW + 0.12)], "gear", (0, 0, 1)))
    for z in (TOP - 0.12, LOW):
        shape.join(flat([(-0.98, NOTCH[1], z), (0.98, NOTCH[1], z), (0.98, NOTCH[1], z + 0.12), (-0.98, NOTCH[1], z + 0.12)], "trim", (0, -1, 0)))
    half = louvres()
    for z, way, skin in ((TOP, 1, "deck"), (LOW, -1, "belly")):
        half.join(flat([(0.98, NOTCH[1], z), (4.95, NOTCH[1], z), (4.95, REAR, z), (0.98, REAR, z)], skin, (0, 0, way)))
    half.join(flat([(4.95, SIDE, TOP), (4.95, REAR, TOP), (4.95, REAR, LOW), (4.95, SIDE, LOW)], "trim", (1, 0, 0)))
    half.join(flat([(0.98, back, TOP), (0.98, REAR, TOP), (0.98, REAR, LOW), (0.98, back, LOW)], "gear", (-1, 0, 0)))
    for hole in VENTS:
        half.join(pocket(hole, TOP, 0.22, "gear", "dark"))
        half.join(block((0.76, hole[2], TOP - 0.2), (0.80, hole[3], TOP - 0.05), "gear"))
    return shape.join(both(half)).join(block((-0.72, -5.95, TOP - 0.01), (0.72, -2.6, TOP + 0.05), "deck", 0.03))


def hatch():
    x0, x1, y0, y1 = HATCH
    shape = pocket(HATCH, TOP, 0.42, "gear", "dark")
    rim = TOP + 0.04
    for low, high in (((x0 - 0.1, y0 - 0.1), (x1 + 0.1, y0)), ((x0 - 0.1, y1), (x1 + 0.1, y1 + 0.1)), ((x0 - 0.1, y0), (x0, y1)), ((x1, y0), (x1 + 0.1, y1)), ((2.02, y0), (2.14, y1)), ((2.78, y0), (2.90, y1))):
        shape.join(block((*low, TOP - 0.12), (*high, rim), "trim"))
    for x in (3.02, 3.22, 3.42):
        shape.join(block((x - 0.05, y0, TOP - 0.40), (x + 0.05, y1, TOP - 0.10), "steel"))
    shape.join(block((1.38, -4.95, TOP - 0.40), (1.90, -4.42, TOP + 0.02), "trim", 0.04))
    shape.join(block((1.38, -5.65, TOP - 0.40), (1.90, -5.12, TOP - 0.16), "steel", 0.04))
    unit = block((ENGINE[0] - 0.17, -7.36, TOP - 0.10), (ENGINE[0] + 0.17, -4.62, TOP + 0.24), "pale", 0.05)
    unit.join(flat([(ENGINE[0] + dx, y, TOP - 0.10) for dx, y in ((-0.17, -7.36), (0.17, -7.36), (0.17, -4.62), (-0.17, -4.62))], "pale", (0, 0, -1)))
    unit.join(block((ENGINE[0] - 0.21, -7.10, TOP - 0.12), (ENGINE[0] + 0.21, -6.92, TOP + 0.28), "steel"))
    return shape.join(unit)


def drive():
    x0, x1, z, y0, y1 = 1.24, 3.71, 1.69, -3.76, 3.0
    holes = [BAY, (2.47, 2.55, -3.5, 2.75)]
    shape = grid(cuts(x0, x1, holes, 0), cuts(y0, y1, holes, 2), holes, z, "deck")
    low = [(1.09, TOP), (4.00, TOP)]
    shape.join(flat([(x0, y0, z), (x0, y1, z), (low[0][0], y1, TOP), (low[0][0], y0, TOP)], "trim", (-1, 0, 0)))
    shape.join(flat([(x1, y0, z), (x1, y1, z), (low[1][0], y1, TOP), (low[1][0], y0, TOP)], "trim", (1, 0, 0.6)))
    for y, way in ((y0, -1), (y1, 1)):
        shape.join(flat([(x0, y, z), (x1, y, z), (low[1][0], y, TOP), (low[0][0], y, TOP)], "trim", (0, way, 0)))
    shape.join(pocket(holes[1], z, 0.12, "gear", "dark")).join(pocket(BAY, z, 0.30, "gear", "dark"))
    a, b, c, d = BAY
    floor = z - 0.30
    for low, high, tall in (((a + 0.10, c + 0.15), (a + 0.24, d - 0.15), 0.24), ((a + 0.36, c + 0.20), (b - 0.12, c + 0.42), 0.20), ((a + 0.36, c + 0.60), (a + 0.62, c + 1.35), 0.25), ((a + 0.72, c + 0.60), (b - 0.12, c + 0.86), 0.18),
                            ((a + 0.72, c + 1.04), (b - 0.12, c + 1.35), 0.22), ((a + 0.36, c + 1.55), (b - 0.12, c + 1.72), 0.20), ((a + 0.36, c + 1.88), (b - 0.12, c + 2.05), 0.20), ((a + 0.36, c + 2.21), (b - 0.12, c + 2.38), 0.20)):
        shape.join(block((*low, floor), (*high, floor + tall), "gear", 0.03))
    return shape


def spine():
    rows = []
    for y, top in ((4.61, 2.10), (4.55, 2.10), (2.0, 2.10), (-0.6, 2.10), (-3.17, 2.10), (-3.45, 1.90), (-4.24, TOP + 0.02)):
        t = (4.61 - y) / 8.85
        base = foot(4.61).x + (0.29 - foot(4.61).x) * t
        cap = crown(4.61).x + (0.14 - crown(4.61).x) * t
        tall = top - TOP
        ring = [(base, 0.0), (base + (cap - base) * 0.80, 0.80), (base + (cap - base) * 0.94, 0.94), (cap * 0.72, 1.0)]
        rows.append([(x, y, TOP - 0.02 + tall * h + 0.02 * h) for x, h in ring] + [(-x, y, TOP - 0.02 + tall * h + 0.02 * h) for x, h in ring[::-1]])
    shape = loft(rows, "spine", caps=(False, True))
    for y in (4.45, 0.55):
        t = (4.61 - y) / 8.85
        base, cap = foot(4.61).x + (0.29 - foot(4.61).x) * t + 0.035, crown(4.61).x + (0.14 - crown(4.61).x) * t + 0.03
        ring = [(base, 0.0), (cap + 0.05, 0.80), (cap + 0.01, 0.84), (cap * 0.72, 0.89)]
        shape.join(loft([[(x, k, TOP + h) for x, h in ring] + [(-x, k, TOP + h) for x, h in ring[::-1]] for k in (y - 0.09, y + 0.09)], "frame", smooth=False))
    return shape


def canopy():
    shape = pane([flip(APEX), APEX, BROW, flip(BROW)], (0.12, 0.13, 0.16, 0.13), "frame", "glass", 0.10, (0, 6.5, 0.5))
    roof = [flip(APEX), APEX, crown(4.61), flip(crown(4.61))]
    shape.join(flat(roof, "frame", (0, 0, 1))).join(flat([p - Vector((0, 0, 0.09)) for p in roof], "cabin", (0, 0, -1)))
    half = pane([APEX, crown(5.30), foot(5.95), BROW], (0.12, 0.15, 0.13, 0.13), "frame", "glass", 0.10, (0, 6.5, 0.5))
    half.join(flat([crown(5.30), crown(4.61), foot(4.61), foot(5.95)], "frame", (1, 0, 0.3)))
    half.join(flat([crown(5.30) - Vector((0.05, 0, 0)), foot(5.95) - Vector((0.05, 0, 0)), foot(5.2) - Vector((0.05, 0, 0))], "cabin", (-1, 0, 0)))
    return shape.join(both(half))


def cockpit():
    floor, back = -0.72, 5.25
    shape = flat([(-BROW.x, 8.45, floor), (BROW.x, 8.45, floor), (foot(back).x, back, floor), (-foot(back).x, back, floor)], "cabin", (0, 0, 1))
    shape.join(flat([(-BROW.x, 8.44, floor), (BROW.x, 8.44, floor), BROW, flip(BROW)], "cabin", (0, -1, 0)))
    a, b = foot(back), crown(back)
    shape.join(flat([(-a.x, back, floor), (a.x, back, floor), a, b - Vector((0, 0, 0.03)), flip(b) - Vector((0, 0, 0.03)), flip(a)], "cabin", (0, 1, 0)))
    half = flat([(foot(back).x, back, floor), (BROW.x, 8.45, floor), BROW, foot(back)], "cabin", (-1, 0, 0))
    half.join(block((0.52, 6.3, floor), (0.86, 7.9, -0.02), "panel", 0.04)).join(block((0.60, 6.9, -0.03), (0.78, 7.6, 0.02), "gear"))
    half.join(bar((0.34, 5.78, 0.3), (0.24, 5.78, 1.32), 0.07, "strap"))
    shape.join(both(half))
    shape.join(block((-0.50, 7.72, floor), (0.50, 8.32, -0.22), "panel", 0.05)).join(block((-0.40, 7.70, -0.62), (0.40, 7.74, -0.30), "gear"))
    for x in (-0.22, 0.0, 0.22):
        shape.join(block((x - 0.08, 7.68, -0.52), (x + 0.08, 7.71, -0.36), "lamp"))
    shape.join(block((-0.42, 5.62, floor), (0.42, 5.98, 1.05), "seat", 0.08)).join(block((-0.42, 5.98, floor), (0.42, 6.9, -0.28), "seat", 0.05)).join(block((-0.26, 5.72, 1.0), (0.26, 5.94, 1.34), "seat", 0.05))
    man = pilot()
    for side in (1, -1):
        man.join(ball((0.17 * side, -1.12 + 0.06, 2.43), (0.13, 0.22, 0.15), "crest", 10, 6))
    man.join(ball((0, -1.12 + 0.02, 2.30), (0.045, 0.385, 0.335), "crest", 8, 8, bottom=90))
    return shape.join(man, moved(0, 6.86 + 1.12 * 0.85, -0.98) @ scaled(0.85, 0.85, 0.85))


def wing():
    stops = [4.95, 5.5, 10.0, 12.76, 16.10]
    rings = []
    for x in stops:
        front, rear, top, low = (between(WINGS, x, k) for k in (1, 2, 3, 4))
        c = 0.055
        rings.append([(x, rear + c, top), (x, front - c, top), (x, front, top - c), (x, front, low + c), (x, front - c, low), (x, rear + c, low), (x, rear, low + c), (x, rear, top - c)])
    shape = loft(rings, "trim", smooth=False)
    shape.faces = [(f, {0: "wing_r", 4: "low_r"}.get(i % 8, m) if i < 32 else m, s, uv) for i, (f, m, s, uv) in enumerate(shape.faces)]
    del shape.faces[8 + 2]
    a, b = rings[1], rings[2]
    shape.join(rim([a[2], b[2], b[3], a[3]], (0.12, 0.22, 0.12, 0.22), "trim", "dark", 0.5, (7.7, 0, -0.5)))
    rail = [[(x, between(WINGS, x, 1) - d, (between(WINGS, x, 3) + between(WINGS, x, 4)) / 2 + h) for d, h in ((0.10, -0.03), (0.10, 0.03), (0.3, 0.03), (0.3, -0.03))] for x in (5.7, 9.8)]
    shape.join(loft(rail, "steel", smooth=False))

    def raised(x0, x1, y0, y1, up, skin="wing_r", inset=0.04):
        ring = lambda cut, h: [(x, y, wing_top(x) + h) for x, y in ((x0 + cut, y0 + cut), (x1 - cut, y0 + cut), (x1 - cut, y1 - cut), (x0 + cut, y1 - cut))]
        shape.join(loft([ring(0, -0.02), ring(0, up - inset), ring(inset, up)], skin, smooth=False))

    raised(9.85, 11.20, -0.05, 2.20, 0.07)
    raised(10.30, 10.80, 0.35, 0.95, 0.19)
    raised(9.80, 11.25, -0.95, -0.50, 0.06)
    raised(6.02, 6.86, -1.40, 3.30, 0.07)
    raised(5.98, 6.92, -4.35, -2.90, 0.05)
    raised(14.80, 15.45, 1.35, 1.95, 0.05)
    raised(14.80, 15.45, 0.55, 1.15, 0.05)
    return shape


def duct():
    ring = [(4.90, 0.35), (7.83, -0.28), (7.46, -1.45), (7.36, -1.55), (4.90, -1.55)]
    front = lambda x: 3.30 - (x - 4.95) * 0.129
    shape = loft([[(x, -4.88, z) for x, z in ring], [(x, front(x), z) for x, z in ring]], "metal", caps=(False, False), smooth=False)
    for y0, deep, width in ((None, 1.6, 0.13), (-4.88, 0.10, 0.15)):
        at = lambda x, z: Vector((x, front(x) if y0 is None else y0, z))
        shape.join(rim([at(4.90, 0.24), at(7.77, -0.46), at(7.42, -1.55), at(4.90, -1.55)], width, "trim", "dark" if y0 is None else "metal", deep, (6, 0, -0.8), (0, -deep if y0 is None else deep, 0)))
    shape.join(block((5.45, 1.9, -1.30), (6.95, 2.72, -0.72), "gear", 0.06))
    shape.join(bar((5.1, 2.95, -0.50), (7.5, 2.65, -0.50), 0.08, "steel"))
    for y in (1.9, -3.5):
        shape.join(loft([[(x + (0.03 if x > 5 else 0), k, z - (0.03 if z < -1 else 0)) for x, z in ring[1:]] + [(4.90, k, -0.2)] for k in (y - 0.12, y + 0.12)], "metal", smooth=False))
    return shape


def mouth(sign):
    place = lambda profile: [(y * sign, r) for y, r in profile][::sign]
    shape = lathe(place([(4.84, 0.99), (4.84, 0.90), (4.66, 0.90)]), 36, "trim")
    shape.join(lathe(place([(4.66, 0.90), (4.66, 0.74)]), 36, "dark")).join(lathe(place([(4.66, 0.74), (4.80, 0.74), (4.80, 0.64), (4.42, 0.64)]), 36, "trim")).join(lathe(place([(4.42, 0.64), (4.42, 0.0)]), 36, "dark"))
    for i in range(6):
        shape.join(block((-0.10, 4.6, 0.72), (0.10, 4.82, 0.92), "trim") if sign > 0 else block((-0.10, -4.82, 0.72), (0.10, -4.6, 0.92), "trim"), turned(30 + 60 * i, "Y"))
    y0, y1 = sorted((4.40 * sign, 4.62 * sign))
    for i in range(7):
        x = -0.48 + i * 0.16
        tall = math.sqrt(0.645 ** 2 - (abs(x) + 0.03) ** 2)
        shape.join(block((x - 0.03, y0, -tall), (x + 0.03, y1, tall), "slat"))
    for z in (-0.24, 0.24):
        shape.join(block((-0.585, min(4.6 * sign, 4.68 * sign), z - 0.03), (0.585, max(4.6 * sign, 4.68 * sign), z + 0.03), "steel"))
    return shape


def cannon():
    shape = lathe([(-5.28, 0.99), (-5.20, 1.06), (-3.42, 1.07), (-3.40, 1.03), (-3.28, 1.03), (-3.26, 1.07), (1.50, 1.07), (1.52, 1.03), (1.64, 1.03), (1.66, 1.07), (3.44, 1.07), (3.46, 1.03), (3.56, 1.03), (3.58, 1.07), (4.76, 1.06), (4.84, 0.99)], 36, "pod", POD_LONG)
    shape.join(mouth(1)).join(mouth(-1), moved(0, -0.44, 0))
    drop = MUZZLE[2] - POD[1]
    gun = lathe([(4.40, 0.25), (4.92, 0.25), (4.95, 0.19), (5.02, 0.19), (5.05, 0.23), (5.12, 0.23), (5.15, 0.19), (5.22, 0.19), (5.25, 0.23), (5.32, 0.23), (5.35, 0.13), (5.58, 0.13), (5.61, 0.19), (5.68, 0.20), (5.74, 0.17), (5.76, 0.14), (5.79, 0.14), (5.81, 0.19), (5.92, 0.20), (5.94, 0.18), (5.94, 0.10)], 20, "gun")
    gun.join(lathe([(5.94, 0.10), (5.6, 0.09), (5.6, 0.0)], 14, "dark"))
    shape.join(gun, moved(0, 0, drop))
    skid = loft([[(x, y, z) for x, z in ((-0.13, -1.02), (0.13, -1.02), (0.10, -1.13), (-0.10, -1.13))] for y in (-3.1, 1.4)], "steel", smooth=False)
    return Shape().join(shape.join(skid), moved(POD[0], 0, POD[1]))


def engine():
    bell = lathe([(-7.56, 0.80), (-7.56, 0.90), (-7.46, 0.92), (-7.42, 0.89), (-7.34, 0.89), (-7.30, 0.92), (-6.64, 0.90), (-6.60, 0.82), (-5.9, 0.80)], 36, "nozzle", NOZZLE_LONG)
    bell.join(lathe([(-6.70, 0.50), (-6.70, 0.70), (-7.10, 0.74), (-7.56, 0.80)], 36, "gear")).join(lathe([(-6.62, 0.0), (-6.62, 0.38), (-6.70, 0.50)], 36, "hot"))
    for i in range(12):
        bell.join(block((-0.03, -7.35, 0.62), (0.03, -6.72, 0.76), "gear"), turned(30 * i, "Y"))
    shape = Shape().join(bell, moved(ENGINE[0], 0, ENGINE[1]))
    corners = [(0.98, TOP), (4.95, TOP), (4.95, LOW), (0.98, LOW)]
    shape.join(rim([(x, REAR, z) for x, z in corners], 0.17, "trim", "dark", 0.88, (3, 0, 0)))
    shape.join(block((1.15, REAR + 0.5, LOW + 0.1), (1.36, REAR + 0.02, TOP - 0.1), "pale"))
    y = REAR + 0.22
    shape.join(pipe([(4.20, y, -0.98), (4.20, y, -0.15), (3.70, y, -0.02), (3.18, y, -0.72), (3.18, y, -0.98)], 0.10, "pale")).join(pipe([(3.94, y, -0.98), (3.92, y, -0.40), (3.66, y, -0.32), (3.42, y, -0.72), (3.42, y, -0.98)], 0.07))
    shape.join(rod((4.58, y, -0.98), (4.58, y, 1.06), 0.08)).join(rod((3.62, y, 0.25), (4.72, y, 0.25), 0.07)).join(rod((4.20, y + 0.1, 0.25), (4.20, y + 0.1, 1.06), 0.12)).join(rod((3.75, y + 0.1, 0.40), (3.75, y + 0.1, 1.06), 0.09))
    shape.join(block((3.48, REAR + 0.5, 0.55), (4.70, REAR + 0.2, 0.68), "gear")).join(block((1.40, REAR + 0.5, -0.95), (2.90, REAR + 0.18, -0.80), "gear", 0.03)).join(block((4.02, REAR + 0.5, 0.80), (4.38, REAR + 0.12, 1.02), "steel", 0.03))
    collar = lathe([(-6.70, 0.86), (-6.70, 1.00), (-6.55, 1.02), (-6.3, 1.02)], 30, "gear")
    return shape.join(collar, moved(ENGINE[0], 0, ENGINE[1]))


def stern():
    shape = Shape()
    shape.join(rod((0, -5.98, 0.42), (0, -5.98, TOP - 0.10), 0.27, "pale", 18)).join(rod((0, -5.98, 0.34), (0, -5.98, 0.46), 0.34, "steel", 18)).join(rod((0, -5.98, 0.76), (0, -5.98, 0.84), 0.31, "steel", 18))
    loop = lathe([(-0.10, 0.52), (-0.07, 0.59), (0.0, 0.62), (0.07, 0.59), (0.10, 0.52), (0.07, 0.45), (0.0, 0.42), (-0.07, 0.45), (-0.10, 0.52)], 28, "steel")
    shape.join(loop, moved(0, -5.98, -0.38) @ scaled(1.0, 1, 1.0)).join(disc(0, 0.44, 24, "gear", False), moved(0, -5.92, -0.38))
    shape.join(rod((0, -5.98, -0.80), (0, -5.98, 0.4), 0.09, "steel"))
    for side in (1, -1):
        shape.join(block((0.80 * side - 0.18, -6.12, 0.30), (0.80 * side + 0.18, -5.7, 0.50), "pale")).join(rod((0.76 * side, -5.95, -1.0), (0.76 * side, -5.95, 0.32), 0.08))
    for x in (-0.48, 0.0, 0.48):
        long = -7.05 if x else -7.20
        fin = loft([[(x - w, y, TOP + a), (x + w, y, TOP + a), (x + w, y, TOP + b), (x - w, y, TOP + b)] for y, w, a, b in ((-4.75, 0.05, 0.0, 0.10), (-5.05, 0.09, 0.0, 0.26), (long + 0.05, 0.09, -0.04, 0.26), (long, 0.06, 0.0, 0.22))], "steel", smooth=False)
        shape.join(fin)
    return shape


def intake():
    rows = [(LOW + 0.06, 2.47, 2.27, -6.00), (-1.62, 1.62, 1.92, -5.24), (-2.53, 1.24, 1.92, -4.93)]
    shape = loft([[(-x, back, z), (x, back, z), (x, front, z), (-x, front, z)] for z, x, front, back in rows], "metal", smooth=False)
    shape.join(flat([(-1.16, 1.90, -2.535), (1.16, 1.90, -2.535), (1.16, -4.85, -2.535), (-1.16, -4.85, -2.535)], "dark", (0, 0, -1)))
    shape.join(flat([(-1.18, 1.93, -2.50), (1.18, 1.93, -2.50), (1.42, 1.93, -1.70), (-1.42, 1.93, -1.70)], "dark", (0, 1, 0)))
    for i in range(8):
        x = -1.015 + i * 0.29
        path = [(2.06, -1.64), (2.06, -2.50), (1.96, -2.61), (-4.90, -2.61), (-5.04, -2.52), (-5.30, -1.64)]
        inner = [(1.86, -1.64), (1.86, -2.44), (1.80, -2.44), (-4.80, -2.44), (-4.86, -2.44), (-5.16, -1.64)]
        rings = [[(x - 0.075, *p), (x + 0.075, *p), (x + 0.075, *q), (x - 0.075, *q)] for p, q in zip(path, inner)]
        shape.join(loft(rings, "slat", smooth=False))
    shape.join(block((-1.66, 1.86, -1.74), (1.66, 2.12, -1.58), "metal"))
    for side in (1, -1):
        shape.join(loft([[(side * (1.24 + (z + 2.53) * -0.42 * -1 - w), y, z) for w, y in ((0.12, 1.9), (0.0, 1.9), (0.0, 2.08), (0.12, 2.08))] for z in (-2.6, -1.62)], "metal", smooth=False))
        shape.join(loft([[(side * (1.24 - w), y, z) for w, z in ((0.12, -2.5), (-0.01, -2.5), (-0.01, -2.62), (0.12, -2.62))] for y in (-4.95, 2.08)], "metal", smooth=False))
    return shape


def flap():
    top = [Vector(p) for p in ((8.39, -5.38, 0.04), (4.36, -6.88, 1.22), (4.34, -7.32, 1.24), (6.07, -8.00, 0.73), (8.36, -6.00, 0.06))]
    low = [p - Vector((0.02, 0, 0.13)) if i not in (0, 1) else p - Vector((0, 0, 0.0)) for i, p in enumerate(top)]
    for p in low[:2]:
        p.z -= 0.13
    middle = sum(top, Vector()) / 5
    inset = [p + (middle - p) * 0.035 for p in top]
    shape = loft([[p + Vector((0, 0, 0.09)) for p in low], [p - Vector((0, 0, 0.03)) for p in top], inset], "metal", smooth=False)
    return shape


def shapes():
    half = Shape()
    for part in (hatch, drive, wing, duct, cannon, engine):
        half.join(part())
    body = both(half)
    for part in (nose, hull, spine, canopy, cockpit, stern, intake):
        body.join(part())
    tail = flap()
    return {name: dressed(shape) for name, shape in (("body", body), ("part_1", tail), ("part_2", port(tail)))}


def dressed(shape):
    kit.sheet_uv(shape, SHEETS)
    (a0, a1), (b0, b1) = WIDE
    for i, (face, material, smooth, uv) in enumerate(shape.faces):
        if uv is None and material in ("trim", "metal"):
            corners = [shape.corners[v] for v in face]
            normal = sum(((b - corners[0]).cross(c - corners[0]) for b, c in zip(corners[1:], corners[2:])), Vector())
            way = max(range(3), key=lambda k: abs(normal[k]))
            spots = [((c.y, c.z), (abs(c.x), c.z), (abs(c.x), c.y))[way] for c in corners]
            shape.faces[i] = (face, material, smooth, tuple(((a - a0) / (a1 - a0), (b - b0) / (b1 - b0)) for a, b in spots))
    return shape


def materials(folder):
    made = {name: kit.painted(name, folder, 90) for name in PAINTED}
    made.update(
        dark=kit.plain("dark", (0.014, 0.014, 0.016), 0.65), gear=kit.plain("gear", (0.075, 0.077, 0.080), 0.6, 0.15), steel=kit.plain("steel", (0.23, 0.23, 0.225), 0.62), slat=kit.plain("slat", (0.12, 0.125, 0.13), 0.55, 0.15),
        pale=kit.plain("pale", (0.48, 0.47, 0.45), 0.5), gun=kit.plain("gun", (0.05, 0.052, 0.056), 0.42, 0.5), frame=kit.plain("frame", (0.13, 0.133, 0.14), 0.5), hot=kit.plain("hot", (0.42, 0.030, 0.014), 0.5, glow=0.30),
        cabin=kit.plain("cabin", (0.05, 0.052, 0.056), 0.75), panel=kit.plain("panel", (0.09, 0.095, 0.10), 0.6), seat=kit.plain("seat", (0.035, 0.04, 0.04), 0.7), lamp=kit.plain("lamp", (0.45, 0.47, 0.45), 0.4),
        glass=kit.plain("glass", (0.05, 0.08, 0.16), 0.04, clear=0.14, coat=1), suit=kit.plain("suit", (0.70, 0.155, 0.018), 0.8), strap=kit.plain("strap", (0.50, 0.49, 0.45), 0.8),
        helmet=kit.plain("helmet", (0.60, 0.59, 0.55), 0.4), face=kit.plain("face", (0.50, 0.27, 0.18), 0.6), crest=kit.plain("crest", (0.24, 0.045, 0.025), 0.5))
    return made


def assemble(folder, opened=None):
    paint = materials(folder)
    things = {}
    for name, shape in shapes().items():
        things[name] = kit.build(name, shape, paint, 38.0)
        print(name, "triangles", shape.triangles())
    return things
