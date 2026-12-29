import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from mathutils import Matrix, Vector
from mathutils.geometry import tessellate_polygon

import kit
from awing import pilot, shrunk, smooth_path, tidy
from kit import Shape, ball, bar, block, disc, lathe, loft, moved, scaled, turned

SHEETS = {
    "top": ((0, 1), (-8.4, 8.4), (-7.1, 8.9)),
    "bottom": ((0, 1), (-8.4, 8.4), (-7.1, 8.9)),
    "side_r": ((1, 2), (-7.1, 8.9), (-1.8, 3.1)),
    "side_l": ((1, 2), (-7.1, 8.9), (-1.8, 3.1)),
    "back": ((0, 2), (-7.4, 7.4), (-1.8, 2.4)),
    "skirt": ((1, 2), (-7.1, 8.9), (-1.8, 0.4)),
    "deck": ((0, 1), (-2.0, 2.0), (-5.6, -3.4)),
    "blade": ((1, 2), (-7.1, -4.4), (-1.8, 1.7)),
}
CANNON_LONG = (-6.7, 11.1)
PAINTED = (*SHEETS, "cannon")

CLOSE = {
    "cockpit": ((-0.75, 0.75, 0.6), (0, 1.6, 1.6), 9), "stern": ((0.35, -1, 0.3), (0, -6, 0.3), 15), "housing": ((1, 0.1, 0.5), (5, -2.2, 0.4), 12),
    "intake": ((0.35, 1, 0.45), (4.2, -1.2, 0.8), 9), "muzzle": ((0.6, 0.7, -0.25), (3.9, 9.6, 0.2), 5), "harpoon": ((0.8, -0.8, 0.8), (0, -5, 2.1), 6),
    "under": ((0.25, -0.75, -0.75), (0, -4.6, -1), 15), "nose": ((0.2, 1, 0.8), (0, 5.8, 0.5), 9), "belt": ((-1, -0.05, 0.55), (-4.5, 0, 0.3), 16),
    "nozzle": ((0.45, -1, 0.1), (4.6, -6.6, 0.8), 4.5),
}

FINS = [i * 0.44 for i in range(-5, 6)]
P = (3.29, 8.69)
NB = (0.79, 7.44, -0.31)
T1, T2 = (8.06, -1.33), (8.27, -6.04)
W3 = (5.07, -6.95)
CF, CR, CB = (0.948, 3.12, 2.61), (1.12, -2.46, 2.97), (1.56, -3.48, 2.13)
DR = (1.85, -5.41, 1.77)
H1F, H1R = (1.50, 2.19), (1.83, 2.20)
H2, H3 = (3.95, 2.07), (5.88, 1.12)
HOUSE = (-2.72, -5.2)
HATCH = (-2.95, -5.08)
BAY = -5.35
Q0, Q1, Q2, Q3 = (2.30, -5.2), (2.30, -6.10), (4.45, -6.50), (4.98, -6.15)
BRACE = [(1.58, 1.33), (3.93, 1.27), (4.90, 0.70), (5.80, None)]
BRACE_LONG = (1.25, 2.38)


def top_at(x, y):
    return 1.25 - 0.464 * (x - 1.7) - 0.0388 * (y - 0.79)


def on_top(x, y, up=0.0):
    return (x, y, top_at(x, y) + up)


def on_back(along, up):
    return (3.327 + 0.907 * along + 0.421 * up, HOUSE[1], 0.728 - 0.421 * along + 0.907 * up)


def wall_at(y, z):
    return 1.12 + 0.45 * (2.73 - z) - 0.06 * (y + 0.65)


def sill(y):
    z = 1.25
    for _ in range(30):
        x = wall_at(y, z)
        z = top_at(x, y)
    return x, y, z


def skin(points, name, way, holes=()):
    loops = [[Vector(p) for p in points]] + [[Vector(p) for p in hole] for hole in holes]
    corners = [c for loop in loops for c in loop]
    if len(points) < 5 and not holes:
        faces = [tuple(range(len(points)))]
    else:
        faces = [tuple(f) for f in tessellate_polygon(loops)]
    shape = Shape()
    for f in faces:
        shape.join(tidy(Shape().add([corners[v] for v in f], [tuple(range(len(f)))], name, False), way))
    return shape


def normal(points):
    points = [Vector(p) for p in points]
    return sum((a.cross(b) for a, b in zip(points, points[1:] + points[:1])), Vector()).normalized()


def plate(points, name, way, thick, holes=(), under="frame"):
    out = normal(points)
    out = out if out.dot(Vector(way)) > 0 else -out
    down = out * -thick
    shape = skin(points, name, out, holes)
    shape.join(skin([Vector(p) + down for p in points], under, -out, [[Vector(p) + down for p in hole] for hole in holes]))
    for k, loop in enumerate([points, *holes]):
        loop = [Vector(p) for p in loop]
        turn = 1 if normal(loop).dot(out) > 0 else -1
        for a, b in zip(loop, loop[1:] + loop[:1]):
            shape.join(skin([a, b, b + down, a + down], "edge", (b - a).cross(out) * turn * (-1 if k else 1)))
    return shape


def port(shape):
    other = Shape().join(shape, scaled(x=-1))
    other.faces = [(face, "side_l" if name == "side_r" else name, smooth, uv) for face, name, smooth, uv in other.faces]
    return other


def both(shape):
    return Shape().join(shape).join(port(shape))


def wing():
    shape = Shape()
    base = [sill(y) for y in (5.02, 3.0, 0.0, -3.3)]
    outline = [base[0], *((x - 0.05, y, top_at(x - 0.05, y)) for x, y, _ in base[1:]), on_top(2.0, -3.3), on_top(2.0, -5.0), on_top(*Q0), on_top(*Q1), on_top(*Q2), on_top(*Q3), on_top(*W3), on_top(*T2), on_top(*T1), on_top(*P)]
    shape.join(skin(outline, "top", (0, 0, 1)))
    nose, tip = Vector(NB), Vector(on_top(*P))
    nose_low, tip_low = nose - Vector((0, 0, 0.11)), tip - Vector((0, 0, 0.13))
    shape.join(skin([base[0], nose, tip], "top", (0, 0.5, 1)))
    one, two = Vector((*T1, -1.70)), Vector((*T2, -1.63))
    shape.join(skin([nose, tip, tip_low, nose_low], "edge", (-0.3, 1, 0)))
    shape.join(skin([tip, on_top(*T1), one, tip_low], "edge", (1, 0.4, 0)))
    shape.join(skin([on_top(*T1), on_top(*T2), two, one], "edge", (1, 0, 0)))
    root, hinge, corner, tail = Vector((2.2, -1.2, -0.85)), Vector((2.4, BAY + 0.12, -0.87)), Vector((5.28, BAY + 0.12, -0.92)), Vector((5.66, -6.78, -0.98))
    for points in ((nose_low, tip_low, root), (tip_low, one, root), (root, one, corner), (root, corner, hinge), (corner, one, two), (corner, two, tail)):
        shape.join(skin(points, "bottom", (0, 0, -1)))
    lift = 0.10
    plate_low = [on_top(x, y, -lift) for x, y in (Q1, Q2, Q3, W3)]
    rim = [on_top(x, y) for x, y in (Q1, Q2, Q3, W3)]
    end_top, end_low = on_top(5.66, -6.78, -lift), tail
    shape.join(skin([*plate_low, end_top, (5.28, BAY, top_at(5.28, BAY) - lift), (2.4, BAY, top_at(2.4, BAY) - lift)], "bay", (0, 0, -1)))
    for a, b, c, d in zip(rim, rim[1:], plate_low, plate_low[1:]):
        shape.join(skin([a, b, d, c], "edge", (-0.4 if a[0] > 4.9 else 0, -1, 0)))
    shape.join(skin([rim[-1], on_top(*T2), on_top(*T2, -lift), plate_low[-1]], "edge", (0.3, -1, 0)))
    shape.join(skin([end_top, on_top(*T2, -lift), two, end_low], "bay", (0.3, -1, 0)))
    shape.join(skin([(5.28, BAY, top_at(5.28, BAY) - lift), end_top, end_low, corner, (5.28, BAY, -0.78)], "bay", (-1, 0, 0)))
    shape.join(skin([(2.4, BAY, top_at(2.4, BAY) - lift), (5.28, BAY, top_at(5.28, BAY) - lift), (5.28, BAY, -0.78), (2.4, BAY, -0.78)], "bay", (0, -1, 0)))
    shape.join(skin([(2.4, BAY, -0.78), (5.28, BAY, -0.78), corner, hinge], "bay", (0, -1, -1)))
    keel = [Vector((0.79, 7.44, -0.42)), Vector((1.80, -1.2, -1.28)), Vector((2.05, -5.45, -1.30))]
    side = [Vector((0.79, 7.44, -0.42)), root, Vector((2.4, -5.45, -0.88))]
    shape.join(skin([keel[0], keel[1], side[1]], "skirt", (1, 0, 0))).join(skin([keel[1], keel[2], side[2], side[1]], "skirt", (1, 0, 0)))
    shape.join(skin([(0, 7.44, -0.42), keel[0], keel[1], (0, -1.2, -1.28)], "bottom", (0, 0, -1)))
    shape.join(skin([(0, -1.2, -1.28), keel[1], keel[2], (0, -5.45, -1.30)], "bottom", (0, 0, -1)))
    shape.join(skin([keel[2], side[2], (2.4, -5.45, 1.0), (2.05, -5.45, 1.0)], "bay", (0, -1, 0)))
    shape.join(skin([side[2], (2.4, BAY, -0.88), (2.4, BAY, 1.0), (2.4, -5.45, 1.0)], "bay", (1, 0, 0)))
    return shape


def nose():
    left, right = [(-x, y, z) for x, y, z in (NB, sill(5.02))], [NB, sill(5.02)]
    shape = skin([left[0], right[0], right[1], left[1]], "top", (0, 1, 1))
    shape.join(skin([left[0], right[0], (0.79, 7.44, -0.42), (-0.79, 7.44, -0.42)], "edge", (0, 1, 0)))
    slope = lambda y: NB[2] + (7.44 - y) * (sill(5.02)[2] - NB[2]) / (7.44 - 5.02)
    way = Vector((0, sill(5.02)[2] - NB[2], 7.44 - 5.02)).normalized()
    lean = Matrix.Translation((0, 5.47, slope(5.47))) @ way.to_track_quat("Z", "Y").to_matrix().to_4x4()
    shape.join(block((-0.94, -0.27, -0.03), (0.94, 0.27, 0.02), "edge"), lean)
    for i in range(14):
        z = -0.23 + i * 0.0354
        shape.join(block((-0.90, z - 0.011, 0.02), (0.90, z + 0.011, 0.042), "grille"), lean)
    lean = Matrix.Translation((0, 7.12, slope(7.12))) @ way.to_track_quat("Z", "Y").to_matrix().to_4x4()
    for side in (1, -1):
        shape.join(block((0.47 * side - 0.13, -0.05, -0.02), (0.47 * side + 0.13, 0.05, 0.035), "dark"), lean)
        shape.join(block((0.47 * side - 0.16, -0.08, -0.02), (0.47 * side + 0.16, -0.05, 0.055), "edge"), lean)
    return shape


WINDOWS = [
    [(-2.45, 2.70), (-1.67, 2.70), (-1.67, 2.24), (-2.62, 2.26)],
    [(-1.45, 2.71), (0.15, 2.62), (0.15, 1.62), (-1.45, 1.68)],
    [(0.36, 2.61), (1.15, 2.55), (1.15, 1.57), (0.36, 1.61)],
    [(1.33, 2.54), (3.05, 2.42), (3.82, 1.86), (3.72, 1.46), (1.33, 1.56)],
]


def glaze(points, way, sink=0.035):
    out = normal(points)
    out = out if out.dot(Vector(way)) > 0 else -out
    return skin([Vector(p) - out * sink for p in points], "glass", way)


def canopy():
    mirror = lambda points: points + [(-x, y, z) for x, y, z in points[::-1]]
    shape = Shape()
    mix = lambda a, b, t: tuple(p + (q - p) * t for p, q in zip(a, b))
    front = sill(5.02)
    rise = lambda y: (CF[1] - y) / (CF[1] - CR[1])
    roof_z = lambda y: CF[2] + (CR[2] - CF[2]) * rise(y)
    light = mirror([(0.72, 1.46, roof_z(1.46)), (0.64, 2.79, roof_z(2.79))])
    shape.join(plate(mirror([CR, CF]), "top", (0, 0, 1), 0.07, [light]))
    shape.join(glaze(light, (0, 0, 1)))
    glass_z = lambda y: CF[2] + (front[2] - CF[2]) * (y - CF[1]) / (front[1] - CF[1])
    screen = [(p[0], p[1], glass_z(p[1])) for p in ([(0.74, 3.34), (1.14, 4.78), (0.60, 4.78), (0.57, 4.52)] + [(-0.57, 4.52), (-0.60, 4.78), (-1.14, 4.78), (-0.74, 3.34)])]
    shape.join(plate(mirror([CF, front]), "top", (0, 1, 1), 0.07, [screen]))
    shape.join(glaze(screen, (0, 1, 1)))
    back_z = lambda y: CR[2] + (CB[2] - CR[2]) * (y - CR[1]) / (CB[1] - CR[1])
    rear = [(x, y, back_z(y)) for x, y in ((0.97, -2.64), (1.27, -3.30), (-1.27, -3.30), (-0.97, -2.64))]
    shape.join(plate(mirror([CR, CB]), "top", (0, -1, 1), 0.07, [rear]))
    shape.join(glaze(rear, (0, -1, 1)))
    spot = lambda y, z: (wall_at(y, z), y, z)
    holes = [[spot(*p) for p in window] for window in WINDOWS]
    wall = [spot(CR[1], CR[2]), spot(CF[1], CF[2]), front, sill(3.0), sill(0.0), sill(-3.3), spot(-3.48, 1.6), spot(CB[1], CB[2])]
    pane = plate(wall, "side_r", (1, 0, 0.4), 0.07, holes)
    for hole in holes:
        pane.join(glaze(hole, (1, 0, 0.4)))
    return shape.join(both(pane))


def deck():
    left = [(-CB[0], *CB[1:]), (-DR[0], *DR[1:])]
    wide = lambda p, by: (p[0] + math.copysign(by, p[0]), *p[1:])
    shape = skin([wide(CB, 0.05), wide(DR, 0.02), wide(left[1], 0.02), wide(left[0], 0.05)], "deck", (0, 0, 1))
    shape.join(skin([(-1.85, -5.38, 1.45), (1.85, -5.38, 1.45), (1.85, -5.46, 1.45), (-1.85, -5.46, 1.45)], "bay", (0, 0, 1)))
    shape.join(skin([wide(DR, 0.02), wide(left[1], 0.02), (-1.87, -5.41, 1.40), (1.87, -5.41, 1.40)], "edge", (0, -1, 0)))
    for side in (1, -1):
        shape.join(skin([(1.87 * side, DR[1], DR[2]), (1.839 * side, -5.18, deck_at(-5.18)), (1.839 * side, -5.18, 1.15), (1.87 * side, DR[1], 1.15)], "edge", (side, 0, 0)))
    tilt = moved(0, -4.9, deck_at(-4.9)) @ turned(math.degrees(math.atan((CB[2] - DR[2]) / (CB[1] - DR[1]))), "X")
    for side in (1, -1):
        shape.join(block((1.04 * side - 0.27, -0.33, -0.05), (1.04 * side + 0.27, 0.33, 0.045), "deck", 0.05), tilt)
        shape.join(block((1.04 * side - 0.17, -0.22, 0.0), (1.04 * side + 0.17, 0.22, 0.085), "edge", 0.03), tilt)
    return shape


def deck_at(y):
    return CB[2] + (DR[2] - CB[2]) * (y - CB[1]) / (DR[1] - CB[1])


def inner_at(points, x):
    for (a, p), (b, q) in zip(points, points[1:]):
        if x <= b:
            return p + (q - p) * (x - a) / (b - a)
    return points[-1][1]


def housing():
    shape = Shape()
    y0, y1 = HOUSE
    foot = lambda y: (7.10, y, top_at(7.10, y))
    front = [(H1F[0], y0, H1F[1]), (H2[0], y0, H2[1]), (H3[0], y0, H3[1]), foot(y0)]
    rear = [(H1R[0], y1, H1R[1]), (H2[0], y1, H2[1]), (H3[0], y1, H3[1]), foot(y1)]
    shape.join(skin([front[0], front[1], rear[1], rear[0]], "top", (0, 0, 1)))
    at = lambda y, z: (H3[0] + (H3[1] - z) * (7.10 - H3[0]) / (H3[1] - top_at(7.10, y)), y, z)
    a, b = HATCH
    shape.join(skin([front[1], front[2], (H3[0], a, H3[1]), (H2[0], a, H2[1])], "top", (0, 0, 1)))
    shape.join(skin([rear[1], rear[2], (H3[0], b, H3[1]), (H2[0], b, H2[1])], "top", (0, 0, 1)))
    shape.join(skin([front[2], (H3[0], a, H3[1]), at(-3.4, 0.3), at(-4.85, 0.3), (H3[0], b, H3[1]), rear[2], rear[3], front[3]], "side_r", (1, 0, 0.4)))
    inner = [(H1F[0] + 0.03, H1F[1] - 0.12), (H2[0] - 0.03, H2[1] - 0.12), (H3[0] - 0.09, H3[1] - 0.09), (6.95, top_at(6.95, y0))]
    lips = [(x, y0 + 0.0, z) for x, z in inner]
    deep = -3.2
    for p, q, r, s in zip(front, front[1:], lips, lips[1:]):
        shape.join(skin([p, q, s, r], "edge", (0, 1, 0)))
    for p, q in zip(lips, lips[1:]):
        shape.join(skin([p, q, (q[0], deep, q[2]), (p[0], deep, p[2])], "rib", (-0.5, 0, -1)))
    floor = [(6.95, deep, top_at(6.95, deep)), (1.6, deep, top_at(1.6, deep))]
    shape.join(skin([(x, deep, z) for x, z in inner[:3]] + floor, "ribs", (0, 1, 0)))
    x = 1.78
    while x < 6.8:
        height = inner_at(inner, x + 0.05) - 0.02
        low = top_at(x, y0) - 0.12
        if height - low > 0.12:
            shape.join(block((x - 0.055, deep, low), (x + 0.055, y0 - 0.10, height), "rib"))
        x += 0.30
    shape.join(skin([front[0], rear[0], (1.83, y1, 1.2), (H1F[0], y0, 1.2)], "edge", (-1, 0, 0)))
    outer = [*rear, on_top(Q0[0], y1), (Q0[0], y1, 1.2), (1.83, y1, 1.2)]
    hole = [on_back(*spot) for spot in ((3.24, 0.59), (3.47, 0.10), (3.93, 0.10))]
    pit = [(x, y1 + 0.10, z) for x, _, z in hole]
    shape.join(skin(outer, "back", (0, -1, 0), [hole])).join(skin(pit, "back", (0, -1, 0)))
    middle = sum((Vector(c) for c in hole), Vector()) / 3
    for i in range(3):
        p, q = hole[i - 1], hole[i]
        shape.join(skin([p, q, pit[i], pit[i - 1]], "edge", middle - (Vector(p) + Vector(q)) / 2))
    shape.join(skin([(1.80, y1, 1.21), (2.295, y1, 1.205), (2.295, -5.46, 0.99), (1.80, -5.46, 0.99)], "bay", (0, -0.5, 1)))
    side = [on_top(*Q0), on_top(*Q1), on_top(*Q1, -0.10), on_top(*Q0, -0.10)]
    shape.join(skin(side, "edge", (-1, 0, 0)))
    shape.join(skin([on_top(x, y, -0.10) for x, y in (Q0, Q1, (2.4, BAY), (2.4, Q0[1]))], "bay", (0, 0, -1)))
    sink = 0.85
    pit = [(H2[0], H2[1]), (H3[0], H3[1]), at(-4.0, 0.3)[0::2]]
    low = [(H2[0], H2[1] - sink), (H3[0] - 0.45, H3[1] - 0.75), (at(-4.0, 0.3)[0] - 0.02, 0.25)]
    for p, q in zip(low, low[1:]):
        a = deep - 0.05
        shape.join(skin([(p[0], a, p[1]), (q[0], a, q[1]), (q[0], b, q[1]), (p[0], b, p[1])], "bay", (0.3, 0, 1)))
    a = deep - 0.05
    for y, way in ((a, -1), (b, 1)):
        shape.join(skin([(p, y, z) for p, z in pit + low[::-1]], "bay", (0, way, 0)))
    shape.join(skin([(H2[0], a, H2[1]), (H2[0], b, H2[1]), (H2[0], b, H2[1] - sink), (H2[0], a, H2[1] - sink)], "bay", (1, 0, 0)))
    for x, y, w, l, h in ((4.3, -3.4, 0.5, 0.6, 0.35), (4.9, -4.2, 0.7, 0.5, 0.3), (4.3, -4.5, 0.4, 0.7, 0.45), (5.1, -3.4, 0.5, 0.4, 0.4), (4.7, -4.8, 0.3, 0.3, 0.5)):
        z = low[0][1] + (low[1][1] - low[0][1]) * (x - low[0][0]) / (low[1][0] - low[0][0])
        shape.join(block((x - w / 2, y - l / 2, z - 0.15), (x + w / 2, y + l / 2, z + h), "gear", 0.05))
    return shape


def hatch():
    a, b = HATCH[0] - 0.006, HATCH[1] + 0.006
    at = lambda y, z: (H3[0] + (H3[1] - z) * (7.10 - H3[0]) / (H3[1] - top_at(7.10, y)), y, z)
    shape = plate([(H2[0] + 0.004, a, H2[1]), (H3[0], a, H3[1]), (H3[0], b, H3[1]), (H2[0] + 0.004, b, H2[1])], "top", (0, 0, 1), 0.06, under="bay")
    return shape.join(plate([(H3[0], a, H3[1]), at(-3.408, 0.306), at(-4.842, 0.306), (H3[0], b, H3[1])], "side_r", (1, 0, 0.4), 0.06, under="bay"))


def brace():
    shape = Shape()
    y0, y1 = BRACE_LONG
    line = lambda y: [(x, y, top_at(x, y) if z is None else z) for x, z in BRACE]
    rear, front = line(y0), line(y1)
    for i, name in enumerate(("top", "top", "side_r")):
        shape.join(skin([rear[i], rear[i + 1], front[i + 1], front[i]], name, (0.4, 0, 1)))
    inner = lambda y: [(BRACE[0][0], y, BRACE[0][1] - 0.11), (BRACE[1][0] - 0.04, y, BRACE[1][1] - 0.13), (BRACE[2][0] - 0.10, y, BRACE[2][1] - 0.09), (5.66, y, top_at(5.66, y))]
    for y, way in ((y0, -1), (y1, 1)):
        outer, inside = line(y), inner(y)
        deep = y - way * 0.32
        for p, q, r, s in zip(outer, outer[1:], inside, inside[1:]):
            shape.join(skin([p, q, s, r], "edge", (0, way, 0)))
        for p, q in zip(inside, inside[1:]):
            shape.join(skin([p, q, (q[0], deep, q[2]), (p[0], deep, p[2])], "rib", (-0.5, 0, -1)))
        shape.join(skin([(x, deep, z) for x, _, z in inside] + [on_top(5.66, deep), on_top(2.0, deep)], "ribs", (0, way, 0)))
        for x, z, w, h, d in ((2.6, 1.0, 0.34, 0.16, 0.12), (3.05, 0.92, 0.36, 0.34, 0.2), (3.45, 0.86, 0.22, 0.4, 0.14), (4.95, 0.12, 0.26, 0.42, 0.18), (5.2, -0.22, 0.2, 0.26, 0.24)):
            shape.join(block((x - w / 2, min(deep, deep + d * way), z - h / 2), (x + w / 2, max(deep, deep + d * way), z + h / 2), "gear"))
        for x, z, r, long in ((2.35, 1.02, 0.07, 0.30), (2.78, 0.86, 0.06, 0.24), (5.38, -0.36, 0.085, 0.52), (5.2, -0.36, 0.07, 0.42)):
            shape.join(bar((x, deep, z), (x, deep + long * way, z), r * 2, "gear", 10, r * 1.7, smooth=True))
    return shape


def axis(y):
    return 4.64 - (y + 6.5) * 0.0455, 1.07 - (y + 6.5) * 0.0476


def slung(shape):
    for c in shape.corners:
        x, z = axis(c.y)
        c.x += x
        c.z += z
    return shape


def nozzle():
    shape = lathe([(-6.95, 0.0), (-6.95, 0.06), (-6.88, 0.11), (-6.70, 0.12)], 14, "steel")
    shape.join(lathe([(-6.70, 0.12), (-6.70, 0.27), (-6.90, 0.29)], 20, "dark"))
    shape.join(lathe([(-6.90, 0.29), (-6.92, 0.31), (-6.92, 0.36), (-6.87, 0.38), (-6.66, 0.39)], 24, "steel")).join(lathe([(-6.66, 0.39), (-6.66, 0.44)], 24, "dark"))
    shape.join(lathe([(-6.66, 0.44), (-6.76, 0.45), (-6.76, 0.48), (-6.50, 0.49)], 24, "steel"))
    shape.join(lathe([(-6.50, 0.49), (-6.50, 0.69)], 24, "gear")).join(lathe([(-6.50, 0.69), (-6.56, 0.70), (-6.56, 0.73), (-6.52, 0.74)], 24, "edge"))
    shape.join(lathe([(-6.52, 0.74), (-6.30, 0.74), (-6.28, 0.725), (-6.22, 0.725), (-6.20, 0.74), (-6.10, 0.71), (-5.19, 0.71)], 24, "cannon", CANNON_LONG))
    for i in range(10):
        shape.join(stud((-0.035, -6.9, 0.36), (0.035, -6.76, 0.42), "steel"), turned(36 * i))
    for i in range(10):
        shape.join(stud((-0.012, -6.76, 0.12), (0.012, -6.70, 0.28), "steel"), turned(36 * i + 18))
    for quarter in range(4):
        for turn in (-24, 0, 24):
            tube = lathe([(-6.60, 0.0), (-6.60, 0.085)], 10, "dark").join(lathe([(-6.60, 0.085), (-6.76, 0.09), (-6.78, 0.10), (-6.76, 0.118), (-6.50, 0.122)], 10, "steel"))
            shape.join(tube, turned(90 * quarter + turn) @ moved(0, 0, 0.60))
    return shape


CANNON = [(-3.22, 0.80), (-1.78, 0.80), (-1.74, 0.775), (-1.64, 0.775), (-1.18, 0.655), (-1.15, 0.68), (-1.06, 0.68), (-1.04, 0.58), (-0.50, 0.58), (-0.48, 0.665), (-0.40, 0.665), (-0.38, 0.55),
          (-0.10, 0.55), (-0.08, 0.50), (0.03, 0.50), (0.05, 0.57), (0.60, 0.57), (0.66, 0.53), (0.68, 0.33), (1.12, 0.33), (1.14, 0.42), (1.26, 0.42)]
BARREL = [(2.36, 0.50), (2.66, 0.50), (2.71, 0.41), (2.92, 0.41), (2.94, 0.47), (3.03, 0.47), (3.06, 0.32), (3.68, 0.31), (3.73, 0.24), (6.3, 0.235), (8.90, 0.23), (8.91, 0.37), (8.96, 0.41), (9.35, 0.42),
          (10.32, 0.41), (10.38, 0.37), (10.40, 0.29), (10.62, 0.31), (10.78, 0.29), (10.92, 0.22), (11.04, 0.14)]


def stud(low, high, name):
    shape = block(low, high, name)
    shape.faces = shape.faces[1:]
    return shape


def cannon():
    shape = nozzle()
    shape.join(lathe(CANNON, 24, "cannon", CANNON_LONG)).join(lathe(BARREL, 18, "cannon", CANNON_LONG))
    shape.join(disc(1.26, 0.42, 24, "bay")).join(disc(2.36, 0.50, 18, "bay", False))
    shape.join(lathe([(11.04, 0.14), (11.04, 0.10), (10.80, 0.09), (10.80, 0.0)], 16, "dark"))
    for i in range(18):
        shape.join(stud((-0.035, -1.06, 0.56), (0.035, -0.49, 0.665), "edge"), turned(20 * i))
        shape.join(stud((-0.075, -0.94, 0.575), (0.075, -0.60, 0.605), "rib"), turned(20 * i + 10))
    for i in range(16):
        shape.join(stud((-0.018, -0.09, 0.49), (0.018, 0.04, 0.545), "edge"), turned(22.5 * i))
    for i in range(10):
        shape.join(stud((-0.045, 0.66, 0.31), (0.045, 1.14, 0.40), "edge"), turned(36 * i))
    sling = lathe([(9.02, 0.0), (9.02, 0.20), (9.10, 0.28)] + [(9.10 + 0.075 * i, 0.31 if i % 2 else 0.24) for i in range(1, 14)] + [(10.12, 0.28), (10.34, 0.20), (10.34, 0.0)], 10, "edge")
    shape.join(sling, moved(0, 0, -0.24))
    for side in (1, -1):
        shape.join(lathe([(8.98, 0.0), (8.98, 0.045), (9.45, 0.045), (9.47, 0.07), (9.72, 0.09), (9.86, 0.075), (9.95, 0.045), (10.55, 0.04), (10.55, 0.0)], 6, "edge"), moved(0.36 * side, 0, -0.27))
    return slung(shape)


def blade(points, radii, wide=0.075):
    edge = smooth_path(points, radii, 3)
    flat = shrunk(edge, 0.03)
    return loft([[(out, p.x, p.y) for p in ring] for ring, out in ((flat, wide / 2), (edge, wide / 2 - 0.018), (edge, 0.018 - wide / 2), (flat, -wide / 2))], "blade")


def radiator():
    shape = skin([(-2.4, -5.45, 1.08), (-2.28, -5.45, 1.17), (-2.28, -5.45, 1.45), (2.28, -5.45, 1.45), (2.28, -5.45, 1.17), (2.4, -5.45, 1.08), (2.05, -5.45, -1.30), (-2.05, -5.45, -1.30)], "bay", (0, -1, 0))
    tall = blade([(-5.42, 1.44), (-6.88, 1.44), (-6.90, -1.44), (-6.72, -1.60), (-5.75, -1.60), (-4.75, -1.33), (-4.75, -1.25), (-5.42, -1.25)], [0, 0.28, 0.12, 0.05, 0.05, 0, 0, 0])
    middle = blade([(-5.42, 1.44), (-6.88, 1.44), (-6.90, -0.52), (-5.42, -0.52)], [0, 0.28, 0, 0])
    stub = blade([(-5.42, -1.15), (-6.80, -1.15), (-6.84, -1.45), (-6.72, -1.60), (-5.75, -1.60), (-4.75, -1.33), (-4.75, -1.25), (-5.42, -1.25)], [0, 0, 0.05, 0.05, 0.05, 0, 0, 0])
    for x in FINS:
        if abs(x) < 0.01:
            shape.join(middle).join(stub)
        else:
            shape.join(tall, moved(x, 0, 0))
    short = blade([(-5.36, 1.0), (-6.62, 1.0), (-6.66, -1.28), (-5.36, -1.28)], [0, 0.16, 0.16, 0])
    for side in (1, -1):
        shape.join(short, moved(2.72 * side, 0, 0))
        shape.join(block((min(2.38 * side, 2.70 * side), -5.75, -0.72), (max(2.38 * side, 2.70 * side), BAY - 0.02, 0.62), "gear", 0.0))
        fan = lathe([(-5.60, 0.0), (-5.60, 0.10), (-5.55, 0.12), (-5.55, 0.26), (-5.60, 0.28), (-5.60, 0.44), (-5.54, 0.46), (-5.54, 0.60), (-5.62, 0.62), (-5.62, 0.72), (-5.45, 0.74)], 18, "gear")
        shape.join(fan, moved(1.55 * side, 0, 0.0))
        shape.join(bar((0.62 * side, -5.66, 1.10), (0.62 * side, -5.66, -1.22), 0.20, "gear", 10, smooth=True))
        shape.join(bar((1.0 * side, -5.60, 0.92), (2.3 * side, -5.60, 0.92), 0.14, "gear", 8, smooth=True))
        for i in range(6):
            shape.join(block((min(0.10 * side, 1.25 * side), -5.72, 1.02 + i * 0.065), (max(0.10 * side, 1.25 * side), -5.45, 1.05 + i * 0.065), "gear"))
        shape.join(block((min(1.0 * side, 2.0 * side), -5.62, -1.18), (max(1.0 * side, 2.0 * side), -5.45, -0.86), "gear"))
    for z in (-0.54, -1.14):
        shape.join(block((-0.44, -6.82, z - 0.035), (0.44, -5.45, z + 0.035), "blade"))
    for side in (1, -1):
        nut = lathe([(-6.42, 0.04), (-6.42, 0.10), (-5.45, 0.10)], 12, "steel").join(lathe([(-6.30, 0.0), (-6.30, 0.04), (-6.42, 0.04)], 12, "dark"))
        shape.join(nut, moved(0.2 * side, 0, -0.32))
        shape.join(lathe([(-6.45, 0.0)] + [(-6.45 + 0.04 * i, 0.08 if i % 2 else 0.055) for i in range(1, 9)] + [(-5.6, 0.05)], 10, "steel"), moved(0.13 * side, 0, -0.90))
    shape.join(block((-0.30, -6.0, -1.10), (0.30, -5.45, -0.62), "gear"))
    return shape.join(block((-0.10, -6.5, -0.80), (0.10, -5.8, -0.68), "steel", 0.02))


def bay():
    shape = Shape()
    back = BAY
    for x0, x1, z0, z1, d in ((2.55, 3.05, -0.75, 0.45, 0.16), (3.1, 3.45, -0.6, 0.55, 0.24), (3.62, 4.25, -0.72, 0.0, 0.12), (3.7, 4.1, 0.05, 0.36, 0.20), (4.35, 4.68, -0.55, -0.05, 0.18), (4.3, 5.1, -0.82, -0.62, 0.22), (4.8, 5.1, -0.5, -0.25, 0.14)):
        shape.join(block((x0, back - d, z0), (x1, back, z1), "gear"))
    for x, z in ((3.72, -0.12), (3.72, -0.42), (4.02, -0.24), (4.02, -0.54)):
        shape.join(block((x - 0.09, back - 0.19, z - 0.07), (x + 0.09, back - 0.1, z + 0.07), "gear"))
    for x, z, long in ((2.8, 0.3, 0.3), (2.8, 0.0, 0.3), (2.8, -0.4, 0.3)):
        shape.join(bar((x - 0.16, back - 0.22, z), (x + 0.24, back - 0.22, z), 0.13, "gear", 8, smooth=True))
    shape.join(ball((4.52, back - 0.24, 0.02), (0.13, 0.11, 0.13), "gear", 8, 6))
    shape.join(bar((3.92, back - 0.05, 0.42), (3.92, -5.95, -0.18), 0.34, "steel", 12, smooth=True))
    return shape.join(bar((4.72, back - 0.05, 0.05), (4.80, -5.80, -0.42), 0.10, "steel", 8, smooth=True))


FLAP = [(3.49, -5.24), (5.22, -5.24), (5.58, -6.49), (4.50, -6.69), (4.36, -6.98), (3.49, -6.98)]


def flap():
    shape = plate([(x, y, -0.91) for x, y in FLAP], "bottom", (0, 0, -1), 0.07, under="flap")
    shape.join(bar((3.92, -5.95, -0.18), (3.92, -6.42, -0.74), 0.24, "steel", 12, smooth=True))
    for side in (1, -1):
        shape.join(block((3.92 + 0.15 * side - 0.03, -6.58, -0.84), (3.92 + 0.15 * side + 0.03, -6.24, -0.62), "gear"))
    shape.join(block((3.68, -6.66, -0.85), (4.16, -6.16, -0.80), "gear"))
    for i in range(6):
        t = i / 6
        shape.join(bar((4.80, -5.80 - 0.40 * t, -0.42 - 0.34 * t), (4.80, -5.80 - 0.40 * (t + 0.11), -0.42 - 0.34 * (t + 0.11)), 0.15, "steel", 9, smooth=True))
    shape.join(block((4.64, -6.40, -0.85), (4.96, -6.02, -0.78), "gear"))
    for x in (3.72, 4.35, 4.95):
        ridge = [[(x - 0.05, -5.30, -0.91), (x + 0.05, -5.30, -0.91), (x + 0.03, -5.30, -0.96), (x - 0.03, -5.30, -0.96)], [(x - 0.05, -5.62, -0.91), (x + 0.05, -5.62, -0.91), (x + 0.03, -5.60, -0.98), (x - 0.03, -5.60, -0.98)], [(x - 0.02, -5.95, -0.91), (x + 0.02, -5.95, -0.91), (x + 0.01, -5.92, -0.93), (x - 0.01, -5.92, -0.93)]]
        shape.join(loft(ridge, "edge", smooth=False))
    return shape


def low_at(x, y):
    a, b, c = Vector((0.79, 7.44, -0.42)), Vector((*P, top_at(*P) - 0.13)), Vector((2.2, -1.2, -0.85))
    n = (b - a).cross(c - a)
    return a.z - (n.x * (x - a.x) + n.y * (y - a.y)) / n.z


def belly():
    shape = Shape()
    spot = lambda x, y, down=0.0: (x, y, low_at(x, y) - down)
    corners = [(3.16, 5.75), (0.98, 4.05), (1.08, 3.62), (3.24, 5.30)]
    shape.join(plate([spot(x, y, 0.07) for x, y in corners], "strip", (0, 0, -1), 0.09, under="strip"))
    for x, y in ((2.72, 8.02), (2.38, 7.82), (2.02, 7.62), (1.66, 7.40), (1.28, 7.16)):
        ring = [(x - 0.07, y - 0.50), (x + 0.07, y - 0.50), (x + 0.05, y - 0.12), (x, y), (x - 0.05, y - 0.12)]
        shape.join((loft([[spot(a, b, -0.02) for a, b in ring], [spot(x + (a - x) * 0.4, b if b < y - 0.4 else y - 0.3 + (b - y + 0.3) * 0.55, 0.09) for a, b in ring]], "edge", smooth=False)))
        shape.join(skin([spot(x - 0.03, y - 0.51, 0.005), spot(x + 0.03, y - 0.51, 0.005), spot(x + 0.03, y - 0.51, 0.05), spot(x - 0.03, y - 0.51, 0.05)], "dark", (0, -1, 0)))
    return shape




def placard():
    corners = [(1.62, 2.62), (2.28, 2.62), (2.28, 3.86), (1.62, 3.86)]
    low = [on_top(x, y, -0.05) for x, y in corners]
    high = [on_top(x * 0.985 + 0.02, y, 0.17) for x, y in corners]
    return loft([low, high], "top", smooth=False)


def harpoon():
    x, y = 0.03, -4.78
    base = deck_at(y)
    ring = lathe([(-0.03, 0.44), (0.03, 0.44), (0.045, 0.42), (0.045, 0.36), (0.02, 0.35), (0.02, 0.30), (0.07, 0.29), (0.08, 0.20), (0.05, 0.19), (0.05, 0.14), (0.12, 0.12), (0.14, 0.085), (0.55, 0.07), (0.55, 0.0)], 16, "steel")
    shape = Shape().join(kit.upright(ring), moved(x, y, base))
    z = 2.58
    shape.join(lathe([(-7.01, 0.0), (-6.99, 0.045), (-7.01, 0.05), (-7.01, 0.078), (-6.72, 0.078), (-6.70, 0.062), (-5.75, 0.066), (-5.73, 0.085), (-5.45, 0.09), (-5.43, 0.12), (-5.02, 0.13), (-5.0, 0.0)], 12, "steel"), moved(x, 0, z))
    shape.join(lathe([(-6.42, 0.0), (-6.42, 0.06), (-6.28, 0.06), (-6.26, 0.04), (-5.4, 0.04), (-5.4, 0.0)], 10, "steel"), moved(x, 0, z - 0.17))
    shape.join(block((x - 0.03, -6.35, z - 0.15), (x + 0.03, -5.4, z - 0.02), "steel"))
    for low, high in (((-0.15, -5.1, -0.24), (0.15, -4.5, 0.10)), ((-0.20, -5.0, -0.15), (0.20, -4.62, 0.03)), ((-0.10, -5.05, 0.08), (0.10, -4.58, 0.17)), ((-0.24, -4.92, -0.10), (0.24, -4.74, -0.01)), ((-0.12, -4.52, -0.18), (0.12, -4.40, 0.04)), ((-0.22, -4.85, -0.27), (-0.08, -4.6, -0.12)), ((0.08, -4.85, -0.27), (0.22, -4.6, -0.12))):
        shape.join(block(tuple(a + b for a, b in zip(low, (x, 0, z))), tuple(a + b for a, b in zip(high, (x, 0, z))), "steel", 0.03).add([(x + p, q, z + low[2]) for p, q in ((low[0], low[1]), (low[0], high[1]), (high[0], high[1]), (high[0], low[1]))], [(0, 1, 2, 3)], "steel", False))
    return shape


def crew():
    person = pilot()
    person.faces = [(face, "steel" if name == "dark" and min(person.corners[v].z for v in face) > 1.9 else name, smooth, uv) for face, name, smooth, uv in person.faces]
    person.join(ball((0, -0.86, 2.14), (0.235, 0.20, 0.13), "visor", 12, 6))
    for x in (-0.13, 0.0, 0.13):
        crest = [[(x - 0.028, -1.12 - 0.02 + math.sin(t) * 0.408 * squeeze(x), 2.24 + math.cos(t) * 0.367 * squeeze(x)), (x + 0.028, -1.12 - 0.02 + math.sin(t) * 0.408 * squeeze(x), 2.24 + math.cos(t) * 0.367 * squeeze(x))] for t in (math.radians(-75 + 25 * i) for i in range(7))]
        for a, b in zip(crest, crest[1:]):
            middle = (Vector(a[0]) + Vector(b[1])) / 2 - Vector((0, -1.14, 2.24))
            person.join(skin([a[0], a[1], b[1], b[0]], "crest", middle))
    pilot_seat = moved(0, 2.92, -0.10)
    gunner = moved(0, -1.42, -0.14) @ turned(180, "Z")
    return Shape().join(person, pilot_seat).join(person, gunner)


def squeeze(x):
    return math.sqrt(max(0.0, 1 - (x / 0.35) ** 2)) + 0.012


def cabin():
    floor = 0.55
    shape = skin([(-1.25, -3.3, floor), (1.25, -3.3, floor), (1.25, 4.9, floor), (-1.25, 4.9, floor)], "cabin", (0, 0, 1))
    edge = [(x - 0.09, y, z) for x, y, z in (sill(y) for y in (5.0, 3.0, 0.0, -3.3))]
    for side in (1, -1):
        for a, b in zip(edge, edge[1:]):
            shape.join(skin([(a[0] * side, a[1], a[2] + 0.02), (b[0] * side, b[1], b[2] + 0.02), (1.25 * side, b[1], floor), (1.25 * side, a[1], floor)], "cabin", (-side, 0, 0)))
        shape.join(block((min(0.72 * side, 1.35 * side), -2.6, 1.0), (max(0.72 * side, 1.35 * side), 3.6, 1.34), "panel", 0.05))
        for i in range(8):
            shape.join(block((1.0 * side - 0.16, -2.2 + i * 0.69, 1.33), (1.0 * side + 0.16, -1.85 + i * 0.69, 1.33 + (0.08 if i % 3 else 0.16)), "gear", 0.02))
        shape.join(bar((1.18 * side, -2.4, 1.48), (1.18 * side, 3.4, 1.48), 0.06, "steel", 6, smooth=True))
        shape.join(bar((0.95 * side, -2.4, 1.3), (0.72 * side, -2.4, 2.75), 0.07, "edge"))
        shape.join(bar((0.72 * side, -2.42, 2.72), (1.20 * side, -2.15, 2.15), 0.06, "edge"))
    for y, way in ((4.9, -1), (-3.3, 1)):
        shape.join(skin([(-1.5, y, 2.18 if y < 0 else 1.25), (1.5, y, 2.18 if y < 0 else 1.25), (1.25, y, floor), (-1.25, y, floor)], "cabin", (0, way, 0)))
    shape.join(block((-0.72, 3.45, floor), (0.72, 4.75, 1.32), "panel", 0.10))
    shape.join(block((-0.34, 3.30, 1.20), (0.34, 3.95, 1.62), "panel", 0.08))
    for x in (-0.2, 0.0, 0.2):
        for z in (1.32, 1.46):
            shape.join(kit.ball((x, 3.30, z), (0.045, 0.02, 0.045), "lamp", 6, 4))
    shape.join(block((-0.55, -2.95, floor), (0.55, -2.35, 1.62), "panel", 0.08))
    for x in (-0.3, 0.3):
        shape.join(bar((x, -2.3, 1.5), (x * 0.8, -2.0, 1.62), 0.08, "dark", 6, smooth=True))
    for y, tilt in ((1.18, 1), (0.36, -1)):
        shape.join(block((-0.42, y - 0.13, floor), (0.42, y + 0.13, 2.0), "seat", 0.08))
        shape.join(block((-0.24, y - 0.15, 1.92), (0.24, y + 0.15, 2.38), "seat", 0.08))
        shape.join(block((-0.44, y + (0.1 if tilt > 0 else -1.0), floor), (0.44, y + (1.0 if tilt > 0 else -0.1), 0.92), "seat", 0.06))
    return shape.join(block((-0.6, 0.50, floor), (0.6, 1.04, 1.7), "gear", 0.06))


def materials(folder):
    made = {name: kit.painted(name, folder, 90) for name in PAINTED}
    made.update(
        edge=kit.plain("edge", (0.40, 0.385, 0.355), 0.6), steel=kit.plain("steel", (0.33, 0.325, 0.31), 0.5, 0.15), gear=kit.plain("gear", (0.10, 0.098, 0.095), 0.6, 0.1), bay=kit.plain("bay", (0.045, 0.044, 0.043), 0.75),
        rib=kit.plain("rib", (0.115, 0.128, 0.145), 0.6), ribs=kit.plain("ribs", (0.035, 0.040, 0.048), 0.75), grille=kit.plain("grille", (0.10, 0.092, 0.085), 0.6), strip=kit.plain("strip", (0.15, 0.155, 0.165), 0.6),
        flap=kit.plain("flap", (0.115, 0.11, 0.105), 0.65), dark=kit.plain("dark", (0.018, 0.018, 0.02), 0.6), frame=kit.plain("frame", (0.20, 0.20, 0.20), 0.6), cabin=kit.plain("cabin", (0.05, 0.052, 0.056), 0.75),
        panel=kit.plain("panel", (0.13, 0.135, 0.145), 0.6), seat=kit.plain("seat", (0.12, 0.13, 0.15), 0.7), lamp=kit.plain("lamp", (0.75, 0.75, 0.72), 0.4), glass=kit.plain("glass", (0.05, 0.07, 0.09), 0.04, clear=0.10, coat=1),
        suit=kit.plain("suit", (0.70, 0.155, 0.018), 0.8), strap=kit.plain("strap", (0.50, 0.49, 0.45), 0.8), helmet=kit.plain("helmet", (0.60, 0.59, 0.55), 0.4), face=kit.plain("face", (0.50, 0.27, 0.18), 0.6),
        visor=kit.plain("visor", (0.30, 0.13, 0.015), 0.15), crest=kit.plain("crest", (0.13, 0.018, 0.016), 0.5))
    return made


def shapes():
    body = Shape()
    half = Shape()
    for part in (wing, housing, brace, cannon, bay, belly):
        half.join(part())
    body.join(both(half))
    for part in (nose, canopy, deck, radiator, placard, harpoon, crew, cabin):
        body.join(part())
    cover, brake = hatch(), flap()
    return {"body": body, "part_1": port(cover), "part_2": cover, "part_3": brake, "part_4": port(brake)}


def assemble(folder, opened=None):
    paint = materials(folder)
    things = {}
    for name, shape in shapes().items():
        things[name] = kit.build(name, kit.sheet_uv(shape, SHEETS), paint)
        print(name, "triangles", shape.triangles())
    return things
