import math
import sys
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))

from mathutils import Matrix, Vector

import skin
import slim
from kit import Shape, bar, block, lathe, loft, moved, turned

ENGINES = [(x, 9.3) for x in (-15.6, -5.2, 5.2, 15.6)] + [(x, 0.0) for x in (-10.4, 0.0, 10.4)] + [(x, -9.3) for x in (-15.6, -5.2, 5.2, 15.6)]
HEAD, BARREL, TURRET, TOWER = 57.4, -15.0, 35.5, -14.0
DOMES, PORTS = ((26.0, 6.9), (18.4, 7.1)), (25.0, 19.0, 13.0, 7.0)
FLAT = 5
ACROSS = turned(-90, "Z")
NAMES = ("hull", "works", "dark", "window", "red", "fins", "gun", "cap", "channel")


def at(shape, *steps):
    move = Matrix()
    for step in steps:
        move = move @ step
    return Shape().join(shape, move)


def both(shape):
    return Shape().join(shape).join(shape, Matrix.Diagonal((-1, 1, 1, 1)))


def section(y, corners):
    half = [(x, y, z) for x, z in corners]
    return half + [(-x, y, z) for x, y, z in reversed(half)]


def head():
    shape = lathe([(-12.2, 4.3), (-11.8, 4.75), (-7.5, 5.35), (-2.0, 5.6), (2.0, 5.6), (7.5, 5.35), (11.8, 4.75), (12.2, 4.3)], 16, "hull", smooth=True)
    for side in (-1, 1):
        shape.join(lathe([(side * 12.2, 4.3), (side * 11.7, 4.0), (side * 11.7, 0.0)][::side], 16, "cap"))
    shape = at(shape, moved(0, HEAD, 0), ACROSS)
    shape.join(loft([[(x, y, z) for x, z in ((-1.5, 5.75), (1.5, 5.75), (1.7, 4.0), (-1.7, 4.0))] for y in (HEAD + 2.6, HEAD - 3.0)], "works", smooth=False))
    hexagon = ((-4.6, -0.2), (-2.6, 1.9), (2.6, 1.9), (4.6, -0.2), (2.4, -2.0), (-2.4, -2.0))
    shape.join(loft([[(x * 1.1, HEAD + 4.2, z * 1.1) for x, z in hexagon], [(x, HEAD + 6.3 - 0.13 * abs(z), z) for x, z in hexagon]], "red", smooth=False))
    shape.join(block((-2.5, HEAD + 5.9, 0.1), (2.5, HEAD + 6.35, 1.25), "window"))
    return shape


def neck():
    rings = []
    for y, wide, top, low in ((HEAD - 2.5, 5.2, 4.5, 4.3), (50.5, 4.5, 4.2, 4.0), (45.0, 4.1, 4.0, 3.9), (TURRET, 3.9, 4.0, 4.0)):
        rings.append([(wide * math.cos(a), y, (top if math.sin(a) > 0 else low) * math.sin(a)) for a in (math.tau * i / 12 for i in range(12))])
    shape = loft(rings, "hull")
    shape.join(loft([section(y, ((1.7, 2.0), (1.25, top))) for y, top in ((HEAD - 3.4, 4.9), (49.0, 5.2), (38.0, 8.0), (TURRET, 8.0))], "hull", smooth=False))
    return shape


def turret(up):
    shape = lathe([(3.0, 3.5), (7.6, 3.5), (7.6, 3.9), (9.1, 3.9), (9.1, 3.5), (8.3, 3.4)], 14, "hull").join(lathe([(8.3, 3.45), (8.35, 0.0)], 14, "works"))
    shape = at(shape, turned(90, "X"))
    shape.join(at(lathe([(-1.5, 0.0), (-1.45, 1.5), (1.45, 1.5), (1.5, 0.0)], 8, "hull", smooth=False), moved(0, -0.4, 9.4), ACROSS))
    for x in (-1.25, 1.25):
        shape.join(bar((x, 0.6, 9.9), (x, 7.6, 10.9), 0.36, "gun")).join(bar((x, 6.2, 10.7), (x, 7.8, 10.93), 0.62, "gun"))
    return at(shape, moved(0, TURRET, 0), Matrix.Diagonal((1, 1, 1, 1)) if up else turned(180, "Y"))


def middle():
    rings = []
    for y, top, high, edge, low, under in ((34.0, 3.2, 5.0, 5.6, 2.4, 4.0), (25.5, 3.9, 6.4, 10.6, 4.0, 5.2), (6.5, 3.9, 6.8, 10.6, 4.0, 5.2), (-10.5, 2.8, 6.0, 7.0, 3.0, 4.6)):
        rings.append(section(y, ((low, -under), (edge - 0.5, -2.6), (edge - 0.9, -2.4), (edge - 0.9, -0.5), (edge, -0.3), (edge, 0.7), (top, high))))
    shape = loft(rings, "hull", smooth=False)
    shape.faces = [(f, "channel" if i % 14 in (2, 10) else m, s, u) for i, (f, m, s, u) in enumerate(shape.faces)]
    shape.join(loft([section(y, ((1.9, 5.0), (1.6, z))) for y, z in ((31.0, 6.6), (24.0, 7.7), (2.0, 7.9), (-9.0, 7.0))], "works", smooth=False))
    top = loft([[(0.0, 8.0, 5.8), (2.4, 8.0, 6.3), (0.0, 8.0, 6.9)], [(2.0, -13.0, 4.2), (12.6, -13.0, 3.9), (2.0, -13.0, 7.4)]], "hull", smooth=False)
    edge = loft([[(7.0, 9.0, -0.5), (10.55, 9.0, -0.3), (10.55, 9.0, 0.7), (7.0, 9.0, 2.2)], [(7.0, -12.5, -1.2), (13.0, -12.5, -0.9), (13.0, -12.5, 1.1), (7.0, -12.5, 2.2)]], "hull", smooth=False)
    low = loft([[(0.0, 4.0, -5.0), (2.4, 4.0, -4.9), (0.0, 4.0, -4.0)], [(2.0, -13.0, -5.4), (12.0, -13.0, -4.0), (2.0, -13.0, -3.6)]], "hull", smooth=False)
    shape.join(both(Shape().join(top).join(edge).join(low)))
    side = Shape()
    for y, x in DOMES:
        dome = lathe([(-0.5, 3.1), (0.5, 3.0), (2.1, 1.75), (2.9, 0.0)], 10, "hull", smooth=True)
        side.join(at(dome, moved(x, y, 3.0), turned(32, "Y"), turned(90, "X")))
        side.join(bar((x + 1.3, y, 5.2), (x + 2.2, y + 2.9, 6.9), 0.28, "gun"))
    for i, y in enumerate(PORTS):
        ball = lathe([(0.0, 1.5), (1.1, 1.2), (1.7, 0.0)] if i % 2 else [(0.0, 1.5), (1.1, 1.5), (0.5, 0.95), (0.5, 0.0)], 6, "hull", smooth=bool(i % 2))
        side.join(at(ball, moved(8.3, y, -3.2), turned(140, "Y"), turned(90, "X")))
    return shape.join(both(side))


def crossing():
    shape = lathe([(-14.2, 4.0), (-14.2, 5.2), (-11.5, 5.35), (11.5, 5.35), (14.2, 5.2), (14.2, 4.0)], 16, "hull", smooth=True)
    for side in (-1, 1):
        shape.join(lathe([(side * 14.2, 4.1), (side * 13.4, 3.9), (side * 13.4, 2.9), (side * 15.4, 2.8), (side * 15.4, 0.0)][::side], 16, "dark"))
    shape = at(shape, moved(0, BARREL, 0), ACROSS)
    shape.join(loft([section(y, ((w * 0.6, -h), (w, -h * 0.5), (w, h * 0.5), (w * 0.6, h))) for y, w, h in ((BARREL - 3, 8.5, 5.6), (-26.0, 9.5, 7.0))], "hull", smooth=False))
    column = lathe([(4.0, 3.6), (8.4, 3.2), (9.0, 3.7), (11.0, 3.7), (11.5, 3.0), (11.5, 0.0)], 12, "hull")
    shape.join(at(column, moved(0, TOWER, 0), turned(90, "X")))
    dish, ways = [], [(-1.0, -1.0), (1.0, -1.0), (1.0, 1.0), (-1.0, 1.0)]
    for i in range(5):
        x = -3.8 + 7.6 * i / 4
        y = TOWER + 2.6 + 0.075 * x * x
        dish.append([(x, y, 12.9), (x, y + 0.9, 17.6), (x, y + 0.65, 17.6), (x, y - 0.25, 12.9)])
    shape.join(loft(dish, "hull", smooth=False))
    for x in (-1.6, 1.6):
        shape.join(bar((x, TOWER, 11.3), (x * 0.8, TOWER + 2.7, 14.9), 0.45, "gun"))
    return shape


def squircle(x, z, wide, high, y, cut):
    return [(x + sx * a, y, z + sz * b) for sx, sz, a, b in ((1, -1, wide - cut, high), (1, -1, wide, high - cut), (1, 1, wide, high - cut), (1, 1, wide - cut, high),
                                                         (-1, 1, wide - cut, high), (-1, 1, wide, high - cut), (-1, -1, wide, high - cut), (-1, -1, wide - cut, high))]


def engine(x, z):
    centre = abs(z) < 1
    front = squircle(x * 0.80, z * 0.66, 3.2, 2.2 if not centre else 3.4, -22.6, 0.8)
    shape = loft([front, squircle(x, z, 4.7, 4.4, -32.5, 1.3), squircle(x, z, 4.7, 4.4, -45.5, 1.3), squircle(x, z, 4.2, 4.1, -46.6, 1.5)], "hull", smooth=False)
    spin = lambda profile, material, smooth=False: at(lathe(profile[::-1], 10, material, smooth=smooth), moved(x, 0, z))
    shape.join(spin([(-46.0, 3.8), (-55.5, 3.8), (-55.6, 4.15), (-62.6, 3.95)], "hull"))
    shape.join(spin([(-62.6, 3.95), (-63.0, 3.6), (-61.8, 2.45)], "fins")).join(spin([(-61.8, 2.45), (-56.5, 0.0)], "dark"))
    if not centre:
        up = math.copysign(1, z)
        for side in (-2.1, 2.1):
            ends = [[(x + side + w, y, z + up * h) for w, h in ((-1.35, 4.3), (1.35, 4.3), (1.1, 4.95), (-1.1, 4.95))] for y in (-34.0, -44.5)]
            shape.join(loft(ends, "works", smooth=False))
    if abs(x) > 10:
        side = 1 if x > 0 else -1
        drum = lathe([(side * 3.5, 3.5), (side * 5.5, 3.5), (side * 5.9, 3.1), (side * 5.7, 0.0)][::side], 10, "hull")
        shape.join(at(drum, moved(x, -38.5, z), ACROSS))
    return shape


def body():
    shape = Shape().join(head()).join(neck()).join(turret(True)).join(turret(False)).join(middle()).join(crossing())
    shape.join(block((-17.0, -45.0, -9.0), (17.0, -26.0, 9.0), "works", cut=1.5))
    for x, z in ENGINES:
        shape.join(engine(x, z))
    return skin.together("blockade_runner", [skin.solid("blockade_runner", shape, NAMES, 33)], 33)


def assemble(folder, size=2048):
    import blockade_runner_paint
    thing, = slim.slim([body()], FLAT)
    skin.unwrap(thing, 0.002)
    return {"blockade_runner": skin.painted(thing, folder, "blockade_runner", size, 9.0, blockade_runner_paint.paint)}
