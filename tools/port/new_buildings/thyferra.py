from PIL import Image, ImageDraw, ImageFilter

import kit
from kile import PI, Kit, at, cached, flat, inset, math, np, side, t
from taloraan import Sheet

STONE, SHADE, PALE, ROOF = (142, 134, 114), (97, 90, 73), (176, 168, 143), (96, 90, 79)
STEEL = (118, 118, 118)
SLITS = (19., 43.)


def rough(base, seed, k=12, grain=.12, w=64, h=64):
    return Sheet(base, seed, w, h, k, var=.06, grain=grain, streak=0.)


def pitted(s, seed, depth=.16, layered=True):
    h, w = s.a.shape[:2]
    grains, chips = kit.fb(h, w, 90, 90, seed, 2), kit.fb(h, w, *((16, 46) if layered else (40, 40)), seed + 3, 3)
    layers = kit.fb(h, w, 5, 22, seed + 6, 3)
    step = max(1, int(.2 * s.k))
    lit = (np.roll(grains, step, 0) - grains) * 3 + (np.roll(chips, step, 0) - chips) * 4
    holes = np.clip((.3 - chips) / .12, 0, 1)
    s.a *= (1 + np.clip(lit, -1, 1) * depth + (grains - .5) * depth * 1.5 + (layers - .5) * depth * 1.5 * layered - holes * depth * 1.4)[..., None]


def slit(s, x, y0, y1, wide=2.2):
    s.rect(x - wide - 1., y0 - 1., x + wide + 1., y1 + 1.2, (166, 158, 136))
    s.rect(x - wide - .9, y1 + .2, x + wide + 1., y1 + 1.2, (92, 85, 68))
    s.rect(x - wide, y0, x + wide, y1, (58, 53, 42))
    s.rect(x - wide + .9, y0 + .9, x + wide, y1, (10, 9, 7))
    for y in np.linspace(y0, y1, 5)[1:-1]:
        s.rect(x - wide + .9, y - .25, x + wide, y + .25, (62, 57, 46))


def weathered(s, rows):
    n = s.a.shape[0]
    y = np.arange(n) / s.k
    s.a *= np.interp(y, *zip(*rows))[:, None, None]


@cached
def stone(v=1):
    s = rough(STONE, 1101)
    weathered(s, [(0, 1.04), (12, .98), (22, .82), (44, .83), (52, .74), (64, .46)])
    pitted(s, 1102)
    for x in SLITS:
        slit(s, x, 5, 20)
    return s.out()


@cached
def bare(v=1):
    s = rough(STONE, 1103)
    weathered(s, [(0, 1.04), (12, .98), (22, .82), (44, .83), (52, .74), (64, .46)])
    pitted(s, 1104)
    return s.out()


@cached
def slab(v=1):
    s = rough(SHADE, 1105)
    pitted(s, 1106, .24)
    return s.out()


@cached
def panel(slits=True):
    s = rough(PALE, 1107)
    weathered(s, [(0, .8), (3, .98), (24, .98), (28, .86), (64, .86)])
    pitted(s, 1108, .22)
    for x in (11, 54) if slits else ():
        s.rect(x - 3.4, 0, x + 3.4, 64, (134, 126, 105))
        s.rect(x - 3.4, 0, x - 2.9, 64, (84, 77, 61))
        s.rect(x + 2.9, 0, x + 3.4, 64, (84, 77, 61))
        s.rect(x - 1.2, 0, x + 1.2, 64, (14, 13, 10))
    return s.out()


@cached
def ground(v=1):
    s = rough((150, 142, 120), 1109, grain=.06)
    pitted(s, 1110, .13, False)
    return s.out()


@cached
def crest(v=1):
    s = rough((158, 150, 129), 1115)
    pitted(s, 1116, .2)
    return s.out()


@cached
def boards(v=1):
    s = rough(ROOF, 1111)
    y = 0.
    while y < 64:
        e = min(y + s.r.uniform(3.4, 6.4), 64)
        s.mul(0, y, 64, e, s.r.uniform(.86, 1.2))
        s.mul(0, y, 64, y + .6, 1.25)
        s.mul(0, e - .9, 64, e, .55)
        y = e
    pitted(s, 1117, .2)
    return s.out()


@cached
def gate(v=1):
    s = rough((20, 18, 14), 1112, 16, .1)
    for x in np.arange(5, 62, 7.7):
        s.pipe(x - 1.3, x + 1.3, 0, 64, (58, 53, 43))
    for y in (3, 25, 40, 61):
        s.plate(0, y - 1.6, 64, y + 1.6, (54, 50, 41), .5, 1.3, .55)
    s.rect(0, 26.6, 64, 38.4, (12, 11, 9))
    return s.out()


def starbird(n=768):
    y, x = (np.mgrid[:n, :n] + .5) / n * 2.1 - 1.05
    keep = x * x + y * y < 1
    for way in (1, -1):
        a = x * way
        keep &= ~(((a - .43) / .33) ** 2 + ((y + .28) / .43) ** 2 < 1)
        keep &= ~((y < -.42) & (a > 0) & (a < .52 + (y + .42) * .12))
    im = Image.fromarray((keep * 255).astype(np.uint8))
    place = lambda q: [((a + 1.05) / 2.1 * n, (b + 1.05) / 2.1 * n) for a, b in q]
    half = [(0, -1.), (.07, -.86), (.17, -.76), (.29, -.7), (.25, -.56), (.13, -.47), (.1, -.36), (.11, -.18), (.17, .02), (.3, .2), (0, .34)]
    ImageDraw.Draw(im).polygon(place(half + [(-a, b) for a, b in half[::-1]]), fill=255)
    return im.filter(ImageFilter.GaussianBlur(n / 500))


@cached
def armour(badge=False):
    s = Sheet(STEEL, 1113, 64, 64, 14, var=.05, grain=.05, streak=.07)
    for x0, y0, x1, y1, g in ((0, 0, 15, 29, 1.02), (15, 0, 47, 29, 1.05), (47, 0, 64, 29, .99), (0, 30, 22, 64, .97), (22, 30, 56, 64, 1.02), (56, 30, 64, 64, .94)):
        s.mul(x0, y0, x1, y1, g)
    s.mul(0, 0, 64, 1, 1.25)
    s.rect(0, 28, 57, 28.8, (156, 156, 156))
    s.rect(0, 28.8, 57, 30, (70, 70, 71))
    s.mul(15, 0, 15.4, 28, .75)
    s.mul(56, 30, 56.5, 64, .72)
    for x0, y0, x1, y1 in ((50.5, 3, 60, 15.5),) + (() if badge else ((25.5, 5, 31, 12.5),)):
        s.rect(x0 - .5, y0 - .9, x1 + .5, y0 + .4, (54, 54, 55))
        s.plate(x0, y0, x1, y1, (138, 138, 138), .5, 1.18, .66)
        for x in (x0 + 1.2, x1 - 1.2):
            s.rect(x - .5, y1 - 1.9, x + .5, y1 - .9, (62, 62, 63))
    s.plate(23, 32, 52, 51.5, (122, 122, 122), .6, 1.22, .68)
    s.plate(25, 34, 50, 49.5, (114, 114, 115), .4, .8, 1.14)
    s.rect(30.4, 53.4, 46, 61, (142, 142, 142))
    s.rect(31.2, 54.2, 45.4, 60.4, (22, 22, 23))
    for x in np.arange(32.4, 45, 2.1):
        s.rect(x, 54.6, x + .9, 60, (92, 92, 93))
    for x0, y0, x1, y1, g in ((24.6, 54, 28.4, 60.5, 140), (49.4, 45, 54, 50, 96), (49, 54.5, 54.4, 62, 98), (9, 36, 14.5, 41, 104)):
        s.plate(x0, y0, x1, y1, (g, g, g), .4, 1.2, .62)
    s.mul(0, 61.6, 64, 64, .78)
    if badge:
        n = int(27 * s.k)
        mark = np.asarray(starbird().resize((n, n), Image.LANCZOS), float)[..., None] / 255 * .93
        x, y = int(17.4 * s.k), int(1 * s.k)
        s.a[y:y + n, x:x + n] = s.a[y:y + n, x:x + n] * (1 - mark) + np.array((92, 44, 58)) / 255 * mark
    return s.out()


@cached
def deck(v=1):
    s = Sheet((66, 66, 66), 1114, 64, 64, 12, var=.05, grain=.08, streak=0.)
    n = s.a.shape[0]
    y, x = (np.mgrid[:n, :n] + .5) / n * 64 - 32
    r, a = np.hypot(x, y), np.arctan2(y, x)
    s.a[(r > 26.2) & (r < 26.8)] *= 1.25
    s.a[(r > 26.8) & (r < 27.3)] *= .72
    s.a[r > 27.3] *= .93
    s.a[(np.abs((a / (PI / 4) + .5) % 1 - .5) * r * PI / 4 < .16) & (r > 6) & (r < 26)] *= .84
    s.rect(31.1, 35, 32.9, 58, (44, 44, 44))
    s.rect(32.9, 35, 33.4, 58, (86, 86, 86))
    s.a[r < 3.2] = .34
    s.a[r < 2.7] = .3
    s.a[r < 1.1] = .12
    return s.out()


def mats(s):
    m = {}
    for k, a in dict(stone=stone(), bare=bare(), slab=slab(), panel=panel(), pale=panel(False), rim=crest(), ground=ground(), boards=boards(), gate=gate(), armour=armour(), badge=armour(True), deck=deck()).items():
        m[k] = s.mat(k, (1, 1, 1), 0, .9, 0, 0, s.texture(a))
    for k, a, g in (("jamb", bare(), .5), ("shadow", bare(), .16)):
        m[k] = s.mat(k, (g, g, g), 0, .9, 0, 0, s.texture(a))
    for k, c in dict(steel=(84, 84, 85), clamp=(132, 132, 132), pipe=(214, 214, 214), edge=(74, 74, 75), dark=(22, 22, 23)).items():
        m[k] = s.mat(k, tuple((np.array(c) / 255) ** 2.2), 0, .8)
    return m


def doorway(f, wall, outline, depth, jamb, back):
    (a, low), (b, high), (c, _), (d, _) = outline
    (l0, r0), (l1, r1), (l2, r2) = f.limits(low), f.limits(high), f.limits(min(f.v))
    v = min(f.v)
    f.put([(l0, low, 0), (a, low, 0), (b, high, 0), (l1, high, 0)], wall)
    f.put([(d, low, 0), (r0, low, 0), (r1, high, 0), (c, high, 0)], wall)
    f.put([(l1, high, 0), (r1, high, 0), (r2, v, 0), (l2, v, 0)], wall)
    for (p, q), (r, z) in zip(outline, outline[1:]):
        f.put([(p, q, 0), (p, q, -depth), (r, z, -depth), (r, z, 0)], jamb)
    P = np.array([f.at(*q, -depth)[0] for q in (outline[1], outline[2], outline[3], outline[0])])
    U = np.array([(0, 0), (1, 0), (1, 1), (0, 1)], float)
    if (f.a[1] < f.a[0]) == (f.v[1] > f.v[0]):
        P, U = P[::-1], U[::-1]
    f.p.tri(np.array([P[[0, 1, 2]], P[[0, 2, 3]]]), np.array([U[[0, 1, 2]], U[[0, 2, 3]]]), back, 20)


def sheeted(f, mat=None, d=0.):
    lo, hi = f.ends()
    a, b = sorted(f.v)
    f.put([(lo, b, d), (hi, b, d), (hi, a, d), (lo, a, d)], mat)


def ledge(p, low, high, mat):
    n = len(low)
    for j in range(n):
        k = (j + 1) % n
        q = [low[j], low[k], high[k], high[j]]
        p.face(q, mat, [(x[0] * .25, x[2] * .25 + x[1] * .25) for x in q])


def floor(p, ring, mat, scale):
    p.face(ring, mat, [(x[0] * scale, x[2] * scale) for x in ring])


def ringed(r, corners):
    return np.array([(r * math.cos(2 * PI * k / corners), -r * math.sin(2 * PI * k / corners)) for k in range(corners)])


def striped(f, M, d=.12, middle="panel"):
    lo, hi = f.ends()
    a, b = t(23), t(51)
    for v0, v1, h, m in ((0, a, d, "slab"), (a, b, 0, middle), (b, 1, d, "slab")):
        f.put([(lo, v1, h), (hi, v1, h), (hi, v0, h), (lo, v0, h)], M[m])
    f.put([(lo, a, 0), (hi, a, 0), (hi, a, d), (lo, a, d)], M["shadow"])
    f.put([(lo, b, d), (hi, b, d), (hi, b, 0), (lo, b, 0)], M["rim"])


def cvl1(s, M):
    p = Kit(s)
    A, B, C, D = (ringed(r, 6) for r in (3.02, 3.32, 3.5, 3.85))
    door = 5
    for j in range(6):
        f = side(p, A, 0, B, 2.1, j, M["stone"], (.05, .95), (0, 1))
        if j == door:
            doorway(f, M["bare"], [(.23, 1), (.32, .35), (.68, .35), (.77, 1)], .32, M["jamb"], M["gate"])
        else:
            sheeted(f)
        sheeted(side(p, C, 1.93, C, 3.15, j, M["bare"], (1, 0), v=(.52, 1)))
        sheeted(side(p, D, 3.15, D, 4.73, j, M["slab"], (1, 0), v=(.42, 0)))
    ledge(p, at(B, 1.93, -.1), at(C, 1.93), M["shadow"])
    ledge(p, at(C, 3.15, -.1), at(D, 3.15), M["shadow"])
    inner = at(D, 4.73, -.24)
    ledge(p, at(D, 4.73), inner, M["rim"])
    sunk = at(D, 4.6, -.24)
    ledge(p, inner, sunk, M["jamb"])
    last, rise = sunk, 0.
    steps = 3
    for i in range(steps):
        r0, r1 = 1 - i / steps, 1 - (i + 1) / steps
        for j in range(6):
            k = (j + 1) % 6
            c = np.array((0, 4.6, 0))
            a, b = c + (sunk[j] - c) * r0, c + (sunk[k] - c) * r0
            d, e = c + (sunk[k] - c) * r1, c + (sunk[j] - c) * r1
            if i == steps - 1:
                p.face([a, b, c], M["boards"], [(0, 1), (r0, 1), (r0 / 2, 1 - r0)])
            else:
                p.face([a, b, d, e], M["boards"], [(0, r0), (r0, r0), ((r0 + r1) / 2, r1), ((r0 - r1) / 2, r1)])


def chamfered(x0, x1, z0, z1, c):
    return np.array([(x0 + c, z1), (x1 - c, z1), (x1, z1 - c), (x1, z0 + c), (x1 - c, z0), (x0 + c, z0), (x0, z0 + c), (x0, z1 - c)], float)


def box(x0, x1, z0, z1):
    return np.array([(x0, z1), (x1, z1), (x1, z0), (x0, z0)], float)


def cvl2(s, M):
    p = Kit(s)
    A = chamfered(-7.82, 5.02, -6.82, 6.02, 1.71)
    wide = [(0, 2), (0, .5)] * 4
    back = 4
    for j in range(8):
        f = side(p, A, 0, A, 4.6, j, M["stone"], wide[j])
        if j != back:
            sheeted(f)
    x0, x1, z, deep, y = -3., .2, -6.82, -4.8, 3.
    k = lambda x: (3.31 - x) / 9.42 * 2
    f = side(p, A, 0, A, 4.6, back, M["stone"], (0, 2))
    v = 1 - y / 4.6
    f.put([(0, 1, 0), (k(x1), 1, 0), (k(x1), v, 0), (0, v, 0)])
    f.put([(k(x0), 1, 0), (2, 1, 0), (2, v, 0), (k(x0), v, 0)])
    f.put([(0, v, 0), (2, v, 0), (2, 0, 0), (0, 0, 0)])
    sheeted(flat(p, (x1, 0, z), (x1, 0, deep), (x1, y, deep), (x1, y, z), M["bare"], (0, .6)), M["jamb"])
    sheeted(flat(p, (x0, 0, deep), (x0, 0, z), (x0, y, z), (x0, y, deep), M["bare"], (0, .6)), M["bare"])
    sheeted(flat(p, (x0, y, z), (x0, y, deep), (x1, y, deep), (x1, y, z), M["shadow"], (0, .6)), M["shadow"])
    doorway(flat(p, (x1, 0, deep), (x0, 0, deep), (x0, y, deep), (x1, y, deep), M["bare"], (0, 1)), M["bare"], [(.23, 1), (.32, .35), (.68, .35), (.77, 1)], .3, M["jamb"], M["gate"])
    ledge(p, at(A, 4.6), at(A, 4.6, -.3), M["rim"])
    ledge(p, at(A, 4.6, -.3), at(A, 4.42, -.3), M["jamb"])
    C = box(-6.2, 3.4, -5.2, 4.4)
    inner = at(A, 4.42, -.3)
    floor(p, inner, M["ground"], .16)
    for j in range(4):
        f = side(p, inset(C, .1), 4.42, inset(C, .1), 5.8, j, M["bare"], (0, 2), v=(1, .45))
        f.bands([(.45, .62, .1), (.62, 1, 0)])
    floor(p, at(C, 5.8), M["ground"], .16)
    G, H = box(-2.91, .11, -4.71, 3.91), box(-1.43, -1.37, -4.71, 3.91)
    for j in range(4):
        u = ((.27, .73), (.49, .51)) if j % 2 == 0 else ((0, 2), (0, 2))
        f = side(p, G, 5.8, H, 10.4, j, M["panel"], *u)
        striped(f, M, .09, "panel" if j % 2 else "pale")
    p.face(at(H, 10.4, .09), M["rim"], [(0, 1), (1, 1), (1, 0), (0, 0)])


def cvl3(s, M):
    p = Kit(s)
    X0, X1, Z0, Z1 = -1.6, 4., -4.6, 6.6
    T = box(X0, X1, Z0, Z1)
    for j in range(4):
        sheeted(side(p, T, 1.4 if j % 2 == 0 else 3.9, T, 4.8, j, M["stone"], (0, 2) if j % 2 == 0 else (0, 4), v=(1, 0) if j % 2 == 0 else (.27, 0)))
    ledge(p, at(T, 4.8), at(T, 4.8, -.26), M["rim"])
    ledge(p, at(T, 4.8, -.26), at(T, 4.66, -.26), M["jamb"])
    floor(p, at(T, 4.66, -.26), M["ground"], .2)
    for x0, x1, out in ((-2., 0., 3), (2.4, 4.4, 1)):
        W = box(x0, x1, -5.6, 7.6)
        for j in range(4):
            long = j % 2
            striped(side(p, inset(W, .12), 0, inset(W, .12), 4., j, M["panel"], (0, 4) if long else (0, 1)), M)
        floor(p, at(W, 4.), M["slab"], .25)
    for z0, z1 in ((-4.4, -2.4), (4.4, 6.4)):
        for way, x, far in ((1, 4.3, 5.8), (-1, -1.9, -3.4)):
            low = box(*sorted((x, far)), z0, z1)
            high = box(*sorted((x, x + way * .22)), z0, z1)
            low, high = inset(low, .05), np.array(high)
            high[:, 1] = low[:, 1]
            for j in range(4):
                if (j, way) in ((3, 1), (1, -1)):
                    continue
                striped(side(p, low, 0, high, 4., j, M["panel"], (.22, .78) if j % 2 else (.23, .77)), M, .05)
            p.face(at(high, 4., .05), M["rim"], [(0, 1), (1, 1), (1, 0), (0, 0)])
    for z, way in ((5.6, 1), (-3.6, -1)):
        a, b = ((0., 2.4) if way > 0 else (2.4, 0.))
        f = flat(p, (a, 0, z), (b, 0, z), (b, 1.4, z), (a, 1.4, z), M["bare"], (0, 1))
        for i in (0, 1):
            half = flat(p, (a + (b - a) * i / 2, 0, z), (a + (b - a) * (i + 1) / 2, 0, z), (a + (b - a) * (i + 1) / 2, 1.4, z), (a + (b - a) * i / 2, 1.4, z), M["bare"], (0, 1))
            doorway(half, M["jamb"], [(.23, 1), (.32, .35), (.68, .35), (.77, 1)], .2, M["shadow"], M["gate"])
        q = [(0., 1.4, z), (0., 1.4, z + way), (2.4, 1.4, z + way), (2.4, 1.4, z)]
        p.face(q if way > 0 else q[::-1], M["shadow"], [(0, 0), (0, 1), (1, 1), (1, 0)])


def octagon(x, z):
    return np.array([(z, x), (x, z), (x, -z), (z, -x), (-z, -x), (-x, -z), (-x, z), (-z, x)], float)


def pipes(p, M, x0, x1, low, high):
    (y0, z0), (y1, z1) = low, high
    r = (x1 - x0) / 8
    n = 5
    a = np.linspace(0, PI, n)
    for i in range(4):
        c = x0 + r * (2 * i + 1)
        foot, top = ([np.array((c + r * .97 * math.cos(q), y, z - r * 2.1 * math.sin(q))) for q in a] for y, z in (low, high))
        P = []
        for j in range(n - 1):
            P += [(foot[j], foot[j + 1], top[j + 1]), (foot[j], top[j + 1], top[j])]
        p.tri(np.array(P), np.zeros((len(P), 3, 2)), M["pipe"], 70)
    q = box(x0 - .03, x1 + .03, z1 - .32, z1 + .3)
    for j in (1, 2, 3):
        sheeted(side(p, q, y1 - .16, q, y1, j, M["clamp"]))
    p.face(at(q, y1), M["clamp"], [(0, 1), (1, 1), (1, 0), (0, 0)])


def tank(s, M):
    p = Kit(s)
    for low, high, y0, y1, top in (((3.05, 1.26), (2.96, 1.22), 0, 2.1, 2.6), ((2.35, .98), (2.28, .95), 2.12, 3.74, 4.12)):
        A, B = octagon(*low), octagon(*high)
        for j in range(8):
            badge = j in (1, 5, 7)
            f = side(p, A, y0, B, y1, j, M["badge" if badge else "armour"])
            sheeted(f)
            if j != 3:
                f.box(t(23), t(52), t(32), t(51.5), 0, .05, None, M["edge"])
        rim, inner = at(B, y1), at(B, y1, -.13)
        ledge(p, rim, inner, M["steel"])
        ledge(p, inner, at(B, y1 - .1, -.13), M["dark"])
        ring = at(B, y1 - .1, -.13)
        k = 1 / (2 * np.abs(ring[:, 0]).max())
        c = np.array((0, top, 0))
        for j in range(8):
            q = [ring[j], ring[(j + 1) % 8], c]
            p.face(q, M["deck"], [(.5 + x[0] * k, .5 + x[2] * k) for x in q])
    pipes(p, M, -.36, .69, (0., -2.9), (2.03, -2.82))
    pipes(p, M, -.46, .54, (2.02, -2.22), (3.67, -2.16))


BUILDINGS = dict(i_bacta_cvl1=cvl1, i_bacta_cvl2=cvl2, i_bacta_cvl3=cvl3, r_bacta_hi=tank)
