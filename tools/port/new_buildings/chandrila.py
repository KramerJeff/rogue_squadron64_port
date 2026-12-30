from kile import PI, Kit, at, blended, cached, flat, math, np, side, t
from taloraan import Sheet

PANES = [(12, 18, 28), (22, 36, 52), (34, 56, 74), (16, 24, 36), (60, 86, 102), (92, 116, 128)]
WHITE, GREY = (236, 237, 237), (205, 213, 211)
ROWS = [(4.2, 6), (15.8, 17.8), (23.8, 25.6), (31.8, 33.6), (39.8, 41.6), (47.8, 49.6), (55.8, 57.6)]
SLOTS = [6.5, 23.5, 39.2, 55.5]
SLITS = [(16, 23, [2.5 + 5.9 * i for i in range(11)]), (42, 54, [.7, 6.6, 12.5, 18.4, 46.4, 52.3, 58.2, 64.7])]
ROUND = 32


def sheet(base, seed, w=64, h=64, k=8):
    return Sheet(base, seed, w, h, k, var=.012, grain=.018, streak=0.)


def panes(s, x0, x1, y0, y1, step=1.7, bright=1.):
    s.rect(x0, y0, x1, y1, (12, 17, 26))
    x = x0 + .15
    while x < x1 - .3:
        e = min(x + step * s.r.uniform(.7, 1.3), x1 - .15)
        c = np.array(PANES[s.r.integers(len(PANES))], float) * bright
        s.rect(x, y0 + .25, e, y1 - .15, c)
        s.rect(x, y0 + .25, e, y0 + .25 + (y1 - y0) * .25, c * .6)
        x = e + .22


def patches(s, places, soft, seed, mirror=False):
    for x0, y0, x1, y1, c in places:
        s.rect(x0, y0, x1, y1, c)
        if mirror:
            s.rect(64 - x1, y0, 64 - x0, y1, c)
    blended(s, seed, .1, soft)


@cached
def plating(v=1):
    s = sheet((181, 191, 188), 801)
    patches(s, ((10, 0, 25, 8, (184, 196, 197)), (1, 0, 9, 14, (173, 181, 179)), (0, 14, 9, 28, (190, 188, 188)), (15, 9, 25, 17, (189, 199, 199)),
                (10, 25, 25, 36, (172, 182, 179)), (0, 29, 9, 37, (175, 176, 184)), (11, 37, 25, 41, (180, 179, 184)), (16, 42, 25, 55, (186, 196, 198)),
                (10, 42, 16, 55, (173, 183, 180)), (0, 47, 9, 51, (175, 175, 186)), (0, 52, 9, 62, (187, 197, 199)), (10, 59, 25, 64, (184, 193, 194)),
                (25, 0, 32, 8, (199, 205, 203)), (25, 9, 32, 21, (178, 177, 185)), (25, 22, 32, 34, (193, 204, 201)), (25, 35, 32, 44, (180, 192, 189)), (25, 44, 32, 62, (182, 185, 183))), .4, 802, True)
    return s.out()


@cached
def cap(v=1):
    s = sheet((198, 206, 204), 816)
    patches(s, ((0, 0, 32, 20, (203, 210, 208)), (32, 22, 64, 44, (202, 208, 208)), (0, 46, 32, 64, (194, 202, 201)), (32, 46, 64, 64, (199, 207, 206))), .5, 817)
    for y in (21, 45):
        s.rect(0, y, 64, y + .5, (180, 188, 187))
    for x, y0, y1 in ((0, 21, 64), (32, 45, 64)):
        s.rect(x, y0, x + .5, y1, (180, 188, 187))
    return s.out()


@cached
def office(v=1):
    s = sheet(WHITE, 803, k=12)
    s.plate(0, 1, 64, 4, (188, 188, 188), .3, 1.12, .8)
    s.rect(0, 4, 64, 4.7, (212, 212, 212))
    for x in (14.8, 31.2, 47.4, 63.4):
        s.rect(x - .5, 4.4, x + .5, 60, (201, 202, 202))
        s.rect(x - .5, 4.4, x - .25, 60, (176, 177, 178))
        s.rect(x - .5, 5, x + .5, 7, (124, 124, 125))
    for x in SLOTS:
        s.plate(x - 2.1, 9, x + 2.1, 57.2, (228, 229, 229), .25, .92, 1.04)
        for y0, y1, g in ((10, 28, 104), (31.4, 56, 74)):
            s.rect(x - 1.2, y0, x + 1.2, y1, (g, g + 2, g + 4))
            s.rect(x - 1.2, y0, x + 1.2, y0 + 1.6, (26, 27, 30))
            for y in np.arange(y0 + 4, y1 - 1, 3):
                s.rect(x - 1.2, y, x + 1.2, y + .3, (g * .62, g * .63, g * .65))
    s.rect(0, 60, 64, 60.6, (214, 214, 214))
    s.plate(0, 60.6, 64, 62.6, (190, 190, 190), .3, 1.12, .8)
    return s.out()


@cached
def attic(v=1):
    s = sheet(WHITE, 804, 64, 16, k=12)
    s.rect(0, 3.6, 64, 4.3, (200, 201, 201))
    for a, b, g in ((3, 11, 96), (13, 28, 72), (35, 43, 96), (45, 60, 72)):
        s.rect(a, 10, b, 12.4, (g, g + 2, g + 4))
        s.rect(a, 10, b, 10.6, (28, 29, 32))
    return s.out()


@cached
def striped(v=1):
    s = sheet(GREY, 805, k=12)
    patches(s, ((5, 0, 9, 64, (200, 200, 202)), (54, 0, 59, 64, (200, 202, 204)), (23, 27, 30, 40, (202, 204, 205)), (48, 50, 55, 62, (199, 203, 203)), (22, 47, 26, 60, (203, 206, 206))), .5, 806)
    s.rect(0, 0, 5, 64, WHITE)
    s.rect(59, 0, 64, 64, WHITE)
    s.rect(4.8, 0, 5.1, 64, (182, 184, 185))
    s.rect(58.9, 0, 59.2, 64, (182, 184, 185))
    for y in (1, 8.8, 62):
        s.plate(5, y, 59, y + 1.1, (199, 199, 200), .2, 1.08, .84)
    for y0, y1 in ROWS:
        s.rect(9, y0 - .7, 54.5, y0, (158, 165, 164))
        panes(s, 9, 54.5, y0, y1, 1.7, 1.45)
    return s.out()


@cached
def slim(v=1):
    s = sheet((198, 205, 206), 807, k=12)
    patches(s, ((16, 1, 37, 13, (201, 208, 207)), (37, 5, 48, 14, (188, 187, 200)), (48, 9, 64, 14, (192, 191, 203)), (5, 27, 16, 40, (190, 190, 202)), (25, 27, 36, 40, (184, 185, 197)),
                (56, 27, 64, 34, (192, 192, 204)), (16, 58, 36, 64, (187, 187, 200))), .5, 808)
    for y0, y1 in ((14, 25.4), (40, 55.6)):
        s.plate(-2, y0, 66, y1, (226, 228, 237), .35, 1.05, .86)
        s.rect(0, y1, 64, y1 + 1.6, (161, 168, 178))
    for y0, y1, xs in SLITS:
        for x in xs:
            s.rect(x - 1.3, y0 - .4, x + 1.3, y1 + .4, (202, 205, 216))
            s.rect(x - .85, y0, x + .85, y1, (38, 42, 88))
            s.rect(x - .85, y0, x + .85, y0 + 1.1, (16, 18, 36))
            for y in np.arange(y0 + 2.6, y1 - .5, 2.4):
                s.rect(x - .85, y, x + .85, y + .3, (92, 98, 138))
    for x, y in ((10, 33), (54, 33), (32.5, 47.5)):
        s.rect(x - .8, y - .7, x + .8, y + .8, (96, 102, 142))
    return s.out()


@cached
def lined(v=1):
    s = sheet((196, 200, 200), 809, k=12)
    patches(s, ((0, 2, 16, 13, (200, 203, 201)), (24, 2, 36, 15, (200, 207, 212)), (44, 8, 58, 17, (187, 188, 188)), (16, 22, 30, 33, (199, 202, 202)), (44, 22, 56, 30, (189, 191, 191)),
                (25, 36, 36, 41, (187, 187, 187)), (42, 31, 60, 40, (200, 206, 209)), (0, 48, 10, 62, (199, 204, 209)), (16, 48, 36, 55, (200, 205, 211)), (20, 55, 30, 64, (187, 188, 188)), (48, 50, 60, 64, (191, 193, 193))), .5, 810)
    for y0, y1, w in ((18, 20.2, 2.2), (42, 43.3, 2.6), (45, 46.3, 2.6)):
        s.rect(0, y0 - .5, 64, y0, (166, 170, 176))
        s.rect(0, y0, 64, y1, (18, 20, 44))
        x = 0
        while x < 63.6:
            e = min(x + w * s.r.uniform(.6, 1.4), 64)
            s.rect(x, y0 + .2, e - .2, y1, [(26, 30, 74), (62, 68, 128), (40, 46, 100), (18, 20, 48), (96, 102, 150)][s.r.integers(5)])
            x = e
    for x in (9.5, 32.5, 53.5):
        s.rect(x - .7, 30.3, x + .7, 31.8, (52, 56, 104))
    return s.out()


@cached
def shaft(v=1):
    s = sheet((205, 206, 207), 811, k=12)
    patches(s, ((0, 0, 32, 16, (203, 203, 209)), (0, 22, 9, 36, (201, 201, 208)), (24, 22, 32, 36, (201, 201, 207)), (46, 25, 56, 40, (208, 209, 209)), (32, 56, 48, 63, (201, 201, 207))), .6, 812)
    for y in (1, 62):
        s.rect(5, y, 59, y + .7, (186, 192, 194))
    s.rect(5, 8.6, 59, 9.4, (191, 191, 203))
    for y in (5, 13, 33, 56):
        for x in (14, 25, 37, 48.7):
            s.rect(x - 1.5, y - 1.5, x + 1.5, y + 1.5, (178, 183, 187))
            s.rect(x - 1, y - 1, x + 1, y + 1, (30, 42, 54))
            s.rect(x - 1, y - 1, x + 1, y - .4, (14, 20, 28))
    return s.out()


@cached
def banded(v=1):
    s = sheet((205, 205, 206), 813, k=12)
    patches(s, ((0, 0, 30, 12, (211, 211, 212)), (0, 40, 14, 56, (199, 199, 200)), (25, 37, 37, 40, (192, 192, 193)), (16, 44, 48, 56, (206, 206, 207)), (52, 40, 64, 54, (198, 198, 199))), .5, 814)
    for y0, y1 in ((14, 17.2), (21, 24.8), (59, 62.2)):
        s.rect(0, y0 - 1, 64, y0, (124, 133, 141))
        panes(s, 0, 64, y0, y1, 2.2, 1.15)
        s.rect(0, y1, 64, y1 + .6, (160, 166, 174))
    s.plate(-2, 27, 66, 29, (158, 158, 159), .3, 1.12, .8)
    for x0, x1 in ((1, 19.6), (26.3, 28.7), (35.8, 38.2), (44, 62.8)):
        s.rect(x0 - .5, 31.4, x1 + .5, 35.6, (176, 180, 184))
        panes(s, x0, x1, 32, 35, 2.2)
    return s.out()


@cached
def glass(v=1):
    s = sheet((20, 28, 38), 815, 64, 32, k=12)
    for j in range(4):
        x = 0
        while x < 63.5:
            e = min(x + 2.6 * s.r.uniform(.7, 1.4), 64)
            c = np.array([(12, 18, 28), (26, 42, 58), (14, 22, 34), (78, 94, 106), (134, 146, 152), (40, 60, 78)][s.r.integers(6)], float)
            s.rect(x + .15, j * 8 + .5, e - .15, j * 8 + 7.6, c)
            s.rect(x + .15, j * 8 + .5, e - .15, j * 8 + 2, c * .65)
            x = e
    return s.out()


def mats(s):
    m = {}
    for k, a in dict(plates=plating(), cap=cap(), office=office(), attic=attic(), stripe=striped(), slim=slim(), lined=lined(), shaft=shaft(), banded=banded(), panes=glass()).items():
        m[k] = s.mat(k, (1, 1, 1), 0, .85, 0, 0, s.texture(a))
    for k, c in dict(reveal=(150, 156, 158), slot=(96, 100, 104), under=(168, 176, 180)).items():
        m[k] = s.mat(k, tuple((np.array(c) / 255) ** 2.2), 0, .85)
    return m


def lathe(p, rings, mat, repeats=8, n=ROUND, ang=32):
    c = 2 * PI * (np.arange(n) + .5) / n
    places, pictures = [], []
    for (r0, y0, v0), (r1, y1, v1) in zip(rings, rings[1:]):
        for k in range(n):
            a, b = c[k], c[(k + 1) % n]
            u = k * repeats / n % 1
            w = u + repeats / n
            q = [(r0 * math.sin(a), y0, r0 * math.cos(a)), (r0 * math.sin(b), y0, r0 * math.cos(b)), (r1 * math.sin(b), y1, r1 * math.cos(b)), (r1 * math.sin(a), y1, r1 * math.cos(a))]
            e = [(u, v0), (w, v0), (w, v1), (u, v1)]
            for one in ([0, 1, 2], [0, 2, 3]):
                if len({q[i] for i in one}) == 3:
                    places.append([q[i] for i in one])
                    pictures.append([e[i] for i in one])
    p.tri(np.array(places), np.array(pictures), mat, ang)


def holed(f, rows, depth, reveal, d=0.):
    lo, hi = f.ends()
    a, b = sorted(f.v)
    last = a
    strip = lambda v0, v1, u0=lo, u1=hi: v1 - v0 > 1e-6 and f.put([(u0, v1, d), (u1, v1, d), (u1, v0, d), (u0, v0, d)])
    for v0, v1, holes in sorted(rows):
        strip(last, v0)
        last, x = v1, lo
        for u0, u1 in sorted(holes):
            if min(f.shown(u0, u1, v0), f.shown(u0, u1, v1)) < .999:
                continue
            strip(v0, v1, x, u0)
            x = u1
            f.put([(u0, v1, d - depth), (u1, v1, d - depth), (u1, v0, d - depth), (u0, v0, d - depth)])
            q = [(u0, v1), (u1, v1), (u1, v0), (u0, v0)]
            for one, two in zip(q, q[1:] + q[:1]):
                f.put([(*one, d), (*two, d), (*two, d - depth), (*one, d - depth)], reveal)
        strip(v0, v1, x, hi)
    strip(last, b)


def ledge(f, v0, v1, d):
    f.bands([(v0, v0, 0), (v0, v1, d), (v1, v1, 0)])


def post(f, corner, foot, top, d):
    q = [(corner, 1, d), (foot, 1, d), (top, -1, d)]
    e = [(foot, 1, 0), (top, -1, 0), (top, -1, d), (foot, 1, d)]
    f.put(q if corner < foot else [q[1], q[0], q[2]])
    f.put(e if corner < foot else e[::-1])


def pentagon(x1, z1, x0, z0, back):
    return np.array([(x1, z1), (x1, -z1), (x0, -z0), (back, 0), (x0, z0)], float)


def peak(p, ring, y, d, top, M, low=.98, high=0.):
    base = at(ring, y, d)
    for j in range(5):
        p.face([base[j], base[(j + 1) % 5], np.array((0, top, 0.))], M["plates"], [(.02, low), (.98, low), (.49, high)])


def pointed(low, y0, high, y1, top, d):
    def build(s, M):
        p = Kit(s)
        for j in range(5):
            f = side(p, low, y0, high, y1, j, M["stripe"], (0, .99), (.08, .92), v=(1, -1))
            holed(f, [(k + t(a), k + t(b), [(t(9), t(54.5))]) for k in (-1, 0) for a, b in ROWS], d, M["reveal"])
            post(f, 0, t(5), .08, d * .5)
            post(f, .99, .99 - t(5), .92, d * .5)
            for v in (-1 + t(8.8), t(8.8)):
                f.box(t(5.5), t(58.5), v, v + t(1.1), 0, d * .35)
            ledge(f, -1, -1 + t(2.1), d * .5)
        peak(p, high, y1, d * .5, top, M)
    return build


def chan2(s, M):
    p = Kit(s)
    quad = lambda x, z: np.array([(-x, z), (x, z), (x, -z), (-x, -z)], float)
    A, B = quad(4.79, 12.47), quad(4.79, 10.08)
    for j in range(4):
        long = j % 2
        f = side(p, A, 0, B, 23.96, j, M["office"], (0, 2) if long else (0, 1), (.2, 1.8) if long else (0, 1), v=(1, -1))
        columns = [i + t(x) for i in range(2 if long else 1) for x in SLOTS if long or x in (SLOTS[0], SLOTS[3])]
        holed(f, [(k + t(a), k + t(b), [(u - t(1.2), u + t(1.2)) for u in columns]) for k in (-1, 0) for a, b in ((10, 28), (31.4, 56))], .16, M["slot"])
        for v0, v1 in ((-1, -1 + t(4)), (-t(3.4), t(4)), (1 - t(3.4), 1)):
            ledge(f, v0, v1, .16)
    p.face(at(B, 23.96, .16), M["plates"], [(0, 1), (1, 1), (1, -1), (0, -1)])
    C, D = quad(3.36, 8.64), quad(2.4, 7.2)
    for j in range(4):
        f = side(p, C, 23.96, D, 25.92, j, M["attic"], (0, 1) if j % 2 else (0, .5), (.04, .96) if j % 2 else (.03, .47))
        holed(f, [(10 / 16, 12.4 / 16, [(t(a), t(b)) for a, b in ((3, 11), (13, 28), (35, 43), (45, 60)) if j % 2 or b < 32])], .12, M["reveal"])
    p.face(at(D, 25.92), M["plates"], [(0, 1), (1, 1), (1, -1), (0, -1)])
    for way in (1, -1):
        corner = lambda x, y, z: (x * way, y, z * way)
        a, b, c, d = corner(-2.39, 0, 14.39), corner(2.39, 0, 14.39), corner(2.39, 21.56, 12.14), corner(-2.39, 21.56, 12.14)
        e, g, h, i = corner(3.36, 0, 12.46), corner(3.36, 22.52, 10.22), corner(-3.36, 22.52, 10.22), corner(-3.36, 0, 12.46)
        front = flat(p, a, b, c, d, M["plates"], (.14, .86), v=(1, -.73))
        front.bands([(-.73, 1, 0)])
        front.box(t(25), t(39), -.7, 1, 0, .14)
        flat(p, b, e, g, c, M["plates"], (.5, 1), v=(1, -.95)).bands([(-.95, 1, 0)])
        flat(p, i, a, d, h, M["plates"], (0, .5), v=(1, -.95)).bands([(-.95, 1, 0)])
        flat(p, d, c, g, h, M["plates"], (.14, .86), (0, 1), v=(.32, 0)).bands([(0, .32, 0)])


def chan3(s, M):
    p = Kit(s)
    A, B, d = pentagon(1.44, 1.05, -.55, 1.7, -1.78), pentagon(.82, .59, -.31, .96, -1.01), .045
    for j in range(5):
        f = side(p, A, .01, B, 15.02, j, M["slim"], (0, 1), (.1, .9), v=(1, -3))
        f.bands([row for k in range(-3, 1) for row in ((k, k + t(14), 0), (k + t(14), k + t(25.4), d), (k + t(25.4), k + t(27), -d), (k + t(27), k + t(40), 0), (k + t(40), k + t(55.6), d), (k + t(55.6), k + t(57.2), -d), (k + t(57.2), k + 1, 0))])
    peak(p, B, 15.02, 0, 15.45, M)


def chan5(s, M):
    p = Kit(s)
    A, B, d = pentagon(2.44, 1.77, -.93, 2.87, -3.02), pentagon(1.9, 1.38, -.73, 2.23, -2.35), .09
    for j in range(5):
        f = side(p, A, .02, B, 14.62, j, M["lined"], (0, 2), (.1, 1.9), v=(1, -3))
        rows, last = [], -3
        for k in range(-3, 1):
            for a, b in ((18, 20.2), (42, 43.3), (45, 46.3)):
                rows += [(last, k + t(a), 0), (k + t(a), k + t(b), -d)]
                last = k + t(b)
        f.bands(rows + [(last, 1, 0)])
    peak(p, B, 14.62, 0, 15.87, M, 1., .16)


def dome(r, y0, y1, n, start=0.):
    return [(r * math.cos(a), y0 + (y1 - y0) * math.sin(a), 1 - math.sin(a)) for a in np.linspace(start, PI / 2, n)]


def chan7(s, M):
    p = Kit(s)
    lathe(p, [(7.8, -.45, 1), (6.12, 21.8, 0), (4.44, 44.1, -1)], M["shaft"], 16)
    lathe(p, [(4.44, 44.1, 1), (4.62, 44.1, .98), (4.62, 44.35, .9), (3.3, 44.35, .8)], M["cap"], 4)
    lathe(p, [(3.3, 44.35, 1), (4.5, 47.35, 0)], M["panes"], 4)
    lathe(p, [(4.5, 47.35, 0), (7.72, 47.12, 0)], M["under"], 4)
    lathe(p, [(7.72, 47.12, 1), (7.8, 47.3, .97), (6.4, 47.62, .6), (5.15, 48.2, .2)], M["cap"], 8)
    lathe(p, [(x, y, v * .8) for x, y, v in dome(5.3, 47.25, 52.2, 9, .19)], M["cap"], 8)


def chan8(s, M):
    p = Kit(s)
    rows, last = [], -1
    for k in (-1, 0):
        for a, b, d in ((14, 17.2, -.16), (21, 24.8, -.16), (27, 29, .1), (59, 62.2, -.16)):
            rows += [(last, k + t(a), 0), (k + t(a), k + t(b), d)]
            last = k + t(b)
    rows.append((last, 1, 0))
    r = lambda v: 7.1 + .87 * v
    y = lambda v: 9.9 * (1 - v)
    lathe(p, [(r(v) + d, y(v), v) for v0, v1, d in rows[::-1] for v in (v1, v0)], M["banded"], 16)
    lathe(p, [(6.23, 19.8, 1), (4.4, 19.8, .7)], M["cap"], 4)
    lathe(p, [(4.4, 19.8, 1), (5.15, 22.1, 0)], M["panes"], 4)
    lathe(p, [(5.15, 22.1, 0), (6.36, 21.9, 0)], M["under"], 4)
    lathe(p, [(6.36, 21.9, 1), (6.52, 22.0, .99)] + [(x, y, v * .98) for x, y, v in dome(6.52, 22.2, 29.16, 10)], M["cap"], 8)


BUILDINGS = dict(b_chan_hi_2=chan2, b_chan_hi_3=chan3, b_chan_hi_5=chan5, b_chan_hi_7=chan7, b_chan_hi_8=chan8,
                 b_chan_hi_10=pointed(pentagon(11.32, 8.22, -4.32, 13.3, -13.99), .05, pentagon(6.43, 4.67, -2.46, 7.56, -7.95), 40.89, 43.98, .34),
                 b_chan_hi_13=pointed(pentagon(7.55, 5.48, -2.88, 8.87, -9.33), .04, pentagon(4.29, 3.11, -1.64, 5.04, -5.3), 35.78, 38.48, .24))
