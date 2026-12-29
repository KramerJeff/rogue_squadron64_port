import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from mathutils import Vector

import kit
from kit import Shape, ball, bar, lathe, loft, moved, scaled, turned, upright

GUN = (2.81, 17.12, -0.69)
BARREL = -10.33
RIDGE = 11.25
ENGINE = 4.10
BEND = Vector((6.25, 0, 0.15))
TIP = Vector((36.78, 0, -17.45))
SPAN = (TIP - BEND).normalized()
SLOPE = (BEND - Vector((0, 0, RIDGE))).normalized()
HULL_FRONT, HULL_REAR = 4.71, -5.41
NOSE = 14.86
FIN = 0.27
DECK = -2.25
SILL = 3.75

SHEETS = {
    "fin": ((-9.4, 20.9), (-2.7, 44.2)), "roof": ((-5.6, 5.0), (-0.2, 13.2)), "wing": ((-5.6, 5.0), (-0.3, 35.7)), "wing_low": ((-5.6, 5.0), (-0.8, 35.7)),
    "face": ((-0.1, 12.2), (-0.4, 11.4)), "wall": ((0.0, 4.6), (0.0, 4.1)), "shelf": ((0.0, 3.6), (6.3, 11.8)),
    "white": ((-10.0, 34.0), (-18.0, 12.0)), "front": ((-4.0, 4.0), (-4.2, -2.0)), "belly": ((-6.0, 6.0), (-4.0, 15.0)),
}
SIDED = ("fin", "roof", "wing", "face", "wall", "shelf")
TUBE_LONG = (-9.4, 14.3)
FLAT = tuple(f"{name}_{side}" for name in SIDED for side in ("right", "left")) + tuple(n for n in SHEETS if n not in SIDED)
PAINTED = (*FLAT, "tube")

CLOSE = {
    "cockpit": ((-0.62, 0.80, 0.22), (0, 8, 3.4), 17), "cabin": ((0.72, 0.70, 0.16), (1, 8, 3.2), 17), "engine": ((0.35, -1, 0.12), (0, -5, 2.5), 20), "stern": ((0.55, -0.85, -0.1), (0, -2, -3), 24),
    "tray": ((-0.55, 0.85, -0.12), (0, 9, -2.5), 17), "tray_right": ((0.75, 0.68, -0.10), (0, 9, -2.5), 17), "gun": ((-0.6, 0.8, 0.12), (0, 4, -10), 14), "gear": ((0.8, 0.5, -0.25), (0, 3, -6.5), 19),
    "under": ((0.35, 0.45, -0.85), (0, 5, -3), 24), "roof": ((1, 0.05, 0.45), (3, 0, 5), 21), "fin": ((1, 0.02, 0.0), (0, 4, 26), 48), "wing": ((0.45, 0.5, -0.75), (22, 0, -9), 40), "wing_above": ((0.5, 0.02, 0.86), (21, 0, -8), 40),
}


def block(low, high, material, cut=0.0):
    shape = kit.block(low, high, material, cut)
    if cut:
        shape.faces.append(([3, 2, 1, 0], material, False, None))
    return shape


def rod(a, b, r, material="white", sides=9, end=None):
    return bar(a, b, r * 2, material, sides, end * 2 if end is not None else None, 0, True)


def pipe(points, r, material="white", sides=7):
    points = [Vector(p) for p in points]
    path = [points[0]]
    for a, b, c in zip(points, points[1:], points[2:]):
        path += kit.rounded(a, b, c, r * 3)
    path.append(points[-1])
    shape, rings, side = Shape(), [], None
    for i, here in enumerate(path):
        way = (path[min(i + 1, len(path) - 1)] - path[max(i - 1, 0)]).normalized()
        if side is None:
            side = way.cross(Vector((0.31, 0.17, 0.93))).normalized()
        side = (side - way * side.dot(way)).normalized()
        up = side.cross(way)
        rings.append([here + (side * math.cos(t) + up * math.sin(t)) * r for t in (math.tau * k / sides for k in range(sides))])
    return shape.join(loft(rings, material))


def along_y(profile, sides, material, place=(0, 0, 0), **how):
    return Shape().join(lathe(profile, sides, material, **how), moved(*place))


def along_x(profile, sides, material, place):
    return Shape().join(lathe(profile, sides, material), moved(*place) @ turned(-90, "Z"))


def along_z(profile, sides, material, place):
    return Shape().join(upright(lathe(profile, sides, material)), moved(*place))


def prism(points, low, high, material, axis=2):
    rings = []
    for level in (low, high):
        ring = []
        for a, b in points:
            corner = [a, b]
            corner.insert(axis, level)
            ring.append(tuple(corner))
        rings.append(ring)
    return loft(rings, material, smooth=False)


def rounded_box(low, high, r, material, axis=2, ease=0.0):
    a, b = [i for i in range(3) if i != axis]
    corners = ((low[a] + r, low[b] + r, 180), (high[a] - r, low[b] + r, 270), (high[a] - r, high[b] - r, 0), (low[a] + r, high[b] - r, 90))
    middle = ((low[a] + high[a]) / 2, (low[b] + high[b]) / 2)
    outline = [(x + r * math.cos(math.radians(t + s)), y + r * math.sin(math.radians(t + s))) for x, y, t in corners for s in (0, 45, 90)]
    levels = [(low[axis], ease), (low[axis] + ease, 0), (high[axis] - ease, 0), (high[axis], ease)] if ease else [(low[axis], 0), (high[axis], 0)]
    rings = []
    for level, cut in levels:
        ring = []
        for x, y in outline:
            corner = [middle[0] + (x - middle[0]) * (1 - cut / (high[a] - middle[0])), middle[1] + (y - middle[1]) * (1 - cut / (high[b] - middle[1]))]
            corner.insert(axis, level)
            ring.append(tuple(corner))
        rings.append(ring)
    return loft(rings, material)


def both(shape):
    return Shape().join(shape).join(shape, scaled(x=-1))


def recoloured(shape, change):
    shape.faces = [(face, change(face, material), smooth, uv) for face, material, smooth, uv in shape.faces]
    return shape


def fin():
    def front(z):
        return 13.6 - (z - RIDGE) * (16.76 / 32.63) if z > RIDGE else 13.6 + (RIDGE - z) * (6.86 / 13.5)

    shape = Shape()
    bands = [(43.88, 26.5, HULL_REAR), (26.5, RIDGE, HULL_REAR), (RIDGE, 9.75, HULL_REAR), (9.75, -0.1, -4.8), (-0.1, DECK, 12.4)]
    for top, low, rear in bands:
        rear = -8.79 if top > 10 else rear
        rings = []
        for z in (top, low):
            y = front(z)
            rings.append([(FIN, rear, z), (FIN, y - 0.55, z), (0.07, y, z), (-0.07, y, z), (-FIN, y - 0.55, z), (-FIN, rear, z)])
        shape.join(loft(rings, "fin_right", caps=(top > 43, True), smooth=False))
    recoloured(shape, lambda face, m: "fin_right" if sum(shape.corners[v].x for v in face) > -0.001 else "fin_left")
    y = front(DECK)
    shape.join(loft([[(FIN + 0.01, 12.4, z), (FIN + 0.01, y - 0.55 - 0.02, z), (0.08, y, z), (-0.08, y, z), (-FIN - 0.01, y - 0.57, z), (-FIN - 0.01, 12.4, z)] for z in (DECK - 0.02, DECK + 0.20)], "red", smooth=False))
    for side in (1, -1):
        for along in (-1.75, 1.35):
            dome = lathe([(0.0, 0.99), (0.12, 0.98), (0.36, 0.91), (0.58, 0.77), (0.74, 0.57), (0.83, 0.33), (0.86, 0.12), (0.86, 0.0)], 20, "grey")
            shape.join(dome, moved(FIN * side, along, 26.5) @ turned(-90 * side, "Z"))
            shape.join(block((-0.13, -0.13, 0), (0.13, 0.13, 0.16), "grey"), moved((FIN + 0.76) * side, along + 0.1, 26.12) @ turned(65 * side, "Y"))
    return shape


def slab(stations, thick, top, low, edge=0.2, cut=0.45):
    rings = []
    for place, down, rear, front in stations:
        def at(y, deep):
            return Vector((place.x + down.x * deep, y, place.z + down.z * deep))
        rings.append([at(rear, 0), at(front, 0), at(front, edge), at(front - cut, thick), at(rear + cut, thick), at(rear, edge)])
    shape = loft(rings, top, smooth=False)
    count = len(rings[0])
    for i in range((len(rings) - 1) * count):
        if i % count in (2, 3, 4):
            face, _, smooth, uv = shape.faces[i]
            shape.faces[i] = (face, low, smooth, uv)
    return shape


def roof(side):
    down = Vector((-0.8735, 0, -0.4868))
    shape = slab([(Vector((0, 0, RIDGE)), down, HULL_REAR, HULL_FRONT), (BEND, Vector((-1.0, 0, -0.12)), HULL_REAR, HULL_FRONT)], 0.42, f"roof_{side}", "inner", 0.3, 0.1)
    return shape


def wing(side):
    down = Vector((SPAN.z, 0, -SPAN.x))
    shape = slab([(BEND, down, HULL_REAR, HULL_FRONT), (TIP, down, HULL_REAR, -0.91)], 0.55, f"wing_{side}", "wing_low")

    def under(s, y, deep):
        place = BEND + SPAN * s + down * (0.55 + deep)
        return Vector((place.x, y, place.z))

    rows = []
    for s, y in ((1.3, -1.0), (26.2, -2.95)):
        rows.append([under(s, y - 0.42, -0.02), under(s, y - 0.20, 0.30), under(s, y + 0.20, 0.30), under(s, y + 0.42, -0.02)])
    shape.join(loft(rows, "white", smooth=False))

    def box(s0, s1, y0, y1, d0, d1, material="white"):
        return loft([[under(s, y0, d0), under(s, y1, d0), under(s, y1, d1), under(s, y0, d1)] for s in (s0, s1)], material, smooth=False)

    shape.join(box(26.2, 27.4, -3.35, -2.55, -0.02, 0.34)).join(box(26.5, 27.2, -4.4, -3.3, -0.02, 0.24))
    shape.join(box(25.6, 28.2, -6.1, -5.9, -0.10, 0.72)).join(box(25.6, 28.2, -4.45, -4.25, -0.02, 0.72))
    shape.join(box(25.6, 25.8, -5.95, -4.4, -0.02, 0.72)).join(box(28.0, 28.2, -5.95, -4.4, -0.02, 0.72)).join(box(25.75, 28.05, -5.95, -4.4, -0.02, 0.30))
    for s in (25.9, 26.8, 27.7):
        shape.join(box(s - 0.13, s + 0.13, -6.45, -4.7, 0.70, 0.88))
    can = [(-6.6, 0.0), (-6.6, 0.36), (-6.5, 0.44)]
    for i in range(6):
        y = -5.9 + i * 0.62
        can += [(y - 0.07, 0.44), (y - 0.05, 0.50), (y + 0.05, 0.50), (y + 0.07, 0.44)]
    can += [(-2.6, 0.44), (-2.5, 0.0)]
    centre = under(3.2, -4.75, 0.34)
    lean = math.degrees(math.atan2(-SPAN.z, SPAN.x))
    return shape.join(lathe(can, 14, "white"), moved(*centre) @ turned(lean, "Y") @ turned(-90, "Z") @ moved(0, 4.5, 0))


def tube():
    profile = [(-9.29, 0.0), (-9.29, 0.45), (-9.27, 0.60), (-8.25, 0.62), (-8.2, 0.84), (-8.18, 1.12), (-7.84, 1.14), (-7.80, 1.05), (7.95, 1.05), (8.0, 1.09), (8.25, 1.09), (8.3, 1.05), (10.4, 1.03),
               (11.2, 0.96), (12.1, 0.82), (12.9, 0.64), (13.3, 0.54), (13.36, 0.42)]
    shape = lathe(profile, 22, "tube", TUBE_LONG)
    shape.join(lathe([(13.3, 0.42), (13.45, 0.40), (13.75, 0.36), (13.9, 0.37), (14.08, 0.34), (14.2, 0.24), (14.22, 0.0)], 20, "chrome"))
    for start in (96, 128):
        t = math.radians(-start)
        rail = block((-0.09, -7.6, 0), (0.09, 7.7, 0.11), "grey")
        shape.join(rail, turned(math.degrees(t), "Y") @ moved(0, 0, 1.01))
    for y, angle in ((8.1, 120), (8.1, -120), (12.7, 60), (12.7, -60)):
        shape.join(block((-0.16, y - 0.18, 0), (0.16, y + 0.18, 0.12 if y < 10 else 0.10), "grey"), turned(angle, "Y") @ moved(0, 0, 1.05 if y < 10 else 0.62))
    return Shape().join(shape, moved(0, 0, RIDGE))


def on_face(d, z, deep=0.0):
    share = 1 - z / RIDGE
    e = d / (11.94 * share) if share else 0
    flat = Vector((11.25 * 10.15, 11.25 * 6.28, 6.28 * 10.15)).normalized()
    return Vector((6.28 * share * e, HULL_FRONT + 10.15 * share * (1 - e), z)) - flat * deep


def face_length(z):
    return 11.94 * (1 - z / RIDGE)


def front_face(side):
    skin = f"face_{side}"
    start = lambda z: 0.40
    end = lambda z: face_length(z) - 0.12
    top = 10.05
    post = lambda z: start(z) + 0.62
    outer = [(start(0), 0), (end(0), 0), (end(SILL), SILL), (post(SILL), SILL), (post(top), top), (start(top), top)]
    shape = Shape()
    pieces = ([outer[0], outer[1], outer[2], (start(SILL), SILL)], [(start(SILL), SILL), outer[3], outer[4], outer[5]])
    for piece in pieces:
        front, back = [on_face(d, z) for d, z in piece], [on_face(d, z, 0.14) for d, z in piece]
        shape.join(loft([back, front], skin, smooth=False))
    opening = [(post(SILL), SILL), (end(SILL), SILL), (end(top), top), (post(top), top)]
    glass = [on_face(d, z, 0.07) for d, z in opening]
    return shape.add(glass, [(0, 1, 2, 3)], "glass", False)


def cabin():
    shape = Shape()
    floor = [(-6.12, -4.9), (6.12, -4.9), (6.12, 4.55), (0.06, NOSE + 0.02), (-0.06, NOSE + 0.02), (-6.12, 4.55)]
    shape.join(prism(floor, -0.13, 0.02, "white"))
    for side, way in (("right", 1), ("left", -1)):
        half = Shape()
        x = FIN + 0.03
        half.add([(x, 4.7, 3.66), (x, 9.2, 3.66), (x, 9.2, 5.9), (x, 7.4, 7.7), (x, 4.7, 7.7)], [(0, 1, 2, 3, 4)], f"wall_{side}", False)
        half.add([(FIN, 6.4, 3.62), (3.05, 6.4, 3.62), (FIN, 11.15, 3.62)], [(0, 1, 2)], f"shelf_{side}", False)
        half.join(loft([[(FIN, y, 3.61), (x1, y, 3.61), (x1, y, 3.2), (FIN, y, 3.2)] for y, x1 in ((6.4, 3.05), (6.3, 3.05))], "inner", smooth=False))
        half.add([(FIN, 3.2, 0.05), (5.6, 3.2, 0.05), (FIN, 3.2, 9.9)], [(2, 1, 0)], "inner", False)
        shape.join(half, scaled(x=way))
        shape.join(pilot(), moved(1.72 * way, 5.35, 4.0))
        shape.join(front_face(side), scaled(x=way))
    return shape


def pilot():
    rows = []
    for z, a, b in ((-1.2, 0.80, 0.45), (-0.35, 0.92, 0.50), (0.25, 0.98, 0.48), (0.55, 0.80, 0.42), (0.75, 0.42, 0.34), (0.95, 0.28, 0.28)):
        rows.append([(math.cos(t) * a, math.sin(t) * b, z) for t in (math.tau * i / 14 for i in range(14))])
    shape = loft(rows, "suit")
    shape.join(ball((0, 0.04, 1.38), (0.36, 0.42, 0.44), "skin", 12, 8)).join(ball((0, -0.05, 1.50), (0.53, 0.57, 0.52), "suit", 16, 7, bottom=104))
    shape.join(upright(kit.disc(1.385, 0.50, 12, "dark", False)), moved(0, -0.05, 0))
    shape.join(loft([[(x, y, z) for x, z in ((-0.33, 1.32), (0.33, 1.32), (0.33, 1.50), (-0.33, 1.50))] for y in (0.20, 0.47)], "dark", smooth=False))
    shape.join(ball((0, 0.1, 0.80), (0.46, 0.44, 0.17), "dark", 12, 4))
    for way in (1, -1):
        shape.join(ball((0.72 * way, 0.1, 0.18), (0.36, 0.42, 0.38), "suit", 10, 6))
        shape.join(rod((0.76 * way, 0.2, 0.05), (0.62 * way, 1.0, -0.25), 0.26, "suit", 10, 0.20))
        shape.join(rod((0.12 * way, 0.40, 0.72), (0.42 * way, 0.50, -0.2), 0.07, "dark", 6))
    return shape


def spring_gun(start, neck, tip, r, muzzle, ribs):
    profile = [(start, 0.0), (start, r)]
    step = (neck - start) / (ribs + 0.6)
    for i in range(ribs):
        y = start + step * (i + 0.7)
        profile += [(y - 0.07, r), (y, r * 1.20), (y + 0.07, r)]
    profile += [(neck, r), (neck + 0.02, r * 1.05), (neck + 0.22, r * 1.02)]
    for i in range(1, 5):
        t = i / 4
        profile.append((neck + 0.22 + (tip - 0.42 - neck - 0.22) * t, r * 1.02 + (muzzle - r * 1.02) * t ** 0.8))
    profile += [(tip - 0.40, muzzle), (tip - 0.38, muzzle * 1.35), (tip - 0.02, muzzle * 1.35), (tip, muzzle * 1.2), (tip, muzzle * 0.65)]
    shape = lathe(profile, 14, "white")
    return shape.join(lathe([(tip, muzzle * 0.65), (tip - 0.3, muzzle * 0.6), (tip - 0.3, 0.0)], 12, "dark"))


def guns():
    return both(Shape().join(spring_gun(8.9, 14.5, GUN[1], 0.47, 0.13, 5), moved(GUN[0], 0, GUN[2])))


def bulkhead():
    y = -4.9
    shape = prism([(-5.95, 0.0), (5.95, 0.0), (0.0, 10.7)], y, y + 0.3, "white", 1)
    ring = lathe([(-5.62, 0.42), (-5.92, 0.46), (-5.96, 0.52), (-5.96, 0.70), (-5.86, 0.80), (y, 0.82)], 24, "white")
    ring.join(lathe([(-5.25, 0.0), (-5.25, 0.42), (-5.62, 0.42)], 24, "dark")).join(lathe([(-5.45, 0.0), (-5.45, 0.17), (-5.2, 0.17)], 10, "white"))
    for i in range(8):
        ring.join(block((-0.10, -6.06, 0.56), (0.10, -5.6, 0.86), "white"), turned(i * 45, "Y"))
    shape.join(ring, moved(0, 0, 8.55))
    shape.join(rod((0, -5.4, 6.7), (0, -5.4, 7.95), 0.46, sides=16))
    for side in (1, -1):
        half = Shape()
        disc = [(-6.42, 0.0), (-6.42, 0.10), (-6.34, 0.10), (-6.34, 0.72), (-6.24, 0.80), (y, 0.80)]
        half.join(along_y(disc, 14, "white", (4.20, 0, 1.05)))
        half.join(rod((3.75, -5.55, 1.35), (2.3, -5.45, 2.35), 0.27))
        half.join(block((-0.55, -5.55, -0.42), (0.55, y, 0.42), "white", 0.06), moved(3.35, 0, 2.75) @ turned(-60.5, "Y"))
        half.join(block((-0.30, -5.75, -0.30), (0.30, -5.5, 0.30), "white", 0.05), moved(3.42, 0, 2.70) @ turned(-60.5, "Y"))
        edge = lambda z, inset: ((RIDGE - z) * 0.558 - inset, z)
        for inset, r, z0, z1 in ((0.80, 0.09, 7.3, 4.2), (1.05, 0.07, 7.9, 5.6)):
            (xa, za), (xb, zb) = edge(z0, inset), edge(z1, inset)
            half.join(rod((xa, -5.2, za), (xb, -5.2, zb), r, sides=8))
            for t in (0.18, 0.45, 0.72):
                a, b = Vector((xa + (xb - xa) * t, -5.2, za + (zb - za) * t)), Vector((xa + (xb - xa) * (t + 0.13), -5.2, za + (zb - za) * (t + 0.13)))
                half.join(rod(a, b, r * 1.9, sides=7))
        half.join(pipe([(0.62, -5.35, 8.15), (0.95, -5.45, 7.7), (0.80, -5.45, 7.0), (0.9, -5.2, 6.4)], 0.07))
        half.join(pipe([(1.9, -5.15, 7.1), (1.55, -5.35, 6.9), (1.7, -5.35, 6.4), (2.15, -5.15, 6.2)], 0.07))
        half.join(along_z([(-0.16, 0.0), (-0.16, 0.92), (-0.04, 0.98), (0.10, 0.98), (0.16, 0.88), (0.16, 0.0)], 14, "white", (5.0, -5.75, 0.02)))
        half.join(prism([(4.3, -5.2), (4.5, -6.7), (5.4, -6.95), (6.7, -6.55), (6.9, -6.3), (5.9, -5.2)], -0.27, -0.14, "white"))
        half.join(block((4.55, -6.35, -1.25), (5.25, -5.55, -0.25), "white", 0.08)).join(block((4.72, -6.62, -1.75), (5.08, -5.95, -0.6), "white", 0.08))
        half.join(rod((5.25, -5.95, -0.85), (5.75, -5.95, -0.85), 0.24)).join(rod((3.9, -5.9, -0.45), (4.6, -5.9, -0.45), 0.17))
        half.join(rod((0.35, -5.5, 0.42), (1.75, -5.5, 0.42), 0.30, sides=14)).join(rod((0.62, -5.5, 0.42), (0.84, -5.5, 0.42), 0.36, sides=14)).join(rod((1.75, -5.5, 0.42), (2.5, -5.5, 0.42), 0.15))
        shape.join(half, scaled(x=side))
    shape.join(pipe([(-2.15, -5.7, 0.1), (-2.15, -5.85, 0.95), (2.0, -5.85, 0.95), (2.3, -5.85, 0.1), (2.3, -5.85, -0.7)], 0.13))
    shape.join(block((-3.1, -5.75, -0.13), (3.1, -4.7, 0.08), "white"))
    shape.join(rod((-2.6, -5.95, 0.65), (-1.7, -6.1, 0.0), 0.16)).join(ball((2.3, -5.85, -0.75), (0.23, 0.23, 0.23), "white", 10, 6)).join(ball((2.3, -5.85, -0.15), (0.22, 0.22, 0.18), "white", 10, 6))
    half_disc = [(0.95 * math.cos(math.pi * i / 14), -0.95 * math.sin(math.pi * i / 14) - 0.13) for i in range(15)]
    shape.join(prism(half_disc, -5.6, -5.35, "white", 1))
    for x in (-0.28, 0.28):
        shape.join(rod((x, -5.8, -0.45), (x, -5.5, -0.45), 0.13, sides=10))
    return shape


def engine():
    rim = [(-5.52, 2.02), (-5.62, 2.35), (-5.90, 2.66), (-5.94, 2.76), (-5.90, 2.88), (-5.78, 2.94), (-4.9, 2.94)]
    shape = lathe(rim, 34, "white")
    shape.join(lathe([(-5.72, 1.84), (-5.98, 1.86), (-6.02, 1.92), (-6.0, 2.00), (-5.52, 2.02)], 34, "grey"))
    shape.join(lathe([(-5.60, 1.80), (-5.74, 1.83), (-5.72, 1.90)], 34, "red"))
    shape.join(lathe([(-5.35, 1.62), (-5.52, 1.66), (-5.60, 1.80)], 34, "chrome"))
    shape.join(lathe([(-5.02, 0.0), (-5.02, 0.55), (-5.12, 1.1), (-5.35, 1.62)], 34, "lens"))
    return Shape().join(shape, moved(0, 0, ENGINE))


def tray():
    outline = [(3.45, 13.9), (3.75, 13.2), (5.35, 2.0), (5.35, -3.4)]
    full = lambda points: points + [(-x, y) for x, y in points[::-1]]
    shape = loft([[(x, y, z) for x, y in full(outline)] for z in (DECK - 0.17, DECK)], "white", smooth=False)
    top = [(3.30, 12.2), (3.45, 12.0), (5.12, 2.0), (5.12, -3.3)]
    low = [(2.95, 12.2), (3.05, 12.0), (4.70, 2.0), (4.70, -3.3)]
    hull = loft([[(x, y, -3.6) for x, y in full(low)], [(x, y, DECK - 0.17) for x, y in full(top)]], "white", smooth=False)
    recoloured(hull, lambda face, m: "belly" if all(hull.corners[v].z < -3.5 for v in face) else m)
    shape.join(hull)
    core = [(5.9, 4.4), (5.9, -4.6)]
    lower = [(5.1, 3.0), (5.1, -3.4)]
    shape.join(loft([[(x, y, DECK) for x, y in full(lower)], [(x, y, -0.13) for x, y in full(core)]], "white", smooth=False))
    shape.join(block((-4.3, -5.45, DECK - 0.12), (4.3, -3.3, DECK + 0.03), "white"))
    for x in (-2.75, 1.75):
        shape.join(prism([(-4.5, DECK), (-5.4, DECK), (-5.4, -1.75), (-4.95, -0.13), (-4.5, -0.13)], x, x + 1.0, "white", 0))
    slope = [(-2.35, 13.75, DECK - 0.17), (2.35, 13.75, DECK - 0.17), (2.35, 12.1, -3.5), (-2.35, 12.1, -3.5)]
    shape.join(loft([[(x, y - 0.25, z + 0.1) for x, y, z in slope], slope], "front", smooth=False))
    shape.join(block((-2.4, 11.9, -3.68), (2.4, 12.35, -3.46), "white")).join(block((-2.4, 13.6, DECK - 0.34), (2.4, 14.0, DECK - 0.10), "white"))
    for i in range(16):
        x = -2.2 + i * 0.293
        shape.join(block((x - 0.05, 12.3, -3.62), (x + 0.05, 12.45, -3.48), "white"))
    for side in (1, -1):
        half = Shape()
        half.join(block((2.35, 12.0, -3.55), (3.55, 14.15, DECK - 0.02), "white", 0.05))
        cheek = [(3.62, 14.55, DECK + 0.10), (3.80, 12.3, DECK + 0.10), (3.42, 11.6, -3.75), (3.42, 13.5, -3.95)]
        half.join(loft([[Vector(c) + Vector((-0.10, 0, 0)) for c in cheek], [Vector(c) + Vector((0.06, 0, 0)) for c in cheek]], "white", smooth=False))

        def side_at(y, z, out):
            t = (z + 3.6) / 1.18
            a = 3.05 + (12.0 - y) * 0.165
            return Vector((a + 0.41 * t + out, y, z))

        def panel(y0, y1, z0, z1, d0, d1):
            ring = [(y0, z0), (y1, z0), (y1, z1), (y0, z1)]
            return loft([[side_at(y, z, d) for y, z in ring] for d in (d0, d1)], "white", smooth=False)

        half.join(panel(2.6, 9.9, -3.52, -2.48, -0.05, 0.12))
        half.join(panel(2.6, 9.9, -2.66, -2.48, 0.1, 0.36)).join(panel(2.6, 9.9, -3.52, -3.36, 0.1, 0.36))
        for y in (2.6, 4.3, 7.9, 9.7):
            half.join(panel(y, y + 0.2, -3.38, -2.62, 0.1, 0.32))
        half.join(panel(10.35, 11.3, -3.3, -2.5, -0.05, 0.12)).join(panel(10.6, 10.8, -3.2, -2.6, 0.1, 0.30)).join(panel(10.95, 11.05, -3.45, -2.4, 0.1, 0.22))
        half.join(rod(side_at(10.05, -2.55, 0.22), side_at(10.05, -3.5, 0.22), 0.12, sides=10))
        half.join(loft([[(x, y, z) for y, z in ((-2.9 + c, -3.1), (0.5 - c, -3.1), (0.7 - c, -2.9), (0.7 - c, -2.2 + c * 0.2), (0.5 - c, -2.0 - c), (-2.9 + c, -2.0 - c), (-3.1 + c, -2.2 + c * 0.2), (-3.1 + c, -2.9))] for x, c in ((4.7, 0.0), (7.7, 0.0), (8.3, 0.35))], "white", smooth=False))
        half.join(block((7.0, -2.2, -2.02), (7.6, -0.2, -1.9), "white")).join(prism([(4.6, 1.2), (6.9, 0.2), (6.9, -2.6), (4.6, -3.0)], -3.42, -3.30, "white"))
        shape.join(half, scaled(x=side))
    frame = Shape()
    for low, high in (((-2.25, 10.7, -4.0), (-2.1, 12.2, -3.55)), ((-0.75, 10.7, -4.0), (-0.6, 12.2, -3.55)), ((-2.25, 10.6, -4.0), (-0.6, 10.75, -3.55)), ((-2.25, 12.1, -4.0), (-0.6, 12.25, -3.86))):
        frame.join(block(low, high, "white"))
    shape.join(frame).join(block((-2.12, 10.74, -3.72), (-0.73, 12.05, -3.58), "dark"))
    wheel = [(-1.02, 0.0), (-1.02, 0.16), (-0.90, 0.20), (-0.90, 0.40), (-0.78, 0.44), (-0.78, 1.12), (-0.98, 1.18), (-1.02, 1.26), (-1.02, 1.42), (-0.94, 1.50), (-0.1, 1.52), (-0.08, 1.72), (0.06, 1.74)]
    return shape.join(along_z(wheel, 28, "white", (0, 7.2, -3.6)))


def clutter():
    shape = Shape()
    right = Shape()
    right.join(rod((5.45, 4.95, -1.5), (5.45, 4.95, -0.35), 0.33, sides=14)).join(rod((5.45, 4.95, -0.35), (5.45, 4.95, -0.2), 0.24, sides=14)).join(rod((5.45, 4.95, -1.1), (5.45, 4.95, -0.95), 0.40, sides=14))
    right.join(pipe([(5.45, 5.1, -0.85), (6.05, 5.35, -0.85), (6.1, 5.35, -1.75), (5.7, 5.3, -2.0)], 0.14))
    right.join(along_y([(5.2, 0.0), (5.2, 0.42), (6.1, 0.44), (6.9, 0.30), (7.4, 0.17), (7.42, 0.21), (7.72, 0.21), (7.74, 0.0)], 14, "white", (4.75, 0, -0.95)))
    right.join(block((3.55, 6.0, -1.5), (4.25, 8.1, -0.5), "white", 0.08))
    for x in (3.62, 4.28):
        right.join(along_y([(6.6, 0.0), (6.6, 0.34), (8.3, 0.34), (8.42, 0.28), (8.42, 0.17)], 12, "white", (x, 0, -0.85))).join(along_y([(8.42, 0.17), (8.25, 0.16), (8.25, 0.0)], 12, "dark", (x, 0, -0.85)))
    right.join(rod((3.95, 7.3, -1.4), (3.95, 7.3, DECK), 0.16))
    right.join(block((1.75, 7.6, -1.05), (2.15, 10.3, -0.55), "white", 0.05))
    for y in (8.0, 8.5, 9.0, 9.5, 10.0):
        right.join(block((1.68, y - 0.09, -1.12), (2.22, y + 0.09, -0.48), "white"))
    right.join(rounded_box((0.55, 10.5, -1.55), (1.65, 11.7, -0.25), 0.15, "white"))
    for y in (10.7, 10.93, 11.16, 11.39):
        right.join(block((0.48, y - 0.05, -1.62), (1.72, y + 0.05, -0.2), "white"))
    right.join(along_y([(11.6, 0.0), (11.6, 0.36), (12.3, 0.36), (12.36, 0.30), (12.36, 0.0)], 14, "white", (0.95, 0, -0.9)))
    right.join(block((0.75, 12.4, -2.25), (1.9, 12.6, -1.6), "white")).join(block((0.75, 11.7, -2.25), (1.9, 11.9, -1.6), "white")).join(block((0.75, 11.7, -2.25), (1.9, 12.6, -2.08), "white"))
    for x in (1.05, 1.32, 1.59):
        right.join(rod((x, 11.75, -1.75), (x, 12.55, -1.75), 0.08, sides=8))
    left = Shape()
    left.join(spring_gun(8.6, 11.6, 13.75, 0.46, 0.12, 4), moved(-1.0, 0, -0.95))
    left.join(block((-2.2, 9.9, -2.25), (-1.55, 11.4, -0.3), "white", 0.07)).join(block((-2.08, 11.36, -1.9), (-1.67, 11.46, -1.0), "white", 0.04))
    left.join(block((-2.4, 6.4, -1.5), (-1.0, 8.2, -0.5), "white", 0.08))
    left.join(along_y([(5.6, 0.0), (5.6, 0.36), (6.5, 0.36), (6.54, 0.46), (7.15, 0.46), (7.2, 0.30), (7.5, 0.28), (7.52, 0.15), (8.7, 0.15), (8.72, 0.27), (9.1, 0.27), (9.14, 0.13), (9.14, 0.0)], 14, "white", (-3.85, 0, -1.0)))
    left.join(rod((-4.3, 5.7, -0.75), (-4.3, 7.3, -0.75), 0.12)).join(rod((-3.4, 6.4, -1.35), (-3.4, 8.2, -1.35), 0.12)).join(block((-4.35, 6.2, DECK), (-3.45, 7.0, -1.3), "white", 0.05))
    for i in range(5):
        left.join(rod((-5.35, 3.9 + i * 0.42, -0.62), (-5.35, 4.12 + i * 0.42, -0.62), 0.30, sides=12))
    left.join(rod((-5.35, 3.8, -0.62), (-5.35, 6.2, -0.62), 0.22)).join(block((-5.2, 4.3, -1.9), (-4.4, 6.6, -1.55), "white", 0.05))
    left.join(pipe([(-2.9, 8.2, -1.6), (-2.6, 8.9, -1.5), (-2.3, 9.9, -1.6)], 0.10))
    shape.join(right).join(left)
    for side in (1, -1):
        for y in (9.5, 12.6):
            half = 0.34 if y > 10 else 0.42
            shape.join(loft([[(GUN[0] * side - w, y - 0.35, h), (GUN[0] * side + w, y - 0.35, h), (GUN[0] * side + w, y + 0.35, h), (GUN[0] * side - w, y + 0.35, h)] for w, h in ((half + 0.12, DECK), (half - 0.08, GUN[2] - 0.35))], "white", smooth=False))
        shape.join(block((1.2 * side - 0.5, 3.5, -1.9), (1.2 * side + 0.5, 6.3, -0.4), "white", 0.08))
    return shape


def gearbox():
    shape = rounded_box((-1.46, -2.3, -5.85), (1.46, 3.4, -3.5), 0.38, "white", ease=0.22)
    shape.join(block((-0.95, 3.36, -5.2), (0.95, 3.47, -3.75), "white")).join(block((-0.35, 3.44, -5.05), (0.35, 3.52, -4.9), "white"))
    drum = [(1.2, 1.12), (2.62, 1.12), (2.66, 1.18), (2.80, 1.18), (2.84, 1.12), (2.90, 0.95), (2.90, 0.36), (2.98, 0.32), (3.28, 0.30), (3.30, 0.26), (3.30, 0.15), (3.1, 0.14), (3.1, 0.0)]
    for side in (1, -1):
        half = along_x(drum, 24, "white", (0, -0.55, -4.72))
        half.join(rod((1.4, 0.50, -4.45), (2.6, 0.50, -4.45), 0.07, sides=8))
        half.join(block((1.40, 1.35, -4.65), (1.85, 2.55, -4.0), "white", 0.06)).join(block((1.42, 1.35, -5.0), (1.62, 2.55, -4.8), "white"))
        half.join(block((-1.0 if side < 0 else 0.4, 0.9, -6.0), (-0.3 if side < 0 else 1.2, 2.6, -5.82), "white"))
        shape.join(half, scaled(x=side))
    cap = [(-3.55, 0.0), (-3.55, 0.90), (-3.45, 0.98), (-3.05, 1.0), (-3.0, 1.10), (-2.75, 1.10), (-2.7, 1.0), (-2.2, 1.02)]
    shape.join(along_y(cap, 22, "white", (0, 0, -4.55)))
    for x, zz in ((-0.45, -4.2), (0.40, -4.75)):
        shape.join(along_y([(-4.45, 0.0), (-4.42, 0.07), (-4.3, 0.08), (-3.5, 0.42)], 14, "white", (x, 0, zz)))
    shape.join(rod((0.05, -3.9, -4.4), (0.05, -3.9, -2.5), 0.09)).join(rod((0.05, -3.9, -4.4), (0.05, -3.5, -4.4), 0.09))
    shape.join(block((-1.1, -3.3, -5.75), (1.1, -2.2, -5.2), "white", 0.12)).join(ball((0.95, -3.45, -5.35), (0.28, 0.30, 0.28), "white", 12, 8))
    for x, r, low in ((-0.7, 0.17, -6.5), (-0.1, 0.26, -6.75)):
        shape.join(rod((x, -2.9, -5.6), (x, -2.9, low), r * 0.7)).join(rod((x, -2.9, low + 0.1), (x, -2.9, low - 0.2), r)).join(rod((x, -2.9, -6.05), (x, -2.9, -5.85), r))
    for x in (-0.45, -0.15, 0.15, 0.45):
        shape.join(block((x - 0.08, -3.72, -4.0), (x + 0.08, -3.5, -3.72), "white"))
    shape.join(along_z([(-6.12, 0.0), (-6.12, 1.02), (-6.04, 1.06), (-5.92, 1.06), (-5.84, 1.0)], 22, "steel", (0, 0.2, 0)))
    return shape.join(along_z([(-9.2, 0.72), (-6.0, 0.72)], 20, "white", (0, 0.2, 0)))


def cannon():
    shape = Shape()
    case = [(-0.80, -9.05), (0.80, -9.05), (1.30, -9.55), (1.15, -10.9), (0.75, -11.75), (-0.75, -11.75), (-1.15, -10.9), (-1.30, -9.55)]
    shape.join(prism(case, -1.5, 3.1, "white", 1))
    collar = [(-1.05, -8.98), (1.05, -8.98), (1.75, -9.45), (1.60, -9.65), (1.45, -9.75), (1.45, -10.9), (0.9, -11.6), (-0.9, -11.6), (-1.45, -10.9), (-1.45, -9.75), (-1.60, -9.65), (-1.75, -9.45)]
    shape.join(prism(collar, 3.05, 3.45, "white", 1)).join(block((-0.2, 3.4, -9.3), (0.2, 3.75, -8.85), "white"))
    drum = [(3.4, 1.40), (4.0, 1.42), (4.04, 1.47), (4.24, 1.47), (4.28, 1.42), (5.62, 1.42), (5.80, 1.36), (5.84, 1.26), (5.84, 1.16), (5.72, 1.12), (5.72, 0.98), (5.78, 0.94), (5.78, 0.74), (5.62, 0.68), (5.46, 0.56), (5.3, 0.52), (5.3, 0.0)]
    shape.join(along_y(drum, 28, "white", (0, 0, BARREL)))
    barrel = [(5.0, 0.44), (13.4, 0.40), (13.42, 0.30), (22.7, 0.25), (22.72, 0.36), (23.05, 0.38), (23.10, 0.30), (23.32, 0.30), (23.36, 0.38), (23.62, 0.38), (23.70, 0.27), (23.95, 0.25)]
    shape.join(along_y(barrel, 14, "white", (0, 0, BARREL)))
    shape.join(along_y([(23.9, 0.25), (24.05, 0.25), (24.12, 0.21), (24.45, 0.20), (24.6, 0.16), (24.66, 0.07), (24.88, 0.06), (24.88, 0.0)], 16, "steel", (0, 0, BARREL)))
    for t in range(4):
        shape.join(block((-0.12, 13.3, 0.27), (0.12, 15.0, 0.42), "white"), moved(0, 0, BARREL) @ turned(45 + 90 * t, "Y"))
    shape.join(along_y([(13.15, 0.44), (13.2, 0.50), (14.35, 0.50), (14.4, 0.32)], 16, "black", (0, 0, BARREL)))
    for y, shift in ((13.4, 0), (14.15, 20)):
        for i in range(9):
            leaf = loft([[(-w, -0.24, r), (w, 0.02, r), (w, 0.10, r), (-w, -0.16, r)] for w, r in ((0.13, 0.42), (0.34, 0.95), (0.30, 1.12))], "black", smooth=False)
            shape.join(leaf, moved(0, y, BARREL) @ turned(shift + 40 * i, "Y"))
    for side in (1, -1):
        bottle = [(-0.75, 0.0), (-0.72, 0.20), (-0.60, 0.33), (-0.42, 0.42), (-0.2, 0.44), (0.55, 0.44), (0.57, 0.40), (0.67, 0.40), (0.69, 0.44), (1.9, 0.44), (2.2, 0.40), (2.42, 0.28), (2.55, 0.12), (2.58, 0.0)]
        half = along_y(bottle, 12, "chrome", (1.04, 0.35, -8.88))
        half.join(rod((1.3, 0.9, -9.3), (2.0, 0.9, -8.95), 0.10)).join(rod((1.85, 0.9, -9.12), (1.85, 0.9, -8.78), 0.23)).join(rod((1.85, 0.9, -8.78), (1.85, 0.9, -8.68), 0.13))
        half.join(block((1.1, 0.0, -10.7), (1.42, 2.4, -9.8), "white", 0.06))
        half.join(rod((0.42, 4.3, -11.5), (0.42, 4.3, -11.95), 0.16)).join(ball((0.42, 4.3, -11.92), (0.2, 0.2, 0.18), "white", 10, 6))
        head = Shape().join(rounded_box((-0.46, -0.5, 0), (0.46, 0.5, 1.75), 0.1, "white"))
        for zz in (0.35, 0.75, 1.15):
            head.join(block((-0.54, -0.58, zz), (0.54, 0.58, zz + 0.10), "white"))
        half.join(head, moved(0.25, -1.25, -10.8) @ turned(33, "Y"))
        shape.join(half, scaled(x=side))
    shape.join(block((-0.42, 2.7, -9.1), (0.42, 3.3, -8.62), "white", 0.08)).join(rod((0, 3.25, -8.85), (0, 3.62, -8.85), 0.17)).join(rod((0.42, 3.0, -8.75), (0.62, 3.0, -8.75), 0.22)).join(rod((-0.62, 3.0, -8.75), (-0.42, 3.0, -8.75), 0.22))
    shape.join(rounded_box((-0.62, -2.05, -10.0), (0.62, -1.2, -9.05), 0.2, "white", 1, 0.12))
    for x in (-0.3, 0.3):
        shape.join(rod((x, -2.2, -9.6), (x, -1.9, -9.6), 0.15, sides=10))
    shape.join(along_y([(-2.02, 0.0), (-1.98, 0.35), (-1.85, 0.58), (-1.65, 0.68), (-1.62, 0.95), (-1.4, 0.98)], 20, "white", (0, 0, -10.7)))
    left = Shape()
    left.join(along_y([(1.0, 0.0), (1.0, 0.34), (2.3, 0.34), (2.34, 0.42), (2.55, 0.42), (2.6, 0.22), (3.1, 0.20), (3.12, 0.28), (3.3, 0.28), (3.32, 0.0)], 12, "white", (-1.75, 0, -10.15)))
    left.join(rod((-1.4, 1.5, -10.15), (-1.8, 1.5, -10.15), 0.25)).join(rod((-1.35, 2.6, -10.8), (-2.35, 3.0, -11.55), 0.11, sides=9)).join(rod((-2.35, 2.75, -11.62), (-2.35, 3.3, -11.62), 0.25, sides=14))
    left.join(rod((-1.3, 3.1, -9.9), (-1.95, 3.1, -9.9), 0.10)).join(rod((-1.95, 3.1, -9.9), (-2.1, 3.1, -9.9), 0.17))
    right = Shape()
    right.join(along_x([(1.1, 0.62), (1.55, 0.58), (1.6, 0.45), (1.6, 0.25), (1.45, 0.22), (1.45, 0.0)], 14, "white", (0, 0.9, -10.9)))
    right.join(rod((1.35, 2.7, -10.8), (1.75, 2.85, -11.5), 0.11, sides=9)).join(rod((1.75, 2.6, -11.55), (1.75, 3.1, -11.55), 0.22, sides=14)).join(rod((1.35, 3.2, -9.9), (1.9, 3.2, -9.9), 0.12))
    return shape.join(left).join(right)


def distance(place, start, way):
    return (Vector((abs(place.x), 0, place.z)) - start).dot(way)


WHERE = {
    "fin": lambda c: (c.y, c.z), "roof": lambda c: (c.y, distance(c, Vector((0, 0, RIDGE)), SLOPE)), "wing": lambda c: (c.y, distance(c, BEND, SPAN)), "wing_low": lambda c: (c.y, distance(c, BEND, SPAN)),
    "face": lambda c: (abs(c.x) * 1.9013, c.z), "wall": lambda c: (c.y - 4.65, c.z - 3.65), "shelf": lambda c: (abs(c.x), c.y), "front": lambda c: (c.x, c.z), "belly": lambda c: (c.x, c.y),
}


def dressed(shape):
    for i, (face, material, smooth, uv) in enumerate(shape.faces):
        name = material.rsplit("_", 1)[0] if material.endswith(("_right", "_left")) else material
        if uv is not None or name not in SHEETS:
            continue
        corners = [shape.corners[v] for v in face]
        (a0, a1), (b0, b1) = SHEETS[name]
        if name == "white":
            normal = sum(((b - corners[0]).cross(c - corners[0]) for b, c in zip(corners[1:], corners[2:])), Vector())
            flat = max(range(3), key=lambda k: abs(normal[k]))
            spots = [((c.y, c.z), (abs(c.x), c.z), (c.y, c.x) if abs(c.x) < 10 else (abs(c.x), c.y))[flat] for c in corners]
        else:
            spots = [WHERE[name](c) for c in corners]
        shape.faces[i] = (face, material, smooth, tuple(((a - a0) / (a1 - a0), (b - b0) / (b1 - b0)) for a, b in spots))
    return shape


def shapes():
    body = Shape()
    for part in (fin, tube, cabin, bulkhead, engine, tray, clutter, guns, gearbox, cannon):
        body.join(part())
    for side, way in (("right", 1), ("left", -1)):
        body.join(roof(side), scaled(x=way)).join(wing(side), scaled(x=way))
    return {"body": dressed(body)}


def materials(folder):
    made = {name: kit.painted(name, folder, 60, 0.03) for name in PAINTED}
    made.update(
        grey=kit.plain("grey", (0.245, 0.25, 0.255), 0.5), inner=kit.plain("inner", (0.17, 0.175, 0.18), 0.6), red=kit.plain("red", (0.46, 0.028, 0.022), 0.45), black=kit.plain("black", (0.012, 0.012, 0.014), 0.5), dark=kit.plain("dark", (0.02, 0.02, 0.023), 0.55),
        steel=kit.plain("steel", (0.36, 0.33, 0.28), 0.3, 0.9), chrome=kit.plain("chrome", (0.80, 0.80, 0.80), 0.14, 0.95), lens=kit.plain("lens", (0.045, 0.018, 0.024), 0.12, coat=1),
        glass=kit.plain("glass", (0.35, 0.40, 0.43), 0.05, clear=0.07), suit=kit.plain("suit", (0.40, 0.018, 0.014), 0.3), skin=kit.plain("skin", (0.42, 0.22, 0.14), 0.5))
    return made


def assemble(folder, opened=None):
    things = {}
    for name, shape in shapes().items():
        things[name] = kit.build(name, shape, materials(folder), 38.0)
        print(name, "triangles", shape.triangles())
    return things
