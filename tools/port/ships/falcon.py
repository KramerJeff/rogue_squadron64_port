import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree
from mathutils.geometry import delaunay_2d_cdt

import kit
from kit import Shape, ball, bar, disc, lathe, loft, moved, pane, scaled, turned
from ywing import AROUND, clean, facing

INCH = 1.14
TALL = 1.2
DOT = 0.02054
RING = 5.75 * INCH
DISC = 24.0 * INCH
FRONT = 22.5 * INCH
WALL = 25.7
SPLIT = 134.5
BEND, GROW, DROP = 17.0, 1.084, -0.2
COCKPIT = (24.1, 2.16)
ELBOW = Vector((24.1, 15.2, 2.16))
DISH = Vector((-12.1, 18.0, 6.15))
DISH_REACH = 3.45
VENTS = ((1145, 2730), (1363, 2775), (1580, 2728), (1046, 3001), (1363, 3062), (1692, 3000))

FIELD = ((-29.0, 29.0), (-30.0, 45.0))
SIDES = ((-46.0, 46.0), (-9.0, 10.0))
TUBE = (0.0, 46.0)
BANDS = ("part", "machine", "pipe", "rust", "ochre", "mesh", "steel", "bay", "cream")
PAINTED = ("top", "under", "wall", "tube", "fittings")

CLOSE = {
    "cockpit": ((0.35, 1, 0.55), (24, 22.5, 2.2), 13), "turret": ((-0.6, 0.55, 0.8), (0, 4, 6), 15), "machinery": ((-0.35, -0.9, 0.75), (0, -17, 4), 26),
    "mandible": ((-0.75, 0.8, 0.35), (-7, 40, 0), 20), "ring": ((1, -0.3, 0.3), (25, -2, 0.5), 18), "engine": ((0.35, -1, 0.12), (4, -28, 0), 20),
    "dish": ((-0.6, 0.8, 0.6), (-12, 15, 4), 18), "pit": ((-0.3, -0.5, 1), (-15, -9, 3), 14), "gears": ((0.4, 0.5, -0.9), (0, 0, -4), 46), "side": ((-1, 0.25, 0.2), (-24, 12, 0), 26),
    "nose": ((0, 1, 0.25), (0, 38, 0), 24),
}


def at(px, py):
    return (px - 1362 + (2233 - py) * 0.0042) * DOT, (2233 - py) * DOT


def under(px, py):
    return (py - 1165) * 0.0231, (2020 - px) * 0.0231


def polar(radius, angle):
    return math.sin(math.radians(angle)) * radius, math.cos(math.radians(angle)) * radius


def arc(radius, start, stop, step=4.0):
    count = max(1, round(abs(stop - start) / step))
    return [polar(radius, start + (stop - start) * i / count) for i in range(count + 1)]


def flip(points):
    return [(-x, y) for x, y in points[::-1]]


def dome(radius):
    return (math.sqrt(77.48 ** 2 - (radius / INCH) ** 2) - 72.64) * TALL


def prong(y):
    return 1.35 + (43.9 - y) * 0.0125


def skin(x, y):
    radius = math.hypot(x, y)
    if y > 15 and radius > FRONT:
        return prong(y)
    if y < 0 and abs(math.degrees(math.atan2(x, y))) > SPLIT:
        return dome(radius) + 0.12
    return dome(radius)


def seat(x, y, turn=0.0, surface=skin, lift=0.0):
    e = 0.05
    z = surface(x, y)
    a = Vector((2 * e, 0, surface(x + e, y) - surface(x - e, y))).normalized()
    b = Vector((0, 2 * e, surface(x, y + e) - surface(x, y - e))).normalized()
    up = a.cross(b).normalized()
    b = up.cross(a)
    return Matrix.Translation((x, y, z + lift)) @ Matrix((a, b, up)).transposed().to_4x4() @ turned(turn, "Z")


def lump(wide, long, rise, material="part", taper=0.0, sink=0.12, shift=(0, 0)):
    a, b = wide / 2, long / 2
    low = [(-a, -b, -sink), (a, -b, -sink), (a, b, -sink), (-a, b, -sink)]
    high = [(math.copysign(max(abs(x) - taper, 0.01), x) + shift[0], math.copysign(max(abs(y) - taper, 0.01), y) + shift[1], rise) for x, y, _ in low]
    return Shape().add(low + high, [(4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], material, False)


def fewer(radius, sides):
    return min(sides, next((n for reach, n in ((0.115, 4), (0.21, 5), (0.33, 6), (0.45, 8), (0.62, 10)) if radius < reach), sides))


def pipe(points, radius, material, sides=6, bend=0.25):
    sides = fewer(radius, sides)
    points = [Vector(p) for p in points]
    path = [points[0]]
    for before, corner, after in zip(points, points[1:], points[2:]):
        a, b = before - corner, after - corner
        if a.angle(b) > 2.95:
            path.append(corner)
        else:
            path += [corner + a.normalized() * min(bend, a.length * 0.45), corner + b.normalized() * min(bend, b.length * 0.45)]
    path.append(points[-1])
    way = path[1] - path[0]
    side = way.cross(Vector((0, 0, 1))).normalized()
    corners = []
    for i, place in enumerate(path):
        way = (path[min(i + 1, len(path) - 1)] - path[max(i - 1, 0)]).normalized()
        side = (side - way * side.dot(way)).normalized()
        up = side.cross(way)
        corners += [place + (side * math.cos(a) + up * math.sin(a)) * radius for a in (math.tau * k / sides + math.pi / 2 for k in range(sides))]
    faces = [(r * sides + k, r * sides + (k + 1) % sides, (r + 1) * sides + (k + 1) % sides, (r + 1) * sides + k) for r in range(len(path) - 1) for k in range(sides)]
    faces += [tuple(range(sides))[::-1], tuple((len(path) - 1) * sides + k for k in range(sides))]
    a, b, c = (corners[v] for v in faces[0][:3])
    if (b - a).cross(c - b).dot(a - path[0]) < 0:
        faces = [f[::-1] for f in faces]
    return Shape().add(corners, faces, material)


def can(profile, sides=10, material="part"):
    sides = fewer(max(r for _, r in profile), sides)
    return Shape().join(lathe(profile, sides, material), turned(90, "X"))


def brick(wide, long, rise, material="part", taper=0.0, sink=0.12):
    a, b = wide / 2, long / 2
    return lump(wide, long, rise, material, taper, sink).add([(-a, -b, -sink), (-a, b, -sink), (a, b, -sink), (a, -b, -sink)], [(0, 1, 2, 3)], material, False)


def drum(radius, rise, sides=10, material="part", sink=0.1):
    return can([(-sink, radius), (rise, radius), (rise, 0.0)], sides, material)


def cup(radius, rise, hole, deep, sides=12, material="part", inside="machine"):
    shape = can([(-0.1, radius), (rise, radius), (rise, hole)], sides, material)
    return shape.join(can([(rise, hole), (rise - deep, hole), (rise - deep, 0.0)], sides, inside))


def log(long, radius, sides=9, material="part"):
    sides = fewer(radius, sides)
    return Shape().join(lathe([(-long / 2, 0.0), (-long / 2, radius), (long / 2, radius), (long / 2, 0.0)], sides, material))


def wheel(radius, rise, spokes=5, material="part"):
    shape = cup(radius, rise, radius * 0.78, rise * 0.6, 14, material, "bay")
    for i in range(spokes):
        shape.join(lump(radius * 0.17, radius * 0.8, rise, material, 0, -rise * 0.55), turned(360 * i / spokes, "Z") @ moved(0, radius * 0.4, 0))
    return shape.join(drum(radius * 0.24, rise * 1.12, 7, material))


def run(points, radius, lift=0.0, surface=skin, material="pipe", bend=0.25):
    return pipe([(x, y, surface(x, y) + lift + radius * 0.6) for x, y in points], radius, material, 9, bend)


def pixels(points, change=at):
    return [change(*p) for p in points]


def both(shape):
    return Shape().join(shape).join(shape, scaled(x=-1))


def inside(point, polygon):
    x, y = point[0], point[1]
    hit = False
    for (x0, y0), (x1, y1) in zip(polygon, polygon[1:] + polygon[:1]):
        if (y0 > y) != (y1 > y) and x < (x1 - x0) * (y - y0) / (y1 - y0) + x0:
            hit = not hit
    return hit


def shell(outline, holes, height, material="hull", points=()):
    places, edges = [], []
    for loop in [outline] + list(holes):
        start = len(places)
        places += [Vector(p) for p in loop]
        edges += [(start + i, start + (i + 1) % len(loop)) for i in range(len(loop))]
    clear = lambda p: inside(p, outline) and not any(inside(p, h) for h in holes) and min((Vector(p) - q).length for q in places) > 0.7
    grid = [Vector(p) for p in points if clear(p)]
    spots, _, faces, *_ = delaunay_2d_cdt(places + grid, edges, [], 0, 1e-5)
    kept = []
    for face in faces:
        middle = sum((spots[v] for v in face), Vector((0, 0))) / len(face)
        if inside(middle, outline) and not any(inside(middle, h) for h in holes):
            a, b, c = (spots[v] for v in face[:3])
            kept.append(tuple(face) if (b - a).cross(c - a) > 0 else tuple(face[::-1]))
    return Shape().add([(p.x, p.y, height(p.x, p.y)) for p in spots], kept, material)


def grid(rings, step=6.0):
    return [p for i, r in enumerate(rings) for p in arc(r, i % 2 * step / 2, 360 + i % 2 * step / 2 - step, step)]


def ribbon(high, low, material, target=None):
    count = len(high)
    corners = [Vector(p) for p in high] + [Vector(p) for p in low]
    faces = [(i, i + 1, count + i + 1, count + i) for i in range(count - 1)]
    if target is None:
        centre = lambda q: Vector((0, 0, q.z))
        turnedfaces = []
        for face in faces:
            middle = sum((corners[v] for v in face), Vector()) / 4
            turnedfaces += facing(corners, [face], middle + (middle - centre(middle)))
        faces = turnedfaces
    else:
        faces = facing(corners, faces, target)
    return Shape().add(corners, faces, material, False)


def rim(path, height, inner, thick=0.16, base=0.0, wall="machine", reach=WALL):
    high = [(x, y, height(x, y)) for x, y in path]
    low = [(x, y, z - thick) for x, y, z in high]
    back = [(*inner(x, y), z) for x, y, z in low]
    shape = ribbon(high, low, "hull")
    shape.join(ribbon(low, back, "part", (0, 0, -90)))
    return shape.join(ribbon(back, [(x, y, base) for x, y, _ in back], wall))


def two_sided(shape):
    back = Shape()
    for face, material, smooth, uv in shape.faces:
        spots = [shape.corners[v] for v in face]
        way = (spots[1] - spots[0]).cross(spots[2] - spots[0]).normalized()
        back.add([p - way * 0.02 for p in spots][::-1], [tuple(range(len(face)))], material, smooth)
    return shape.join(back)


def pulled(radius):
    return lambda x, y: tuple(v * radius / math.hypot(x, y) for v in (x, y))


def well(polygon, height, deep, material="bay"):
    high = [(x, y, height(x, y)) for x, y in polygon]
    middle = Vector((sum(p[0] for p in high) / len(high), sum(p[1] for p in high) / len(high), 0))
    floor = min(p[2] for p in high) - deep
    low = [(x, y, floor) for x, y, _ in high]
    count = len(high)
    corners = high + low
    aim = middle + Vector((0, 0, floor + deep / 2))
    faces = facing(corners, [(i, (i + 1) % count, count + (i + 1) % count, count + i) for i in range(count)], aim)
    shape = Shape().add(corners, faces, "part", False)
    return shape.add(low, facing(low, [tuple(range(count))], middle + Vector((0, 0, 90))), material, False), floor


PIT_PORT = pixels([(480, 2550), (600, 2532), (760, 2520), (805, 2600), (700, 2690), (580, 2768)])
PIT_STARBOARD = pixels([(1996, 2525), (2273, 2530), (2204, 2704), (2175, 2767), (2146, 2738), (1961, 2600)])
PIT_FRONT = pixels([(1804 + math.cos(math.radians(a)) * 92, 1452 + math.sin(math.radians(a)) * 82) for a in (20, 80, 140, 200, 260, 320)])
PIT_BELLY = [(12.6, 13.6), (15.9, 13.0), (18.2, 9.4), (15.4, 7.4), (13.2, 9.4)]
HOLES = ((11.4, 26.6, 1.68), (7.9, 33.4, 1.6))
ARM_FAR = 23.0


def notch():
    a = math.degrees(math.acos(5.9 / DISC))
    return a, 180 - math.degrees(math.acos(5.7 / DISC))


def saucer(pits):
    a, b = notch()
    half = arc(FRONT, 0, 48, 4)[1:] + arc(DISC, 48, a, 4) + [(ARM_FAR, 4.6), (ARM_FAR, -4.6)] + arc(DISC, b, SPLIT, 4)
    outline = [polar(FRONT, 0)] + half + [polar(r, SPLIT) for r in (22, 18, 14, 10)] + [polar(6.1, angle) for angle in range(134, -135, -14)] + [polar(r, -SPLIT) for r in (10, 14, 18, 22)] + flip(half)
    slots = [[(-3.2, 7.4), (3.2, 7.4), (2.9, 25.0), (-2.9, 25.0)], [(8.0, -2.4), (22.4, -2.4), (22.4, 2.4), (8.0, 2.4)], [(-8.0, -2.4), (-22.4, -2.4), (-22.4, 2.4), (-8.0, 2.4)]]
    height = lambda x, y: dome(math.hypot(x, y))
    shape = shell(outline, slots + pits, height, "hull", grid((8.6, 11.6, 14.6, 17.6, 20.6, 23.4, 25.6), 9))
    inner = pulled(WALL)
    for path in (arc(DISC, 48, a, 4), arc(DISC, b, SPLIT, 4), arc(DISC, -a, -48, 4), arc(DISC, -SPLIT, -b, 4)):
        shape.join(rim(path, height, inner, wall="part"))
    shape.join(rim(arc(FRONT, -48, 48, 4), height, pulled(FRONT - 0.7), 0.14, 0.0, "part"))
    for side in (1, -1):
        for edge, tip in (((ARM_FAR, 4.6), polar(DISC, a)), ((ARM_FAR, -4.6), polar(DISC, b))):
            path = [(edge[0] * side, edge[1]), (tip[0] * side, tip[1])]
            high = [(x, y, height(x, y)) for x, y in path]
            aim = (30 * side, 0, 1)
            shape.join(ribbon(high, [(x, y, 0) for x, y, _ in high], "hull", aim))
            tip3 = Vector(high[1])
            step = Vector((*pulled(WALL)(*path[1]), tip3.z))
            sign = 1 if edge[1] > 0 else -1
            plug = [(ARM_FAR * side, y * sign, z) for y, z in ((3.0, 0), (4.6, 0), (4.6, height(ARM_FAR, 4.6)), (3.0, height(ARM_FAR, 3.0)))]
            shape.add(plug, facing(plug, [(0, 1, 2, 3)], (60 * side, 0, 1)), "machine", False)
            back = [(tip3.x, tip3.y, tip3.z), tuple(step), (step.x, step.y, 0), (tip3.x, tip3.y, 0)]
            shape.add(back, facing(back, [(0, 1, 2, 3)], (step.x, 60 if edge[1] > 0 else -60, 0)), "part", False)
        step = polar(DISC, 48)
        near = polar(24.6, 48)
        wall = [(step[0] * side, step[1], height(*step)), (near[0] * side, near[1], height(*near)), (near[0] * side, near[1], 0), (step[0] * side, step[1], 0)]
        shape.join(two_sided(Shape().add(wall, [(0, 1, 2, 3)], "hull", False)))
    return shape


def stern():
    edge = math.degrees(math.atan2(18.7, -20.9))
    half = [polar(r, SPLIT) for r in (6.1, 10, 14, 18, 22, 26)] + [(18.7, -17.95), (18.7, -20.9)] + arc(28.04, edge, 180, 3.7)[1:]
    outline = half + flip(half[:-1]) + [polar(6.1, angle) for angle in range(-148, -213, -13)]
    holes = [pixels([(px + math.cos(math.tau * i / 14) * 88, py + math.sin(math.tau * i / 14) * 88) for i in range(14)]) for px, py in VENTS]
    shape = shell(outline, holes, lambda x, y: skin(x, y - 0.01), "hull", grid((8.6, 11.6, 14.6, 17.6, 20.6, 23.4, 25.6), 9))
    line = [polar(r, SPLIT) for r in (6.1, 10, 14, 18, 22, 26)] + [(18.7, -17.95), (18.7, -20.9)]
    side = ribbon([(x, y, skin(x, y - 0.01)) for i, (x, y) in enumerate(line)], [(x, y, dome(math.hypot(x, y)) - 0.2) for x, y in line], "hull", (60, -8, 3))
    wall = [(18.7, -17.95), (18.7, -20.9)]
    side.join(ribbon([(x, y, skin(x, y)) for x, y in wall], [(x, y, 0) for x, y in wall], "hull", (60, -20, 0)))
    side.join(ribbon([(x - 0.1, y, skin(x, y) - 0.1) for x, y in wall], [(x - 0.1, y, 0) for x, y in wall], "machine", (0, -20, 0)))
    end = [polar(DISC, SPLIT), polar(WALL, SPLIT)]
    side.join(two_sided(ribbon([(*p, dome(math.hypot(*p))) for p in end], [(*p, 0) for p in end], "hull", (0, -90, 0))))
    shape.join(both(side))
    for i in range(11):
        middle = 180 + (i - 5) * 7.36
        shape.join(flap(middle - 3.5, middle + 3.5))
    path = arc(28.04, edge, 360 - edge, 3.7)
    low = [(x, y, skin(x, y) - 0.5) for x, y in path]
    back = [(*pulled(26.6)(x, y), z) for x, y, z in low]
    shape.join(ribbon(low, back, "vane", (0, 0, -90)))
    shape.join(ribbon(back, [(x, y, 0) for x, y, _ in back], "glow"))
    return shape


FLAP = ((27.45, 0.0), (27.5, 0.14), (28.05, 0.15), (28.42, -0.08), (28.52, -0.5), (27.9, -0.5))


def flap(start, stop):
    def ring(angle, grow=0.0):
        rows = []
        for r, z in FLAP:
            x, y = polar(r + grow * (r > 27.6), angle)
            rows.append((x, y, dome(28.04) + 0.12 + (28.04 - min(r, 28.04)) * 0.3 + z + grow * (z > -0.2)))
        return rows
    shape = loft([ring(start + (stop - start) * i / 2) for i in range(3)], "hull", smooth=False)
    shape.join(loft([ring(start - 0.14, 0.13), ring(start + 0.14, 0.13)], "part", smooth=False))
    return shape


def vanes():
    shape = Shape()
    edge = math.degrees(math.atan2(18.7, -20.9))
    count = 28
    for i in range(count + 1):
        angle = edge + 0.4 + (360 - 2 * edge - 0.8) * i / count
        x, y = polar(27.25, angle)
        shape.join(lump(0.12, 0.8, 1.05, "vane", 0, 1.05), moved(x, y, 0) @ turned(-angle, "Z"))
    path = arc(27.65, edge, 360 - edge, 3.7)
    for z in (-0.62, 0.0, 0.62):
        inner = [pulled(27.35)(x, y) for x, y in path]
        high, low = [(x, y, z + 0.07) for x, y in path], [(x, y, z - 0.07) for x, y in path]
        shape.join(ribbon(high, low, "vane")).join(ribbon(high, [(*p, z + 0.07) for p in inner], "vane", (0, 0, 90))).join(ribbon(low, [(*p, z - 0.07) for p in inner], "vane", (0, 0, -90)))
    return shape


def vents():
    shape = Shape()
    for px, py in VENTS:
        place = seat(*at(px, py))
        shape.join(can([(-0.2, 2.24), (0.42, 2.14), (0.55, 2.04), (0.55, 1.80), (0.12, 1.79)], 22, "part"), place)
        shape.join(can([(0.14, 1.8), (0.14, 0.0)], 22, "mesh"), place)
        for i in range(5):
            x = (i - 2) * 0.62
            long = math.sqrt(1.8 ** 2 - x * x)
            shape.join(Shape().add([(x - 0.05, -long, 0.26), (x + 0.05, -long, 0.26), (x + 0.05, long, 0.26), (x - 0.05, long, 0.26)], [(0, 1, 2, 3)], "machine", False), place @ turned(18, "Z"))
    return shape


def strut(a, b):
    (x0, y0), (x1, y1) = at(*a), at(*b)
    turn = math.degrees(math.atan2(-(x1 - x0), y1 - y0))
    long = math.hypot(x1 - x0, y1 - y0)
    shape = Shape().join(lump(0.95, 0.62, 0.62, "part", 0.08), seat(x0, y0, turn))
    place = seat((x0 + x1) / 2, (y0 + y1) / 2, turn)
    for side in (1, -1):
        shape.join(lathe([(-long / 2, 0.17), (-long * 0.05, 0.19), (-long * 0.05, 0.13), (long / 2, 0.1)], 5, "pipe"), place @ moved(0.2 * side, 0, 0.36))
    return shape.join(lump(0.5, 0.7, 0.5, "part", 0.12, shift=(0, -0.12)), seat(x1, y1, turn))


def frame(px, py, turn, wide=1.0, long=1.5):
    shape = Shape()
    for x in (-wide / 2, wide / 2):
        shape.join(lump(0.12, long, 0.3), moved(x, 0, 0))
    for y in (long / 2, 0.0):
        shape.join(lump(wide, 0.14, 0.34), moved(0, y, 0))
    return Shape().join(shape, seat(*at(px, py), turn))


def fin(px, py, turn):
    shape = Shape()
    for side in (1, -1):
        profile = [(-0.75, -0.1), (0.95, -0.1), (0.95, 0.95), (0.7, 1.08)]
        near = [(0.12 * side, y, z) for y, z in profile]
        far = [(0.42 * side, y, z) for y, z in profile]
        shape.join(loft([near, far], "part", smooth=False))
    shape.join(lump(1.7, 0.5, 0.45, "part", 0.06), moved(0, 0.85, 0)).join(lump(0.3, 1.7, 0.4, "machine"))
    for side in (1, -1):
        shape.join(bar((0.8 * side, 0.9, 0.12), (2.0 * side, 0.35, 0.12), 0.24, "part"))
    return Shape().join(shape, seat(*at(px, py), turn))


def put(shape, piece, px, py, turn=0.0, lift=0.0):
    return shape.join(piece, seat(*at(px, py), turn, lift=lift))


def truss(points, radius=0.09, lift=0.18, material="pipe"):
    spots = [Vector((x, y, skin(x, y) + lift)) for x, y in pixels(points)]
    shape = Shape()
    for a, b in zip(spots, spots[1:]):
        shape.join(bar(a, b, radius * 2, material, 6, turn=0, smooth=True))
    return shape


def works():
    half = Shape()
    for spots in (((585, 3245), (535, 3322)), ((708, 3325), (663, 3412)), ((828, 3392), (792, 3480)), ((966, 3440), (936, 3540)), ((1100, 3483), (1078, 3580)), ((1240, 3503), (1228, 3608))):
        half.join(strut(*spots))
    for px, py, turn in ((715, 3190, -32), (848, 3320, -28), (985, 3390, -20), (1180, 3400, -5)):
        half.join(frame(px, py, turn))
    half.join(fin(652, 3252, -33)).join(fin(1170, 3490, -4))
    half.join(truss([(830, 3385), (965, 3430)], 0.11, 0.42)).join(truss([(900, 3408), (880, 3465)], 0.09, 0.3)).join(truss([(915, 3412), (935, 3480)], 0.09, 0.3))
    put(half, wheel(0.88, 0.75), 709, 3118, 20)
    put(half, wheel(0.72, 0.55), 1176, 3108, 45)
    put(half, wheel(0.58, 0.40), 1120, 2538, 0)
    put(half, lump(1.9, 1.6, 0.22, "part", 0.05), 712, 3128, -32)
    put(half, can([(-0.1, 0.5), (0.35, 0.5), (0.35, 0.34), (0.5, 0.3), (0.5, 0.0)], 12), 1042, 2856)
    put(half, cup(0.46, 0.52, 0.2, 0.2, 10), 1094, 3150)
    put(half, can([(-0.1, 0.33), (0.18, 0.33), (0.3, 0.2), (0.3, 0.0)], 10), 703, 3023)
    put(half, can([(-0.1, 0.27), (0.4, 0.27), (0.5, 0.12), (0.5, 0.0)], 9), 727, 2997)
    put(half, log(1.6, 0.5, 12), 782, 2958, -47, 0.3)
    put(half, log(0.8, 0.42, 12), 805, 2912, -62, 0.25)
    put(half, lump(1.1, 0.9, 0.7, "part", 0.15), 826, 2998, -20)
    put(half, log(1.1, 0.24), 846, 3003, 0, 0.5)
    put(half, log(1.5, 0.42, 12), 1138, 2592, 66, 0.3)
    put(half, lump(1.0, 1.1, 0.7, "part", 0.08), 1250, 2630, 0)
    put(half, drum(0.4, 0.9, 10), 1240, 2632)
    put(half, log(0.9, 0.2), 1200, 2608, 70, 0.3)
    put(half, drum(0.42, 0.35, 12), 1262, 2582)
    put(half, lump(0.5, 1.0, 0.5, "part", 0.05), 1300, 2630)
    for i, (px, py) in enumerate(((886, 3232), (926, 3242), (966, 3258), (1008, 3270))):
        put(half, log(1.7, 0.27, 9), px, py, -14, 0.16)
        put(half, lump(0.62, 0.3, 0.36, "part", 0.05), px + 9, py - 44, -14)
    put(half, lump(3.5, 1.35, 0.32, "part", 0.06), 990, 3140, -20)
    for px, py in ((932, 3130), (1036, 3178)):
        put(half, can([(-0.1, 0.5), (0.5, 0.5), (0.5, 0.36), (0.44, 0.34), (0.44, 0.1), (0.6, 0.1), (0.6, 0.0)], 12), px, py)
    half.join(truss([(935, 3130), (1034, 3178)], 0.1, 0.72))
    for px, py in ((948, 3183), (968, 3180), (994, 3190)):
        put(half, cup(0.18, 0.45, 0.1, 0.1, 7), px, py)
    for i in range(4):
        put(half, lump(0.75, 0.08, 0.42, "machine"), 908 - i * 3, 3160 + i * 9, -20)
        put(half, lump(0.75, 0.08, 0.42, "machine"), 1020 + i * 2, 3208 + i * 9, -20)
    put(half, lump(1.25, 2.1, 0.3, "part", 0.05), 1105, 3222, -14)
    for i in range(6):
        half.join(lump(0.95, 0.17, 0.45, "part", 0.03), seat(*at(1105, 3222), -14) @ moved(0, -0.85 + i * 0.33, 0))
    put(half, log(1.5, 0.27, 9), 1078, 3290, 62, 0.2)
    put(half, wheel(0.36, 0.35, 4), 1105, 3335)
    put(half, drum(0.34, 0.4, 10), 1136, 3330)
    put(half, lump(0.45, 1.3, 0.55, "part", 0.08), 1076, 3318, -14)
    put(half, lump(1.5, 2.0, 0.12, "part", 0.05), 960, 2755, -40)
    for i in range(5):
        half.join(log(1.5, 0.12, 6), seat(*at(960, 2755), -40) @ moved(-0.1, -0.75 + i * 0.36, 0.18) @ turned(90, "Z"))
    put(half, cup(0.28, 0.3, 0.17, 0.1, 9), 926, 2798)
    put(half, lump(1.0, 2.1, 0.2, "part", 0.04), 916, 2945, -20)
    for i in range(7):
        half.join(lump(0.8, 0.12, 0.32, "part"), seat(*at(916, 2945), -20) @ moved(0, -0.75 + i * 0.25, 0))
    half.join(truss([(860, 2832), (948, 2838), (905, 2880), (860, 2832)], 0.09, 0.3))
    put(half, log(0.8, 0.26, 9), 950, 2852, -30, 0.35)
    put(half, lump(0.8, 1.2, 0.45, "part", 0.1), 938, 2878, -25)
    put(half, lump(0.7, 0.9, 0.3, "part", 0.05), 868, 2872, 40)
    half.join(run(pixels([(1185, 2902), (1262, 2908), (1350, 2914)]), 0.13, 0.2))
    half.join(run(pixels([(1150, 2888), (1225, 2912)]), 0.2, 0.15))
    for i in range(3):
        put(half, log(0.36, 0.34, 9), 1076 + i * 19, 2868 + i * 13, 52, 0.25)
    put(half, lump(0.8, 1.0, 0.6, "part", 0.2), 1135, 2900, 50)
    half.join(run(pixels([(1290, 3030), (1290, 2955), (1335, 2955)]), 0.1, 0.12))
    half.join(truss([(1235, 2918), (1206, 2985), (1262, 3003), (1235, 2918)], 0.08, 0.3))
    put(half, lump(1.7, 0.6, 0.25, "part", 0.04), 1235, 3022)
    put(half, lump(0.8, 0.7, 0.55, "part", 0.08), 1190, 3052)
    put(half, lump(0.7, 0.8, 0.5, "part", 0.05), 1240, 3052)
    put(half, lump(0.5, 1.3, 0.55, "part", 0.05), 1245, 3105)
    half.join(run(pixels([(1200, 3152), (1262, 3148)]), 0.1, 0.12))
    for py in (3188, 3246, 3300):
        put(half, log(0.9, 0.2, 9), 1262, py, 90, 0.14)
    half.join(run(pixels([(1200, 3330), (1202, 3368), (1250, 3360), (1290, 3372), (1322, 3370)]), 0.13, 0.14))
    half.join(run(pixels([(1092, 3165), (1120, 3120), (1130, 3085)]), 0.2, 0.2))
    half.join(run(pixels([(1060, 2610), (1040, 2620), (1004, 2720), (1010, 2738), (1036, 2745)]), 0.09, 0.08))
    half.join(run(pixels([(1015, 2755), (985, 2828)]), 0.2, 0.05, material="part"))
    half.join(run(pixels([(990, 2580), (880, 2690), (825, 2760), (838, 2790)]), 0.08, 0.06))
    half.join(run(pixels([(910, 3048), (880, 3075), (1000, 3125)]), 0.12, 0.12)).join(run(pixels([(910, 3048), (985, 3110)]), 0.09, 0.2))
    half.join(run(pixels([(860, 2990), (820, 3120)]), 0.12, 0.08)).join(run(pixels([(842, 3030), (810, 3130), (770, 3210)]), 0.09, 0.08))
    half.join(run(pixels([(835, 3130), (868, 3150)]), 0.15, 0.08))
    half.join(truss([(768, 3130), (800, 3200), (752, 3178), (768, 3130)], 0.09, 0.25)).join(run(pixels([(740, 3050), (795, 3105)]), 0.14, 0.12)).join(run(pixels([(722, 3052), (778, 3110)]), 0.1, 0.12))
    half.join(run(pixels([(846, 3280), (1005, 3345), (1100, 3375)]), 0.08, 0.06)).join(run(pixels([(890, 3285), (1000, 3325), (1100, 3352)]), 0.08, 0.06))
    half.join(run(pixels([(455, 3126), (570, 3232)]), 0.12, 0.06)).join(run(pixels([(765, 3368), (802, 3386)]), 0.12, 0.06)).join(run(pixels([(990, 3458), (1065, 3482)]), 0.12, 0.06))
    put(half, lump(1.1, 0.9, 0.35, "part", 0.1), 590, 3090, -40)
    put(half, lump(1.0, 0.4, 0.16, "part"), 502, 3140, 45)
    whole = both(half)
    whole.join(run(pixels([(1654, 2482), (1760, 2580), (1930, 2740), (2120, 2920), (2292, 3098)]), 0.2, 0.0))
    whole.join(run(pixels([(1075, 2520), (900, 2690), (700, 2880), (455, 3118)]), 0.1, 0.0))
    put(whole, drum(0.32, 0.5, 9), 1745, 2578)
    return whole.join(column())


def column():
    shape = Shape()
    put(shape, lump(1.6, 1.5, 0.4, "part", 0.08), 1362, 2625)
    put(shape, log(1.1, 0.22, 9), 1362, 2640, 90, 0.55)
    put(shape, drum(0.3, 0.75, 9), 1362, 2618)
    shape.join(truss([(1330, 2655), (1332, 2590), (1394, 2590), (1396, 2655), (1330, 2655)], 0.09, 0.5))
    put(shape, lump(2.6, 0.9, 0.3, "part", 0.06), 1362, 2932)
    for x in (-0.8, 0.0, 0.8):
        shape.join(cup(0.25, 0.5, 0.13, 0.15, 8), seat(*at(1362, 2932)) @ moved(x, 0, 0))
    shape.join(run(pixels([(1300, 3170), (1300, 3192), (1420, 3192), (1426, 3170)]), 0.1, 0.1))
    for px in (1312, 1432):
        put(shape, wheel(0.46, 0.45, 6), px, 3235)
    shape.join(run(pixels([(1312, 3236), (1430, 3236)]), 0.12, 0.42))
    put(shape, lump(0.8, 1.3, 0.5, "part", 0.06), 1370, 3258)
    put(shape, lump(1.9, 0.6, 0.55, "part", 0.1), 1370, 3308)
    for side in (-1, 1):
        put(shape, can([(-1.0, 0.0), (-1.0, 0.26), (0.9, 0.32), (1.0, 0.2), (1.0, 0.0)], 9), 1370 + side * 33, 3358, 0)
        put(shape, log(2.0, 0.27, 9), 1370 + side * 33, 3358, 0, 0.35)
        put(shape, drum(0.38, 0.6, 10), 1370 + side * 14, 3424)
        put(shape, log(0.7, 0.16, 8), 1370 + side * 52, 3462, 90, 0.4)
        put(shape, lump(0.45, 0.8, 0.55, "part", 0.06), 1370 + side * 30, 3505, side * 20)
        put(shape, log(1.6, 0.14, 7), 1370 + side * 9, 3575, 0, 0.3)
        put(shape, drum(0.24, 0.45, 8), 1370 + side * 30, 3582)
        put(shape, log(0.9, 0.13, 7), 1370 + side * 38, 3594, 90, 0.2)
        shape.join(run(pixels([(1370 + side * 50, 3335), (1370 + side * 95, 3390), (1370 + side * 112, 3390)]), 0.12, 0.2))
        shape.join(run(pixels([(1370 + side * 55, 3440), (1370 + side * 120, 3440)]), 0.13, 0.16))
        shape.join(run(pixels([(1370 + side * 62, 3498), (1370 + side * 120, 3516)]), 0.1, 0.1))
    put(shape, lump(0.55, 2.2, 0.3, "machine"), 1370, 3370)
    shape.join(run(pixels([(1318, 3458), (1424, 3458)]), 0.15, 0.4)).join(run(pixels([(1325, 3478), (1416, 3478)]), 0.1, 0.36))
    put(shape, lump(0.9, 0.9, 0.6, "part", 0.12), 1370, 3510)
    return put(shape, lump(0.55, 0.5, 0.5, "part", 0.12), 1370, 3625)


def arm():
    def ring(x, top, half, mid, wide):
        return [(x, y, z) for y, z in ((-half, top), (half, top), (wide, mid), (wide, 0.0), (-wide, 0.0), (-wide, mid))]
    near, far = ring(7.0, 5.85, 2.25, 4.0, 3.6), ring(ARM_FAR, 5.25, 2.38, 1.65, 4.35)
    shape = Shape()
    corners = near + far
    for face, target in (((0, 1, 7, 6), (15, 0, 90)), ((1, 2, 8, 7), (15, 90, 40)), ((0, 6, 11, 5), (15, -90, 40)), ((2, 3, 9, 8), (15, 90, 1)), ((5, 11, 10, 4), (15, -90, 1))):
        shape.add([corners[v] for v in face], facing([corners[v] for v in face], [(0, 1, 2, 3)], target), "hull", False)
    shape.add(near, facing(near, [(0, 1, 2, 5)], (0, 0, 5)), "part", False)
    shape.add(far, facing(far, [(0, 1, 2, 3, 4, 5)], (90, 0, 0)), "hull", False)
    ledge = [Vector(p) for p in (near[0], near[1], far[1], far[0])]
    for a, b in ((ledge[0], ledge[3]), (ledge[1], ledge[2])):
        shape.join(bar(a + Vector((0.1, 0, 0.02)), b + Vector((-0.05, 0, 0.02)), 0.16, "part"))
    for a, b in ((far[1], far[2]), (far[0], far[5])):
        shape.join(bar(Vector(a), Vector(b), 0.18, "part"))
    for side in (1, -1):
        for k in range(4):
            start = Vector(near[1]).lerp(Vector(far[1]), 0.72 + k * 0.06)
            stop = Vector(near[2]).lerp(Vector(far[2]), 0.72 + k * 0.06)
            a, b = start.lerp(stop, 0.18), start.lerp(stop, 0.62)
            shape.join(bar((a.x, a.y * side, a.z), (b.x, b.y * side, b.z), 0.14, "part"))
    return shape


def deck(x, y):
    return 5.85 - (abs(x) - 7.0) * 0.6 / (ARM_FAR - 7.0)


def arm_works(starboard):
    shape = Shape()
    side = 1 if starboard else -1

    def set_on(piece, along, across, turn=0.0, lift=0.0):
        shape.join(piece, seat(side * along, across, turn, deck, lift))

    def tube(points, radius=0.09, lift=0.05):
        shape.join(run([(side * a, b) for a, b in points], radius, lift, deck))

    for across in (1.05, -1.05):
        shape.join(bar((side * 8.2, across, deck(8.2, 0) + 0.04), (side * 20.2, across, deck(20.2, 0) + 0.04), 0.12, "part"))
    if starboard:
        for along, across in ((8.2, 1.5), (21.3, 1.55), (21.3, -1.6)):
            set_on(can([(-0.1, 0.32), (0.14, 0.32), (0.26, 0.2), (0.26, 0.0)], 10), along, across)
        set_on(can([(-0.1, 0.25), (0.2, 0.22), (0.3, 0.0)], 9), 10.2, 1.5)
        set_on(lump(0.35, 1.9, 0.3, "part", 0.05), 8.6, 0.0)
        for k in (-0.35, 0.35):
            set_on(lump(1.0, 0.16, 0.42), 9.0, k)
        set_on(lump(1.0, 1.7, 0.1, "machine"), 9.7, 0.05)
        for i in range(6):
            set_on(lump(0.09, 1.6, 0.18), 9.25 + i * 0.18, 0.05)
        tube([(10.7, 0.1), (10.7, 0.75), (13.4, 0.75), (13.4, 0.1)], 0.12)
        for k in (-0.2, -0.65):
            set_on(log(3.0, 0.17, 8), 11.7, k, 90, 0.12)
        set_on(drum(0.35, 0.25, 9), 13.3, -0.1)
        set_on(lump(0.55, 1.0, 0.12, "part", 0.03), 15.0, -0.3)
        set_on(lump(2.7, 2.0, 0.14, "part", 0.05), 16.9, 0.0)
        set_on(can([(-0.1, 0.95), (0.3, 0.9), (0.3, 0.7), (0.16, 0.68)], 12), 16.6, 0.0)
        set_on(drum(0.69, 0.17, 12, "mesh"), 16.6, 0.0)
        for k in (0.45, -0.45):
            set_on(lump(0.3, 0.6, 0.2, "machine"), 17.9, k)
            set_on(log(1.2, 0.1, 6), 19.2, k, 90, 0.12)
            shape.join(run([(side * 19.9, k * 2.6), (side * 20.8, k * 3.6)], 0.1, 0.1, deck)).join(run([(side * 19.9, k * 2.6), (side * 20.8, k * 1.6)], 0.1, 0.1, deck))
        set_on(drum(0.2, 0.42, 8), 16.6, 1.45)
        set_on(drum(0.2, 0.42, 8), 16.6, -1.45)
        set_on(drum(0.25, 0.3, 8), 14.0, 1.7)
        set_on(drum(0.25, 0.3, 8), 14.0, -1.7)
        set_on(lump(1.5, 1.7, 0.16, "part", 0.04), 21.6, 0.0)
        set_on(lump(0.8, 0.8, 0.3, "part", 0.05), 21.2, 0.35)
        set_on(can([(-0.1, 0.28), (0.2, 0.28), (0.36, 0.0)], 9), 21.4, -0.35)
        set_on(log(2.2, 0.13, 7), 22.45, 0.1, 0, 0.1)
        for along in (11.6, 12.0):
            tube([(along - 1.2, 1.75), (along + 0.8, 1.75)], 0.06)
        tube([(10.4, -1.75), (12.6, -1.75)], 0.06)
    else:
        set_on(lump(1.2, 2.8, 0.1, "machine"), 22.1, 0.0)
        for i in range(8):
            set_on(lump(1.0, 0.18, 0.22, "part", 0.04), 22.2, -1.12 + i * 0.32)
        for k in (1.75, -1.75):
            set_on(can([(-0.1, 0.32), (0.14, 0.32), (0.24, 0.16), (0.24, 0.0)], 10), 21.4, k)
        set_on(can([(-0.1, 0.95), (0.18, 0.92), (0.2, 0.72), (0.08, 0.7)], 16), 20.05, 0.0)
        set_on(drum(0.72, 0.1, 16, "machine"), 20.05, 0.0)
        for k in (0.5, -0.5):
            tube([(19.2, k + 0.25), (19.2, k - 0.25)], 0.07)
            tube([(18.0, k + 0.28), (19.1, k + 0.28)], 0.07)
            tube([(18.0, k - 0.28), (19.1, k - 0.28)], 0.07)
            set_on(lump(0.5, 0.35, 0.25, "part", 0.05), 18.5, k)
        set_on(drum(0.15, 0.25, 7), 16.8, -0.7)
        tube([(16.2, 0.8), (16.2, -0.6)], 0.09)
        set_on(lump(2.2, 1.95, 0.16, "part", 0.06), 14.6, 0.0)
        set_on(can([(-0.1, 1.0), (0.32, 0.92), (0.32, 0.66), (0.18, 0.64)], 8), 14.4, 0.0)
        set_on(drum(0.65, 0.18, 12, "mesh"), 14.4, 0.0)
        set_on(lump(1.8, 1.8, 0.12, "part", 0.04), 12.7, 0.0)
        set_on(log(1.4, 0.26, 9), 11.0, 0.3, 90, 0.2)
        set_on(log(0.9, 0.17, 8), 10.7, -0.55, 90, 0.15)
        set_on(lump(0.4, 1.2, 0.35, "part", 0.05), 10.15, 0.2)
        set_on(lump(1.4, 1.7, 0.2, "part", 0.05), 8.7, 0.0)
        set_on(can([(-0.1, 0.68), (0.3, 0.66), (0.3, 0.46), (0.22, 0.45), (0.22, 0.2), (0.4, 0.2), (0.4, 0.0)], 14), 8.75, 0.05)
        tube([(8.65, 1.95), (8.65, 0.9)], 0.07)
        tube([(8.65, -0.9), (8.65, -1.95)], 0.07)
        for along in (20.0, 17.0, 12.8, 9.1):
            for j in (-0.25, 0.0, 0.25):
                set_on(lump(0.13, 0.42, 0.15), along + j, 1.58)
        for along in (14.9, 14.6):
            tube([(along - 1.0, 1.4), (along + 0.8, 1.4)], 0.09)
            tube([(along - 1.0, -1.4), (along + 0.8, -1.4)], 0.09)
    return shape


HATCH = ((-0.75, 2.0), (0.75, 2.0), (1.7, 0.0), (0.75, -2.0), (-0.75, -2.0), (-1.7, 0.0))


def docking():
    shape = Shape()
    outside = lathe([(-3.2, 3.42), (-0.4, 3.42), (0.0, 3.3), (0.0, 3.1), (-0.85, 3.02)], 28, "tube", (TUBE[0] - 42, TUBE[1] - 42))
    shape.join(outside)
    shape.join(disc(-0.85, 3.03, 28, "machine"))
    for z in (-1, 1):
        plate = [(x, -0.85, 0.06 * z + abs(h) * z) for x, h in HATCH[:3] + (HATCH[5],)]
        front = [(x * 0.9, -0.5, 0.12 * z + (abs(h) * 0.93) * z) for x, h in HATCH[:3] + (HATCH[5],)]
        shape.join(loft([plate, front], "part", smooth=False))
        inner = [(x * 0.7, -0.5, 0.25 * z + abs(h) * 0.72 * z) for x, h in HATCH[:3] + (HATCH[5],)]
        shape.join(loft([[(x, -0.52, h) for x, _, h in inner], [(x * 0.92, -0.38, h) for x, _, h in inner]], "machine", smooth=False))
        for x in (-0.45, 0.45):
            shape.join(bar((x, -0.32, 0.35 * z), (x, -0.32, 1.45 * z), 0.13, "pipe"))
            shape.join(bar((x * 1.6, -0.34, 0.75 * z), (x * 0.7, -0.34, 0.95 * z), 0.16, "part"))
        shape.join(bar((-0.8, -0.3, 0.55 * z), (0.8, -0.3, 0.55 * z), 0.12, "pipe")).join(bar((-0.5, -0.3, 1.2 * z), (0.5, -0.3, 1.2 * z), 0.14, "pipe"))
        for x in (-1, 1):
            shape.join(bar((1.38 * x, -0.46, 0.45 * z), (0.92 * x, -0.46, 1.42 * z), 0.2, "red"))
            shape.join(bar((0.8 * x, -0.6, 2.2 * z), (1.5 * x, -0.45, 2.55 * z), 0.16, "pipe"))
            shape.join(bar((1.75 * x, -0.45, 0.15 * z), (2.55 * x, -0.45, 1.5 * z), 0.15, "pipe"))
            shape.join(bar((1.15 * x, -0.4, 2.45 * z), (2.45 * x, -0.4, 1.35 * z), 0.17, "pipe"))
            shape.join(Shape().join(lump(0.55, 0.42, 0.3, "ochre", 0.04), turned(90, "X")), moved(2.2 * x, -0.6, 1.45 * z) @ turned(40 * x * z, "Y") @ scaled(y=-1))
            shape.join(lathe([(-0.85, 0.26), (-0.5, 0.24), (-0.5, 0.0)], 7, "part"), moved(2.1 * x, 0, 0.75 * z))
        shape.join(Shape().join(lump(1.1, 0.5, 0.3, "part", 0.05), turned(90, "X")), moved(0, -0.7, 2.5 * z) @ scaled(y=-1))
    shape.join(bar((-2.9, -0.45, 0), (2.9, -0.45, 0), 0.13, "pipe"))
    for i in range(8):
        a = math.radians(45 * i + 22.5)
        shape.join(bar((math.cos(a) * 2.6, -0.7, math.sin(a) * 2.6), (math.cos(a) * 3.05, -0.35, math.sin(a) * 3.05), 0.2, "part"))
    return shape


def corridor_wide(y):
    return 4.0 - (y - 7.4) * 0.042


def spine(x, y):
    return 5.85 - max(0.0, y - 7.4) * 0.024 - max(0.0, y - 7.4) ** 2 * 0.0037


def corridor(belly=False):
    shape = Shape()
    rows = [7.4, 11, 15, 19, 23, 27, 30, 32.0]
    top = [(corridor_wide(y) - 0.45, y, spine(0, y)) for y in rows]
    low = [(corridor_wide(y) + 0.35, y, min(spine(0, y) - 1.0, max(1.0, skin(3.6, y) - 0.4 if y < 24 else 1.35))) for y in rows]
    front = [(3.0, 32.75, 1.75), (3.0, 32.7, 1.3)]
    for i in range(len(rows) - 1):
        quad = [(-top[i][0], *top[i][1:]), top[i], top[i + 1], (-top[i + 1][0], *top[i + 1][1:])]
        shape.add(quad, facing(quad, [(0, 1, 2, 3)], (0, 20, 90)), "hull")
        side = [top[i], low[i], low[i + 1], top[i + 1]]
        shape.join(both(Shape().add(side, facing(side, [(0, 1, 2, 3)], (90, 20, 5)), "hull", False)))
    a, b, c, d = top[-1], low[-1], front[0], front[1]
    mirror = lambda p: (-p[0], p[1], p[2])
    for quad, target in (((mirror(a), a, c, mirror(c)), (0, 60, 60)), ((mirror(c), c, d, mirror(d)), (0, 90, 1.5))):
        shape.add(quad, facing(quad, [(0, 1, 2, 3)], target), "hull", False)
    corner = [a, b, d, c]
    shape.join(both(Shape().add(corner, facing(corner, [(0, 1, 2, 3)], (60, 40, 2)), "hull", False)))
    floor = [mirror(d), d, low[-1], (low[-3][0], 27.0, 1.3), (-low[-3][0], 27.0, 1.3), mirror(low[-1])]
    shape.add(floor, facing(floor, [(0, 1, 2, 3, 4, 5)], (0, 30, -90)), "part", False)
    stub = [top[0], mirror(top[0]), (mirror(low[0])[0], 7.4, 3.0), (low[0][0], 7.4, 3.0)]
    shape.add(stub, facing(stub, [(0, 1, 2, 3)], (0, -60, 5)), "hull", False)
    back = [(3.6, 25.0, 3.0), (-3.6, 25.0, 3.0), (-3.6, 25.0, 0.0), (3.6, 25.0, 0.0)]
    shape.add(back, facing(back, [(0, 1, 2, 3)], (0, 60, 1)), "bay", False)
    for x in (1.85, -1.85):
        for r0, r1 in zip(rows, rows[1:]):
            shape.join(bar((x, r0, spine(0, r0) + 0.03), (x, r1, spine(0, r1) + 0.03), 0.17, "part"))
    return shape


def on_spine(shape, piece, x, y, turn=0.0, lift=0.0):
    return shape.join(piece, seat(x, y, turn, spine, lift))


def tubes(shape, points, radius=0.09, lift=0.05):
    detailed = []
    for a, b in zip(points, points[1:]):
        count = max(1, round(math.hypot(b[0] - a[0], b[1] - a[1]) / 8))
        detailed += [(a[0] + (b[0] - a[0]) * i / count, a[1] + (b[1] - a[1]) * i / count) for i in range(count)]
    return shape.join(run(detailed + [points[-1]], radius, lift, spine))


def corridor_works():
    shape = Shape()
    line = lambda *points: [at(px + 8, py) for px, py in points]
    for i, px in enumerate((1290, 1301, 1312)):
        tubes(shape, line((px - 4, 1000 + i * 12), (px - 4, [1700, 1560, 1410][i])), 0.08)
    for i, py in enumerate((1150, 1312, 1470, 1640)):
        x, y = at(1366, py)
        on_spine(shape, drum(0.26, 0.4, 8), x, y)
        on_spine(shape, log(1.1, 0.1, 6), x, y - 0.1, 0, 0.2)
        on_spine(shape, lump(0.7, 0.3, 0.26, "part", 0.05), x, y - 0.45)
        tubes(shape, line((1312, py - 45), (1350, py - 45), (1352, py - 14)), 0.08)
    tubes(shape, line((1385, 1010), (1385, 1700)), 0.09)
    tubes(shape, line((1282, 1712), (1360, 1722)), 0.09)
    for px in (1212, 1222, 1232):
        tubes(shape, line((px, 1010), (px, 1250)), 0.07)
    x, y = at(1230, 1265)
    on_spine(shape, lump(1.0, 0.45, 0.3, "part", 0.05), x, y)
    tubes(shape, line((1222, 1370), (1222, 1710)), 0.09)
    for px, py, wide, long, rise in ((1226, 1300, 0.5, 0.7, 0.3), (1222, 1360, 0.8, 1.2, 0.25), (1245, 1470, 0.6, 0.9, 0.4), (1245, 1700, 0.5, 2.4, 0.15), (1500, 1610, 0.7, 5.0, 0.18), (1475, 1060, 0.6, 1.6, 0.3), (1475, 1240, 0.9, 1.1, 0.3), (1470, 1480, 0.8, 1.0, 0.25), (1475, 1770, 1.0, 2.0, 0.2)):
        x, y = at(px, py)
        on_spine(shape, lump(wide, long, rise, "part", 0.05), x, y)
    for px in (1452, 1462, 1472, 1482):
        x, y = at(px, 1200)
        on_spine(shape, log(1.0, 0.09, 6), x, y, 0, 0.12)
    tubes(shape, line((1440, 1010), (1440, 1160)), 0.08)
    x, y = at(1356, 820)
    for a, b in (((0.5, 2.3), (1.0, 0.9)), ((1.0, 0.9), (0.95, -0.4)), ((0.95, -0.4), (0.6, -2.0))):
        for side in (1, -1):
            shape.join(run([(x + a[0] * side, y + a[1]), (x + b[0] * side, y + b[1])], 0.13, 0.12, spine))
    for k in range(6):
        on_spine(shape, lump(1.7, 0.12, 0.2), x, y - 0.6 + k * 0.32)
    on_spine(shape, lump(1.3, 0.25, 0.35), x, y - 2.0)
    on_spine(shape, cup(0.55, 0.3, 0.4, 0.2, 10), x, y - 1.3)
    for side in (1, -1):
        on_spine(shape, log(1.5, 0.19, 8), x + 0.32 * side, y + 2.2, 0, 0.3)
        on_spine(shape, drum(0.27, 0.35, 8), x + 0.75 * side, y + 2.1)
        for k in range(4):
            on_spine(shape, lump(0.4, 0.14, 0.24), x + 1.35 * side, y - 0.35 + k * 0.33)
    tubes(shape, line((1335, 737), (1275, 737), (1275, 820)), 0.08)
    tubes(shape, line((1328, 792), (1290, 792), (1290, 820)), 0.08)
    tubes(shape, line((1376, 792), (1412, 792), (1412, 870)), 0.09)
    for px, py, r in ((1305, 855, 0.2), (1400, 855, 0.2), (1305, 905, 0.2), (1400, 900, 0.2), (1282, 865, 0.34), (1412, 742, 0.26), (1412, 880, 0.24)):
        x, y = at(px, py)
        on_spine(shape, can([(-0.1, r), (0.16, r), (0.26, r * 0.5), (0.26, 0.0)], 9), x, y)
    for px, py, wide, long, rise in ((1362, 930, 1.0, 0.9, 0.3), (1362, 975, 1.6, 0.7, 0.25), (1310, 1000, 0.8, 0.6, 0.35), (1400, 985, 0.5, 0.5, 0.35)):
        x, y = at(px, py)
        on_spine(shape, lump(wide, long, rise, "part", 0.06), x, y)
    for i in range(7):
        for side in (1, -1):
            y = 23.0 + i * 0.75
            z = spine(0, y) - 0.62
            shape.join(bar(((corridor_wide(y) - 0.42) * side, y, z + 0.6), ((corridor_wide(y) + 0.06) * side, y, z - 0.05), 0.24, "part"))
    for side in (1, -1):
        on_spine(shape, lump(0.8, 1.5, 0.5, "part", 0.1), 3.4 * side, 7.9)
        on_spine(shape, drum(0.34, 0.75, 10), 3.4 * side, 8.0)
        on_spine(shape, log(1.6, 0.17, 8), 3.4 * side, 9.6, 0, 0.35)
        on_spine(shape, drum(0.32, 0.3, 9), 1.0 * side, 9.6)
        on_spine(shape, lump(1.1, 0.45, 0.28, "part", 0.04), 1.0 * side, 10.0)
        shape.join(run([(1.3 * side, 7.55), (3.6 * side, 7.55)], 0.16, 0.3, spine))
        shape.join(run([(1.3 * side, 8.55), (3.6 * side, 8.55)], 0.12, 0.3, spine))
    on_spine(shape, lump(1.3, 1.6, 0.4, "part", 0.12), 0.0, 8.6)
    return shape


MANDIBLE = [(3.13, 43.9), (6.3, 43.9), (6.65, 43.6), (12.775, 32.0), (18.9, 20.4), (16.6, 17.6), (12.0, 17.0), (3.5, 20.0), (3.2, 34.0)]


def edge_x(y):
    return 6.65 + (43.6 - y) * 12.25 / 23.2


def ring_of(x, y, r, sides=16):
    return [(x + math.sin(math.tau * i / sides) * r, y + math.cos(math.tau * i / sides) * r / GROW) for i in range(sides)]


def mandible():
    height = lambda x, y: prong(y)
    holes = [ring_of(*h) for h in HOLES]
    shape = shell(MANDIBLE, holes, height, "hull", [(6, 38), (9, 30), (6, 27), (12, 23), (8, 23), (5, 33)])
    outer = [(6.65, 43.6), (12.775, 32.0), (18.9, 20.4)]
    way = Vector((23.2, 12.25)).normalized()
    slide = lambda deep: (lambda x, y: (x - way.x * deep, y - way.y * deep))
    shape.join(rim(outer, height, slide(0.95), 0.18))
    inner = [(3.13, 43.9), (3.2, 34.0), (3.5, 20.0)]
    high = [(x, y, prong(y)) for x, y in inner]
    low = [(x, y, z - 0.18) for x, y, z in high]
    back = [(x + 0.35, y, z) for x, y, z in low]
    shape.join(ribbon(high, low, "hull", (-90, 30, 1))).join(ribbon(low, back, "part", (3, 30, -90))).join(ribbon(back, [(x, y, 0) for x, y, _ in back], "machine", (-90, 30, 0)))
    tip = [(3.13, 43.9), (6.3, 43.9), (6.65, 43.6)]
    shape.join(ribbon([(x, y, prong(y)) for x, y in tip], [(x, y, 0) for x, y in tip], "part", (5, 90, 0)))
    for x, y in (outer[0], outer[-1]):
        spots = [(x, y), slide(1.0)(x, y)]
        shape.join(two_sided(ribbon([(a, b, prong(b) - 0.02) for a, b in spots], [(a, b, 0) for a, b in spots], "hull", (0, 0, 0))))
    nook = [(18.9, 20.4), (16.6, 17.6)]
    shape.join(ribbon([(x, y, prong(y)) for x, y in nook], [(x, y, 0) for x, y in nook], "hull", (40, 0, 0)))
    for x, y, r in HOLES:
        wall, floor = well(ring_of(x, y, r), height, 0.85)
        shape.join(wall).join(bay_works(x, y, r, floor))
    return shape


def bay_works(x, y, r, floor):
    level = lambda *_: floor
    shape = Shape()

    def set_in(piece, a, b, turn=0.0, lift=0.0):
        shape.join(piece, seat(x + a * r, y + b * r, turn, level, lift))

    if r > 1.65:
        set_in(lump(1.0, 1.9, 0.35, "part", 0.06), 0.05, 0.1)
        set_in(cup(0.42, 0.5, 0.22, 0.2, 10), -0.35, -0.3)
        set_in(drum(0.3, 0.45, 9), 0.2, 0.25)
        set_in(lump(0.5, 0.6, 0.5, "part", 0.06), 0.45, -0.3)
        set_in(lump(0.4, 0.5, 0.45, "part", 0.06), -0.1, 0.7)
        set_in(log(1.1, 0.16, 7), 0.62, 0.2, 10, 0.35)
        set_in(log(1.3, 0.12, 6), -0.55, 0.3, -20, 0.4)
        set_in(log(1.0, 0.13, 6), 0.1, -0.68, 80, 0.4)
    else:
        for k in (-0.05, 0.18, 0.4):
            set_in(log(1.5, 0.12, 6), k, 0.3, 0, 0.45)
        set_in(lump(0.7, 1.2, 0.35, "part", 0.06), -0.45, 0.25)
        set_in(lump(0.5, 1.4, 0.4, "part", 0.06), 0.72, -0.05)
        set_in(log(1.7, 0.17, 7), 0.0, -0.45, 80, 0.4)
        set_in(drum(0.32, 0.4, 9), -0.5, -0.45)
        set_in(lump(0.9, 0.5, 0.3, "part", 0.06), 0.1, -0.72)
    return shape


def tip_works():
    shape = Shape()
    middle, wide = 4.8, 3.0
    shape.join(loft([[(middle + x, y, z) for x, z in ((-wide / 2, -0.82), (wide / 2, -0.82), (wide / 2, 0.62), (wide / 2 - 0.15, 0.86), (-wide / 2, 0.86))] for y in (43.7, 44.22)], "part", smooth=False))
    for i in range(9):
        shape.join(bar((middle - wide / 2 + 0.06, 44.25, -0.74 + i * 0.155), (middle + wide / 2 - 0.06, 44.25, -0.74 + i * 0.155), 0.085, "pipe"))
    for z in (1.12, -1.12):
        for i in range(5):
            shape.join(lathe([(43.8, 0.19), (44.25, 0.19), (44.25, 0.11), (44.05, 0.0)], 6, "part"), moved(middle - 1.2 + i * 0.6, 0, z))
    shape.join(lathe([(44.0, 0.24), (44.32, 0.24), (44.32, 0.15), (44.2, 0.14), (44.2, 0.0)], 10, "machine"), moved(middle + 0.8, 0, 0.1))
    return shape


def mandible_top(starboard):
    shape = Shape()

    def set_on(piece, x, y, turn=0.0, lift=0.0):
        shape.join(piece, seat(x, y, turn, skin, lift))

    set_on(lump(1.75, 1.35, 0.6, "part", 0.08), 4.9, 42.9)
    set_on(lump(0.7, 0.35, 0.8, "part", 0.05), 4.9, 42.7)
    set_on(lump(0.35, 0.8, 0.85, "part", 0.05), 5.5, 43.0)
    set_on(drum(0.17, 0.4, 7), 5.95, 42.0)
    rail = [(3.45, 43.6, 0.5), (3.45, 38.0, 0.62), (3.5, 33.6, 0.16)]
    for (x0, y0, h0), (x1, y1, h1) in zip(rail, rail[1:]):
        side = [(x0 - 0.3, y0, prong(y0)), (x0 - 0.3, y0, prong(y0) + h0), (x0 + 0.55, y0, prong(y0) + h0), (x0 + 0.6, y0, prong(y0))]
        far = [(x1 - 0.3, y1, prong(y1)), (x1 - 0.3, y1, prong(y1) + h1), (x1 + 0.35, y1, prong(y1) + h1), (x1 + 0.4, y1, prong(y1))]
        shape.join(loft([side, far], "hull", smooth=False))
    for x0, y0, x1, y1 in ((4.75, 42.0, 5.1, 29.2), (5.45, 42.0, 5.6, 28.6)):
        shape.join(run([(x0, y0), (x1, y1)], 0.07, 0.0))
    turn = 28.0
    if starboard:
        shape.join(run([(6.0, 42.0), (8.3, 38.5), (12.9, 30.5)], 0.13, 0.02))
        shape.join(run([(5.6, 38.7), (5.6, 37.6), (7.4, 34.4), (9.2, 34.2)], 0.12, 0.05))
        shape.join(run([(8.8, 35.3), (9.3, 34.2), (11.3, 30.0), (12.9, 30.6)], 0.11, 0.05))
        for k in (0, 0.55):
            set_on(log(1.0, 0.18, 8), 12.2 + k * 0.2, 29.7 - k, 60, 0.15)
        set_on(brick(0.95, 1.4, 0.4, "part", 0.06), 15.2, 28.1, turn)
        for i in range(6):
            shape.join(lump(0.8, 0.1, 0.5, "part"), seat(15.2, 28.1, turn) @ moved(0, -0.5 + i * 0.2, 0))
    else:
        for k in (0.35, 0.95):
            nx, ny = 0.884 * k, 0.467 * k
            shape.join(run([(6.9 - nx, 42.6 - ny), (13.0 - nx, 31.0 - ny)], 0.11, 0.02))
    set_on(log(2.5, 0.72, 14), 13.4 if not starboard else 13.9, 29.4 if not starboard else 29.6, turn, 0.2)
    set_on(cup(0.3, 1.0, 0.18, 0.2, 9), 13.3 if not starboard else 13.9, 29.7)
    set_on(brick(1.6, 2.4, 0.18, "part", 0.05), 13.4, 29.4, turn)
    set_on(log(0.25, 0.86, 14), 12.95, 30.4, turn, 0.2)
    wedge = lump(1.35, 1.3, 0.95, "part", 0.18, shift=(0, -0.15))
    set_on(wedge, 8.8, 26.9)
    set_on(lump(0.7, 0.3, 0.6, "machine"), 8.8, 27.5)
    for k in (-0.2, 0.2):
        set_on(log(0.9, 0.14, 7), 8.8 + k, 26.7, 0, 1.0)
    set_on(lump(1.15, 2.4, 0.42, "part", 0.08), 8.8, 24.9)
    set_on(log(1.3, 0.12, 6), 8.9, 28.8, 0, 0.12)
    set_on(drum(0.2, 0.3, 7), 8.9, 29.3)
    set_on(lump(1.4, 1.2, 0.45, "part", 0.14), 5.5, 26.1)
    set_on(can([(-0.1, 0.35), (0.55, 0.32), (0.6, 0.0)], 6), 5.6, 26.2)
    shape.join(run([(7.4, 25.4), (6.6, 25.4), (6.6, 23.6)], 0.09, 0.03))
    set_on(drum(0.42, 0.42, 10), 15.9, 25.4)
    set_on(log(2.4, 0.3, 9), 16.6, 24.2, turn, 0.2)
    set_on(log(3.0, 0.22, 8), 17.3, 22.6, turn, 0.2)
    set_on(lump(0.9, 2.2, 0.3, "part", 0.06), 17.0, 22.4, turn)
    set_on(lump(1.3, 1.3, 0.55, "part", 0.1), 18.0, 20.4, turn)
    shape.join(run([(16.3, 23.4), (17.3, 21.5)], 0.09, 0.05)).join(run([(12.6, 25.4), (15.7, 23.9), (16.9, 21.6)], 0.09, 0.05))
    return shape


def clamp():
    shape = Shape()
    place = seat(19.3, 18.2, 28)
    shape.join(brick(2.3, 1.7, 0.35, "part", 0.08), place).join(can([(-0.1, 0.62), (0.5, 0.6), (0.5, 0.4), (0.38, 0.38), (0.38, 0.0)], 12), place)
    shape.join(log(2.6, 0.24, 9), place @ moved(1.3, 0.7, 0.3) @ turned(70, "Z")).join(brick(0.7, 0.9, 0.55, "part", 0.08), place @ moved(1.7, -0.2, 0))
    points = [(18.3, 16.9), (15.0, 15.2), (13.6, 14.3)]
    shape.join(run(points, 0.1, 0.05)).join(run([(18.7, 16.5), (16.5, 15.0), (16.3, 14.2), (14.0, 13.0)], 0.09, 0.05))
    shape.join(run([(17.6, 18.6), (16.6, 18.2), (16.2, 17.2), (15.4, 16.9)], 0.09, 0.05))
    shape.join(run([(20.4, 17.0), (20.6, 15.6), (19.4, 15.0), (19.0, 15.9)], 0.1, 0.05))
    return shape


def side_kit(kind, wide):
    shape = Shape()
    if kind == 0:
        shape.join(can([(-0.1, 0.78), (0.35, 0.78), (0.35, 0.6), (0.22, 0.3), (0.5, 0.28), (0.5, 0.0)], 12))
        shape.join(log(wide, 0.13, 7, "pipe"), moved(0.2, -0.85, 0.35) @ turned(90, "Z"))
        shape.join(drum(0.24, 0.45, 8), moved(wide / 2 - 0.2, 0.65, 0))
    elif kind == 1:
        shape.join(lump(wide * 0.8, 1.7, 0.4, "part", 0.08))
        for i in range(5):
            shape.join(lump(0.12, 1.3, 0.56, "part"), moved((i - 2) * wide * 0.14, 0, 0))
        shape.join(drum(0.2, 0.65, 8), moved(-wide * 0.3, 0.55, 0))
    elif kind == 2:
        for y, r in ((0.7, 0.15), (0.3, 0.1), (-0.05, 0.18), (-0.6, 0.12)):
            shape.join(log(wide * 1.02, r, 7, "pipe"), moved(0, y, 0.3) @ turned(90, "Z"))
        shape.join(lump(0.35, 2.0, 0.52, "part", 0.05), moved(-wide * 0.25, 0, 0)).join(lump(0.6, 0.6, 0.62, "part", 0.08), moved(wide * 0.25, -0.35, 0))
    elif kind == 3:
        shape.join(lump(wide * 0.5, 1.75, 0.3, "part", 0.06), moved(-wide * 0.22, 0, 0)).join(cup(0.36, 0.5, 0.22, 0.15, 10), moved(-wide * 0.22, 0.42, 0)).join(lump(0.55, 0.5, 0.5, "part", 0.08), moved(-wide * 0.22, -0.5, 0))
        for x in (0.12, 0.26, 0.4):
            shape.join(log(1.8, 0.11, 6, "pipe"), moved(wide * x, 0, 0.25))
        shape.join(lump(wide * 0.42, 0.3, 0.45, "ochre", 0.04), moved(wide * 0.26, 0.2, 0))
    elif kind == 4:
        shape.join(log(wide * 0.75, 0.42, 10), moved(0, 0.4, 0.2) @ turned(90, "Z")).join(log(0.2, 0.5, 10), moved(-wide * 0.2, 0.4, 0.2) @ turned(90, "Z"))
        shape.join(lump(wide * 0.8, 0.75, 0.45, "part", 0.08), moved(0, -0.55, 0)).join(drum(0.22, 0.6, 8), moved(wide * 0.2, -0.55, 0))
    else:
        for x in (-wide * 0.27, wide * 0.24):
            shape.join(lump(wide * 0.36, 1.8, 0.5, "ochre" if x > 0 else "part", 0.12), moved(x, 0, 0))
        shape.join(drum(0.28, 0.7, 9), moved(-wide * 0.27, 0.4, 0)).join(bar((wide * 0.1, 0.8, 0.55), (wide * 0.4, -0.8, 0.55), 0.13, "pipe", 6))
    return shape


def trench():
    left = lump(2.0, 0.8, 0.45, "ochre", 0.05)
    left = Shape().join(left, moved(-0.1, 0.5, 0)).join(cup(0.42, 0.75, 0.24, 0.15, 10), moved(-0.35, -0.5, 0)).join(cup(0.42, 0.55, 0.24, 0.15, 10), moved(0.55, -0.4, 0)).join(lump(0.3, 1.9, 0.6, "part", 0.05), moved(-1.0, 0, 0))
    frame_piece = Shape().join(lump(2.9, 0.22, 0.55, "part", 0.04), moved(0, -0.75, 0)).join(bar((-1.3, -0.7, 0.45), (0.1, 0.75, 0.45), 0.26, "part")).join(bar((0.1, 0.75, 0.45), (1.3, -0.5, 0.45), 0.26, "part")).join(bar((-1.2, 0.1, 0.4), (1.0, 0.1, 0.4), 0.15, "pipe", 5)).join(drum(0.2, 0.7, 8), moved(0.1, 0.7, 0)).join(lump(0.6, 0.5, 0.5, "part", 0.06), moved(-0.95, 0.6, 0)).join(lump(0.5, 0.5, 0.4, "part", 0.06), moved(1.05, 0.55, 0))
    plate = Shape().join(can([(-0.1, 0.92), (0.35, 0.92), (0.45, 0.8), (0.45, 0.3), (0.6, 0.26), (0.6, 0.0)], 12), moved(0, 0.1, 0)).join(log(2.6, 0.12, 6, "pipe"), moved(0, -0.82, 0.35) @ turned(90, "Z")).join(drum(0.22, 0.5, 8), moved(1.15, 0.5, 0)).join(lump(0.4, 0.7, 0.4, "part", 0.05), moved(1.15, -0.2, 0))
    port = Shape().join(lump(1.9, 1.75, 0.3, "ochre", 0.08)).join(cup(0.55, 0.6, 0.4, 0.5, 12, "part", "bay"), moved(0.05, 0.15, 0)).join(drum(0.13, 0.42, 6), moved(-0.7, -0.6, 0)).join(drum(0.13, 0.42, 6), moved(0.7, -0.6, 0)).join(lump(0.5, 0.3, 0.45, "part", 0.04), moved(0.0, -0.65, 0))
    ribs = Shape()
    for i in range(5):
        ribs.join(lump(0.14, 1.7, 0.4, "part"), moved(-0.7 + i * 0.3, 0, 0))
    ribs.join(log(1.7, 0.13, 6, "pipe"), moved(0.75, 0, 0.3)).join(lump(0.5, 0.6, 0.5, "part", 0.08), moved(1.15, -0.45, 0)).join(drum(0.2, 0.5, 8), moved(1.15, 0.4, 0))
    return ((2.6, left), (8.2, frame_piece), (14.4, plate), (20.0, port), (25.3, ribs))


SEQUENCE = (3, 0, 5, 1, 4, 2, 0, 3, 1, 2, 5, 4)


def flank_kits():
    shape = Shape()

    def fix(place, out, kind, wide, tall=1.0):
        out = Vector((*out, 0)).normalized()
        along = Vector((0, 0, 1)).cross(out)
        matrix = Matrix((along, Vector((0, 0, 1)), out)).transposed().to_4x4()
        shape.join(side_kit(kind, wide), Matrix.Translation(place) @ matrix @ scaled(y=tall))

    for start, way in ((76.0, -1), (-76.0, 1), (103.5, 1), (-103.5, -1)):
        for at_turn, piece in trench():
            angle = start + way * at_turn
            x, y = polar(WALL, angle)
            flip_it = scaled(x=-1 if (way > 0) else 1)
            fix_on = Vector((x, y, 0)).normalized()
            side_way = Vector((0, 0, 1)).cross(fix_on)
            shape.join(piece, Matrix.Translation((x, y, 0)) @ Matrix((side_way, Vector((0, 0, 1)), fix_on)).transposed().to_4x4() @ flip_it)
    for side in (1, -1):
        for i in range(10):
            y = 41.7 - i * 2.1
            x = edge_x(y) - 0.95 * 1.13
            fix((x * side, y, 0), (0.884 * side, 0.467), SEQUENCE[(i + (4 if side > 0 else 0)) % 12], 2.3, 1.05)
        for z in (-0.7, -0.3, 0.3, 0.7):
            shape.join(bar((3.5 * side, 42.9, z), (3.62 * side, 28.0, z), 0.1, "part"))
        fix((3.45 * side, 35.6, 0), (-side, 0), 0, 1.8, 0.95)
        fix((3.45 * side, 41.2, 0), (-side, 0), 4, 1.8, 0.95)
        fix((3.45 * side, 38.9, 0), (-side, 0), 2, 1.8, 0.95)
    return shape


def bumper():
    shape = Shape()
    shape.join(loft([[(x, y, z) for y, z in ((27.9, -0.8), (29.1, -0.8), (29.2, -0.6), (29.2, -0.1), (29.1, 0.05), (28.7, 0.3), (27.9, 0.3))] for x in (-3.0, 3.0)], "part", smooth=False))
    for x in (-2.4, 2.4):
        shape.join(lathe([(29.0, 0.28), (29.3, 0.28), (29.3, 0.17), (29.2, 0.0)], 9, "part"), moved(x, 0, -0.4))
    for x, wide in ((-1.6, 0.7), (-0.6, 0.5), (0.4, 0.9), (1.6, 0.6)):
        shape.join(lump(wide, 0.6, 0.3, "part", 0.06), moved(x, 28.4, 0.3))
    return shape


def pit_floor(polygon, height, deep, pieces):
    shape, floor = well(polygon, height, deep)
    level = lambda *_: floor
    middle = (sum(p[0] for p in polygon) / len(polygon), sum(p[1] for p in polygon) / len(polygon))
    for kind, spots, size, rise in pieces:
        if kind == "pipe":
            shape.join(run(spots, size, rise, level))
        elif kind == "box":
            shape.join(lump(size[0], size[1], rise, "part", 0.06), seat(*spots[0], size[2], level))
        elif kind == "drum":
            shape.join(cup(size, rise, size * 0.5, 0.15, 10), seat(*spots[0], 0, level))
        elif kind == "log":
            (x0, y0), (x1, y1) = spots
            shape.join(log(math.hypot(x1 - x0, y1 - y0), size, 9), seat((x0 + x1) / 2, (y0 + y1) / 2, math.degrees(math.atan2(-(x1 - x0), y1 - y0)), level, rise))
    return shape


def top_pits():
    height = lambda x, y: dome(math.hypot(x, y))
    p = lambda *points: pixels(points)
    port = pit_floor(PIT_PORT, height, 0.9, [
        ("pipe", p((500, 2575), (500, 2620), (545, 2680)), 0.13, 0.55), ("pipe", p((590, 2560), (610, 2600), (628, 2645)), 0.13, 0.6), ("pipe", p((548, 2705), (660, 2660), (795, 2605)), 0.1, 0.6),
        ("pipe", p((545, 2665), (670, 2612), (770, 2560)), 0.1, 0.5), ("pipe", p((580, 2690), (590, 2740), (640, 2730)), 0.12, 0.5), ("pipe", p((660, 2700), (672, 2670), (700, 2660)), 0.09, 0.4), ("pipe", p((520, 2570), (560, 2560), (580, 2600), (540, 2620)), 0.08, 0.45),
        ("log", p((570, 2655), (608, 2637)), 0.28, 0.3), ("box", p((620, 2720)), (1.6, 1.0, 20), 0.35), ("box", p((560, 2600)), (1.3, 1.2, 20), 0.3), ("box", p((665, 2600)), (1.4, 0.9, 25), 0.35), ("box", p((720, 2578)), (1.0, 0.9, 25), 0.45), ("drum", p((715, 2585)), 0.26, 0.6), ("drum", p((640, 2612)), 0.2, 0.5), ("box", p((700, 2650)), (0.8, 0.8, 30), 0.3), ("box", p((605, 2572)), (0.6, 0.6, 20), 0.5)])
    starboard = pit_floor(PIT_STARBOARD, height, 0.9, [
        ("box", p((2060, 2580)), (1.9, 1.6, -30), 0.5), ("drum", p((2100, 2620)), 0.38, 0.6), ("drum", p((2125, 2640)), 0.34, 0.55), ("drum", p((2052, 2612)), 0.3, 0.65), ("log", p((2110, 2570), (2200, 2590)), 0.24, 0.5), ("log", p((2130, 2590), (2220, 2605)), 0.16, 0.6),
        ("pipe", p((2150, 2560), (2175, 2520), (2190, 2560)), 0.09, 0.85), ("pipe", p((2085, 2705), (2095, 2655), (2125, 2680)), 0.09, 0.8), ("box", p((2185, 2640)), (1.8, 0.7, -25), 0.55), ("box", p((2235, 2555)), (0.8, 0.8, 0), 0.6), ("drum", p((2150, 2690)), 0.3, 0.7), ("box", p((2160, 2715)), (1.1, 0.8, -35), 0.4), ("box", p((2020, 2550)), (0.7, 0.9, -30), 0.7), ("pipe", p((2170, 2650), (2230, 2668)), 0.12, 0.6)])
    front = pit_floor(PIT_FRONT, height, 0.8, [
        ("box", p((1790, 1455)), (2.2, 1.3, -25), 0.4), ("box", p((1850, 1410)), (1.2, 1.2, -25), 0.75), ("drum", p((1860, 1398)), 0.28, 0.95), ("log", p((1740, 1480), (1830, 1520)), 0.2, 0.4), ("log", p((1735, 1500), (1820, 1538)), 0.14, 0.35), ("pipe", p((1750, 1420), (1800, 1430), (1860, 1470)), 0.12, 0.6), ("drum", p((1775, 1440)), 0.24, 0.6), ("box", p((1745, 1440)), (0.6, 0.9, -25), 0.5)])
    shape = port.join(starboard).join(front)
    shape.join(run(p((800, 2590), (775, 2520), (735, 2530)), 0.14, 0.05)).join(run(p((800, 2590), (920, 2505), (1070, 2400)), 0.08, 0.0))
    shape.join(run(p((1555, 1372), (1680, 1372), (1760, 1420), (1870, 1470), (2030, 1558), (2300, 1280)), 0.13, 0.05))
    shape.join(run(p((1905, 1410), (1955, 1335), (1985, 1345), (2090, 1190), (2225, 1300)), 0.08, 0.04)).join(run(p((1870, 1490), (2025, 1440), (2030, 1490), (2060, 1450)), 0.08, 0.04))
    for px, py, w, h, rise, turn in ((2025, 1310, 0.9, 1.0, 0.4, -35), (2065, 1435, 0.7, 0.8, 0.35, -35), (1985, 1385, 0.6, 0.5, 0.25, -35), (900, 2430, 0.5, 0.35, 0.2, 10), (295, 2690, 0.9, 1.8, 0.35, 15), (2175, 2500, 0.9, 0.5, 0.2, 0)):
        put(shape, lump(w, h, rise, "part", 0.06), px, py, turn)
    for i in range(4):
        put(shape, log(0.9, 0.18, 7), 288 + i * 7, 2655 + i * 24, 80, 0.35)
    shape.join(run(p((335, 2700), (360, 2720), (375, 2755), (480, 2700)), 0.12, 0.04)).join(run(p((2235, 2650), (2320, 2690)), 0.1, 0.04)).join(run(p((2180, 2690), (2240, 2712), (2250, 2745), (2375, 2820)), 0.11, 0.04))
    return shape


def ring_plate(belly=False):
    lift = 5.375 * TALL
    window = [(math.sin(math.tau * i / 24) * 2.56, 2.95 + math.cos(math.tau * i / 24) * 2.56) for i in range(24)]
    height = lambda x, y: lift - 0.0013 * (x * x + y * y)
    outline = [polar(6.27, 9 * i) for i in range(40)]
    shape = shell(outline, [window], height, "hull", [polar(4.6, 24 * i) for i in range(15)])
    side = [(p[0], p[1], height(*p)) for p in outline + outline[:1]]
    low = [(x * RING / 6.27, y * RING / 6.27, lift - 0.4) for x, y, _ in side]
    base = [(x, y, lift - 1.05) for x, y, _ in low]
    shape.join(ribbon(side, low, "hull")).join(ribbon(low, base, "hull" if belly else "steel"))
    rim_high = [(x, y, height(x, y)) for x, y in window + window[:1]]
    aim = (0, 2.95, lift)
    shape.join(ribbon(rim_high, [(x, y, lift - 1.5) for x, y, _ in rim_high], "machine", aim))
    floor = [(x, y, lift - 1.5) for x, y in window]
    shape.add(floor, facing(floor, [tuple(range(24))], (0, 0, 90)), "black", False)
    place = moved(0, 2.95, lift - 0.03)
    shape.join(can([(-0.05, 2.72), (0.07, 2.70), (0.07, 2.42), (-0.2, 2.42)], 24, "part"), place)
    shape.join(can([(-0.35, 1.45), (0.0, 1.45), (0.0, 1.22), (-0.35, 1.22)], 20, "steel"), place)
    for i in range(10):
        shape.join(lump(0.18, 1.15, -0.02, "steel", 0, 0.2), place @ turned(36 * i + 18, "Z") @ moved(0, 1.95, 0))
    return shape.join(ring_works(height, lift, 0.2 if belly else 0.55))


def ring_works(height, lift, rise):
    shape = Shape()
    level = height
    wedge = [(-1.0, 0.55, lift + 0.05), (1.0, 0.55, lift + 0.05), (0.75, -2.5, lift + rise), (-0.75, -2.5, lift + rise)]
    foot = [(-1.45, 0.45, lift - 0.1), (1.45, 0.45, lift - 0.1), (1.0, -3.0, lift - 0.1), (-1.0, -3.0, lift - 0.1)]
    corners = wedge + foot
    shape.add(corners, facing(corners, [(0, 1, 2, 3)], (0, 0, 90)) + facing(corners, [(1, 5, 6, 2)], (90, 0, 5)) + facing(corners, [(0, 3, 7, 4)], (-90, 0, 5)) + facing(corners, [(2, 6, 7, 3)], (0, -90, 5)) + facing(corners, [(0, 4, 5, 1)], (0, 90, 5)), "hull", False)
    trapezoid = [(-2.15, 0.35), (-2.9, -2.6), (-1.9, -3.65), (1.9, -3.65), (2.9, -2.6), (2.15, 0.35)]
    for a, b in zip(trapezoid, trapezoid[1:]):
        shape.join(bar((*a, level(*a) + 0.03), (*b, level(*b) + 0.03), 0.13, "part"))

    def set_on(piece, x, y, turn=0.0, up=0.0):
        shape.join(piece, seat(x, y, turn, level, up))

    for side in (1, -1):
        set_on(log(1.5, 0.13, 7), 2.15 * side, -0.4, 13 * side, 0.15)
        set_on(log(1.1, 0.19, 8), 2.4 * side, -1.6, 13 * side, 0.15)
        set_on(lump(0.5, 1.0, 0.22, "part", 0.05), 2.2 * side, -2.2, 13 * side)
        set_on(can([(-0.1, 0.2), (0.12, 0.2), (0.2, 0.08), (0.2, 0.0)], 8), 1.5 * side, -1.5)
        set_on(lump(0.3, 0.7, 0.24, "part", 0.05), 1.4 * side, -2.8)
        set_on(log(0.8, 0.1, 6), 0.85 * side, -3.35, 90, 0.1)
        for k in (0.25, 0.75):
            set_on(log(1.1, 0.18, 8), k * side, -4.3, 0, 0.14)
        set_on(log(0.7, 0.13, 7), 1.2 * side, -4.75, 90, 0.1)
    set_on(lump(1.25, 1.1, 0.12, "part", 0.04), 0.05, -5.45)
    for i in range(6):
        set_on(lump(0.95, 0.08, 0.2, "machine"), 0.05, -5.1 - i * 0.14)
    set_on(can([(-0.1, 0.42), (0.08, 0.42), (0.08, 0.3), (0.16, 0.28), (0.16, 0.0)], 12), 4.6, -2.0)
    for x, y, wide, long, turn in ((4.45, 2.75, 0.75, 0.42, 0), (5.1, 2.6, 0.8, 0.25, 0), (-3.7, 2.9, 1.7, 0.35, 8), (-4.8, -1.3, 0.7, 0.9, 35), (-3.6, 1.95, 0.45, 0.4, 0), (4.4, 0.4, 0.4, 0.4, 30), (5.2, -1.3, 0.45, 0.6, 30), (3.0, -0.9, 0.4, 1.2, 15), (-3.3, -1.0, 0.5, 0.8, -15)):
        set_on(lump(wide, long, 0.12, "part", 0.03), x, y, turn)
    for i in range(20):
        x, y = polar(6.42, i * 18 + 6)
        shape.join(lump(0.4, 0.12, 0.0, "part", 0, 0.3), moved(x, y, lift - 0.12) @ turned(-(i * 18 + 6), "Z"))
    return shape


def tube_arm():
    sides = 28
    start, stop = Vector((8.9, 6.55, 2.85)), ELBOW
    way = (stop - start).normalized()
    bisect = (way + Vector((0, 1, 0)).normalized()).normalized()
    level = Vector((way.x, way.y, 0)).normalized()
    across = level.cross(Vector((0, 0, 1)))
    slant = (Vector((-level.x, -level.y, 0)) * 0.62 + Vector((0, 0, 1)) * 0.78).normalized()
    shape = Shape()
    rows = []
    long = (stop - start).length
    for k in (0.0, 0.37, 0.53, 0.69, 0.85, 1.0):
        centre = start.lerp(stop, k)
        radius = 3.0 + 0.5 * k
        normal = slant if k == 0 else bisect if k == 1 else way
        ring = []
        for i in range(sides):
            a = math.tau * i / sides
            offset = across * math.sin(a) * radius + Vector((0, 0, 1)) * math.cos(a) * radius
            slip = -offset.dot(normal) / way.dot(normal)
            ring.append(centre + offset + way * slip)
        rows.append(ring)
    corners = [p for ring in rows for p in ring]
    along = lambda v: ((corners[v] - start).dot(way) + 0.5) / TUBE[1]
    faces, uv = [], []
    for r in range(len(rows) - 1):
        for i in range(sides):
            j = (i + 1) % sides
            face = (r * sides + i, (r + 1) * sides + i, (r + 1) * sides + j, r * sides + j)
            faces.append(face)
            uv.append(tuple(((i + (k > 1)) / sides, max(0.0, along(v))) for k, v in enumerate(face)))
    a, b, c = (corners[v] for v in faces[sides * 2][:3])
    middle = (a + c) / 2
    if (b - a).cross(c - a).dot(middle - start - way * (middle - start).dot(way)) < 0:
        faces, uv = [f[::-1] for f in faces], [u[::-1] for u in uv]
    shape.add(corners, faces, "tube", True, uv)
    cap = rows[0]
    shape.add(cap, facing(cap, [tuple(range(sides))], start + slant * 50), "part", False)
    side = across
    up = slant.cross(side)
    frame_of = lambda x, y, z=0.0: Matrix.Translation(start + side * x + up * y + slant * z) @ Matrix((side, up, slant)).transposed().to_4x4()
    if frame_of(0, 0).to_3x3().determinant() < 0:
        side = -side
    lip = [start + (p - start) * 1.0 for p in cap] + [cap[0]]
    for a, b in zip(lip, lip[1:]):
        if (a + b).z / 2 > start.z - 0.5:
            shape.join(bar(a, b, 0.14, "part"))
    good = [p for p in ((-1.2, 1.3, 0.5, 2.2), (-0.4, 1.2, 0.45, 2.4), (0.5, 1.3, 0.6, 2.2), (1.3, 1.2, 0.4, 1.6))]
    base = Matrix((side, slant.cross(side), slant)).transposed().to_4x4()
    if (Matrix.Translation(start) @ base @ Vector((0, 1, 0)) - start).z < 0:
        base = base @ turned(180, "Z")
    here = Matrix.Translation(start) @ base
    for x, y, wide, tall in good:
        shape.join(lump(wide, tall, 0.22, "part", 0.05), here @ moved(x, y, 0))
    for y in (0.6, 1.2, 1.8):
        shape.join(log(2.8, 0.09, 6), here @ moved(0, y, 0.3) @ turned(90, "Z"))
    for x, y in ((-1.7, 1.6), (1.8, 1.6), (0.0, 2.6), (-0.9, 0.4)):
        shape.join(cup(0.24, 0.35, 0.12, 0.1, 8), here @ moved(x, y, 0))
    ridge = Matrix((-across, way, (-across).cross(way))).transposed().to_4x4()
    for i in range(16):
        k = 0.24 + i * 0.045
        centre = start.lerp(stop, k)
        radius = 3.0 + 0.5 * k
        place = Matrix.Translation(centre) @ ridge @ moved(0, 0, radius * (1 if ridge.col[2].z > 0 else -1))
        kind = (0, 2, 1, 0, 1, 3)[i % 6]
        if kind == 0:
            shape.join(lump(0.45, 0.6, 0.16, "part", 0.05), place)
        elif kind == 1:
            shape.join(drum(0.2, 0.24, 7), place @ moved(0.1, 0, 0)).join(lump(0.2, 0.5, 0.14), place @ moved(-0.22, 0, 0))
        elif kind == 2:
            shape.join(log(0.6, 0.13, 7), place @ moved(0.12, 0, 0.1)).join(log(0.6, 0.09, 6), place @ moved(-0.16, 0, 0.08))
        else:
            shape.join(lump(0.7, 0.3, 0.2, "part", 0.04), place)
    return shape


NOSE = (17.8, 21.7, 25.45)
CONE = (3.46, 1.98)


def cockpit():
    shape = Shape()
    x0, z0 = COCKPIT
    at_axis = moved(x0, 0, z0)
    sides = 32
    long = (TUBE[0] - 10.5, TUBE[1] - 10.5)
    rows = []
    way = (ELBOW - Vector((8.9, 6.55, 2.85))).normalized()
    bisect = (way + Vector((0, 1, 0))).normalized()
    first = []
    for i in range(sides):
        a = math.tau * i / sides
        offset = Vector((math.sin(a) * 3.5, 0, math.cos(a) * 3.5))
        first.append(ELBOW + offset + Vector((0, -offset.dot(bisect) / bisect.y, 0)))
    profile = [(17.6, 3.5), (20.8, 3.5), (21.7, 3.46)]
    corners = first + [Vector((x0 + math.sin(math.tau * i / sides) * r, y, z0 + math.cos(math.tau * i / sides) * r)) for y, r in profile for i in range(sides)]
    faces, uv = [], []
    for r in range(len(profile)):
        for i in range(sides):
            j = (i + 1) % sides
            face = (r * sides + i, r * sides + j, (r + 1) * sides + j, (r + 1) * sides + i)
            faces.append(face)
            uv.append(tuple(((i + (k in (1, 2))) / sides, (corners[v].y - long[0]) / (long[1] - long[0])) for k, v in enumerate(face)))
    shape.add(corners, faces, "tube", True, uv)

    def cone(angle, y, grow=0.0):
        k = (y - NOSE[1]) / (NOSE[2] - NOSE[1])
        r = CONE[0] + (CONE[1] - CONE[0]) * k + grow
        a = math.radians(angle)
        return Vector((x0 + math.sin(a) * r, y, z0 + math.cos(a) * r))

    def skin_patch(a0, a1, y0, y1, material="tube", step=6, grow=0.0):
        count = max(1, round(abs(a1 - a0) / step))
        angles = [a0 + (a1 - a0) * i / count for i in range(count + 1)]
        points = [cone(a, y, grow) for y in (y0, y1) for a in angles]
        n = count + 1
        quads = [(i, i + 1, n + i + 1, n + i) for i in range(count)]
        spots = [((a % 360 if a1 <= 360 else a) / 360, (y - long[0]) / (long[1] - long[0])) for y in (y0, y1) for a in angles]
        middle = (x0, (y0 + y1) / 2, z0)
        turnedquads = [q[::-1] if f == q else q for q, f in zip(quads, facing(points, quads, middle))]
        shape.add(points, turnedquads, material, True, [tuple(spots[v] for v in q) for q in turnedquads])
        inner = [cone(a, y, grow - 0.1) for y in (y0, y1) for a in angles]
        shape.add(inner, facing(inner, quads, middle), "cabin", True)

    sill = 23.0
    skin_patch(98, 262, NOSE[1], NOSE[2])
    skin_patch(-98, 98, NOSE[1], sill)
    lip = [cone(-98 + 14 * i, sill) for i in range(15)]
    shape.join(ribbon(lip, [cone(-98 + 14 * i, sill, -0.12) for i in range(15)], "cream", (x0, 60, z0)))
    for a in (-98, -57, -20, 20, 57, 98):
        half = 2.3
        pieces = [cone(a - half, sill), cone(a + half, sill), cone(a + half * 1.35, NOSE[2]), cone(a - half * 1.35, NOSE[2])]
        lower = [p + (Vector((x0, p.y, z0)) - p).normalized() * 0.16 for p in pieces]
        raised = [p + (p - Vector((x0, p.y, z0))).normalized() * 0.03 for p in pieces]
        shape.join(loft([lower, raised], "cream", smooth=False))
    for a, b in ((-98, -57), (-57, -20), (-20, 20), (20, 57), (57, 98)):
        count = 4
        angles = [a + (b - a) * i / count for i in range(count + 1)]
        points = [cone(t, y, -0.05) for y in (sill, NOSE[2]) for t in angles]
        shape.add(points, [q[::-1] if f == q else q for q, f in zip([(i, i + 1, count + 2 + i, count + 1 + i) for i in range(count)], facing(points, [(i, i + 1, count + 2 + i, count + 1 + i) for i in range(count)], (x0, 24, z0)))], "glass")
    front = NOSE[2]
    shape.join(lathe([(front - 0.18, 2.02), (front + 0.1, 2.02), (front + 0.12, 1.72), (front - 0.1, 1.72)], 28, "cream"), at_axis)
    shape.join(lathe([(front - 0.05, 0.86), (front - 0.05, 1.12), (front + 0.12, 1.10), (front + 0.12, 0.88), (front - 0.05, 0.86)], 18, "cream"), at_axis)
    for i in range(8):
        a = math.radians(45 * i + 22.5)
        spot = lambda r, y: Vector((x0 + math.sin(a) * r, y, z0 + math.cos(a) * r))
        shape.join(bar(spot(1.05, front + 0.03), spot(1.78, front + 0.03), 0.17, "cream"))
    solid = [Vector((x0 + math.sin(math.radians(t)) * r, front + 0.05, z0 + math.cos(math.radians(t)) * r)) for r in (1.08, 1.76) for t in (112.5, 135, 157.5, 180, 202.5, 225, 247.5)]
    shape.add(solid, facing(solid, [(i, i + 1, 8 + i, 7 + i) for i in range(6)], (x0, 90, z0)), "cream", False)
    shape.join(disc(front, 1.75, 32, "glass"), at_axis)
    return shape.join(cabin()).join(cockpit_works())


def cabin():
    x0, z0 = COCKPIT
    shape = Shape()
    shape.join(disc(21.8, 3.36, 24, "cabin"), moved(x0, 0, z0))
    floor = [(x0 - 3.0, 21.8, z0 - 1.45), (x0 + 3.0, 21.8, z0 - 1.45), (x0 + 1.5, 25.3, z0 - 1.3), (x0 - 1.5, 25.3, z0 - 1.3)]
    shape.add(floor, facing(floor, [(0, 1, 2, 3)], (x0, 23, 90)), "cabin", False)
    door = Shape().join(lump(1.3, 2.2, 0.12, "steel", 0.1), turned(90, "X"))
    shape.join(door, moved(x0, 21.8, z0 - 0.3) @ scaled(y=-1))
    for side in (1, -1):
        for i in range(4):
            for k in range(2):
                shape.join(lathe([(21.8, 0.12), (21.92, 0.12), (21.92, 0.0)], 4, "part"), moved(x0 + side * (1.05 + i * 0.32), 0, z0 + 1.1 - k * 0.5 + (0 if i < 3 else -0.2)))
        chair = moved(x0 + 0.85 * side, 23.1, z0 - 1.4)
        shape.join(lump(0.75, 0.75, 0.5, "seat", 0.05), chair).join(lump(0.7, 0.2, 1.65, "seat", 0.05), chair @ moved(0, -0.35, 0)).join(lump(0.42, 0.18, 1.95, "seat", 0.04), chair @ moved(0, -0.35, 0))
    return shape.join(lump(2.7, 0.6, 0.75, "seat", 0.1), moved(x0, 24.6, z0 - 1.35)).join(lump(0.6, 1.2, 0.6, "seat", 0.05), moved(x0, 23.6, z0 - 1.35))


def cockpit_works():
    x0, z0 = COCKPIT
    shape = Shape()

    def set_on(piece, angle, y, lift=0.0, radius=3.5):
        shape.join(piece, moved(x0, y, z0) @ turned(angle, "Y") @ moved(0, 0, radius + lift))

    set_on(drum(0.27, 0.22, 9), 4, 21.0)
    set_on(cup(0.32, 0.25, 0.18, 0.1, 9), 2, 18.8)
    set_on(lump(0.7, 0.8, 0.2, "part", 0.05), 1, 18.1)
    set_on(lump(0.6, 0.6, 0.26, "part", 0.05), 2, 17.4)
    for a, y0, y1 in ((-4, 17.2, 19.2), (11, 17.2, 19.0)):
        set_on(log(y1 - y0, 0.08, 6), a, (y0 + y1) / 2, 0.06)
    set_on(log(1.2, 0.07, 6), -5, 20.3, 0.06)
    for a in (62, 75, -80):
        set_on(drum(0.13, 0.2, 7), a, 19.2)
    return shape


def dish():
    way = Vector((0.12, 0.94, 0.30)).normalized()
    shape = Shape()
    spin = way.to_track_quat("Y", "Z").to_matrix().to_4x4()
    place = Matrix.Translation(DISH) @ spin
    reach = DISH_REACH
    bowl = [(-0.95 + 0.95 * (r / reach) ** 2, r) for r in (0.5, 1.4, 2.5, reach)]
    shape.join(lathe(bowl[::-1] + [(-0.96, 0.0)], 28, "saucer"), place)
    back = [(y - 0.1, r) for y, r in bowl]
    shape.join(lathe([(-1.35, 0.0), (-1.35, 0.75), (-1.02, 0.95)] + back[1:] + [(0.0, reach)], 28, "saucer"), place)
    for i in range(24):
        a = math.tau * i / 24
        spokes = [Vector((math.sin(a) * r, y + 0.03, math.cos(a) * r)) for y, r in (bowl[1], bowl[2], bowl[3])]
        wide = 0.10 if i % 2 else 0.2
        for p, q in zip(spokes, spokes[1:]):
            shape.join(bar(place @ p, place @ q, wide * 0.6, "part"))
    shape.join(lathe([(-0.95, 0.62), (-0.7, 0.6), (-0.35, 0.42), (-0.2, 0.2), (-0.15, 0.0)], 14, "part"), place)
    foot = Vector((-12.1, 14.5, dome(18.9)))
    ground = seat(-12.1, 14.5, 0, lambda x, y: dome(math.hypot(x, y)))
    shape.join(can([(-0.5, 2.0), (0.55, 2.0), (0.65, 1.9), (0.65, 1.7), (0.3, 1.66)], 28, "part"), ground)
    shape.join(can([(0.31, 1.7), (0.31, 0.0)], 28, "machine"), ground)
    shape.join(can([(0.3, 1.4), (0.45, 1.4), (0.45, 1.22), (0.3, 1.22)], 20, "part"), ground)
    hub = place @ Vector((0, -1.3, 0))
    for side in (1, -1):
        base = ground @ Vector((0.62 * side, 0.1, 0.35))
        shape.join(bar(base, hub + Vector((0.55 * side, 0.1, 0.0)), 0.42, "part", 4, 0.3))
        shape.join(bar(ground @ Vector((0.75 * side, -0.9, 0.35)), hub + Vector((0.5 * side, 0, -0.3)), 0.2, "pipe", 6))
        shape.join(lump(0.6, 0.9, 0.85, "part", 0.1), ground @ moved(0.85 * side, -0.1, 0.3))
    shape.join(bar(hub + Vector((-0.8, 0, 0)), hub + Vector((0.8, 0, 0)), 0.6, "part", 10))
    shape.join(lump(0.8, 0.9, 1.3, "part", 0.15), ground @ moved(0, -0.4, 0.3)).join(bar(ground @ Vector((0, -0.3, 1.2)), hub, 0.4, "machine", 8))
    for i in range(6):
        shape.join(lump(0.2, 0.55, 0.6, "part", 0.03), ground @ turned(60 * i + 20, "Z") @ moved(0, 1.3, 0.2))
    return shape


GEAR_REAR = [(5.6, -5.2), (11.4, -5.4), (13.7, -7.2), (13.7, -17.6), (11.8, -20.0), (6.6, -22.0), (0.0, -22.6)]
GEAR_SIDE = [(5.0, 8.0), (9.4, 6.2), (12.3, 13.4), (10.6, 16.0), (5.2, 18.2)]


def tray(polygon, top, slope=0.9, closed=True):
    middle = Vector((sum(p[0] for p in polygon) / len(polygon), sum(p[1] for p in polygon) / len(polygon)))
    high = []
    for x, y in polygon:
        away = (Vector((x, y)) - middle)
        spot = middle + away * (1 - slope / away.length)
        high.append((spot.x, spot.y, top(spot.x, spot.y)))
    low = [(x, y, dome(math.hypot(x, y)) - 0.15) for x, y in polygon]
    shape = Shape()
    count = len(polygon)
    corners = high + low
    inside_point = Vector((middle.x, middle.y, high[0][2] - 2))
    strips = [(i, (i + 1) % count, count + (i + 1) % count, count + i) for i in range(count)]
    faces = facing(corners, [tuple(range(count))], (middle.x, middle.y, 90))
    faces += [f[::-1] for f in facing(corners, strips, inside_point)]
    return shape.add(corners, faces, "hull", False)


def belly_works():
    shape = Shape()
    flat = lambda x, y: 5.6 + (y + 6) * 0.055
    rear = GEAR_REAR + [(-x, y) for x, y in GEAR_REAR[-2::-1]]
    shape.join(tray(rear, flat, 0.8))

    def set_on(piece, x, y, turn=0.0, lift=0.0, surface=flat):
        shape.join(piece, seat(x, y, turn, surface, lift))

    for side in (1, -1):
        set_on(lump(3.6, 9.2, 0.1, "hull", 0.05), 10.0 * side, -12.6)
        for x in (8.35, 11.65):
            set_on(lump(0.14, 8.8, 0.2, "part"), x * side, -12.6)
        for y in (-8.3, -16.9):
            set_on(lump(3.2, 0.14, 0.2, "part"), 10.0 * side, y)
        set_on(lump(0.5, 0.9, 0.26, "part", 0.05), 9.2 * side, -10.0)
        for i in range(5):
            set_on(log(1.8, 0.13, 6), (2.3 + i * 0.36) * side, -19.6, 0, 0.08)
        set_on(lump(2.2, 2.3, 0.05, "machine"), 3.0 * side, -19.6)
        set_on(log(3.6, 0.09, 6), 5.6 * side, -9.6, 0, 0.05)
        set_on(lump(1.0, 0.7, 0.14, "part", 0.04), 5.4 * side, -14.0)
        shape.join(tray([(x * side, y) for x, y in GEAR_SIDE], lambda x, y: 5.35 - (y - 8) * 0.075, 0.85))
        gear = lambda x, y: 5.35 - (y - 8) * 0.075
        set_on(lump(2.0, 3.6, 0.12, "hull", 0.05), 8.4 * side, 11.4, -14 * side, 0, gear)
        set_on(lump(1.5, 3.1, 0.2, "part", 0.05), 8.4 * side, 11.4, -14 * side, 0, gear)
        set_on(lump(0.8, 0.5, 0.2, "part", 0.03), 6.8 * side, 15.2, 0, 0, gear)
        for i in range(3):
            shape.join(run([((8.6 - i * 0.4) * side, 31.6), ((9.2 - i * 0.4) * side, 26.0)], 0.09, 0.03))
        shape.join(run([(10.6 * side, 25.2), (9.8 * side, 24.0)], 0.1, 0.03)).join(run([(12.0 * side, 27.9), (12.6 * side, 30.6), (8.6 * side, 39.0)], 0.11, 0.03))
        shape.join(run([(7.2 * side, 34.6), (4.8 * side, 38.6)], 0.12, 0.05))
        set_on(drum(0.3, 0.2, 9), 4.8 * side, 38.7, 0, 0, skin)
        set_on(lump(1.1, 3.6, 0.18, "part", 0.05), 4.2 * side, 28.6, 0, 0, skin)
        set_on(lump(1.0, 1.3, 0.3, "part", 0.08), 6.0 * side, 25.6, 0, 0, skin)
        for y, x in ((24.8, 15.2), (23.0, 16.2), (21.4, 17.0)):
            set_on(lump(1.0, 1.2, 0.35, "part", 0.08), x * side, y, -28 * side, 0, skin)
            set_on(log(1.3, 0.2, 7), (x + 0.4) * side, y - 0.6, -28 * side, 0.35, skin)
    centre = [[(x, y, flat(0, y) + z) for x, z in ((-w, -0.1), (-w, h * 0.5), (-w * 0.6, h), (w * 0.6, h), (w, h * 0.5), (w, -0.1))] for y, w, h in ((-9.0, 1.9, 0.5), (-10.2, 2.0, 0.7), (-13.6, 1.3, 0.55), (-15.4, 0.9, 0.4))]
    shape.join(loft(centre, "hull", smooth=False))
    set_on(lump(1.8, 1.7, 0.45, "part", 0.08), 0.0, -7.7)
    for x in (-0.55, 0.0, 0.55):
        set_on(log(1.5, 0.15, 7), x, -7.6, 0, 0.5)
    set_on(cup(0.45, 0.85, 0.3, 0.12, 12), 0.0, -11.2)
    for x in (-0.95, 0.95):
        for y in (-10.4, -12.2):
            set_on(lump(0.35, 0.7, 0.7, "part", 0.06), x, y)
    set_on(log(3.0, 0.14, 7), 0.25, -16.3, 0, 0.18)
    set_on(log(3.0, 0.14, 7), -0.25, -16.3, 0, 0.18)
    set_on(lump(1.8, 1.8, 0.35, "part", 0.08), 0.0, -18.4)
    set_on(lump(1.5, 2.6, 0.3, "hull", 0.06), 0.0, -20.8)
    box = [[(x, y, spine(0, y) + z) for x, z in ((-w, -0.1), (-w, h * 0.6), (-w + 0.3, h), (w - 0.3, h), (w, h * 0.6), (w, -0.1))] for y, w, h in ((12.6, 1.55, 0.12), (13.2, 1.65, 0.45), (21.6, 1.65, 1.0), (22.8, 1.2, 0.25))]
    shape.join(loft(box, "hull", smooth=False))
    lid = lambda x, y: spine(0, y) + 0.45 + (y - 13.2) * 0.55 / 8.4
    set_on(lump(1.7, 5.8, 0.07, "bay", 0.03), 0.0, 17.0, 0, 0, lid)
    for x in (-0.9, 0.9):
        set_on(lump(0.12, 6.0, 0.14, "part"), x, 17.0, 0, 0, lid)
    set_on(lump(1.9, 1.2, 0.18, "part", 0.05), 0.0, 20.7, 0, 0, lid)
    for x in (-0.5, 0.5):
        for y in (20.4, 21.0):
            set_on(drum(0.16, 0.3, 7), x, y, 0, 0, lid)
    set_on(lump(0.8, 0.8, 0.25, "part", 0.05), 0.0, 15.0, 0, 0, lid)
    set_on(cup(0.42, 0.35, 0.3, 0.15, 10), 0.0, 23.6, 0, 0, spine)
    set_on(lump(1.2, 5.0, 0.12, "part", 0.05), 0.0, 27.4, 0, 0, spine)
    set_on(lump(0.35, 4.0, 0.2, "machine"), 0.0, 27.4, 0, 0, spine)
    for x in (-1.3, 1.3):
        set_on(log(3.4, 0.16, 8), x, 25.8, 0, 0.12, spine)
    for x, y, wide, long, rise in ((-0.9, 10.6, 1.2, 1.4, 0.3), (0.8, 10.8, 1.3, 1.7, 0.35), (0.0, 8.7, 1.6, 0.8, 0.4), (0.3, 9.6, 0.5, 0.6, 0.5)):
        set_on(lump(wide, long, rise, "part", 0.06), x, y, 0, 0, spine)
    for side in (1, -1):
        for x, y in ((3.4, 8.0),):
            set_on(lump(0.8, 1.5, 0.45, "part", 0.1), x * side, y, 0, 0, spine)
            set_on(cup(0.36, 0.7, 0.2, 0.12, 10), x * side, y, 0, 0, spine)
        set_on(drum(0.3, 0.12, 9), 9.2 * side, 0.6, 0, 0, deck)
        set_on(drum(0.3, 0.12, 9), 9.2 * side, -0.6, 0, 0, deck)
        for along, wide, long in ((12.6, 1.2, 1.8), (14.3, 0.9, 1.1), (18.6, 1.6, 1.3), (22.0, 0.7, 2.6)):
            set_on(lump(wide, long, 0.16, "part", 0.04), along * side, 0.0, 0, 0, deck)
        for k in (-0.4, 0.4):
            set_on(log(2.4, 0.12, 6), 16.5 * side, k, 90, 0.08, deck)
        for k in (1.35, -1.35):
            shape.join(bar((side * 8.0, k, deck(8, 0) + 0.02), (side * 21.6, k, deck(21.6, 0) + 0.02), 0.12, "part"))
    return shape


def belly_stern():
    shape = Shape()
    half = Shape()
    for angle in (142, 149.2, 156.6, 164, 171.3):
        for turn in (0.0,):
            x0, y0 = polar(25.2, 360 - angle)
            x1, y1 = polar(27.7, 360 - angle)
            back = lambda x, y: (1362 + x / DOT - (y / DOT) * 0.0042, 2233 - y / DOT)
            half.join(strut(back(x0, y0), back(x1, y1)))
    path = [polar(24.0, a) for a in range(-139, -166, -5)]
    half.join(run(path, 0.16, 0.02))
    for i, angle in enumerate(range(163, 179, 3)):
        x, y = polar(24.1, 360 - angle)
        place = seat(x, y, angle)
        if i % 3 == 0:
            half.join(cup(0.5, 0.5, 0.3, 0.2, 10), place).join(log(1.2, 0.14, 6), place @ moved(0.3, 0.7, 0.2) @ turned(90, "Z"))
        elif i % 3 == 1:
            half.join(lump(1.0, 1.4, 0.4, "part", 0.08), place).join(log(1.5, 0.2, 7), place @ moved(0.2, 0, 0.45))
        else:
            half.join(log(1.4, 0.3, 9), place @ moved(0, 0.4, 0.25) @ turned(60, "Z")).join(drum(0.32, 0.6, 9), place @ moved(-0.1, -0.5, 0))
    shape.join(both(half))
    for piece, y in ((lump(1.9, 2.4, 0.35, "part", 0.1), -24.3), (cup(0.6, 0.6, 0.4, 0.2, 12), -26.3), (lump(0.9, 1.0, 0.4, "part", 0.1), -27.0)):
        shape.join(piece, seat(0, y))
    for x in (-0.45, 0.45):
        shape.join(log(1.6, 0.16, 7), seat(x, -24.4, 0, skin, 0.42))
    return shape


def low_pit():
    height = lambda x, y: dome(math.hypot(x, y))
    return pit_floor(PIT_BELLY, height, 0.9, [
        ("pipe", [(13.6, 12.8), (14.4, 10.6), (16.2, 9.0)], 0.13, 0.6), ("pipe", [(14.2, 13.1), (15.0, 11.2), (17.0, 9.6)], 0.11, 0.5), ("pipe", [(13.5, 10.6), (14.9, 11.8), (16.4, 12.0)], 0.1, 0.7),
        ("box", [(15.6, 11.8)], (1.4, 1.2, 30), 0.4), ("box", [(14.6, 9.4)], (1.3, 1.0, 40), 0.45), ("drum", [(16.4, 10.6)], 0.34, 0.6), ("drum", [(13.7, 11.4)], 0.28, 0.5), ("log", [(15.2, 8.4), (16.8, 9.4)], 0.2, 0.4)])


def belly_ring():
    return ring_plate(True)


MOUNT = 0.48


def turret():
    shape = Shape()
    base = 5.375 * TALL - 0.35
    place = moved(MOUNT, 2.95, base)
    shape.join(can([(-0.25, 0.95), (0.35, 0.92), (0.45, 0.8), (0.45, 0.0)], 18, "part"), place)
    for side in (1, -1):
        cheek = [(-0.75, 0.3), (0.95, 0.3), (0.85, 1.1), (0.35, 1.62), (-0.35, 1.62), (-0.75, 1.0)]
        rows = [[(x * side, y, z) for y, z in cheek] for x in (0.42, 0.6)]
        shape.join(loft(rows, "part", smooth=False), place)
        shape.join(log(1.5, 0.2, 9), place @ moved(0.78 * side, -0.35, 0.75)).join(log(0.35, 0.25, 9), place @ moved(0.78 * side, 0.15, 0.75))
        shape.join(bar((0.3 * side, -1.0, 0.35), (0.45 * side, -0.3, 1.1), 0.16, "part"), place)
    shape.join(lump(1.5, 0.35, 0.75, "part", 0.06), place @ moved(0, -0.95, 0)).join(log(1.5, 0.3, 10), place @ moved(0, -0.05, 1.15) @ turned(90, "Z"))
    for i in range(3):
        shape.join(lump(0.18, 0.3, 0.9, "machine"), place @ moved(-0.4 + i * 0.4, -0.95, 0))
    return shape


BARREL = [(3.2, 0.0), (3.2, 0.23), (4.7, 0.25), (5.1, 0.25), (5.12, 0.19), (8.7, 0.125), (8.72, 0.17), (8.97, 0.11), (9.85, 0.105), (9.9, 0.17), (10.35, 0.19), (10.35, 0.1), (10.1, 0.0)]


def guns(height, sign):
    shape = Shape()
    for x in (-0.38, 1.34):
        for z in (0.27, -0.27):
            shape.join(lathe(BARREL, 9, "part"), moved(x, 0, height + z))
        shape.join(brick(0.62, 1.5, 0.52, "part", 0.08, 0.52), moved(x, 3.5, height))
        shape.join(brick(0.3, 0.22, 0.36, "part", 0.02, 0.36), moved(x, 5.7, height))
    shape.join(log(2.0, 0.24, 10), moved(MOUNT, 3.15, height) @ turned(90, "Z"))
    return shape


def triples(spots, least):
    pieces = [(spots[0], b, c) for b, c in zip(spots[1:], spots[2:])]
    for a, b, c in pieces:
        long = max((a - b).length, (b - c).length, (c - a).length)
        steps = max(least, 1 if long < 0.8 else 2 if long < 2 else 4 if long < 6 else 7)
        for i in range(steps):
            for j in range(steps - i):
                u, v = (i + 0.33) / steps, (j + 0.33) / steps
                yield a + (b - a) * u + (c - a) * v
        for p in (a, b, c):
            yield p.lerp((a + b + c) / 3, 0.12)


def visible(shape):
    tree = BVHTree.FromPolygons(shape.corners, [face for face, material, _, _ in shape.faces if material != "glass"])
    kept = []
    for entry in shape.faces:
        spots = [shape.corners[v] for v in entry[0]]
        normal = sum(((b - spots[0]).cross(c - spots[0]) for b, c in zip(spots[1:], spots[2:])), Vector()).normalized()
        wanted = 10 if entry[1] in BANDS else 1
        ways = [way for way in AROUND if way.dot(normal) > 0.04]
        count = 0
        for spot in triples(spots, 1 if entry[1] in BANDS else 9):
            start = spot + normal * 0.03
            for way in ways:
                count += tree.ray_cast(start, way)[0] is None
                if count >= wanted:
                    break
            if count >= wanted:
                break
        if count >= wanted or entry[1] in ("glass", "cabin", "seat", "bay"):
            kept.append(entry)
    shape.faces = kept
    return shape


def dressed(shape):
    for i, (face, material, smooth, uv) in enumerate(shape.faces):
        spots = [shape.corners[v] for v in face]
        if material == "hull":
            way = sum(((b - spots[0]).cross(c - spots[0]) for b, c in zip(spots[1:], spots[2:])), Vector())
            way = way.normalized() if way.length > 1e-9 else Vector((0, 0, 1))
            if abs(way.z) > 0.4:
                material = "top" if way.z > 0 else "under"
                (x0, x1), (y0, y1) = FIELD
                uv = tuple(((p.x - x0) / (x1 - x0), (p.y - y0) / (y1 - y0)) for p in spots)
            else:
                material = "wall"
                axis = 1 if abs(way.x) > abs(way.y) else 0
                (a0, a1), (z0, z1) = SIDES
                uv = tuple(((p[axis] - a0) / (a1 - a0), (p.z - z0) / (z1 - z0)) for p in spots)
        elif material in BANDS:
            band = BANDS.index(material)
            uv = tuple((((p.y + 0.5 * p.x) + 50) / 110, (band + 0.12 + 0.76 * abs(1 - (p.z + 0.35 * p.x) % 2)) / len(BANDS)) for p in spots)
            material = "fittings"
        shape.faces[i] = (face, material, smooth, uv)
    return shape


def warped(shape):
    shape.corners = [Vector((c.x, c.y if c.y < BEND else BEND + (c.y - BEND) * GROW, c.z + DROP)) for c in shape.corners]
    return shape


def shapes():
    down = scaled(z=-1)
    body = saucer([PIT_PORT, PIT_STARBOARD, PIT_FRONT])
    lower = saucer([PIT_BELLY, flip(PIT_BELLY)])
    for part in (stern(), vents(), works(), both(arm()), arm_works(True), arm_works(False), corridor(), corridor_works(), both(mandible()), mandible_top(True), Shape().join(mandible_top(False), scaled(x=-1)), Shape().join(clamp(), scaled(x=-1)), top_pits(), ring_plate(), tube_arm(), cockpit(), dish(), flank_kits(), bumper(), vanes(), both(tip_works())):
        body.join(part)
    for part in (plain_stern(), belly_stern(), belly_works(), both(arm()), corridor(True), both(mandible()), both(low_pit()), belly_ring()):
        lower.join(part)
    body.join(lower, down)
    for side, turn in ((1, -90), (-1, 90)):
        body.join(docking(), moved(26.07 * side, 0, 0) @ turned(turn, "Z"))
    upper, under_turret = turret(), Shape().join(turret(), down)
    found = {"body": warped(dressed(visible(clean(body)))), "part1": warped(dressed(clean(under_turret))), "part3": warped(dressed(clean(upper)))}
    found["part2"] = dressed(clean(guns(-7.88, -1)))
    found["part4"] = dressed(clean(guns(7.55, 1)))
    return found


def plain_stern():
    global VENTS
    kept, VENTS = VENTS, ()
    shape = stern()
    VENTS = kept
    return shape


COLOURS = {
    "red": ((0.25, 0.04, 0.028), 0.6), "black": ((0.006, 0.006, 0.007), 0.9), "cabin": ((0.035, 0.037, 0.04), 0.7), "seat": ((0.10, 0.105, 0.11), 0.7), "saucer": ((0.40, 0.375, 0.325), 0.6),
}


def materials(folder):
    made = {name: kit.painted(name, folder, 50) for name in PAINTED}
    made.update({name: kit.plain(name, colour, rough) for name, (colour, rough) in COLOURS.items()})
    made.update(glass=kit.plain("glass", (0.05, 0.07, 0.09), 0.04, clear=0.14, coat=1), glow=kit.plain("glow", (0.62, 0.72, 0.80), 0.5, glow=0.35),
                vane=kit.plain("vane", (0.45, 0.56, 0.66), 0.5, glow=0.2))
    return made


def assemble(folder, opened=0):
    paint = materials(folder)
    things = {}
    for name, shape in shapes().items():
        things[name] = kit.build(name, shape, paint)
        print(name, "triangles", shape.triangles())
    return things
