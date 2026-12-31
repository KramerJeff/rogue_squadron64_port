import bake
import base_kit
import kit
from kile import PI, Kit, cached, math, np
from taloraan import Sheet

RUST, CLAY, TAN = (101, 80, 60), (104, 82, 60), (91, 73, 56)
TEAL, BLUE, SOOT = (92, 118, 120), (88, 99, 105), (15, 12, 10)
HIGH = 6.05
DRUM, DOMED, TOWER = (0., 0.), (8.3, 4.3), (10.7, -1.8)
SIDE = math.radians(-22)


def noise(s, kx, ky, seed, n=4):
    return kit.fb(*s.a.shape[:2], kx, ky, seed, n)


def part(x, low, high):
    x = np.clip((x - low) / (high - low), 0, 1)
    return x * x * (3 - 2 * x)


def blend(s, colour, amount):
    amount = np.asarray(amount)[..., None]
    s.a = s.a * (1 - amount) + np.array(colour, float) / 255 * amount


def slot(s, x, y, w, h):
    s.mul(x - .25, y - .3, x + w + .25, y, .7)
    s.rect(x, y, x + w, y + h, SOOT)
    s.mul(x - .15, y + h, x + w + .15, y + h + .3, 1.2)


def arch(s, x, y, w, h, frame=.45):
    def shape(grow):
        r = w / 2 + grow
        top = [(x + w / 2 - r * math.cos(t), y + w / 2 - r * 1.15 * math.sin(t)) for t in np.linspace(0, PI, 14)]
        return [(x - grow, y + h)] + top + [(x + w + grow, y + h)]
    s.poly(shape(frame), 1.2)
    s.poly(shape(0), SOOT)
    s.mul(x - frame, y + h, x + w + frame, y + h + .3, 1.2)


def hole(s, x, y, rx, ry):
    ring = lambda k: [(x + rx * k * math.cos(t), y + ry * k * math.sin(t)) for t in np.linspace(0, 2 * PI, 20, False)]
    s.poly(ring(1.6), 1.25)
    s.poly(ring(1.), SOOT)


def groove(s, y, tall=.3, dark=.6):
    s.mul(0, y, s.w, y + tall, dark)
    s.mul(0, y + tall, s.w, y + tall + .3, 1.1)


def plastered(seed, w, foot, ledge, frames, drains):
    s = Sheet(RUST, seed, w, 64, 8, var=0., grain=.09, streak=0.)
    h, k = s.a.shape[0], w / 128
    y, x = ((np.arange(h) + .5) / 8)[:, None], ((np.arange(s.a.shape[1]) + .5) / 8)[None]
    much = lambda n: max(3, int(n * k))
    blend(s, (112, 77, 59), .4 * min(k, 1) * part(noise(s, much(22), 2, seed + 1), .4, .9))
    blend(s, (120, 97, 72), .14 * part(noise(s, much(26), 3, seed + 2), .45, .9))
    s.a *= (1 + (noise(s, much(70), 2, seed + 3, 3) - .5) * .18)[..., None]
    s.a *= (1 - .08 * part(noise(s, much(30), 14, seed + 8), .5, .9))[..., None]
    long, runs = noise(s, much(30), 1, seed + 5, 3), noise(s, much(72), 1, seed + 4, 3)
    s.a *= (1 - .36 * part(runs, .5, .9) * part(long + .4 - y / 64, 0, .6))[..., None]
    s.a *= (1 - .34 * part(3 + 10 * noise(s, much(80), 1, seed + 9, 3) - y, 0, 9))[..., None]
    s.a *= (1 - .3 * part(1.6 - np.abs(y - 24 - .8 * (noise(s, much(10), 1, seed + 10) - .5)), 0, 1.6) * part(noise(s, much(12), 3, seed + 11), .35, .7))[..., None]
    for at in np.arange(4, w, 10.67):
        at += s.r.uniform(-1.6, 1.6)
        s.mul(at, 0, at + .18, 64, .84)
        s.mul(at + .18, 0, at + .34, 64, 1.07)
    for at in drains:
        s.a[:int(ledge * 8)] *= (1 - .42 * np.exp(-((x - at) / .7) ** 2) * (1 - .6 * y[:int(ledge * 8)] / ledge))[..., None]
    edge = foot + 1.6 * (noise(s, much(30), 1, seed + 12) - .5)
    blend(s, (127, 107, 80), .62 * part(y - edge, 0, .7))
    s.a *= (1 + .16 * (noise(s, much(120), 90, seed + 13, 2) - .5) * part(y - edge, 0, .7))[..., None]
    blend(s, (148, 124, 92), .35 * part(y + 2 * (noise(s, much(30), 2, seed + 7) - .5), 57, 65))
    s.a *= (1 - .34 * part(ledge + 2.4 + 6 * part(noise(s, much(110), 1, seed + 14, 3), .4, 1.) - y, 0, 4.5) * (y > ledge))[..., None]
    if frames:
        s.a[int(frames * 8):int(ledge * 8)] *= .88
        s.mul(0, frames, w, frames + .45, 1.5)
        s.mul(0, frames + .45, w, frames + .8, .66)
        for at in np.arange(0, w, 2.):
            s.mul(at + s.r.uniform(0, 1), frames - .5, at + 1.2, frames, 1.3)
        for at in np.arange(5, w, 16):
            s.mul(at, frames + .4, at + 1.1, ledge, 1.32)
            s.mul(at + 1.1, frames + .4, at + 1.4, ledge, .62)
    return s


@cached
def wall(v=1):
    s = plastered(1301, 384, 52.4, 45, 37, (21, 63, 104, 158, 187, 240, 281, 322, 366))
    high = ((10, 9), (11.6, 9), (11.6, 11.2), (14.2, 10), (15.6, 10), (49, 10), (50.4, 10), (52, 11), (84, 9.4), (85.6, 9.4), (85.6, 11.6), (88, 10.4),
            (89.4, 10.4), (110, 11), (36, 17), (72, 19), (98, 25), (28, 30), (55, 28), (118, 21), (76, 32))
    low = ((8, 1.1), (13, 1.1), (27, 1.4), (46, 1.1), (49, 1.4), (60, 1.1), (74, 1.1), (77, .8), (92, 1.4), (94.3, 1.4), (108, 1.1), (124, 1.1))
    for third in range(3):
        moved = s.r.uniform(-5, 5, 8) + third * 128
        lower = s.r.uniform(-1.5, 3, 8)
        kept = s.r.random(8) > .2
        for x, y in high:
            if kept[int(x // 16)]:
                slot(s, (x + moved[int(x // 16)]) % 383, y + lower[int(x // 16)], .75, 1.1)
        for x, w in low:
            slot(s, x + third * 128 + (moved[int(x // 16)] - third * 128) * .3, 41.4, w, 1.7)
        for x in (36, 115):
            arch(s, x + third * 128 + (moved[int(x // 16)] - third * 128) * .3, 40.2, 2.2, 3.6)
        for x in (22, 24.4, 68, 99):
            slot(s, x + moved[int(x // 16)], 48.6, .8, 1.1)
        for x in (41, 87):
            arch(s, x + moved[int(x // 16)], 53.6, 1.7, 4.4)
        for x, y in ((57, 57), (103, 56), (12, 58)):
            slot(s, x + moved[int(x // 16)], y, .7, 1)
    return s.out()


@cached
def small(v=1):
    s = plastered(1401, 128, 45, 45, 0, (30, 88))
    s.a[int(3.5 * 8):int(20 * 8)] *= .94
    for at in np.arange(9, 128, 18):
        s.mul(at, 5.6, at + .9, 19.6, 1.24)
        s.mul(at + .9, 5.6, at + 1.15, 19.6, .7)
    groove(s, 5.2)
    for x, y in ((14, 14), (22, 14.6), (40, 14), (42, 14), (57, 14.6), (76, 14), (78, 14), (97, 14.4), (112, 14), (33, 9), (68, 8.6), (104, 9.2)):
        slot(s, x, y, 1., 2.)
    for x in np.arange(1.2, 128, 3.2):
        slot(s, x, 21.4, .6, .8)
    for x in (12, 31, 52, 71, 90, 116):
        arch(s, x, 26.6, .9, 3.4, .3)
    for x in (22, 25.4, 83, 86.4):
        arch(s, x, 40.6, 2.1, 3.8, .4)
    for x in (47, 49, 110, 112):
        arch(s, x, 47.6, .8, 3., .3)
    return s.out()


@cached
def mast(v=1):
    s = plastered(1501, 64, 52, 52, 0, (14, 45))
    blend(s, (122, 103, 79), .1 * part(noise(s, 14, 4, 1520), .5, .9))
    for y in (6., 23., 43.):
        groove(s, y)
    for x, y in ((9, 13), (10.2, 13), (36, 15), (50, 12), (22, 30), (23.2, 30), (55, 33), (41, 47), (12, 49)):
        slot(s, x, y, .7, 1.1)
    return s.out()


def plates(s, n, seed, high):
    for i in range(n):
        x, w = i * s.w / n, s.w / n
        s.mul(x, 0, x + w, high, s.r.uniform(.93, 1.05))
        s.mul(x, 0, x + .14, high, .78)
        s.mul(x + .14, 0, x + .28, high, 1.08)


@cached
def roof(v=1):
    s = Sheet(CLAY, 1311, 64, 32, 8, var=0., grain=.07, streak=0.)
    plates(s, 12, 1312, 32)
    blend(s, (116, 80, 60), .2 * part(noise(s, 9, 3, 1313), .5, .85))
    s.a *= (1 + (noise(s, 60, 1, 1314, 3) - .5) * .08)[..., None]
    for y in (10.5, 21.):
        s.mul(0, y, 64, y + .3, .8)
    s.grad(0, 16, 64, 31, 1., .82)
    s.mul(0, 30.6, 64, 32, 1.1)
    s.grad(0, 0, 64, 3, .55, 1.)
    return s.out()


@cached
def cap(v=1):
    s = Sheet(CLAY, 1321, 64, 32, 8, var=0., grain=.07, streak=0.)
    plates(s, 16, 1322, 32)
    blend(s, (114, 80, 61), .2 * part(noise(s, 5, 4, 1323), .5, .85))
    s.a *= (1 - .22 * part(noise(s, 44, 1, 1324, 3), .5, .85))[..., None]
    for y in (8.8, 18.6, 25.2):
        groove(s, y, .3, .66)
    for i in range(20):
        hole(s, (i + .5) * 3.2, 27.2, .24, .5)
    s.grad(0, 28.6, 64, 32, 1., .72)
    return s.out()


@cached
def crown(v=1):
    s = Sheet(CLAY, 1326, 64, 32, 8, var=.05, grain=.07, streak=0.)
    plates(s, 12, 1327, 32)
    s.a *= (1 - .25 * part(noise(s, 40, 1, 1328, 3), .5, .85))[..., None]
    groove(s, 14., .3, .7)
    return s.out()


@cached
def blue(v=1):
    s = Sheet(BLUE, 1331, 64, 16, 8, var=.1, grain=.08, streak=0.)
    blend(s, (98, 88, 78), .5 * part(noise(s, 40, 1, 1332), .5, .9))
    for i in range(32):
        s.mul(i * 2, 0, i * 2 + .2, 16, .82)
    s.mul(0, 0, 64, 1.4, .6)
    s.mul(0, 14.4, 64, 16, .6)
    return s.out()


@cached
def trim(v=1):
    s = Sheet(TAN, 1341, 64, 8, 8, var=.06, grain=.09, streak=0.)
    s.a *= (1 + (noise(s, 40, 1, 1342, 3) - .5) * .2)[..., None]
    return s.out()


@cached
def openings(v=1):
    s = Sheet(TEAL, 1351, 64, 16, 8, var=.1, grain=.09, streak=0.)
    blend(s, (74, 60, 50), .6 * part(noise(s, 16, 2, 1352), .52, .8))
    for i in range(8):
        arch(s, i * 8 + 2.4, 8.4, 2.6, 5.6, .5)
        s.mul(i * 8 + 6.4, 0, i * 8 + 6.7, 16, .6)
    s.rect(0, 14.6, 64, 16, (84, 68, 55))
    s.grad(0, 0, 64, 9, .5, 1.)
    return s.out()


@cached
def slats(v=1):
    s = Sheet(TEAL, 1356, 64, 8, 8, var=.1, grain=.08, streak=0.)
    for i in range(16):
        s.rect(i * 4 + .8, 2.6, i * 4 + 2.9, 6.6, SOOT)
        s.mul(i * 4 + .8, 6.6, i * 4 + 2.9, 7, 1.3)
    s.grad(0, 0, 64, 4, .45, 1.)
    return s.out()


@cached
def ports(v=1):
    s = Sheet((93, 75, 56), 1358, 64, 8, 8, var=.06, grain=.08, streak=0.)
    for i in range(18):
        hole(s, (i + .5) * 64 / 18, 4.2, .75, 1.5)
    s.grad(0, 0, 64, 3, .55, 1.)
    return s.out()


@cached
def rafters(v=1):
    s = Sheet((52, 39, 31), 1361, 64, 32, 8, var=.05, grain=.06, streak=0.)
    for i in range(24):
        x = i * 64 / 24
        s.mul(x, 0, x + .3, 32, .6)
    s.grad(0, 0, 64, 16, .45, 1.)
    return s.out()


@cached
def beam(v=1):
    s = Sheet((70, 55, 44), 1366, 32, 8, 8, var=.08, grain=.1, streak=0.)
    s.a *= (1 + (noise(s, 3, 12, 1367, 3) - .5) * .3)[..., None]
    return s.out()


@cached
def flare(v=1):
    s = Sheet((95, 76, 56), 1371, 64, 16, 8, var=.06, grain=.07, streak=0.)
    s.a *= (1 + (noise(s, 40, 1, 1372, 3) - .5) * .2)[..., None]
    for i in range(16):
        s.mul(i * 4, 0, i * 4 + .2, 16, .82)
    groove(s, 11.6, .35, .7)
    s.grad(0, 0, 64, 9, .5, 1.)
    return s.out()


@cached
def lip(v=1):
    s = Sheet(RUST, 1381, 128, 8, 8, var=0., grain=.08, streak=0.)
    blend(s, (112, 77, 59), .3 * part(noise(s, 22, 1, 1383), .5, .8))
    s.a *= (1 + (noise(s, 60, 1, 1382, 3) - .5) * .26)[..., None]
    for x in np.arange(5, 128, 10.67):
        s.mul(x, 0, x + .2, 8, .76)
    s.grad(0, 5.5, 128, 8, 1., .66)
    return s.out()


def mats(s):
    made = dict(wall=wall(), small=small(), mast=mast(), roof=roof(), cap=cap(), crown=crown(), blue=blue(), trim=trim(), openings=openings(),
                slats=slats(), ports=ports(), rafters=rafters(), beam=beam(), flare=flare(), lip=lip())
    return {k: s.mat(k, (1, 1, 1), 0, .9, 0, 0, s.texture(a)) for k, a in made.items()}


def spot(middle, a, r, y):
    return np.array((middle[0] + r * math.cos(a), y, middle[1] - r * math.sin(a)))


def turned(p, middle, n, repeat, mat, outline, ang=45):
    angles = np.append(np.arange(n), 0) * 2 * PI / n
    P, U = [], []
    for (y0, r0, v0), (y1, r1, v1) in zip(outline, outline[1:]):
        for i in range(n):
            spots = [(spot(middle, angles[k], r, y), (k * repeat / n, v)) for k, y, r, v in ((i, y0, r0, v0), (i + 1, y0, r0, v0), (i + 1, y1, r1, v1), (i, y1, r1, v1))]
            for t in ((0, 1, 2), (0, 2, 3)):
                P.append([spots[k][0] for k in t])
                U.append([spots[k][1] for k in t])
    p.tri(np.array(P), np.array(U, float), mat, ang)


def strut(p, a, b, wide, high, mat, faces="tblrse"):
    a, b = np.array(a, float), np.array(b, float)
    way = (b - a) / np.linalg.norm(b - a)
    side = np.cross(way, (0, 1, 0)) if abs(way[1]) < .99 else np.array((1., 0, 0))
    side /= np.linalg.norm(side)
    up = np.cross(side, way) * high / 2
    side = side * wide / 2
    quads = dict(t=(a + up - side, a + up + side, b + up + side, b + up - side), b=(a - up + side, a - up - side, b - up - side, b - up + side),
                 r=(a + side + up, a + side - up, b + side - up, b + side + up), l=(a - side - up, a - side + up, b - side + up, b - side - up),
                 s=(a + up + side, a + up - side, a - up - side, a - up + side), e=(b + up - side, b + up + side, b - up + side, b - up - side))
    middle = (a + b) / 2
    P, U = [], []
    for name in faces:
        q = quads[name]
        if np.cross(q[1] - q[0], q[2] - q[0]) @ (np.mean(q, 0) - middle) < 0:
            q = q[::-1]
        for t in ((0, 1, 2), (0, 2, 3)):
            P.append([q[k] for k in t])
            U.append([((0, 0), (0, 1), (1, 1), (1, 0))[k] for k in t])
    p.tri(np.array(P), np.array(U, float), mat, 10)


def pegs(p, M, middle, n, y, r, reach, size, turn=0., seed=1):
    random = np.random.default_rng(seed)
    for i in range(n):
        a = turn + i * 2 * PI / n
        strut(p, spot(middle, a, r - .04, y), spot(middle, a, r + reach * random.uniform(.75, 1.15), y), size, size, M["beam"], "tblre")


def ribs(p, M, n, r0, y0, r1, y1, seed):
    random = np.random.default_rng(seed)
    for i in range(n):
        a = (i + .5) * 2 * PI / n
        strut(p, spot(DRUM, a, r0, y0), spot(DRUM, a, r1 + random.uniform(-.02, .08), y1), .1, .09, M["beam"], "blre")


def plaster(*rings):
    return [(y, r, 1 - y / HIGH) for y, r in rings]


def spread(*rings, a=1., b=0.):
    rings = np.array(rings, float)
    along = np.append(0, np.cumsum(np.hypot(*np.diff(rings, axis=0).T)))
    return [(y, r, a + (b - a) * d / along[-1]) for (y, r), d in zip(rings, along)]


def drum(p, M):
    ring = lambda repeat, mat, outline, ang=45: turned(p, DRUM, 48, repeat, M[mat], outline, ang)
    ring(1, "wall", plaster((0, 5.8), (1.72, 5.58)))
    ring(9, "trim", spread((1.72, 5.58), (1.74, 5.7), (1.82, 5.7), (1.86, 5.56)), 20)
    ring(1, "wall", plaster((1.86, 5.56), (3.9, 5.34), (HIGH, 5.16)))
    ring(4, "rafters", spread((HIGH, 5.16), (5.86, 6.28), a=0, b=1))
    ribs(p, M, 48, 5.14, 5.99, 6.38, 5.83, 11)
    ring(9, "trim", spread((5.86, 6.28), (5.94, 6.32)), 20)
    ring(4, "roof", spread((5.94, 6.32), (6.06, 5.97), (6.22, 5.6), (6.42, 5.24)))
    ring(3, "lip", [(6.42, 5.24, 1), (6.7, 5.22, .6)])
    ring(3, "beam", spread((6.7, 5.22), (6.71, 5.13), (6.79, 5.13), (6.8, 5.21)), 20)
    ring(3, "lip", [(6.8, 5.21, .5), (7.08, 5.18, 0)])
    ring(9, "trim", spread((7.08, 5.18), (7.1, 5.26), (7.2, 5.25), (7.2, 5.02), (7.06, 5.), (7.06, 4.42)), 20)
    ring(4, "openings", [(7.06, 4.42, 1), (7.92, 4.42, 0)])
    for i in range(32):
        a = (i + .82) * 2 * PI / 32
        strut(p, spot(DRUM, a, 4.4, 7.4), spot(DRUM, a, 4.56, 7.4), .16, .5 + .16 * (i % 3 == 0), M["beam"], "tlre")
    ring(4, "rafters", spread((7.92, 4.42), (7.72, 5.42), a=0, b=1))
    ribs(p, M, 48, 4.4, 7.86, 5.52, 7.69, 12)
    ring(9, "trim", spread((7.72, 5.42), (7.8, 5.46)), 20)
    ring(4, "roof", spread((7.8, 5.46), (7.95, 5.16), (8.13, 4.78), (8.32, 4.33), (8.51, 3.83), (8.68, 3.3)))
    ring(6, "trim", spread((8.68, 3.3), (8.72, 3.36), (8.78, 3.36), (8.78, 3.2)), 20)
    ring(4, "slats", [(8.78, 3.2, 1), (9., 3.2, 0)])
    ring(3, "rafters", spread((9., 3.2), (8.95, 3.72), a=0, b=1))
    ring(6, "trim", spread((8.95, 3.72), (9.02, 3.76)), 20)
    ring(3, "roof", spread((9.02, 3.76), (9.18, 3.42), (9.36, 2.95), (9.54, 2.4), (9.69, 1.75), (9.8, 1.)))
    knob = lambda repeat, mat, outline, ang=45: turned(p, DRUM, 27, repeat, M[mat], outline, ang)
    knob(2, "trim", spread((9.8, 1.), (9.86, 1.02), (9.9, .98), (9.9, .82)), 20)
    knob(1, "blue", spread((9.9, .82), (10.1, .84)))
    knob(2, "trim", spread((10.1, .84), (10.11, .94), (10.17, .93)), 20)
    knob(1, "crown", spread((10.17, .93), (10.32, .84), (10.47, .62), (10.58, .32), (10.62, 0)))
    for turn in (.35, 2.4, 4.6):
        for y in (4.45, 3.5, 2.8):
            r = np.interp(y, (1.86, 3.9, HIGH), (5.56, 5.34, 5.16))
            strut(p, spot(DRUM, turn, r - .04, y), spot(DRUM, turn, r + .15, y), .15, .04, M["beam"], "tblre")
    for turn, r, tall in ((SIDE + .12, 5.02, .42), (SIDE + .2, 4.92, .26), (2.7, 5., .34)):
        strut(p, spot(DRUM, turn, r, 7.1), spot(DRUM, turn, r, 7.2 + tall), .2, .26, M["beam"], "tblre")


def stair(p, M):
    n, start, end, inner, outer, top = 20, SIDE - .02, SIDE - 1.12, 5.5, 6.2, 1.84
    angle = lambda i: start + (end - start) * i / n
    foot = lambda a: a / (2 * PI) % 1 + 1
    P, U, W, V = [], [], [], []
    for i in range(n):
        a, b, y, low = angle(i), angle(i + 1), top * (1 - i / n), top * (1 - (i + 1) / n)
        for q in ((spot(DRUM, a, inner, y), spot(DRUM, a, outer, y), spot(DRUM, b, outer, y), spot(DRUM, b, inner, y)),
                  (spot(DRUM, b, inner, y), spot(DRUM, b, outer, y), spot(DRUM, b, outer, low), spot(DRUM, b, inner, low))):
            if np.cross(q[1] - q[0], q[2] - q[0]) @ (spot(DRUM, end, 6, .5) - spot(DRUM, start, 6, 0)) < 0:
                q = q[::-1]
            for t in ((0, 1, 2), (0, 2, 3)):
                P.append([q[k] for k in t])
                U.append([((0, 0), (1, 0), (1, 1), (0, 1))[k] for k in t])
        q = ((b, 0), (a, 0), (a, y), (b, y))
        for t in ((0, 1, 2), (0, 2, 3)):
            W.append([spot(DRUM, q[k][0], outer, q[k][1]) for k in t])
            V.append([(foot(b) + (0 if k in (0, 3) else (a - b) / (2 * PI)), 1 - q[k][1] / HIGH) for k in t])
    p.tri(np.array(P), np.array(U, float), M["trim"], 10)
    p.tri(np.array(W), np.array(V, float), M["wall"], 45)
    q = [spot(DRUM, start, r, y) for r, y in ((outer, 0), (inner, 0), (inner, top), (outer, top))]
    if np.cross(q[1] - q[0], q[2] - q[0]) @ (spot(DRUM, start, 6, 0) - spot(DRUM, end, 6, 0)) < 0:
        q = q[::-1]
    p.tri(np.array([[q[0], q[1], q[2]], [q[0], q[2], q[3]]]), np.array([[(0, 1), (1, 1), (1, 0)], [(0, 1), (1, 0), (0, 0)]], float), M["trim"], 10)
    posts = [spot(DRUM, angle(i), outer - .05, top * (1 - i / n)) for i in range(0, n + 1, 2)]
    for low in posts:
        strut(p, low, low + (0, .3, 0), .05, .05, M["beam"], "tblr")
    for a, b in zip(posts, posts[1:]):
        strut(p, a + (0, .3, 0), b + (0, .3, 0), .05, .05, M["trim"], "tblr")


def domed(p, M):
    ring = lambda repeat, mat, outline, ang=45: turned(p, DOMED, 36, repeat, M[mat], outline, ang)
    ring(1, "small", plaster((0, 2.74), (1.72, 2.64)))
    ring(4, "trim", spread((1.72, 2.64), (1.8, 2.64), (1.83, 2.53)), 20)
    ring(1, "small", plaster((1.83, 2.53), (3.72, 2.4)))
    ring(4, "trim", spread((3.72, 2.4), (3.74, 2.47), (3.8, 2.47), (3.82, 2.41)), 20)
    ring(1, "small", plaster((3.82, 2.41), (4.08, 2.39)))
    ring(4, "trim", spread((4.08, 2.39), (4.1, 2.47), (4.17, 2.46), (4.2, 2.38)), 20)
    ring(1, "small", plaster((4.2, 2.38), (HIGH, 2.25)))
    ring(4, "trim", spread((HIGH, 2.25), (6.07, 2.34), (6.17, 2.34), (6.19, 2.27), (6.3, 2.27), (6.3, 1.72)), 20)
    ring(2, "slats", [(6.3, 1.72, 1), (6.5, 1.76, 0)])
    ring(2, "rafters", spread((6.5, 1.76), (6.74, 2.34), a=0, b=1), 60)
    for i in range(24):
        a = (i + .5) * 2 * PI / 24
        strut(p, spot(DOMED, a, 1.74, 6.46), spot(DOMED, a, 2.36, 6.7), .07, .07, M["beam"], "blr")
    ring(4, "trim", spread((6.74, 2.34), (6.72, 2.48), (6.82, 2.52), (6.9, 2.5), (6.92, 2.44)), 30)
    ring(1, "cap", spread((6.92, 2.44), (7.2, 2.42), (7.5, 2.33), (7.8, 2.19), (8.1, 1.99), (8.4, 1.72), (8.68, 1.36), (8.9, .96), (9.05, .54), (9.12, .16)))
    pegs(p, M, DOMED, 20, 7.95, 2.09, .26, .035, .1, 21)
    pegs(p, M, DOMED, 12, 8.78, 1.17, .24, .03, .2, 22)
    turned(p, DOMED, 8, 1, M["trim"], spread((9.12, .16), (9.24, .1), (9.32, .17), (9.42, .08), (9.75, 0)))
    strut(p, spot(DOMED, 2.2, .5, 9.), spot(DOMED, 2.2, .5, 9.85), .09, .09, M["beam"], "tblr")
    balcony(p, M)


def balcony(p, M):
    def place(out, along, y):
        return np.array((DOMED[0] + out * math.cos(SIDE) - along * math.sin(SIDE), y, DOMED[1] - out * math.sin(SIDE) - along * math.cos(SIDE)))
    strut(p, place(2.1, 0, 5.32), place(2.95, 0, 5.32), 1.3, .07, M["trim"], "tblre")
    strut(p, place(2.1, 0, 5.98), place(3.02, 0, 5.86), 1.4, .05, M["roof"], "tblre")
    for side in (-.6, .6):
        strut(p, place(2.9, side, 5.32), place(2.9, side, 5.88), .06, .06, M["beam"], "tblr")
        strut(p, place(2.28, side, 4.9), place(2.86, side, 5.3), .06, .06, M["beam"], "tblr")
        for y in (5.48, 5.6):
            strut(p, place(2.2, side, y), place(2.9, side, y), .035, .035, M["beam"], "tblr")
    for y in (5.48, 5.6):
        strut(p, place(2.9, -.6, y), place(2.9, .6, y), .035, .035, M["beam"], "tblr")
    strut(p, place(2.9, .6, 5.32), place(3.02, .66, 4.86), .1, .05, M["beam"], "tblrse")


def tower(p, M):
    ring = lambda repeat, mat, outline, ang=45: turned(p, TOWER, 30, repeat, M[mat], outline, ang)
    up = lambda *rings: [(y, r, 1 - y / 8.) for y, r in rings]
    ring(1, "mast", up((0, 1.76), (2.6, 1.6)))
    ring(3, "trim", spread((2.6, 1.6), (2.64, 1.6), (2.68, 1.53)), 20)
    ring(1, "mast", up((2.68, 1.53), (4.7, 1.43)))
    ring(3, "trim", spread((4.7, 1.43), (4.72, 1.49), (4.8, 1.49), (4.82, 1.42)), 20)
    ring(1, "mast", up((4.82, 1.42), (6.1, 1.36)))
    ring(3, "trim", spread((6.1, 1.36), (6.14, 1.36), (6.17, 1.3)), 20)
    ring(1, "mast", up((6.17, 1.3), (7.5, 1.25)))
    ring(3, "trim", spread((7.5, 1.25), (7.52, 1.34), (7.62, 1.34), (7.64, 1.27), (7.7, 1.27), (7.72, 1.34), (7.86, 1.33), (7.88, 1.2)), 20)
    ring(1, "ports", [(7.88, 1.2, 1), (8.22, 1.2, 0)])
    ring(1, "flare", spread((8.22, 1.2), (8.42, 1.31), (8.6, 1.56), (8.72, 1.94)), 60)
    ring(3, "trim", spread((8.72, 1.94), (8.76, 2.), (8.83, 2.), (8.86, 1.94)), 20)
    ring(2, "roof", spread((8.86, 1.94), (9., 1.6), (9.2, 1.27), (9.3, 1.19)), 60)
    ring(3, "trim", spread((9.3, 1.19), (9.36, 1.18), (9.4, 1.1)), 20)
    ring(1, "blue", spread((9.4, 1.1), (9.6, .99), (9.8, .98)), 50)
    ring(2, "rafters", spread((9.8, .98), (9.78, 1.2), a=0, b=1))
    pegs(p, M, TOWER, 20, 9.8, 1.14, .1, .06, 0, 31)
    ring(3, "trim", spread((9.78, 1.2), (9.84, 1.27), (9.9, 1.27)), 20)
    ring(1, "crown", [(9.9, 1.27, 1), (10.14, 1.28, .8)])
    ring(1, "blue", [(10.14, 1.27, 1), (10.36, 1.25, 0)])
    ring(3, "trim", spread((10.36, 1.25), (10.38, 1.32), (10.43, 1.32), (10.45, 1.22)), 20)
    ring(1, "crown", spread((10.45, 1.22), (10.62, 1.12), (10.79, .95), (10.94, .73), (11.06, .48), (11.15, .22), (11.18, 0), a=.8))
    strut(p, spot(TOWER, 0, 0, 11.14), spot(TOWER, 0, 0, 11.6), .05, .05, M["trim"], "tblr")
    strut(p, spot(TOWER, 2.6, .16, 11.1), spot(TOWER, 2.6, .16, 11.45), .07, .07, M["beam"], "tblr")
    pegs(p, M, TOWER, 16, 7.3, 1.26, .22, .04, .1, 32)
    pegs(p, M, TOWER, 14, 5.1, 1.41, .22, .04, .25, 33)
    for y, r in ((7.3, 1.26), (5.1, 1.41)):
        for a in (SIDE, SIDE + PI):
            strut(p, spot(TOWER, a, r - .04, y), spot(TOWER, a, r + .34, y), .13, .13, M["beam"], "tblre")
            strut(p, spot(TOWER, a, r + .1, y), spot(TOWER, a, r + .22, y), .24, .22, M["beam"], "tblrse")


def draft(s, M):
    p = Kit(s)
    drum(p, M)
    stair(p, M)
    domed(p, M)
    tower(p, M)


def face_light(name, material, normals):
    return np.clip(EVEN + normals @ np.array(TILT), 0, 1)[..., None] * np.array(WARM)


def palace(s, M):
    plain = base_kit.Scene()
    draft(plain, mats(plain))
    if not bake.baked("b_jab_hi", s, plain):
        draft(s, M)


DRAFTS = dict(b_jab_hi=draft)
HEIGHTS = dict(b_jab_hi=2893)
EVEN, TILT, WARM = .84, (-.13, 0, -.093), (1, .975, .94)
BUILDINGS = dict(b_jab_hi=palace)
