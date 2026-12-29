import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from mathutils import Vector

import kit
from kit import Shape, ball, bar, block, disc, lathe, loft, moved, rounded, scaled, turned

ENGINE = (3.47, -0.41)
GUN = (7.03, -0.54)
EDGE = -0.22
STERN = -2.46
TAIL = -7.3

SHEETS = {
    "top": ((0, 1), (-6.9, 6.9), (-7.6, 11.5)),
    "bottom": ((0, 1), (-6.9, 6.9), (-7.6, 11.5)),
    "side": ((1, 2), (-2.6, 11.5), (-1.6, 1.2)),
    "fin": ((1, 2), (-11.5, -2.2), (-4.2, 4.1)),
    "fin_in": ((1, 2), (-11.5, -2.2), (-4.2, 4.1)),
    "back": ((0, 2), (-6.8, 6.8), (-2.3, 3.0)),
}
NACELLE_LONG = (-11.5, -2.0)
HOOD_LONG = (-7.5, -1.9)
PAINTED = (*SHEETS, "nacelle", "hood")

CLOSE = {
    "cockpit": ((-0.65, 0.75, 0.7), (0, 0.2, 1.9), 8.5), "stern": ((0.45, -1, 0.28), (0, -8, 0), 13), "gun": ((1, 0.45, 0.3), (7, 0.2, -0.3), 8.5),
    "nose": ((0.35, 0.8, 0.8), (0.4, 7.4, 0), 10), "engine": ((1, -0.75, 0.35), (3.6, -7.6, 0), 11), "side": ((1, 0.12, 0.12), (4, 0.5, 0), 24),
    "deck": ((0.3, -0.7, 0.9), (0, -4.6, 1.5), 9.5), "keel": ((0.15, 0.25, -1), (0, 1.5, -1.8), 17), "bulkhead": ((0.1, -1, 0.06), (0, -7.3, 0), 9),
}

HIGH = [(-2.46, 1.45), (0, 1.42), (3, 1.23), (5.2, 0.98), (7.55, 0.60), (9.7, 0.16), (11.36, -0.13)]
LOW = [(-2.46, -2.08), (0, -1.98), (3, -1.76), (5.2, -1.47), (7.55, -1.04), (9.7, -0.60), (11.36, -0.31)]
WIDE = [(-2.46, 6.63), (-0.1, 6.42), (0.67, 6.02), (7.67, 3.08), (8.53, 2.77), (9.68, 2.48), (11.36, 2.29)]
DECK = [(-2.46, 1.45), (-2.17, 1.47), (1.28, 2.46), (9.7, 2.31), (11.36, 2.26)]
KEEL = [(-2.46, 1.76), (-2.2, 1.76), (0.19, 2.44), (9.7, 2.31), (11.36, 2.26)]
SLOT = [(2.6, 0.07), (2.68, 0.14), (2.85, 0.185), (3.1, 0.2), (7.5, 0.16), (9.7, 0.10), (10.2, 0.05), (10.3, 0.02)]
OPEN = [(-2.0, 1.16), (0, 1.08), (1.3, 0.86), (2.65, 0.56)]
RIBS = [(-2.31, 1.68), (1.96, 1.41)]
CANOPY_WIDE = [(-2.0, 1.30), (-1.0, 1.29), (0, 1.22), (1.0, 1.05), (2.0, 0.82), (2.65, 0.63), (3.2, 0.44), (3.7, 0.22), (4.0, 0.03)]
CANOPY_HIGH = [(-2.0, 1.62), (-1.0, 1.60), (0, 1.42), (1.0, 1.08), (2.0, 0.68), (2.65, 0.42), (3.2, 0.26), (3.7, 0.11), (4.0, 0.0)]
BELL = [(0, 1), (0.17, 0.98), (0.33, 0.91), (0.50, 0.77), (0.66, 0.58), (0.80, 0.36), (0.91, 0.16), (1, 0)]


def at(table, y):
    if y <= table[0][0]:
        return table[0][1]
    for (a, p), (b, q) in zip(table, table[1:]):
        if y <= b:
            return p + (q - p) * (y - a) / (b - a)
    return table[-1][1]


def curve(table, y):
    if y <= table[0][0]:
        return table[0][1]
    slopes = [(q - p) / (b - a) for (a, p), (b, q) in zip(table, table[1:])]
    tangents = [slopes[0]] + [(m + n) / 2 for m, n in zip(slopes, slopes[1:])] + [slopes[-1]]
    for i, ((a, p), (b, q)) in enumerate(zip(table, table[1:])):
        if y <= b:
            t, long = (y - a) / (b - a), b - a
            return p * (2 * t ** 3 - 3 * t ** 2 + 1) + tangents[i] * long * (t ** 3 - 2 * t ** 2 + t) + q * (3 * t ** 2 - 2 * t ** 3) + tangents[i + 1] * long * (t ** 3 - t ** 2)
    return table[-1][1]


BELL = [(u, curve(BELL, u)) for u in (0, 0.1, 0.2, 0.3, 0.41, 0.52, 0.63, 0.74, 0.84, 0.92, 1)]


def deck_height(y, x=0.0):
    wide = at(DECK, y)
    return curve(HIGH, y) + 0.06 * (1 - min(1, abs(x) / wide) ** 2) * min(1, (11.36 - y) / 3)


UPPER = [(0.14, 0.94), (0.30, 0.88), (0.50, 0.79), (0.69, 0.69), (0.82, 0.60), (0.91, 0.50), (0.965, 0.37), (0.992, 0.18), (1.0, 0.0)]
LOWER = [(0.14, 0.94), (0.30, 0.86), (0.50, 0.75), (0.69, 0.61), (0.82, 0.48), (0.91, 0.36), (0.965, 0.23), (0.992, 0.10), (1.0, 0.0)]


def section(y, slot=0.0, tub=False, ribs=False):
    wide, high, low, deck, keel = curve(WIDE, y) if y > 0.67 else at(WIDE, y), curve(HIGH, y), curve(LOW, y), at(DECK, y), at(KEEL, y)
    gap = at(SLOT, y) if 2.6 <= y <= 10.3 else 0.02
    notch = y > 10.049
    if notch:
        inner = 0.15 + (y - 10.05) / 1.31 * 0.07
    elif y > 7.4:
        inner = 0.06 + (y - 7.4) / 2.65 * 0.09
    elif y > 2.65:
        inner = 0.06 + (7.4 - y) / 4.75 * 0.50
    else:
        inner = at(OPEN, y)
    under = inner if y > 7.4 else 0.06 + (7.4 - y) / 5.44 * 1.35 if y > 1.96 else at(RIBS, y)
    top = deck_height(y, inner)
    groove = min(0.16, (y - 7.4) * 0.2) if y > 7.4 else 0
    floor = 0.1 if tub else EDGE if notch else top - groove
    roof = low + 0.10 if ribs else EDGE if notch else low + groove * 0.8
    half = [(0, floor), (inner, floor), (inner, top), ((inner + deck) / 2, deck_height(y, (inner + deck) / 2)), (deck, high)]
    half += [(deck + (wide - deck) * u, EDGE + gap + (high - EDGE - gap) * f) for u, f in UPPER]
    half += [(wide - slot, EDGE + gap), (wide - slot, EDGE - gap)]
    half += [(keel + (wide - keel) * u, EDGE - gap + (low - EDGE + gap) * f) for u, f in LOWER[::-1]]
    half += [(keel, low), (under, low), (under, roof), (0, roof)]
    return half


def hull():
    rows = [(STERN, {}), (-2.31, {}), (-2.31, {"ribs": 1}), (-2.17, {"ribs": 1}), (-2.0, {"ribs": 1}), (-2.0, {"ribs": 1, "tub": 1})]
    rows += [(y, {"ribs": 1, "tub": 1}) for y in (-1.2, -0.5, -0.1, 0.19, 0.67, 1.28, 1.96)] + [(1.96, {"tub": 1}), (2.6, {"tub": 1}), (2.6, {"tub": 1, "slot": 0.35}), (2.65, {"tub": 1, "slot": 0.35}), (2.65, {"slot": 0.35})]
    rows += [(y, {"slot": 0.35}) for y in (2.72, 2.85, 3.1, 3.8, 4.6, 5.5, 6.4, 7.4, 7.9, 8.5, 9.1, 9.7, 10.0, 10.049)] + [(10.05, {"slot": 0.3}), (10.2, {"slot": 0.2}), (10.3, {"slot": 0.12}), (10.3, {}), (10.8, {}), (11.28, {}), (11.36, {})]
    halves = [section(y, **how) for y, how in rows]
    size = len(halves[0])
    corners = [(x * side, y, z) for (y, _), half in zip(rows, halves) for side in (1, -1) for x, z in half]
    shape = Shape()
    first = 5
    slot = first + len(UPPER) - 1
    for r, ((y0, how), (y1, _)) in enumerate(zip(rows, rows[1:])):
        for k in range(size - 1):
            if y0 >= 10.05 and k in (0, size - 2):
                continue
            tub = how.get("tub") or rows[r + 1][1].get("tub")
            if k < 2 and tub:
                name = "cabin"
            elif slot <= k <= slot + 2 and how.get("slot"):
                name = "slot"
            elif slot - 2 <= k <= slot + 4:
                name = "side"
            else:
                name = "top" if k < slot else "bottom"
            for s in (0, 1):
                a, b = r * 2 * size + s * size + k, (r + 1) * 2 * size + s * size + k
                face = (a, b, b + 1, a + 1) if s else (a, a + 1, b + 1, b)
                shape.faces.append((list(face), name, True, None))
    shape.corners = [Vector(c) for c in corners]
    last = (len(rows) - 1) * 2 * size
    front = Shape()
    ring = halves[-1][1:-1]
    for side in (1, -1):
        cap = [(x * side, 11.36, z) for x, z in ring]
        front.add(cap, [tuple(range(len(cap)))[::-side]], "red", False)
    shape.join(tidy(front, (0, 1, 0)))
    shape.join(wing_back(halves[0]))
    return shape


def tidy(shape, way):
    way = Vector(way)
    for i, (face, material, smooth, uv) in enumerate(shape.faces):
        normal = sum((shape.corners[a].cross(shape.corners[b]) for a, b in zip(face, face[1:] + face[:1])), Vector())
        if normal.dot(way) < 0:
            shape.faces[i] = (face[::-1], material, smooth, uv[::-1] if uv else None)
    return shape


def wing_back(half):
    clean = half[2:-2]
    ring = [(0, half[2][1])] + clean + [(0, clean[-1][1])]
    ring += [(-x, z) for x, z in clean[::-1]]
    wide = max(x for x, _ in ring)
    small = [(x * (wide - 0.11) / wide, EDGE + (z - EDGE) * 0.93) for x, z in ring]
    n, deep = len(ring), STERN + 0.40
    corners = [(x, STERN, z) for x, z in ring] + [(x, STERN, z) for x, z in small] + [(x, deep, z) for x, z in small]
    lip = Shape().add(corners[:2 * n], [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)], "back", False)
    shape = tidy(lip, (0, -1, 0))
    for i in range(n):
        j = (i + 1) % n
        wall = Shape().add([corners[n + i], corners[n + j], corners[2 * n + j], corners[2 * n + i]], [(0, 1, 2, 3)], "back", False)
        x, _, z = corners[n + i]
        shape.join(tidy(wall, (-x, 0, EDGE - z)))
    shape.join(tidy(Shape().add(corners[2 * n:], [tuple(range(n))], "back", False), (0, -1, 0)))
    for side in (1, -1):
        for z, long in ((0.28, 0.8), (-0.02, 1.15), (-0.32, 1.15), (-0.62, 0.8)):
            shape.join(block((min(5.1 * side, (5.1 + long) * side), deep - 0.16, z - 0.05), (max(5.1 * side, (5.1 + long) * side), deep, z + 0.05), "back"))
        shape.join(block((min(5.25 * side, 5.5 * side), deep - 0.26, -0.75), (max(5.25 * side, 5.5 * side), deep, 0.42), "back", 0.0))
        shape.join(bar((6.05 * side, deep - 0.12, -0.5), (6.05 * side, deep - 0.12, 0.2), 0.12, "back", 6))
    return shape


def slab(outline, thick, name):
    under = [(x * (1 if x < 3 else 0.985), z - thick) for x, z in outline]
    half = outline + under[::-1]
    ring = half + [(-x, z) for x, z in half[::-1]]
    ring = [p for i, p in enumerate(ring) if p != ring[i - 1]]
    shape = loft([[(x, y, z) for x, z in ring] for y in (TAIL, STERN + 0.05)], name, smooth=False)
    outside = 1 if thick > 0 else -1
    for i, (face, _, smooth, _) in enumerate(shape.faces):
        spots = [shape.corners[v] for v in face]
        normal = sum((a.cross(b) for a, b in zip(spots, spots[1:] + spots[:1])), Vector()).normalized()
        shape.faces[i] = (face, name if normal.z * outside > 0.3 else "back", smooth, None)
    return shape


TOP_PLATE = [(0, 1.50), (1.45, 1.46), (2.4, 1.33), (3.42, 1.15)]
LOW_PLATE = [(0, -2.09), (1.76, -2.08), (2.6, -1.97), (3.6, -1.81)]


def tail():
    shape = slab(TOP_PLATE, 0.10, "top").join(slab(LOW_PLATE, -0.10, "bottom"))
    wall = -6.55
    outline = [(0, 1.42), (1.45, 1.38), (2.4, 1.25), (3.3, 1.08), (3.4, -1.74), (2.6, -1.89), (1.76, -1.99), (0, -2.0)]
    ring = [(x, wall, z) for x, z in outline + [(-x, z) for x, z in outline[-2:0:-1]]]
    shape.join(tidy(Shape().add(ring, [tuple(range(len(ring)))], "back", False), (0, -1, 0)))
    for side in (1, -1):
        shape.join(tidy(Shape().add([(3.3 * side, wall, 1.08), (3.4 * side, wall, -1.74), (3.4 * side, STERN, -1.74), (3.3 * side, STERN, 1.08)], [(0, 1, 2, 3)], "back", False), (side, 0, 0)))
        shape.join(bar((2.08 * side, wall - 0.12, 1.12), (2.08 * side, wall - 0.12, -1.75), 0.13, "steel", 6, smooth=True))
        shape.join(bar((2.08 * side, wall - 0.14, 0.72), (1.74 * side, wall - 0.14, 1.02), 0.12, "steel", 6, smooth=True))
        shape.join(block((min(1.95 * side, 2.22 * side), wall - 0.3, -0.62), (max(1.95 * side, 2.22 * side), wall, -0.2), "steel", 0.0))
        shape.join(block((min(1.88 * side, 2.32 * side), wall - 0.28, -1.72), (max(1.88 * side, 2.32 * side), wall, -1.42), "steel", 0.0))
        for x, z in ((1.75, 0.82), (1.9, -1.2)):
            shape.join(ball((x * side, wall - 0.05, z), (0.1, 0.1, 0.1), "steel", 8, 5))
    return shape


def oval(low, high, half, grow=0.0):
    middle = [(half * u, low + (high - low) * f) for u, f in ((0, 1), (0.18, 0.99), (0.36, 0.95), (0.54, 0.87), (0.72, 0.74), (0.86, 0.58), (0.96, 0.40), (1.0, 0.26), (0.985, 0.13), (0.92, 0.04), (0.82, 0.0), (0.4, 0.0), (0, 0.0))]
    ring = middle + [(-x, z) for x, z in middle[-2:0:-1]]
    ring = [(a[0] * (1 - t) + b[0] * t, a[1] * (1 - t) + b[1] * t) for a, b in zip(ring, ring[1:] + ring[:1]) for t in (0.25, 0.75)]
    centre = (low + high) / 2
    sx, sz = (half + grow) / half, (abs(high - low) / 2 + grow) / (abs(high - low) / 2)
    return [(x * sx, centre + (z - centre) * sz) for x, z in ring]


def thrusters():
    shape = Shape()
    for low, high, centre in ((-0.36, 1.27, 0.30), (-0.46, -1.88, -1.06)):
        outer, inner = oval(low, high, 1.80), oval(low, high, 1.80, -0.075)
        n = len(outer)
        mouth, floor = TAIL + 0.03, -6.35
        for a, b, name in (((outer, floor), (outer, mouth), "rim"), ((outer, mouth), (inner, mouth), "rim"), ((inner, mouth), (inner, floor), "inner")):
            for i in range(n):
                j = (i + 1) % n
                face = Shape().add([(a[0][i][0], a[1], a[0][i][1]), (a[0][j][0], a[1], a[0][j][1]), (b[0][j][0], b[1], b[0][j][1]), (b[0][i][0], b[1], b[0][i][1])], [(0, 1, 2, 3)], name)
                x, z = outer[i][0] + outer[j][0], (outer[i][1] + outer[j][1]) / 2 - (low + high) / 2
                way = (0, -1, 0) if a[1] == b[1] else (x, 0, z * 2) if a[0] is outer else (-x, 0, -z * 2)
                shape.join(tidy(face, way))
        shape.join(tidy(Shape().add([(x, floor, z) for x, z in inner], [tuple(range(n))], "dark", False), (0, -1, 0)))
        for side in (1, -1):
            cup = lathe([(-6.5, 0.0), (-6.5, 0.07), (-6.66, 0.10), (-6.66, 0.15), (-6.45, 0.17), (-6.45, 0.30), (-6.60, 0.33), (-6.62, 0.40), (-7.02, 0.54), (-7.04, 0.58), (-6.98, 0.60), (-6.36, 0.50)], 18, "steel")
            for i in range(8):
                cup.join(block((-0.014, -6.7, 0.19), (0.014, -6.45, 0.30), "rim"), turned(45 * i))
            shape.join(cup, moved(0.94 * side, 0, centre))
        way = 1 if high > low else -1
        shape.join(block((-0.3, -6.8, min(centre - 0.42 * way, centre + 0.2 * way)), (0.3, floor, max(centre - 0.42 * way, centre + 0.2 * way)), "back"))
        for x in (-0.2, 0, 0.2):
            shape.join(bar((x, -6.84, centre - 0.5 * way), (x, -6.84, centre + 0.45 * way), 0.09, "steel", 6, smooth=True))
        shape.join(block((-0.24, -6.95, centre - 0.12), (0.24, -6.75, centre + 0.1), "steel"))
    return shape


def arch(y, wide, high, base, lift=0.0):
    right = [((wide + lift) * u, base + (high + lift) * f) for u, f in BELL]
    return [(-x, y, z) for x, z in right[::-1]] + [(x, y, z) for x, z in right[1:]]


def skin(rings, material, sheet=None, inside=False):
    shape, n = Shape(), len(rings[0])
    for a, b in zip(rings, rings[1:]):
        for i in range(n - 1):
            face, uv = [a[i], a[i + 1], b[i + 1], b[i]], None
            if sheet:
                uv = tuple((k / (n - 1), (p[1] - sheet[0]) / (sheet[1] - sheet[0])) for p, k in zip(face, (i, i + 1, i + 1, i)))
            part = Shape().add(face, [(0, 1, 2, 3)], material, True, [uv] if uv else None)
            x, z = (a[i][0] + a[i + 1][0]) / 2, 0.8
            shape.join(tidy(part, (-x, 0, -z) if inside else (x, 0, z)))
    return joined(shape)


def joined(shape):
    spots, order, corners = {}, [], []
    for c in shape.corners:
        key = tuple(round(v, 5) for v in c)
        if key not in spots:
            spots[key] = len(corners)
            corners.append(c)
        order.append(spots[key])
    shape.corners = corners
    kept = []
    for face, material, smooth, uv in shape.faces:
        face = [order[v] for v in face]
        if len(set(face)) == len(face):
            kept.append((face, material, smooth, uv))
        elif len(set(face)) > 2:
            keep = [i for i, v in enumerate(face) if v != face[i - 1]]
            kept.append(([face[i] for i in keep], material, smooth, tuple(uv[i] for i in keep) if uv else None))
    shape.faces = kept
    return shape


def dome(y, lift=0.0):
    wide = curve(CANOPY_WIDE, y)
    return arch(y, wide, curve(CANOPY_HIGH, y), deck_height(y, wide) - 0.01, lift)


def hood_ring(y, lift=0.0):
    t = (-2.0 - y) / 5.0
    wide = 1.30 - 0.10 * t
    return arch(y, wide, 1.62 - 0.27 * t, 1.44, lift)


def hood():
    shape = skin([hood_ring(y) for y in (-2.0, -3.0, -4.0, -5.0, -6.0, -6.97)], "hood", HOOD_LONG)
    shape.join(band([hood_ring(y, 0.045) for y in (-6.95, -7.42)], [hood_ring(y, -0.04) for y in (-6.95, -7.42)], "rim"))
    shape.join(skin([hood_ring(y, -0.04) for y in (-6.6, -7.0)], "inner", inside=True))
    wall = hood_ring(-6.7)
    shape.join(tidy(Shape().add(wall, [tuple(range(len(wall)))], "back", False), (0, -1, 0)))
    for a, b in (((-0.55, 1.75), (0, 2.45)), ((0.55, 1.75), (0, 2.45)), ((-0.3, 2.35), (0.3, 2.35)), ((0, 1.7), (0, 2.6))):
        shape.join(bar((a[0], -6.74, a[1]), (b[0], -6.74, b[1]), 0.07, "steel"))
    front = hood_ring(-2.02)
    shape.join(tidy(Shape().add(front, [tuple(range(len(front)))], "cabin", False), (0, 1, 0)))
    rings = []
    for y, half, tall in ((-5.25, 0.01, 0.0), (-4.7, 0.09, 0.05), (-3.7, 0.15, 0.12), (-2.8, 0.18, 0.17), (-2.5, 0.16, 0.15), (-2.36, 0.10, 0.08), (-2.32, 0.02, 0.0)):
        base = hood_ring(y)[len(BELL) - 1][2] - 0.05
        rings.append([(half * math.cos(t), y, base + (tall + 0.05) * max(0, math.sin(t))) for t in (math.pi * i / 8 for i in range(9))])
    shape.join(skin(rings, "red"))
    for y, z, long, tall in ((-2.42, 2.46, 0.30, 0.13), (-2.36, 2.12, 0.22, 0.24), (-2.44, 1.78, 0.30, 0.13)):
        for side in (1, -1):
            x = hood_side(y, z)
            shape.join(block((min(x * side, (x - 0.12) * side), y - long / 2, z - tall / 2), (max((x + 0.05) * side, (x - 0.12) * side) if side > 0 else (x - 0.12) * side, y + long / 2, z + tall / 2), "red") if side > 0 else
                       block(((x + 0.05) * side, y - long / 2, z - tall / 2), ((x - 0.12) * side, y + long / 2, z + tall / 2), "red"))
    for side in (1, -1):
        x = hood_side(-2.7, 2.15) + 0.01
        shape.join(bar((x * side, -2.72, 2.36), ((hood_side(-2.7, 1.85) + 0.01) * side, -2.72, 1.85), 0.05, "dark"))
        shape.join(bar((x * side, -2.72, 2.36), ((hood_side(-2.5, 2.4) + 0.02) * side, -2.52, 2.40), 0.05, "dark"))
    return shape


def hood_side(y, z):
    ring = hood_ring(y)[len(BELL) - 1:]
    for a, b in zip(ring, ring[1:]):
        if b[2] <= z:
            return a[0] + (b[0] - a[0]) * (a[2] - z) / (a[2] - b[2])
    return ring[-1][0]


def band(outer, inner, material):
    shape = skin(outer, material).join(skin(inner, material, inside=True))
    for k, way in ((0, 1 if outer[0][0][1] > outer[-1][0][1] else -1), (-1, -1 if outer[0][0][1] > outer[-1][0][1] else 1)):
        a, b = outer[k], inner[k]
        for i in range(len(a) - 1):
            shape.join(tidy(Shape().add([a[i], a[i + 1], b[i + 1], b[i]], [(0, 1, 2, 3)], material, False), (0, way, 0)))
    return shape


def canopy():
    shape = skin([dome(y) for y in (-1.95, -1.4, -0.9, -0.4, 0.1, 0.6, 1.1, 1.6, 2.1, 2.6)], "glass")
    for near, far in ((-2.1, -1.93), (-0.48, -0.34), (2.56, 2.70)):
        shape.join(band([dome(y, 0.035) for y in (near, far)], [dome(y, -0.035) for y in (near, far)], "frame"))
    sill = [dome(y) for y in (-1.95, -1.2, -0.5, 0.2, 0.8, 1.4, 2.0, 2.6)]
    for a, b in zip(sill, sill[1:]):
        for end in (0, -1):
            shape.join(bar(a[end], b[end], 0.10, "frame"))
    for ring in sill[1:-1]:
        for end, way in ((0, -1), (-1, 1)):
            x, y, z = ring[end]
            shape.join(block((min(x, x + 0.12 * way), y - 0.05, z - 0.06), (max(x, x + 0.12 * way), y + 0.05, z + 0.05), "frame"))
    shape.join(skin([dome(y) for y in (2.62, 2.9, 3.2, 3.5, 3.75, 4.0)], "frame"))
    back = dome(2.63)
    return shape.join(tidy(Shape().add(back, [tuple(range(len(back)))], "cabin", False), (0, -1, 0)))


def cockpit():
    shape = Shape()
    shape.join(block((-0.44, 0.9, 0.1), (0.44, 2.45, 1.60), "panel", 0.06))
    shape.join(block((-0.33, 1.02, 1.55), (0.33, 1.95, 1.82), "panel", 0.07))
    for x in (-0.2, 0.0, 0.2):
        shape.join(bar((x, 1.08, 1.85), (x, 1.75, 1.85), 0.05, "steel", 6, smooth=True))
    for x in (-0.17, 0.17):
        shape.join(Shape().join(kit.upright(lathe([(0.0, 0.0), (0.0, 0.1), (0.14, 0.1), (0.16, 0.06), (0.16, 0.0)][1:], 10, "dark")), moved(x, 2.2, 1.58)))
    for side in (1, -1):
        shape.join(block((min(0.46 * side, 0.72 * side), 0.55, 1.12), (max(0.46 * side, 0.72 * side), 1.9, 1.36), "panel", 0.04))
        for i in range(4):
            shape.join(block((0.59 * side - 0.05, 0.7 + i * 0.28, 1.34), (0.59 * side + 0.05, 0.86 + i * 0.28, 1.41), "dark"))
        shape.join(bar((0.7 * side, -0.9, 1.18), (0.62 * side, 0.4, 1.2), 0.16, "steel", 6, smooth=True))
        shape.join(bar((0.26 * side, 0.92, 1.35), (0.26 * side, 0.6, 1.42), 0.08, "dark", 6, smooth=True))
    for x, z in ((-0.24, 1.3), (0.02, 1.42), (0.24, 1.28), (-0.1, 1.12)):
        shape.join(block((x - 0.08, 0.86, z - 0.05), (x + 0.08, 0.91, z + 0.05), "lamp"))
    shape.join(block((-0.46, -1.98, 0.1), (0.46, -1.62, 2.2), "cabin", 0.08))
    shape.join(ball((0, -1.6, 2.3), (0.26, 0.12, 0.3), "dark", 10, 6))
    for side in (1, -1):
        shape.join(bar((0.5 * side, -1.9, 1.4), (0.42 * side, -1.9, 2.5), 0.11, "steel", 7, smooth=True))
        shape.join(bar((0.42 * side, -1.9, 2.5), (0.12 * side, -1.88, 2.8), 0.1, "steel", 7, smooth=True))
        shape.join(block((0.68 * side - 0.1, -1.98, 1.6), (0.68 * side + 0.1, -1.8, 1.95), "steel"))
    return shape


def pilot():
    shape, place = Shape(), moved(0, -1.12, 0)
    shape.join(ball((0, 0, 1.18), (0.56, 0.36, 0.62), "suit", 12, 7), place)
    shape.join(block((-0.2, 0.26, 1.02), (0.2, 0.40, 1.42), "strap", 0.04), place)
    for side in (1, -1):
        shape.join(bar((0.16 * side, 0.2, 1.72), (0.2 * side, 0.36, 1.1), 0.08, "strap"), place)
        shape.join(bar((0.48 * side, 0.02, 1.42), (0.6 * side, 0.62, 1.02), 0.27, "suit", 8, 0.22, smooth=True), place)
        shape.join(bar((0.6 * side, 0.62, 1.02), (0.3 * side, 1.62, 1.36), 0.22, "suit", 8, 0.16, smooth=True), place)
        shape.join(ball((0.28 * side, 1.68, 1.38), (0.11, 0.13, 0.1), "dark", 8, 5), place)
        shape.join(ball((0.33 * side, 0.02, 2.14), (0.08, 0.17, 0.19), "dark", 10, 6), place)
    shape.join(ball((0, 0.07, 2.12), (0.25, 0.30, 0.31), "face", 12, 8), place)
    shape.join(ball((0, -0.02, 2.24), (0.345, 0.40, 0.36), "helmet", 16, 8, bottom=98), place)
    rim = [(0.34 * math.cos(math.tau * i / 16), 0.396 * math.sin(math.tau * i / 16) - 0.02, 2.191) for i in range(16)]
    shape.join(tidy(Shape().add(rim, [tuple(range(16))], "helmet", False), (0, 0, -1)), place)
    shape.join(ball((0, -0.10, 2.16), (0.335, 0.33, 0.36), "helmet", 14, 7), place)
    return shape.join(bar((0.18, 0.28, 1.95), (0.34, 0.1, 1.5), 0.08, "dark", 6, smooth=True), place)


def engine():
    profile = [(-8.45, 0.0), (-8.45, 0.10), (-8.62, 0.13), (-8.62, 0.19), (-8.42, 0.22)]
    shape = lathe(profile, 18, "steel").join(lathe([(-8.42, 0.22), (-8.36, 0.60)], 18, "plate"))
    shape.join(lathe([(-8.36, 0.60), (-8.46, 0.64), (-8.46, 0.74), (-8.40, 0.78), (-8.40, 0.90), (-8.58, 0.93), (-8.60, 1.04), (-8.78, 1.07), (-8.80, 1.17), (-8.90, 1.19)], 26, "inner"))
    shape.join(lathe([(-8.90, 1.19), (-9.20, 1.30)], 32, "lit"))
    for i in range(12):
        shape.join(block((-0.05, -8.72, 0.94), (0.05, -8.56, 1.06), "steel"), turned(30 * i))
    skin_line = [(-9.20, 1.30), (-9.25, 1.33), (-9.25, 1.41), (-9.20, 1.45), (-9.05, 1.45), (-9.03, 1.42), (-8.97, 1.42), (-8.95, 1.46), (-8.80, 1.46), (-8.76, 1.43), (-8.17, 1.42), (-8.15, 1.40), (-7.4, 1.40), (-6.6, 1.40), (-5.8, 1.40), (-5.0, 1.39), (-4.2, 1.37), (-3.4, 1.34), (-2.7, 1.29), (-2.0, 1.22)]
    shape.join(lathe(skin_line, 32, "nacelle", NACELLE_LONG))
    for c in shape.corners:
        if c.y > -8.15 and c.x > 0:
            c.x *= 1 - 0.27 * ((c.y + 8.15) / 5.7) ** 1.6
    shape = joined(shape)
    return Shape().join(shape, moved(ENGINE[0], 0, ENGINE[1]))


def smooth_path(points, radii, steps=6):
    out = []
    for i, (p, r) in enumerate(zip(points, radii)):
        p = Vector(p)
        if not r:
            out.append(p)
            continue
        a, b = Vector(points[i - 1]) - p, Vector(points[(i + 1) % len(points)]) - p
        first, last = p + a.normalized() * min(r, a.length * 0.48), p + b.normalized() * min(r, b.length * 0.48)
        out += [first * (1 - t) ** 2 + p * 2 * t * (1 - t) + last * t ** 2 for t in (k / steps for k in range(steps + 1))]
    return out


def shrunk(points, amount):
    out, n = [], len(points)
    spin = sum(a.x * b.y - a.y * b.x for a, b in zip(points, points[1:] + points[:1]))
    for i, p in enumerate(points):
        a, b = (p - points[i - 1]).normalized(), (points[(i + 1) % n] - p).normalized()
        way = (a + b).normalized() * (1 if spin > 0 else -1)
        out.append(p + Vector((-way.y, way.x)) * amount)
    return out


FIN_HIGH = ([(-2.42, 0.95), (-2.42, 1.36), (-4.55, 1.58), (-5.75, 3.92), (-10.62, 3.92), (-10.98, 0.95)], [0, 0.1, 1.25, 0.95, 1.35, 0])
FIN_LOW = ([(-2.52, -1.55), (-2.55, -2.12), (-5.45, -2.36), (-6.25, -4.05), (-11.22, -4.05), (-11.30, -1.55)], [0, 0.25, 0.9, 0.8, 1.4, 0])


def lean(z):
    return 3.45 - 0.132 * z


def fin():
    shape = Shape()
    for points, radii in (FIN_HIGH, FIN_LOW):
        edge = smooth_path(points, radii)
        flat = shrunk(edge, 0.10)
        rings = [[(lean(p.y) + out, p.x, p.y) for p in ring] for ring, out in ((flat, 0.10), (edge, 0.045), (edge, -0.045), (flat, -0.10))]
        part = loft(rings, "fin", caps=(True, True))
        for i, (face, _, smooth, _) in enumerate(part.faces):
            middle = sum((part.corners[v].x - lean(part.corners[v].z) for v in face), 0.0) / len(face)
            part.faces[i] = (face, "fin" if middle > -0.01 else "fin_in", smooth, None)
        shape.join(part)
    hoop = lathe([(-10.50, 1.31), (-11.31, 1.33)], 32, "lit")
    hoop.join(lathe([(-11.31, 1.33), (-11.35, 1.36), (-11.35, 1.43), (-11.31, 1.47), (-11.12, 1.47), (-11.10, 1.44), (-11.05, 1.44), (-11.03, 1.47), (-10.86, 1.47), (-10.84, 1.44), (-10.79, 1.44), (-10.77, 1.46), (-10.54, 1.45), (-10.48, 1.41), (-10.50, 1.31)], 32, "nacelle", NACELLE_LONG))
    for i in range(24):
        hoop.join(tidy(Shape().add([(-0.05, -11.16, 1.318), (0.05, -11.16, 1.318), (0.05, -11.09, 1.316), (-0.05, -11.09, 1.316)], [(0, 1, 2, 3)], "dark", False), (0, 0, -1)), turned(15 * i))
    for x, z, y0, y1 in ((0.16, 1.36, -9.0, -10.56), (-0.52, -1.24, -9.0, -10.56)):
        hoop.join(block((x - 0.11, y1, min(z, z - 0.13 * math.copysign(1, z))), (x + 0.11, y0, max(z, z - 0.13 * math.copysign(1, z))), "rim"))
    return shape.join(hoop, moved(ENGINE[0], 0, ENGINE[1]))


def gun():
    shape = lathe([(-3.35, 0.0), (-3.35, 0.10), (-3.30, 0.13), (-2.95, 0.13), (-2.92, 0.17), (-2.55, 0.18), (-2.45, 0.27), (-2.40, 0.31), (-1.75, 0.31), (-1.72, 0.28), (-1.62, 0.28), (-1.59, 0.31), (-0.42, 0.31), (-0.30, 0.28), (-0.05, 0.20)], 16, "gun")
    shape.join(lathe([(-0.05, 0.20), (0.35, 0.20), (0.38, 0.17), (0.95, 0.17), (1.0, 0.20), (1.12, 0.20), (1.14, 0.135)], 14, "gun"))
    shape.join(lathe([(1.14, 0.135), (2.74, 0.135)], 14, "barrel")).join(lathe([(2.74, 0.135), (2.75, 0.17), (3.50, 0.17), (3.61, 0.135), (3.61, 0.075)], 14, "red"))
    shape.join(lathe([(3.61, 0.075), (3.35, 0.07), (3.35, 0.0)], 14, "dark"))
    rail = lathe([(-3.05, 0.0), (-3.05, 0.09), (-2.3, 0.09), (-2.28, 0.065), (0.9, 0.065), (0.92, 0.085), (1.15, 0.085), (1.17, 0.055), (2.0, 0.055), (2.02, 0.075), (2.18, 0.075), (2.2, 0.0)], 10, "gun")
    shape.join(rail, moved(0.10, 0, 0.56))
    shape.join(lathe([(-0.2, 0.0), (-0.2, 0.06), (1.35, 0.06), (1.37, 0.0)], 8, "gun"), moved(0.02, 0, 0.31))
    for y, long in ((-2.2, 0.3), (-1.0, 0.5), (0.55, 0.22)):
        shape.join(block((-0.09, y - long / 2, 0.12), (0.19, y + long / 2, 0.56), "gun"))
    shape.join(block((-0.13, -2.75, 0.44), (0.24, -2.35, 0.68), "gun"))
    shape.join(loft([[(0.24 + out, y, z) for y, z in ((-2.05, -0.16), (-0.7, -0.16), (-0.55, 0.0), (-0.7, 0.16), (-2.05, 0.16), (-2.2, 0.0))] for out in (0.0, 0.17, 0.25)], "gun", smooth=False))
    for y in (-1.8, -1.5, -1.2, -0.9):
        shape.join(block((0.42, y - 0.05, -0.12), (0.50, y + 0.05, 0.12), "gun"))
    shape.join(Shape().join(lathe([(0.12, 0.17), (0.30, 0.19), (0.60, 0.28), (0.72, 0.28), (0.72, 0.0)], 14, "gun"), moved(0, -0.98, 0) @ turned(90, "Z")))
    return Shape().join(shape, moved(GUN[0], 0, GUN[1]))


def plate_height(x):
    return at([(0, 1.50), (1.45, 1.46), (2.4, 1.33), (3.42, 1.15)], abs(x))


def details():
    shape = Shape()
    for side in (1, -1):
        x, y = 4.8, -1.66
        z = surface(x, y)
        tilt = moved(x * side, y, z) @ turned(13 * side, "Y")
        for low, high in (((-0.46, -0.30), (-0.34, 0.24)), ((0.34, -0.30), (0.46, 0.24)), ((-0.46, 0.16), (0.46, 0.30)), ((-0.46, -0.34), (-0.12, -0.24)), ((0.12, -0.34), (0.46, -0.24))):
            shape.join(block((low[0], low[1], -0.05), (high[0], high[1], 0.075), "cream", 0.02), tilt)
        for y in (-4.36, -3.5):
            shape.join(kit.upright(lathe([(0.0, 0.07), (0.05, 0.06), (0.06, 0.0)], 10, "steel")), moved(2.95 * side, y, plate_height(2.95) - 0.01))
    lift = plate_height(2.1)
    for x, way in ((2.1, 1), (-2.1, -1)):
        hatch = block((-0.34, -5.75, -0.06), (0.34, -4.55, 0.04), "cream", 0.03)
        hatch.join(bar((-0.12, -5.6, 0.08), (-0.12, -4.75, 0.08), 0.09, "steel", 7, smooth=True))
        hatch.join(bar((-0.12, -4.95, 0.08), (0.2, -4.75, 0.08), 0.08, "steel", 7, smooth=True))
        hatch.join(ball((0.2, -4.75, 0.07), (0.09, 0.09, 0.08), "steel", 8, 5))
        shape.join(hatch, moved(x, 0, lift) @ turned(8 * way, "Y"))
    for side in (1, -1):
        for y in (6.24, 7.34):
            z = deck_height(y, 1.2)
            shape.join(kit.upright(lathe([(0.0, 0.085), (0.05, 0.07), (0.055, 0.0)], 10, "dark")), moved(1.18 * side, y, z - 0.01))
        shape.join(block((1.97 * side - 0.2, 4.75, deck_height(4.9, 1.97) - 0.06), (1.97 * side + 0.2, 5.15, deck_height(4.9, 1.97) + 0.03), "red", 0.02))
    return shape.join(belly())


def surface(x, y):
    half = section(y)[4:5 + len(UPPER)]
    for a, b in zip(half, half[1:]):
        if b[0] >= x:
            return a[1] + (b[1] - a[1]) * (x - a[0]) / (b[0] - a[0])
    return half[-1][1]


def belly():
    shape = Shape()

    def lump(x0, x1, y0, y1, down, material="red", cut=0.02):
        part = Shape().join(block((x0, y0, -0.04), (x1, y1, down), material, cut), scaled(z=-1))
        for c in part.corners:
            c.z += curve(LOW, c.y) if c.y > STERN else at(LOW_PLATE, abs(c.x))
        shape.join(part)

    for side in (1, -1):
        lump(min(0.71 * side, 0.83 * side), max(0.71 * side, 0.83 * side), -7.1, -2.42, 0.05)
        lump(min(1.0 * side, 1.35 * side), max(1.0 * side, 1.35 * side), -5.95, -5.55, 0.04)
        lump(min(2.05 * side, 2.65 * side), max(2.05 * side, 2.65 * side), -5.5, -4.75, 0.03, "cream")
        lump(min(1.6 * side, 2.15 * side), max(1.6 * side, 2.15 * side), 3.5, 5.2, 0.05)
        lump(min(0.75 * side, 0.84 * side), max(0.75 * side, 0.84 * side), 4.45, 6.1, 0.07, "steel", 0.0)
        lump(min(0.70 * side, 0.90 * side), max(0.70 * side, 0.90 * side), 4.2, 4.5, 0.10, "steel")
        shape.join(Shape().join(lathe([(0.0, 0.0), (0.0, 0.13), (0.4, 0.13), (0.45, 0.08), (0.45, 0.0)], 10, "steel"), moved(0.75 * side, TAIL - 0.02, -2.14)))
        shape.join(bar((0.8 * side, -7.1, -2.12), (1.55 * side, -6.95, -2.1), 0.1, "steel", 6))
    lump(-0.58, 0.58, -3.65, -2.5, 0.07)
    lump(-0.30, 0.30, -3.0, -2.62, 0.12, "steel")
    lump(-0.12, 0.12, -3.5, -3.0, 0.11, "steel")
    lump(-0.13, 0.13, -5.6, -4.9, 0.10, "steel")
    lump(-0.22, 0.22, -7.2, -6.7, 0.10, "steel")
    lump(-0.55, 0.55, 5.85, 6.2, 0.05)
    for i in range(4):
        lump(-0.52 + i * 0.28, -0.32 + i * 0.28, 5.5, 5.78, 0.09, "steel", 0.03)
    for i in range(3):
        lump(-0.38 + i * 0.30, -0.22 + i * 0.30, 5.92, 6.14, 0.10, "steel", 0.02)
    return shape


def materials(folder):
    made = {name: kit.painted(name, folder, 100) for name in PAINTED}
    made.update(
        slot=kit.plain("slot", (0.012, 0.012, 0.013), 0.8), red=kit.plain("red", (0.155, 0.022, 0.019), 0.55), cream=kit.plain("cream", (0.50, 0.485, 0.43), 0.55), rim=kit.plain("rim", (0.53, 0.51, 0.45), 0.5),
        frame=kit.plain("frame", (0.035, 0.037, 0.042), 0.4), steel=kit.plain("steel", (0.20, 0.19, 0.175), 0.5, 0.3), plate=kit.plain("plate", (0.55, 0.53, 0.48), 0.35, 0.7), inner=kit.plain("inner", (0.17, 0.165, 0.15), 0.55),
        lit=kit.plain("lit", (0.72, 0.49, 0.14), 0.5, glow=0.35), dark=kit.plain("dark", (0.02, 0.021, 0.024), 0.55), cabin=kit.plain("cabin", (0.03, 0.032, 0.035), 0.7), panel=kit.plain("panel", (0.27, 0.27, 0.25), 0.6),
        lamp=kit.plain("lamp", (0.8, 0.42, 0.06), 0.4, glow=1.2), glass=kit.plain("glass", (0.05, 0.07, 0.09), 0.04, clear=0.14, coat=1), gun=kit.plain("gun", (0.045, 0.048, 0.056), 0.42, 0.3), barrel=kit.plain("barrel", (0.56, 0.54, 0.49), 0.5),
        suit=kit.plain("suit", (0.045, 0.15, 0.045), 0.8), strap=kit.plain("strap", (0.20, 0.20, 0.17), 0.8), helmet=kit.plain("helmet", (0.05, 0.085, 0.06), 0.4), face=kit.plain("face", (0.50, 0.27, 0.18), 0.6))
    return made


def shapes():
    body = Shape()
    for part in (hull, tail, thrusters, hood, canopy, cockpit, pilot, details):
        body.join(part())
    side = engine()
    body.join(side).join(side, scaled(x=-1))
    right, tip = fin(), gun()
    return {"body": body, "part_4": right, "part_6": Shape().join(right, scaled(x=-1)), "part_7": tip, "part_8": Shape().join(tip, scaled(x=-1))}


def assemble(folder, opened=None):
    paint = materials(folder)
    things = {}
    for name, shape in shapes().items():
        things[name] = kit.build(name, kit.sheet_uv(shape, SHEETS), paint)
        print(name, "triangles", shape.triangles())
    return things
