import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from mathutils import Matrix, Vector

import kit
from kit import Shape, ball, bar, block, disc, lathe, loft, moved, pane, scaled, turned

SHEETS = {
    "deck": ((0, 1), (-4.4, 4.4), (-3.9, 3.1)), "belly": ((0, 1), (-4.4, 4.4), (-3.9, 3.1)),
    "brow": ((0, 1), (-1.8, 1.8), (2.5, 8.7)), "chin": ((0, 1), (-1.8, 1.8), (2.5, 8.7)),
    "flank": ((1, 2), (-4.6, 8.7), (-1.6, 3.5)), "bow": ((0, 2), (0, 4.4), (-1.6, 3.5)), "stern": ((0, 2), (0, 4.4), (-1.6, 3.5)),
    "fin": ((1, 2), (-4.6, 4.6), (2.2, 10.5)), "wing_out": ((1, 2), (-3.2, 2.8), (0.2, 10.4)), "wing_in": ((1, 2), (-3.2, 2.8), (0.2, 10.4)),
    "root_up": ((0, 1), (3.5, 5.8), (-3.2, 2.8)), "root_low": ((0, 1), (3.5, 5.8), (-3.2, 2.8)),
}
WIDE = ((-4.7, 10.6), (-4.7, 10.6))
PAINTED = (*SHEETS, "trim")
LIT = ("dark", "gear", "steel", "window", "lamp", "glow", "slat")

CLOSE = {
    "cockpit": ((-0.62, 0.9, 0.35), (0, 6.0, 0.0), 8), "nose": ((-0.45, 1, -0.12), (0, 7.6, -0.8), 5), "tube": ((-0.6, 1, 0.15), (-3.8, 2.6, -0.4), 5),
    "stern": ((0.45, -1, 0.3), (0, -3.2, 0.2), 10), "foot": ((0.9, -0.55, 0.45), (0, -2.0, 2.3), 6), "deck": ((0.35, 0.35, 1), (0, 0, 1), 11),
    "under": ((0.4, 0.6, -0.8), (0, 1.5, -1), 13), "fin": ((1, 0.1, 0.05), (0, 0, 6.3), 12), "wing": ((1, 0.15, 0.1), (6, 0, 4.6), 14),
    "inner": ((-1, 0.25, 0.1), (6, 0, 4.8), 12), "root": ((0.85, 0.7, 0.1), (4.6, 1.2, -0.2), 6), "neck": ((0.8, 0.5, 0.6), (1, 3.2, 0.6), 5),
}

TUBE = (3.55, -0.69, 0.70)
FRONT, REAR = 2.93, -2.65
FIN = [(3.45, 2.29), (4.54, 3.63), (0.13, 10.38), (-2.88, 10.38), (-4.54, 2.29)]
STATIONS = (0.89, -1.53, -2.30)
WEB = 2.72
SHARP = 38.0
OUTER = (Vector((5.66, 0, 0.30)), Vector((6.67, 0, 10.21)))
INNER = (Vector((5.27, 0, 0.50)), Vector((6.42, 0, 10.28)))
LEAD, TRAIL = (2.41, -0.22), (-3.08, -3.07)
ROOT_LOW = (Vector((4.01, 0, -0.90)), Vector((5.66, 0, 0.30)))
ROOT_UP = (Vector((3.74, 0, -0.39)), Vector((5.27, 0, 0.50)))
ALONG = (OUTER[1] - OUTER[0]).normalized()


def lerp(a, b, t):
    return a + (b - a) * t


def at(table, y):
    a, b = next(((a, b) for a, b in zip(table, table[1:]) if y >= b[0]), table[-2:])
    t = (y - a[0]) / (b[0] - a[0])
    return tuple(lerp(p, q, t) for p, q in zip(a[1:], b[1:]))


def facing(shape, way):
    way = Vector(way)
    for i, (face, material, smooth, uv) in enumerate(shape.faces):
        normal = sum((shape.corners[a].cross(shape.corners[b]) for a, b in zip(face, face[1:] + face[:1])), Vector())
        if normal.dot(way) < 0:
            shape.faces[i] = (face[::-1], material, smooth, uv[::-1] if uv else None)
    return shape


def flat(points, material, way):
    return facing(Shape().add(points, [tuple(range(len(points)))], material, False), way)


def solid(rings, material, smooth=False):
    return loft(rings, material, smooth=smooth)


def both(shape):
    return Shape().join(shape).join(shape, scaled(x=-1))


def rod(a, b, r, material="steel", sides=10):
    return bar(a, b, r * 2, material, sides, None, 0, True)


def inset(points, wide):
    points = [Vector(p) for p in points]
    turn = 1 if sum(a.x * b.y - b.x * a.y for a, b in zip(points, points[1:] + points[:1])) > 0 else -1
    widths = wide if isinstance(wide, (tuple, list)) else [wide] * len(points)
    out = []
    for i, corner in enumerate(points):
        a, b = (corner - points[i - 1]).normalized(), (points[(i + 1) % len(points)] - corner).normalized()
        na, nb = Vector((-a.y, a.x)) * turn, Vector((-b.y, b.x)) * turn
        s, t, k = widths[i - 1], widths[i], na.dot(nb)
        if 1 - k * k < 1e-4:
            out.append(corner + na * s)
        else:
            out.append(corner + na * ((s - t * k) / (1 - k * k)) + nb * ((t - s * k) / (1 - k * k)))
    return out


def raised(place, points, low, high, material, cut=0.025):
    if kit.LEAN:
        return loft([[place(*p, h) for p in points] for h in (low, high)], material, caps=(False, True), smooth=False)
    top = inset(points, cut)
    return solid([[place(*p, low) for p in points], [place(*p, high - cut * 0.6) for p in points], [place(*p, high) for p in top]], material)


def fin_half(z):
    return 0.205 - (z - 2.29) * 0.155 / 8.09


def on_fin(y, z, h):
    return Vector((fin_half(z) + h, y, z))


def drawn(*spots):
    return [(4.54 - (x - 213) / 63.2, 10.38 - (y - 97) / 59.3) for x, y in spots]


def fin():
    half = Shape()
    ring = lambda points, part: [Vector((fin_half(z) * part, y, z)) for y, z in points]
    half.join(solid([ring(FIN, 0.42), ring(FIN, 0.85), ring(inset(FIN, 0.03), 1.0)], "fin"))
    core = inset(FIN, [0.16, 0.16, 0.05, 0.0, 0.05])
    half.join(flat(ring(core, 0.421), "dark", (1, 0, 0)))
    for points in (drawn((495, 113), (550, 113), (484, 290), (376, 290)), drawn((372, 299), (482, 299), (437, 429), (278, 429)), drawn((271, 437), (431, 437), (386, 558), (298, 558), (237, 488)),
                   drawn((546, 203), (640, 203), (640, 345), (494, 345)), drawn((489, 355), (640, 355), (640, 495), (565, 495), (546, 530), (519, 543), (515, 556), (417, 556)),
                   drawn((575, 108), (641, 108), (641, 196), (548, 196))):
        half.join(raised(on_fin, points, -0.01, 0.022, "fin"))
    for points in (drawn((371, 307), (474, 307), (462, 338), (349, 338)), drawn((584, 116), (638, 116), (638, 142), (573, 142)), drawn((578, 151), (602, 151), (602, 193), (561, 193))):
        half.join(raised(on_fin, points, 0.01, 0.036, "fin", 0.016))
    half.join(raised(on_fin, drawn((662, 443), (741, 443), (768, 565), (745, 565), (716, 503), (662, 503)), -0.01, 0.03, "fin"))
    for x0, y0, x1, y1 in ((645, 108, 651, 217), (624, 151, 640, 193), (619, 205, 638, 231), (330, 412, 368, 427), (514, 116, 531, 124), (299, 549, 322, 556), (516, 339, 527, 344)):
        half.join(raised(on_fin, drawn((x0, y0), (x1, y0), (x1, y1), (x0, y1)), 0.0, 0.05, "trim", 0.012))
    for y in (453, 490):
        half.join(raised(on_fin, drawn((664, y - 8), (694, y - 8), (694, y + 8), (664, y + 8)), 0.0, 0.07, "trim", 0.02))
        half.join(raised(on_fin, drawn((679, y - 4), (690, y - 4), (690, y + 4), (679, y + 4)), 0.0, 0.12, "steel", 0.01))
    for i in range(12):
        t = (i + 0.5) / 12
        y, z = lerp(-2.88, -4.54, t) + 0.10, lerp(10.38, 2.29, t)
        half.join(Shape().join(disc(0, 0.03, 6, "gear"), moved(fin_half(z) + 0.004, y, z) @ turned(-90, "Z")))
    shape = both(half)
    edges = [(FIN[0], FIN[1]), (FIN[1], FIN[2])]
    for a, b in edges:
        a, b = Vector(a), Vector(b)
        for i in range(2, 9 if b.y > 5 else 3):
            p = lerp(a, b, i / 9)
            wide = fin_half(p.y) * 0.42
            shape.join(block((-wide, p.x - 0.14, p.y - 0.09), (wide, p.x - 0.01, p.y + 0.09), "gear"))
    return shape.join(Shape().join(lathe([(-0.03, 0.05), (0.06, 0.05), (0.10, 0.03), (0.11, 0.0)], 10, "lamp"), moved(0, 0.10, 10.33) @ turned(28, "X")))


def foot():
    outline = [(-0.67, 1.85), (-0.67, 2.32), (-0.89, 2.69), (-1.31, 2.89), (-1.54, 3.33), (-3.32, 3.33), (-3.69, 2.57), (-3.69, 1.85)]
    wide = lambda z: 0.50 - (z - 1.85) * 0.18
    place = lambda y, z, h: Vector((wide(z) + h, y, z))
    shape = solid([[place(y, z, 0).lerp(Vector((-wide(z), y, z)), k) for y, z in points] for points, k in ((inset(outline, 0.05), 0.0), (outline, 0.08), (outline, 0.92), (inset(outline, 0.05), 1.0))], "flank")
    half = Shape()
    for y in (-1.44, -1.95, -2.45):
        rings = [[(wide(2.95) - 0.05, y + dy, 2.95), (wide(2.6) + 0.13, y + dy - 0.03, 2.55), (wide(1.95) + 0.34, y + dy - 0.10, 1.98), (wide(1.9) - 0.05, y + dy, 1.95)] for dy in (-0.05, 0.05)]
        half.join(solid(rings, "trim"))
        half.join(raised(place, [(y + 0.32, 2.05), (y + 0.10, 2.05), (y + 0.10, 2.62), (y + 0.32, 2.62)], 0.0, 0.008, "gear", 0.004))
    half.join(raised(place, [(-2.62, 2.10), (-3.22, 2.10), (-3.22, 2.72), (-2.62, 2.72)], 0.0, 0.05, "trim"))
    for i in range(4):
        y = -2.72 - i * 0.135
        half.join(raised(place, [(y, 2.17), (y - 0.075, 2.17), (y - 0.075, 2.65), (y, 2.65)], 0.05, 0.056, "dark", 0.004))
    return shape.join(both(half))


UPPER = [(1.98, -0.03), (1.95, 0.20), (1.84, 0.46), (1.66, 0.82), (1.50, 1.08), (1.37, 1.21), (1.18, 1.29), (0.70, 1.33)]


def upper():
    front, back = (lambda z: 2.80 - 0.06 * z), (lambda z: -3.07 - 0.545 * z)
    rows = [[(x, y(z) if callable(y) else y, z) for x, z in UPPER] + [(-x, y(z) if callable(y) else y, z) for x, z in UPPER[::-1]] for y in (front, 1.6, 0.2, -1.4, -2.7, back)]
    shape = loft(rows, "hull", caps=(False, False))
    shape.join(flat(rows[0], "hull", (0, 1, 0)))
    lip = [Vector(c) for c in rows[-1]]
    middle = Vector((0, -3.4, 0.62))
    inner = [c + (Vector((middle.x, c.y, middle.z)) - c) * 0.10 for c in lip]
    deep = [c + Vector((0, 0.75, 0)) for c in inner]
    count = len(lip)
    for a, b, material in ((lip, inner, "trim"), (inner, deep, "gear")):
        for i in range(count):
            j = (i + 1) % count
            shape.join(flat([a[i], a[j], b[j], b[i]], material, (0, -1, 0) if material == "trim" else Vector((-(a[i].x + a[j].x), 0, middle.z * 2 - a[i].z - a[j].z))))
    shape.join(flat([Vector((c.x, -2.62 - 0.545 * max(c.z, 0) * 0.2, c.z)) for c in inner], "dark", (0, -1, 0)))
    for y, wide in ((2.45, 0.10), (-0.55, 0.05), (-2.45, 0.05)):
        ring = lambda k, grow: [(x + grow * 0.8, k, z + grow) for x, z in UPPER] + [(-x - grow * 0.8, k, z + grow) for x, z in UPPER[::-1]]
        shape.join(loft([ring(y - wide, 0.0), ring(y - wide + 0.02, 0.025), ring(y + wide - 0.02, 0.025), ring(y + wide, 0.0)], "hull", caps=(False, False)))
    return shape


def machinery():
    shape = Shape()
    for x, wide, z0, z1, y in ((0.0, 0.34, 0.15, 1.05, -3.12), (0.62, 0.20, 0.10, 0.80, -3.05), (1.02, 0.14, 0.20, 0.95, -3.18), (1.42, 0.16, 0.05, 0.62, -3.0)):
        for side in ((1, -1) if x else (1,)):
            shape.join(block((x * side - wide, y, z0), (x * side + wide, -2.6, z1), "gear", 0.04))
            shape.join(block((x * side - wide * 0.6, y - 0.06, z0 + 0.14), (x * side + wide * 0.6, y + 0.02, z1 - 0.20), "slat", 0.02))
    half = Shape()
    for points in ([(0.42, -3.28, 0.08), (0.42, -3.30, 0.52), (0.80, -3.26, 0.72), (1.20, -3.22, 0.72)], [(0.30, -3.36, 1.0), (0.85, -3.40, 1.0), (1.22, -3.30, 0.86)], [(1.62, -3.05, 0.06), (1.55, -3.12, 0.42), (1.30, -3.18, 0.60)]):
        for a, b in zip(points, points[1:]):
            half.join(rod(a, b, 0.05, "steel", kit.fine(8, 6)))
    for x, z in ((0.62, 0.95), (1.05, 0.12)):
        half.join(rod((x, -3.02, z), (x, -3.42, z), 0.09, "slat", 12))
    return shape.join(both(half))


def spine():
    high, low = 1.87, 1.28
    stations = [(1.25, 1.33), (0.75, 1.52), (-0.33, 1.87), (-3.55, 1.87), (-3.71, 1.80)]
    rows = []
    for y, z in stations:
        top = max(z, low + 0.02)
        rows.append([(0.90, y, low), (0.86, y, lerp(low, top, 0.7)), (0.74, y, top), (-0.74, y, top), (-0.86, y, lerp(low, top, 0.7)), (-0.90, y, low)])
    shape = solid(rows, "hull")
    slope = lambda x, y, h: Vector((x, y, 1.33 + (1.25 - y) * 0.342 + h))
    hood = [(0.40, -0.18), (0.40, 0.40), (0.34, 0.66), (0.20, 0.86), (0.0, 0.93), (-0.20, 0.86), (-0.34, 0.66), (-0.40, 0.40), (-0.40, -0.18)]
    shape.join(raised(slope, [(x * 1.28, 0.33 + (y - 0.33) * 1.16) for x, y in hood], -0.02, 0.07, "trim", 0.05))
    shape.join(flat([slope(x, y, 0.074) for x, y in hood], "window", (0, 0, 1)))
    half = raised(lambda y, z, h: Vector((0.862 + h, y, z)), [(-0.9, 1.40), (-3.45, 1.40), (-3.45, 1.72), (-0.9, 1.72)], -0.03, 0.03, "flank")
    half.join(block((0.30, 1.42, 1.30), (0.62, 2.0, 1.40), "trim", 0.03)).join(block((0.30, 2.08, 1.30), (0.62, 2.36, 1.40), "trim", 0.03))
    return shape.join(both(half))


SCOOP = 2.04


def shoulder():
    count = kit.fine(24, 18)
    turns = [math.radians(-24 + 228 * i / count) for i in range(count + 1)]

    def row(y, r, cut):
        x, z = SCOOP - (0.42 - r) * 0.9, 0.42 - (0.42 - r) * 0.3
        return [(x + math.sin(t) * r, y - cut * max(math.sin(t), 0.0) ** 1.4, z + math.cos(t) * r) for t in turns]

    shape = loft([row(*r)[::-1] for r in ((2.84, 0.415, 0.86), (2.80, 0.43, 0.86), (2.45, 0.43, 0.62), (1.95, 0.43, 0.24), (1.62, 0.43, 0), (1.05, 0.40, 0), (0.55, 0.32, 0), (0.15, 0.21, 0), (-0.12, 0.11, 0), (-0.30, 0.03, 0))], "hull", closed=False)
    inner = [row(*r) for r in ((2.84, 0.415, 0.86), (2.80, 0.385, 0.86), (2.40, 0.375, 0.60), (1.90, 0.36, 0.24), (1.55, 0.33, 0.0))]
    for front, back in zip(inner, inner[1:]):
        for i in range(count):
            shape.add([front[i], front[i + 1], back[i + 1], back[i]], [(0, 1, 2, 3)], "hull", True)
    shape.join(flat(inner[-1], "gear", (0, 1, 0)))
    for y in (1.62, 1.44, 1.26):
        shape.join(Shape().join(lathe([(-0.045, 0.42), (-0.03, 0.448), (0.03, 0.448), (0.045, 0.42)], count, "hull"), moved(SCOOP, y, 0.42)))
    return shape


def web(y, r=TUBE[2]):
    cx, cz = TUBE[:2]
    arc = [(cx - math.sin(t) * (r - 0.02), cz + math.cos(t) * (r - 0.01)) for t in (math.pi * i / 10 for i in range(11))]
    return [(x, y, z) for x, z in arc] + [(-x, y, z) for x, z in arc[::-1]]


def hull():
    shape = loft([web(WEB), web(REAR)], "hull", caps=(True, False), smooth=False)
    cx, cz, r = TUBE
    rows = []
    for t in kit.fine((0, 15, 30, 45, 60, 72, 82, 90), (0, 20, 40, 60, 76, 90)):
        t = math.radians(t)
        y, small = REAR - r * math.sin(t), max(r * math.cos(t), 0.02)
        rows.append([(cx + math.sin(a) * small, y, cz + math.cos(a) * small) for a in (math.pi * i / 14 for i in range(15))] + [(-cx - math.sin(a) * small, y, cz + math.cos(a) * small) for a in (math.pi * i / 14 for i in range(14, -1, -1))])
    shape.join(loft(rows, "hull", caps=(False, True)))
    return shape


def tube():
    cx, cz, r = TUBE
    sides = kit.fine(36, 28)
    shape = lathe([(REAR, r), (1.70, r), (1.72, r + 0.03), (1.98, r + 0.03), (2.00, r), (2.34, r), (2.36, r + 0.03), (2.86, r + 0.03), (FRONT, r - 0.01)], sides, "hull")
    shape.join(lathe([(FRONT, r - 0.01), (FRONT, r - 0.10), (2.80, r - 0.12)], sides, "trim")).join(lathe([(2.80, r - 0.12), (2.05, r - 0.12), (2.05, 0.0)], sides, "gear"))
    for y in (2.62, 2.42, 2.22):
        shape.join(lathe([(y - 0.05, r - 0.12), (y - 0.05, r - 0.16), (y + 0.05, r - 0.16), (y + 0.05, r - 0.12)][::-1][:kit.fine(4, 3)], kit.fine(30, 24), "slat"))
    shape.join(Shape().join(lathe([(2.0, 0.36), (2.66, 0.36), (2.74, 0.33), (2.72, 0.30), (2.58, 0.30)], kit.fine(24, 18), "trim", start=-100, span=200, ends=True), moved(0, 0, 0.02))).join(disc(2.60, 0.31, 20, "dark"))
    for x, z in ((-0.13, -0.10), (0.13, -0.10)):
        gun = lathe([(2.1, 0.09), (2.76, 0.09), (2.78, 0.055), (2.98, 0.055), (3.0, 0.075), (3.12, 0.075), (3.13, 0.05)], kit.fine(12, 10), "steel").join(lathe([(3.13, 0.05), (3.05, 0.04), (3.05, 0.0)], 10, "dark"))
        shape.join(gun, moved(x, 0, z))
    shape.join(block((-0.30, 2.3, -0.34), (0.30, 2.72, -0.20), "slat", 0.03))
    for y in STATIONS:
        shape.join(lathe([(y - 0.13, r), (y - 0.12, r + 0.03), (y + 0.12, r + 0.03), (y + 0.13, r)], sides, "hull"))
        for i in range(13):
            angle = -18 + i * 13.5
            shape.join(solid([[(x, y + dy, h) for x, dy in ((-0.055 + c, -0.11 + c), (0.055 - c, -0.11 + c), (0.055 - c, 0.11 - c), (-0.055 + c, 0.11 - c))] for h, c in kit.fine(((r, 0.0), (r + 0.075, 0.0), (r + 0.095, 0.02)), ((r, 0.0), (r + 0.095, 0.01)))], "trim"), turned(angle, "Y"))
    dark = lathe([(-1.25, r + 0.004), (0.45, r + 0.004)], 14, "dark", start=118, span=46)
    shape.join(dark)
    for y in (0.45, -0.35, -1.25):
        shape.join(lathe([(y - 0.05, r + 0.004), (y - 0.04, r + 0.03), (y + 0.04, r + 0.03), (y + 0.05, r + 0.004)], 14, "trim", start=116, span=50))
    return Shape().join(shape, moved(cx, 0, cz))


def bow_works():
    half = Shape()
    face = lambda x, z, h: Vector((x, WEB + h, z))
    for x0, z0, x1, z1, h in ((1.72, -1.24, 2.62, -0.86, 0.10), (1.72, -0.76, 2.72, -0.16, 0.08), (1.02, -1.28, 1.60, -0.95, 0.16), (1.05, -0.85, 1.60, -0.12, 0.05)):
        half.join(raised(face, [(x0, z0), (x1, z0), (x1, z1), (x0, z1)], -0.02, h, "bow", 0.03))
    half.join(Shape().join(lathe([(0.0, 0.15), (0.05, 0.15), (0.06, 0.11), (0.02, 0.10), (0.02, 0.0)], 16, "steel"), moved(2.02, WEB + 0.08, -0.46)))
    for i in range(4):
        half.join(block((2.28, WEB + 0.06, -0.66 + i * 0.12), (2.62, WEB + 0.11, -0.60 + i * 0.12), "slat"))
    half.join(rod((1.20, WEB + 0.10, -0.85), (1.20, WEB + 0.10, -0.15), 0.05)).join(rod((1.42, WEB + 0.10, -0.85), (1.42, WEB + 0.10, -0.15), 0.04))
    shape = both(half)
    return shape.join(block((-0.95, WEB - 0.05, -1.36), (0.95, 3.2, -1.02), "chin", 0.05)).join(block((-0.95, WEB - 0.05, -1.36), (0.95, 3.2, -1.0), "chin"))


def deck_works():
    half = Shape()
    top = lambda x, y, h: Vector((x, y, 0.0 + h))
    for x0, y0, x1, y1, h in ((2.30, -2.45, 3.30, -1.78, 0.05), (2.30, -1.20, 3.36, 0.55, 0.06), (2.44, 1.25, 3.30, 2.55, 0.05), (2.12, -0.95, 2.26, 0.35, 0.10)):
        half.join(raised(top, [(x0, y0), (x1, y0), (x1, y1), (x0, y1)], -0.03, h, "deck", 0.03))
    half.join(raised(top, [(2.55, -0.95), (3.12, -0.95), (3.12, 0.30), (2.55, 0.30)], 0.04, 0.085, "deck", 0.02))
    for y in (-2.30, -2.08, 1.55, 1.80):
        half.join(block((2.50, y, 0.03), (3.10, y + 0.10, 0.085), "slat"))
    for y in (-1.50, 0.88):
        half.join(block((1.90, y - 0.10, -0.02), (3.30, y + 0.10, 0.045), "trim", 0.02))
    half.join(raised(lambda y, x, h: Vector((x, y, 0.012 + h)), [(1.35, 3.40), (-1.85, 3.40), (-1.70, 3.72), (1.20, 3.72)], -0.06, 0.03, "deck", 0.03))
    return both(half)


def belly_works():
    low = -1.38
    under = lambda x, y, h: Vector((x, y, low - h))
    half, shape = Shape(), Shape()
    for x0, y0, x1, y1, h in ((1.05, -2.35, 1.55, -0.35, 0.07), (1.05, 0.0, 1.55, 1.35, 0.07), (1.75, -2.35, 2.75, -1.45, 0.05), (1.75, -1.15, 2.95, 0.55, 0.05), (1.75, 0.85, 2.75, 2.35, 0.05), (0.62, 1.62, 1.28, 2.22, 0.06)):
        half.join(raised(under, [(x0, y0), (x1, y0), (x1, y1), (x0, y1)], -0.02, h, "belly", 0.03))
    for x0, y0, x1, y1, h in ((0.30, -2.40, 0.80, -1.60, 0.10), (0.34, 0.15, 0.52, 0.95, 0.12), (0.62, 0.15, 0.80, 0.95, 0.12), (1.90, -2.15, 2.60, -2.02, 0.09), (1.90, -1.85, 2.60, -1.72, 0.09), (1.90, 1.15, 2.60, 1.28, 0.09), (1.90, 1.45, 2.60, 1.58, 0.09), (2.05, -0.85, 2.65, 0.25, 0.08)):
        half.join(raised(under, [(x0, y0), (x1, y0), (x1, y1), (x0, y1)], -0.02, h, "gear", 0.02))
    half.join(rod((0.92, -2.4, low - 0.03), (0.92, 1.45, low - 0.03), 0.05)).join(rod((1.65, -2.5, low - 0.01), (1.65, 2.5, low - 0.01), 0.04))
    lamp = lathe([(-0.02, 0.17), (0.05, 0.17), (0.07, 0.13)], 16, "trim").join(lathe([(0.055, 0.13), (0.08, 0.08), (0.085, 0.0)], 16, "lamp"))
    half.join(Shape().join(lamp, moved(0.95, 1.92, low - 0.05) @ turned(-90, "X")))
    shape.join(both(half))
    for x0, y0, x1, y1, h, material in ((-0.80, -1.40, 0.80, -0.15, 0.06, "belly"), (-0.60, -1.15, 0.60, -0.40, 0.10, "belly"), (-0.14, -2.45, 0.14, -1.55, 0.13, "gear"), (-0.50, 1.20, 0.50, 2.45, 0.05, "belly"), (-0.12, 0.10, 0.12, 1.0, 0.09, "slat")):
        shape.join(raised(under, [(x0, y0), (x1, y0), (x1, y1), (x0, y1)], -0.02, h, material, 0.03))
    return shape


def pill(cx, cz, straight, r, y, sides=12):
    sides = kit.fine(sides, 9)
    ends = [(cx + straight + math.sin(t) * r, y, cz + math.cos(t) * r) for t in (math.pi * i / sides for i in range(sides + 1))]
    return ends + [(cx - straight - math.sin(t) * r, y, cz - math.cos(t) * r) for t in (math.pi * i / sides for i in range(sides + 1))]


ENGINE = (2.0, -0.69, 1.12)


def engines():
    cx, cz, straight = ENGINE
    ring = lambda r, y: pill(cx, cz, straight, r, y)
    half = loft([ring(0.50, -2.90), ring(0.50, -3.34), ring(0.47, -3.45), ring(0.42, -3.48), ring(0.37, -3.46)], "stern", caps=(False, False))
    inside = loft([ring(0.37, -3.46), ring(0.35, -3.37)], "trim", caps=(False, False))
    inside.faces = [(f[::-1], m, s, uv) for f, m, s, uv in inside.faces]
    half.join(inside).join(flat(ring(0.352, -3.375), "glow", (0, -1, 0)))
    return both(half)


TOPS = [(8.55, 0.83, -1.14), (6.35, 1.10, 0.053), (4.88, 1.28, 0.85), (4.40, 1.18, 1.10), (3.96, 1.02, 1.28), (3.70, 0.95, 1.27), (3.48, 0.90, 1.14)]
CREASE = [(8.55, 0.90, -1.20), (4.43, 1.49, 0.25), (3.85, 1.30, 0.36), (3.40, 1.12, 0.38)]
LOWS = [(8.40, 0.93, -1.38), (4.75, 1.63, -0.70), (3.80, 1.22, -0.55), (3.40, 1.10, -0.52)]


def head_ring(y):
    wt, zt = at(TOPS, y)
    xc, zc = at(CREASE, y)
    xl, zl = at(LOWS, min(y, 8.40))
    front = y > 8.5
    a = Vector((wt, zt))
    down = (Vector((xc, zc)) - a).normalized()
    soft = min(0.13, (Vector((xc, zc)) - a).length * 0.35)
    half = [(0.0, y, zt + 0.02), (wt - soft, y, zt + 0.008), (wt - soft * 0.35, y, zt - soft * 0.10), (wt + down.x * soft * 0.6, y, zt + down.y * soft * 0.6), (wt + down.x * soft * 1.2, y, zt + down.y * soft * 1.2)]
    half += [(xc - 0.012, y, zc + 0.04), (xc, y, zc - 0.03), (xl, y - (0.23 if front else 0), zl), (xl - 0.12, y - (0.23 if front else 0), zl - 0.02)]
    return half + [(-x, k, z) for x, k, z in half[:0:-1]]


def head_side(y, k):
    wt, zt = at(TOPS, y)
    xc, zc = at(CREASE, max(y, 4.43))
    return Vector((lerp(wt, xc, k), y, lerp(zt, zc, k)))


def cockpit():
    stops = [8.55, 7.8, 7.0, 6.35, 5.6, 4.88, 4.43, 4.15, 3.96, 3.70, 3.48]
    rows = [head_ring(y) for y in stops]
    shape = loft(rows, "head", caps=(False, False))
    shape.join(flat([Vector(p) - Vector((0, 0.02, 0)) for p in rows[0]], "dark", (0, 1, -0.5)))
    back = [Vector(p) for p in rows[-1]]
    middle = Vector((0, 3.48, 0.3))
    rim = [p + (middle - p) * 0.14 for p in back]
    count = len(back)
    for i in range(count):
        j = (i + 1) % count
        shape.join(flat([back[i], back[j], rim[j], rim[i]], "trim", (0, -1, 0)))
        shape.join(flat([rim[i], rim[j], rim[j] + Vector((0, 0.35, 0)), rim[i] + Vector((0, 0.35, 0))], "gear", middle - rim[i]))
    shape.join(flat([p + Vector((0, 0.35, 0)) for p in rim], "dark", (0, -1, 0)))
    lift = Vector((0, 0.477, 0.879)) * 0.065
    glass = [Vector(p) + lift for p in ((-1.23, 4.96, 0.807), (1.23, 4.96, 0.807), (1.06, 6.38, 0.036), (-1.06, 6.38, 0.036))]
    shape.join(pane(glass, 0.075, "trim", "window", 0.05, (0, 5, -1)))
    half = Shape()
    side = [head_side(6.45, 0.40), head_side(4.98, 0.20), head_side(4.62, 0.80), head_side(6.05, 0.86)]
    out = (side[1] - side[0]).cross(side[3] - side[0]).normalized()
    out = out if out.x > 0 else -out
    half.join(pane([p + out * 0.035 for p in side], 0.055, "trim", "window", 0.06, (0, 5.5, -0.3)))
    flank = lambda y, z, h: Vector((lerp(*(at(t, y)[0] for t in (LOWS, CREASE)), min(1, max(0, (z - at(LOWS, y)[1]) / (at(CREASE, y)[1] - at(LOWS, y)[1])))) + h, y, z))
    half.join(raised(flank, [(7.0, -0.93), (5.75, -0.62), (5.75, -0.48), (7.0, -0.80)], -0.02, 0.03, "trim", 0.015))
    for y in (5.9, 6.2, 6.5, 6.8):
        z = -0.63 - (y - 5.9) * 0.25
        half.join(raised(flank, [(y, z - 0.055), (y + 0.20, z - 0.105), (y + 0.20, z - 0.025), (y, z + 0.025)], 0.028, 0.036, "gear", 0.004))
    return shape.join(both(half)).join(grin()).join(chin())


def grin():
    a, b = Vector((0.84, 8.55, -1.16)), Vector((0.90, 8.32, -1.38))
    lip = [Vector((-a.x, a.y, a.z)), a, b, Vector((-b.x, b.y, b.z))]
    out = Vector((0, 0.69, -0.72)) * 0.02
    shape = pane([p + out for p in lip], 0.035, "trim", "dark", 0.25, (0, 7, 0))
    for k in (0.35, 0.65):
        p = a.lerp(b, k)
        shape.join(block((-p.x + 0.04, p.y - 0.12, p.z - 0.014), (p.x - 0.04, p.y + 0.01, p.z + 0.014), "steel"))
    return shape


def chin():
    low = lambda y: at(LOWS, min(y, 8.40))[1] - 0.02
    shape = flat([(-0.82, 8.30, low(8.30) - 0.012), (0.82, 8.30, low(8.30) - 0.012), (1.02, 7.05, low(7.05) - 0.012), (-1.02, 7.05, low(7.05) - 0.012)], "dark", (0, 0, -1))
    for i in range(6):
        k = (i - 2.5) / 2.5
        rows = [[(k * w - 0.025, y, z0), (k * w + 0.025, y, z0), (k * w + 0.025, y, z1), (k * w - 0.025, y, z1)] for y, w, z0, z1 in ((8.36, 0.80, low(8.36), low(8.36) - 0.05), (8.22, 0.81, low(8.22), low(8.22) - 0.13), (7.55, 0.92, low(7.55), low(7.55) - 0.11), (7.05, 1.0, low(7.05), low(7.05) - 0.01))]
        shape.join(solid(rows, "trim"))
    under = lambda x, y, h: Vector((x, y, low(y) - h))
    for x0, y0, x1, y1, h, material in ((-0.42, 5.0, 0.42, 6.8, 0.07, "chin"), (-0.24, 5.3, 0.24, 6.5, 0.11, "chin"), (0.55, 5.1, 1.20, 6.6, 0.05, "chin"), (-1.20, 5.1, -0.55, 6.6, 0.05, "chin"), (0.62, 6.68, 0.95, 6.95, 0.08, "gear"), (-0.95, 6.68, -0.62, 6.95, 0.08, "gear")):
        shape.join(raised(under, [(x0, y0), (x1, y0), (x1, y1), (x0, y1)], -0.02, h, material, 0.03))
    return shape


def neck():
    ring = lambda y, w, z0, z1, c: [(-w + c, y, z0), (w - c, y, z0), (w, y, z0 + c), (w, y, z1 - c), (w - c, y, z1), (-w + c, y, z1), (-w, y, z1 - c), (-w, y, z0 + c)]
    shape = solid([ring(2.6, 0.80, -0.50, 0.98, 0.18), ring(4.1, 0.80, -0.50, 0.92, 0.18)], "gear")
    for y in (2.90, 3.14, 3.38):
        shape.join(solid([ring(y - 0.07, 0.86, -0.56, 1.05, 0.2), ring(y - 0.05, 0.90, -0.58, 1.09, 0.2), ring(y + 0.05, 0.90, -0.58, 1.09, 0.2), ring(y + 0.07, 0.86, -0.56, 1.05, 0.2)], "trim"))
    half = Shape()
    for z in (-0.22, 0.02, 0.26, 0.50):
        half.join(block((0.80, 2.98, z), (0.97, 3.34, z + 0.17), "trim", 0.0))
    half.join(rod((0.55, 2.7, 1.07), (0.55, 3.7, 1.05), 0.05)).join(rod((0.30, 2.7, 1.10), (0.30, 3.7, 1.07), 0.04))
    low = solid([[(-0.9, 2.7, -0.95), (0.9, 2.7, -0.95), (0.9, 2.7, -0.45), (-0.9, 2.7, -0.45)], [(-1.0, 4.9, -0.74), (1.0, 4.9, -0.74), (1.0, 4.6, -0.50), (-1.0, 4.6, -0.50)]], "chin")
    for y in (3.1, 3.4, 3.7, 4.0, 4.3):
        half.join(block((0.88, y, -0.84 + (y - 3.1) * 0.08), (0.99, y + 0.2, -0.62 + (y - 3.1) * 0.05), "gear"))
    return shape.join(both(half)).join(low)


def on_wing(outside):
    line = OUTER if outside else INNER
    out = (ALONG.cross(Vector((0, 1, 0))) * (-1 if outside else 1)).normalized()
    if (out.x > 0) != outside:
        out = -out
    return lambda y, s, h: lerp(line[0], line[1], s) + Vector((0, y, 0)) + out * h


def planned(*spots):
    return [(2.41 - (x - 380) / 55.9 + 0.13 * (y - 821) / 405, (y - 821) / 405) for x, y in spots]


def edge_y(s):
    return lerp(*LEAD, s)


def blade():
    out, into = on_wing(True), on_wing(False)
    line = [(LEAD[0], 0.0), (LEAD[1], 1.0), (TRAIL[1], 1.0), (TRAIL[0], 0.0)]
    tight = [(LEAD[0] - 0.03, 0.0), (LEAD[1] - 0.03, 0.997), (TRAIL[1] + 0.03, 0.997), (TRAIL[0] + 0.03, 0.0)]
    core = [(LEAD[0] - 0.16, 0.0), (LEAD[1] - 0.16, 0.99), (TRAIL[1], 0.99), (TRAIL[0], 0.0)]
    across = lambda points, k: [out(y, s, 0).lerp(into(y, s, 0), k) for y, s in points]
    shape = solid([across(tight, 0.0), across(line, 0.07), across(line, 0.30)], "wing_out").join(solid([across(line, 0.70), across(line, 0.93), across(tight, 1.0)], "wing_in")).join(solid([across(core, 0.25), across(core, 0.75)], "dark"))
    for place, skin in ((out, "wing_out"), (into, "wing_in")):
        for points, h in (((430, 843), (549, 843), (549, 1078), (516, 1078)), 0.02), (((559, 843), (659, 843), (659, 1077), (559, 1077)), 0.02), (((503, 1094), (667, 1094), (667, 1135), (517, 1135)), 0.02), (((520, 1144), (668, 1144), (668, 1211), (541, 1211)), 0.02):
            shape.join(raised_wing(place, planned(*points), -0.01, h, skin))
        for points in (((443, 853), (541, 853), (541, 1026), (503, 1026)), ((570, 853), (652, 853), (652, 1026), (570, 1026)), ((526, 1101), (657, 1101), (657, 1126), (533, 1126))):
            shape.join(raised_wing(place, planned(*points), 0.01, 0.034, skin))
        for x0, y0, x1, y1 in ((676, 912, 683, 1195), (627, 1015, 652, 1024), (633, 1104, 648, 1112), (612, 1101, 623, 1106), (530, 853, 540, 859), (443, 855, 449, 864), (505, 902, 512, 906)):
            shape.join(raised_wing(place, planned((x0, y0), (x1, y0), (x1, y1), (x0, y1)), 0.0, 0.05, "trim", 0.01))
    for i in range(7):
        s = 0.09 + i * 0.085
        y = edge_y(s)
        shape.join(solid([[out(y - d, s + e, 0).lerp(into(y - d, s + e, 0), k) for e, k in ((-0.014, 0.28), (0.014, 0.28), (0.014, 0.72), (-0.014, 0.72))] for d in (0.17, 0.02)], "gear"))
    lamp = lathe([(-0.02, 0.055), (0.07, 0.055), (0.10, 0.035), (0.11, 0.0)], 10, "lamp")
    return shape.join(lamp, moved(6.53, -0.27, 10.21) @ turned(35, "X"))


def raised_wing(place, points, low, high, material, cut=0.022):
    long = 9.95
    real = lambda y, d, h: place(y, d / long, h)
    return raised(real, [(y, s * long) for y, s in points], low, high, material, cut)


def across_root(k, h, upper):
    line = ROOT_UP if upper else ROOT_LOW
    d = (line[1] - line[0]).normalized()
    out = Vector((-d.z, 0, d.x)) * (1 if upper else -1)
    return lerp(line[0], line[1], k) + out * h


def on_root(upper):
    return lambda y, k, h: across_root(k, h, upper) + Vector((0, y, 0))


def root_plate():
    rings = []
    for y, small in ((2.0, 0.02), (1.97, 0.0), (-3.03, 0.0), (-3.06, 0.02)):
        rings.append([across_root(0, -small, False) + Vector((0, y + (0.68 if y > 0 else 0), 0)), across_root(1, -small, False) + Vector((0, y + (0.41 if y > 0 else -0.02), 0)), across_root(1, -small, True) + Vector((0, y + (0.41 if y > 0 else -0.02), 0)), across_root(0, -small, True) + Vector((0, y + (0.66 if y > 0 else 0), 0))])
    shape = solid(rings, "trim")
    shape.faces = [(f, {0: "root_low", 2: "root_up"}.get(i % 4, m) if i < 12 else m, s, uv) for i, (f, m, s, uv) in enumerate(shape.faces)]
    return shape


POD = (1.85, 0.47)


def root():
    shape = root_plate()
    d = (ROOT_LOW[1] - ROOT_LOW[0]).normalized()
    n = Vector((-d.z, 0, d.x))
    middle = (across_root(POD[1], 0, False) + across_root(POD[1], 0, True)) / 2 + Vector((0, POD[0], 0))
    frame = Matrix(((d.x, 0, n.x, middle.x), (0, 1, 0, middle.y), (d.z, 0, n.z, middle.z), (0, 0, 0, 1)))
    shape.join(ball((0, 0, 0), (0.55, 0.50, 0.52), "pod", kit.fine(24, 20), kit.fine(16, 12)), frame)
    for sign in (1, -1):
        ring = lathe([(0.255, 0.60), (0.275, 0.60), (0.30, 0.52)], kit.fine(28, 20), "trim")
        shape.join(ring, frame @ turned(90 * sign, "X"))
    for upper in (True, False):
        place = on_root(upper)
        for y in STATIONS:
            for i in range(5):
                k = 0.16 + i * 0.085
                shape.join(raised(lambda y, d, h: place(y, d / 1.9, h), [(y - 0.10, k * 1.9), (y + 0.10, k * 1.9), (y + 0.10, k * 1.9 + 0.105), (y - 0.10, k * 1.9 + 0.105)], -0.02, 0.085, "trim", 0.02))
        skin = "root_up" if upper else "root_low"
        for y0, y1, a, b, h in ((0.62, 0.30, 0.30, 0.97, 0.03), (0.10, -0.20, 0.30, 0.97, 0.03), (-2.15, -2.95, 0.80, 0.97, 0.04)):
            shape.join(raised(lambda y, d, h: place(y, d / 1.9, h), [(y0, a * 1.9), (y1, a * 1.9), (y1, b * 1.9), (y0, b * 1.9)], -0.02, h, skin, 0.02))
        shape.join(raised(lambda y, d, h: place(y, d / 1.9, h), [(-1.80, 1.02), (-2.05, 1.02), (-2.05, 1.30), (-1.80, 1.30)], -0.02, 0.08, "trim", 0.03))
    for x, z in ((4.61, 0.25), (4.96, -0.35)):
        gun = lathe([(1.55, 0.0), (1.55, 0.10), (2.38, 0.10), (2.40, 0.075), (2.62, 0.075), (2.64, 0.045), (4.00, 0.038), (4.02, 0.062), (4.28, 0.062), (4.33, 0.045)], kit.fine(12, 10), "steel").join(lathe([(4.33, 0.045), (4.22, 0.03), (4.22, 0.0)], kit.fine(10, 8), "dark"))
        shape.join(gun, moved(x, 0, z))
        shape.join(block((x - 0.14, 1.95, z - 0.12), (x + 0.14, 2.30, z + 0.12), "slat", 0.03))
    shape.join(rod((4.61, 2.48, 0.25), (4.96, 2.48, -0.35), 0.06, "gear")).join(rod((4.61, 2.2, 0.25), (4.96, 2.2, -0.35), 0.08, "gear"))
    return shape


def wing():
    return root().join(blade())


def shapes():
    half = Shape()
    for part in (shoulder, tube):
        half.join(part())
    body = Shape()
    for part in (hull, upper, machinery, spine, bow_works, deck_works, belly_works, engines, cockpit, neck, foot, fin):
        body.join(part())
    right = dressed(wing())
    return {"body": dressed(body.join(both(half))), "wing_l": Shape().join(right, scaled(x=-1)), "wing_r": right}


def way_of(shape, face):
    corners = [shape.corners[v] for v in face]
    return sum(((b - corners[0]).cross(c - corners[0]) for b, c in zip(corners[1:], corners[2:])), Vector())


def skins(material, way, low):
    side = max(range(3), key=lambda k: abs(way[k]))
    if side == 0:
        return "flank"
    if side == 1:
        return "bow" if way.y > 0 else "stern"
    if material == "head":
        return "brow" if way.z > 0 else "chin"
    return "deck" if way.z > 0 else "belly"


def dressed(shape):
    (a0, a1), (b0, b1) = WIDE
    for i, (face, material, smooth, uv) in enumerate(shape.faces):
        if uv is not None:
            continue
        way = way_of(shape, face)
        corners = [shape.corners[v] for v in face]
        if material in ("hull", "head"):
            material = skins(material, way, corners)
        if material == "pod":
            material = "trim"
        if material == "trim":
            side = max(range(3), key=lambda k: abs(way[k]))
            spots = [((c.y, c.z), (abs(c.x), c.z), (abs(c.x), c.y))[side] for c in corners]
            shape.faces[i] = (face, material, smooth, tuple(((a - a0) / (a1 - a0), (b - b0) / (b1 - b0)) for a, b in spots))
        elif material in SHEETS:
            axes, across, up = SHEETS[material]
            fold = abs if material in ("bow", "stern") else float
            shape.faces[i] = (face, material, smooth, tuple(((fold(c[axes[0]]) - across[0]) / (across[1] - across[0]), (c[axes[1]] - up[0]) / (up[1] - up[0])) for c in corners))
    return shape


def materials(folder):
    made = {name: kit.painted(name, folder, 90) for name in PAINTED}
    made.update(
        dark=kit.plain("dark", (0.016, 0.017, 0.019), 0.65), gear=kit.plain("gear", (0.125, 0.128, 0.135), 0.6, 0.1), steel=kit.plain("steel", (0.24, 0.245, 0.25), 0.55, 0.1),
        slat=kit.plain("slat", (0.21, 0.215, 0.225), 0.55, 0.1), window=kit.plain("window", (0.010, 0.011, 0.013), 0.08, coat=1), lamp=kit.plain("lamp", (0.95, 0.88, 0.70), 0.4, glow=0.6),
        glow=kit.plain("glow", (0.85, 0.92, 1.0), 0.5, glow=1.2))
    return made


def assemble(folder, opened=None, made=None):
    paint = materials(folder)
    things = {}
    for name, shape in (made or shapes()).items():
        things[name] = kit.build(name, shape, paint, SHARP)
        print(name, "triangles", shape.triangles())
    if opened:
        for name, sign in (("wing_r", 1), ("wing_l", -1)):
            hinge = Matrix.Translation((3.876 * sign, 0, -0.644))
            things[name].matrix_world = hinge @ Matrix.Rotation(math.radians(opened * sign), 4, "Y") @ hinge.inverted()
    return things
