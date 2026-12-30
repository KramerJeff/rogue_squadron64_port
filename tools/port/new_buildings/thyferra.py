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


TILE = 4.
WALL, TRIM, DARK, TIMBER = (158, 144, 116), (186, 174, 146), (112, 100, 80), (112, 84, 56)


def blocks(base, seed, courses=8, across=4, spread=.13, joint=.42):
    s = rough(base, seed, 14, .06)
    h = 64 / courses
    for i in range(courses):
        cut = np.sort(np.arange(across) * 64 / across + s.r.uniform(-3, 3, across) + (32 / across if i % 2 else 0))
        for x0, x1 in zip(cut, np.append(cut[1:], cut[0] + 64)):
            tone = np.array(base, float) * s.r.uniform(1 - spread, 1 + spread) * (1 + s.r.uniform(-.03, .03, 3))
            for shift in (0, -64):
                a, b, c, d = x0 + shift + joint / 2, i * h + joint / 2, x1 + shift - joint / 2, (i + 1) * h - joint / 2
                if c > 0 and a < 64:
                    s.rect(a - joint, b - joint, c + joint, d + joint, tuple(np.array(base) * .42))
                    s.rect(a, b, c, d, tone)
                    s.mul(a, b, c, b + .4, 1.2)
                    s.mul(a, b, a + .3, d, 1.1)
                    s.mul(a, d - .5, c, d, .74)
                    s.mul(c - .3, b, c, d, .84)
    pitted(s, seed + 1, .13, False)
    return s.out()


@cached
def wall(v=1):
    return blocks(WALL, 1201)


@cached
def footing(v=1):
    return blocks(DARK, 1203, 4, 3, .1, .5)


@cached
def trim(v=1):
    s = rough(TRIM, 1205, grain=.06)
    pitted(s, 1206, .12, False)
    return s.out()


@cached
def timber(v=1):
    s = Sheet(TIMBER, 1207, 64, 64, 14, var=.05, grain=.05, streak=0.)
    n = s.a.shape[0]
    y = 0.
    while y < 63.9:
        e = min(y + 6.4, 64)
        s.mul(0, y, 64, e, s.r.uniform(.8, 1.22))
        s.mul(0, y, 64, y + .5, 1.25)
        s.mul(0, e - .7, 64, e, .4)
        x = s.r.uniform(4, 60)
        s.mul(x, y, x + .5, e, .45)
        y = e
    s.a *= (1 + (kit.fb(n, n, 3, 90, 1208, 3) - .5) * .45)[..., None]
    return s.out()


@cached
def flags(v=1):
    return blocks((140, 130, 108), 1209, 5, 5, .1, .4)


@cached
def pane(v=1):
    s = Sheet((9, 9, 10), 1211, 32, 64, 10, var=.05, grain=.03, streak=0.)
    s.grad(0, 0, 32, 64, .6, 1.25)
    s.rect(0, 0, 32, 2, (30, 24, 18))
    s.rect(0, 0, 2.5, 64, (30, 24, 18))
    s.rect(29.5, 0, 32, 64, (30, 24, 18))
    s.rect(14.4, 0, 17.6, 64, (34, 27, 20))
    for y in (20, 41):
        s.rect(0, y, 32, y + 2.6, (34, 27, 20))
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
def armour(kind="plain"):
    s = Sheet((150, 150, 146), 1113, 64, 64, 14, var=.04, grain=.04, streak=.03)
    for x0, y0, x1, y1, g in ((0, 0, 14, 30, .95), (14, 0, 50, 30, 1.05), (50, 0, 64, 30, .98), (0, 30, 20, 64, 1.03), (20, 30, 64, 64, .96)):
        s.plate(x0, y0, x1, y1, None, .5, 1.16, .66)
        s.mul(x0, y0, x1, y1, g)
        for x in (x0 + 1.8, x1 - 1.8):
            for y in (y0 + 2, y1 - 2):
                s.rect(x - .4, y - .4, x + .4, y + .4, (84, 84, 82))
    s.rect(0, 57, 64, 60.5, (150, 92, 48))
    s.mul(0, 56.6, 64, 57, .6)
    s.mul(0, 60.5, 64, 61, .6)
    s.rect(2.5, 37, 12, 50, (74, 76, 78))
    for y in np.arange(38.4, 49, 2.1):
        s.rect(3.4, y, 11.1, y + 1, (30, 31, 33))
    if kind == "badge":
        n, w = int(46 * s.k), int(32 * s.k)
        mark = np.asarray(starbird().resize((w, n), Image.LANCZOS), float)[..., None] / 255 * .95
        x, y = int(16 * s.k), int(5 * s.k)
        s.a[y:y + n, x:x + w] = s.a[y:y + n, x:x + w] * (1 - mark) + np.array((150, 40, 42)) / 255 * mark
    return s.out()


@cached
def bacta(v=1):
    s = Sheet((92, 190, 206), 1213, 32, 64, 10, var=.08, grain=.02, streak=0.)
    s.grad(0, 0, 32, 64, 1.12, .6)
    for i in range(26):
        x, y, r = s.r.uniform(4, 28), s.r.uniform(8, 60), s.r.uniform(.5, 1.5)
        s.poly([(x + r * math.cos(q), y + r * math.sin(q)) for q in np.linspace(0, 2 * PI, 14)], (190, 238, 240))
    s.rect(0, 0, 32, 5, (44, 70, 78))
    for y in range(12, 60, 8):
        s.rect(0, y, 7, y + .9, (22, 50, 56))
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
    for k, a in dict(wall=wall(), footing=footing(), trim=trim(), timber=timber(), flags=flags(), gate=gate(), armour=armour(), badge=armour("badge"), deck=deck()).items():
        m[k] = s.mat(k, (1, 1, 1), 0, .9, 0, 0, s.texture(a))
    for k, a, g in (("jamb", trim(), .5), ("shadow", wall(), .2), ("beam", timber(), .8), ("under", timber(), .25)):
        m[k] = s.mat(k, (g, g, g), 0, .9, 0, 0, s.texture(a))
    for k, a, g in (("pane", pane(), 0), ("bacta", bacta(), .3)):
        m[k] = s.mat(k, (1, 1, 1), 0, .6, g, 0, s.texture(a))
    for k, c in dict(steel=(104, 105, 104), rim=(74, 75, 75), pipe=(150, 150, 146), clamp=(82, 80, 76), copper=(150, 88, 50), pipe_top=(78, 78, 76), copper_top=(84, 50, 30), edge=(74, 74, 75), dark=(22, 22, 23)).items():
        m[k] = s.mat(k, tuple((np.array(c) / 255) ** 2.2), 0, .7)
    return m


def X(x):
    return x / TILE


def Y(y):
    return -y / TILE


def masonry(p, low, y0, high, y1, j, mat):
    k = (j + 1) % len(low)
    a, b = (np.linalg.norm(np.subtract(r[j], r[k])) / 2 for r in (low, high))
    return side(p, low, y0, high, y1, j, mat, (-X(a), X(a)), (-X(b), X(b)), v=(Y(y0), Y(y1)))


def block(f, x0, x1, y0, y1, d0, d1, mat, edge=None):
    f.box(X(x0), X(x1), Y(y1), Y(y0), d0, d1, mat, edge)


def band(f, y0, y1, mat=None, d=0.):
    lo, hi = f.ends()
    f.put([(lo, Y(y0), d), (hi, Y(y0), d), (hi, Y(y1), d), (lo, Y(y1), d)], mat)


def shelf(f, y, d0, d1, mat):
    lo, hi = f.ends()
    f.put([(lo, Y(y), d0), (hi, Y(y), d0), (hi, Y(y), d1), (lo, Y(y), d1)], mat)



def pierced(f, y0, y1, holes, h0, h1, depth, M, glass="pane", mat=None):
    lo, hi = f.ends()
    band(f, y0, h0, mat)
    band(f, h1, y1, mat)
    edges = [lo] + [X(x) for one in holes for x in one] + [hi]
    for a, b in zip(edges[::2], edges[1::2]):
        f.put([(a, Y(h0), 0), (b, Y(h0), 0), (b, Y(h1), 0), (a, Y(h1), 0)], mat)
    for x0, x1 in holes:
        q = [(X(x0), Y(h0)), (X(x0), Y(h1)), (X(x1), Y(h1)), (X(x1), Y(h0))]
        for a, b in zip(q, q[1:] + q[:1]):
            f.put([(*a, 0), (*a, -depth), (*b, -depth), (*b, 0)], M["jamb"])
        f.picture(X(x0), X(x1), Y(h1), Y(h0), -depth, M[glass])


def framed(f, x0, x1, y0, y1, M, out=.12):
    w = x1 - x0
    block(f, x0 - w * .55, x1 + w * .55, y1, y1 + .2, 0, out, M["trim"])
    block(f, x0 - w * .4, x1 + w * .4, y0 - .13, y0, 0, out, M["trim"])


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


def portal(f, w0, w1, y0, y1, depth, M, frame=.3, out=.28):
    q = [(-X(w0), Y(y0)), (-X(w1), Y(y1)), (X(w1), Y(y1)), (X(w0), Y(y0))]
    doorway(f, f.mat, q, depth, M["jamb"], M["gate"])
    for way in (-1, 1):
        f.plate([(way * X(w0), Y(y0)), (way * X(w1), Y(y1)), (way * X(w1 + frame), Y(y1)), (way * X(w0 + frame), Y(y0))], 0, out, M["trim"])
    block(f, -w1 - frame * 1.5, w1 + frame * 1.5, y1, y1 + frame * 1.1, 0, out * 1.3, M["trim"])


def rows(f, step, w, y0, y1, d0, d1, mat, edge=None, off=0.):
    lo, hi = f.limits(Y((y0 + y1) / 2))
    wide = (hi - lo) * TILE
    n = max(int(round(wide / step)), 1)
    for i in range(n):
        x = (i + .5 + off) * wide / n - wide / 2
        block(f, x - w / 2, x + w / 2, y0, y1, d0, d1, mat, edge)


def posts(f, w, y0, y1, d, mat):
    f.posts(X(w), Y(y1), Y(y0), 0, d, mat)


def ledge(p, low, high, mat):
    n = len(low)
    for j in range(n):
        k = (j + 1) % n
        q = [low[j], low[k], high[k], high[j]]
        wide = np.linalg.norm(q[1] - q[0]) / TILE
        deep = max(np.linalg.norm(q[3] - q[0]) / TILE, .05)
        p.face(q, mat, [(0, deep), (wide, deep), (wide, 0), (0, 0)])


def floor(p, ring, mat, scale=1 / TILE):
    p.face(ring, mat, [(x[0] * scale, x[2] * scale) for x in ring])


def coping(p, poly, y, inside, M, over=.14, thick=.2):
    out = inset(poly, -over)
    ledge(p, at(poly, y - thick), at(out, y - thick), M["shadow"])
    ledge(p, at(out, y - thick), at(out, y), M["trim"])
    ledge(p, at(out, y), at(poly, y, -inside), M["trim"])


def ringed(r, corners):
    return np.array([(r * math.cos(2 * PI * k / corners), -r * math.sin(2 * PI * k / corners)) for k in range(corners)])


def rafter(p, a, b, w, h, mat):
    a, b = np.array(a, float), np.array(b, float)
    out = (b - a) / np.linalg.norm(b - a)
    across = np.cross(out, (0, 1, 0))
    across *= w / 2 / np.linalg.norm(across)
    up = np.array((0, h, 0))
    q = [a - across, a + across, b + across, b - across]
    top = [x + up for x in q]
    long = np.linalg.norm(b - a) / TILE
    for i, u in ((0, .1), (1, long), (2, .1), (3, long)):
        k = (i + 1) % 4
        p.face([q[i], q[k], top[k], top[i]], mat, [(0, .1), (u, .1), (u, 0), (0, 0)])
    p.face(top, mat, [(0, 0), (0, .1), (long, .1), (long, 0)])


def cvl1(s, M):
    p = Kit(s)
    A, B, C, D = (ringed(r, 6) for r in (3.02, 3.32, 3.5, 3.78))
    door = 5
    for j in range(6):
        f = masonry(p, A, 0, B, 2.1, j, M["wall"])
        if j == door:
            portal(f, .74, .52, 0, 1.42, .42, M)
        else:
            pierced(f, 0, 2.1, [(-.86, -.5), (.5, .86)], 1.02, 1.66, .3, M)
            for x in (-.68, .68):
                framed(f, x - .18, x + .18, 1.02, 1.66, M)
            block(f, -1.7, 1.7, 0, .36, 0, .13, M["footing"])
        posts(f, .34, 0, 1.94, .13, M["trim"])
        g = masonry(p, C, 2.1, C, 3.15, j, M["wall"])
        band(g, 2.1, 3.15)
        rows(g, .95, .24, 2.7, 2.93, 0, .42, M["beam"], M["beam"])
        g = masonry(p, D, 3.15, D, 4.5, j, M["footing"])
        band(g, 3.15, 4.5)
        posts(g, .42, 3.15, 4.32, .12, M["wall"])
    ledge(p, at(B, 2.1, -.1), at(C, 2.1), M["shadow"])
    ledge(p, at(C, 3.15, -.1), at(D, 3.15), M["under"])
    coping(p, D, 4.55, .3, M)
    ledge(p, at(D, 4.55, -.3), at(D, 4.2, -.3), M["jamb"])
    ring, y = inset(D, .3), 4.2
    for r, h in ((2.5, 4.62), (1.7, 4.96), (.92, 5.22)):
        eave = ringed(r + .2, 6)
        lip = ringed(r + .2, 6)
        ledge(p, at(ring, y), at(ringed(r, 6), h - .12), M["timber"])
        ledge(p, at(ringed(r, 6), h - .12), at(lip, h - .06), M["under"])
        ledge(p, at(lip, h - .06), at(eave, h + .04), M["beam"])
        ring, y = eave, h + .04
    ledge(p, at(ring, y), at(ringed(.42, 6), 5.6), M["timber"])
    ledge(p, at(ringed(.42, 6), 5.6), at(ringed(.36, 6), 5.86), M["trim"])
    floor(p, at(ringed(.36, 6), 5.86), M["trim"])


def chamfered(x0, x1, z0, z1, c):
    return np.array([(x0 + c, z1), (x1 - c, z1), (x1, z1 - c), (x1, z0 + c), (x1 - c, z0), (x0 + c, z0), (x0, z0 + c), (x0, z1 - c)], float)


def box(x0, x1, z0, z1):
    return np.array([(x0, z1), (x1, z1), (x1, z0), (x0, z0)], float)


def cvl2(s, M):
    p = Kit(s)
    A = chamfered(-7.82, 5.02, -6.82, 6.02, 1.71)
    back = 4
    slots = [(-3.5, -2.9), (-1.5, -.9), (.9, 1.5), (2.9, 3.5)]
    for j in range(8):
        f = masonry(p, A, 0, A, 4.4, j, M["wall"])
        if j == back:
            continue
        holes = slots if j % 2 == 0 else [(-.3, .3)]
        pierced(f, 0, 4.4, holes, 2.55, 3.7, .4, M)
        for x0, x1 in holes:
            framed(f, x0, x1, 2.55, 3.7, M, .16)
        block(f, -5, 5, 0, .62, 0, .22, M["footing"])
        posts(f, .4, 0, 4.2, .2, M["trim"])
        if j % 2 == 0:
            for x in (-2.2, 0, 2.2):
                block(f, x - .28, x + .28, .62, 4.2, 0, .2, M["wall"])
    f = masonry(p, A, 0, A, 4.4, back, M["wall"])
    mid, half, high = .005, 1.6, 3.
    pierced(f, high + .35, 4.4, [], 3.9, 4.0, .1, M)
    lo, hi = f.ends()
    for a, b in ((lo, X(mid - half)), (X(mid + half), hi)):
        f.put([(a, Y(0), 0), (b, Y(0), 0), (b, Y(high + .35), 0), (a, Y(high + .35), 0)])
    f.put([(X(mid - half), Y(high), 0), (X(mid + half), Y(high), 0), (X(mid + half), Y(high + .35), 0), (X(mid - half), Y(high + .35), 0)])
    for x in (-3.6, 3.6):
        f.picture(X(x - .3), X(x + .3), Y(3.7), Y(2.55), .01, M["pane"])
        framed(f, x - .3, x + .3, 2.55, 3.7, M, .16)
        block(f, x - 1.05, x + 1.05, 0, .62, 0, .22, M["footing"])
    posts(f, .4, 0, 4.2, .2, M["trim"])
    for way in (-1, 1):
        x = mid + way * (half + .32)
        block(f, x - .32, x + .32, 0, 3.05, 0, .55, M["trim"])
    block(f, mid - half - .95, mid + half + .95, 3.05, 3.6, 0, .75, M["trim"])
    block(f, mid - half - .7, mid + half + .7, 3.6, 3.85, 0, .5, M["wall"])
    x0, x1, z, deep = -3., .2, -6.82, -4.8
    for a, b in (((x1, z), (x1, deep)), ((x0, deep), (x0, z))):
        g = flat(p, (a[0], 0, a[1]), (b[0], 0, b[1]), (b[0], high, b[1]), (a[0], high, a[1]), M["jamb"], (0, .5), v=(0, -.75))
        g.put([(0, 0, 0), (.5, 0, 0), (.5, -.75, 0), (0, -.75, 0)])
    p.face([np.array(q, float) for q in ((x0, high, z), (x0, high, deep), (x1, high, deep), (x1, high, z))], M["under"], [(0, 0), (0, .5), (.8, .5), (.8, 0)])
    g = flat(p, (x1, 0, deep), (x0, 0, deep), (x0, high, deep), (x1, high, deep), M["wall"], (-X(1.6), X(1.6)), v=(Y(0), Y(high)))
    portal(g, .95, .7, 0, 2.1, .4, M, .22, .2)
    coping(p, A, 4.6, .5, M, .25, .3)
    ledge(p, at(A, 4.6, -.5), at(A, 4.3, -.5), M["jamb"])
    floor(p, at(A, 4.3, -.5), M["flags"])
    C = box(-6.2, 3.4, -5.2, 4.4)
    y, ring = 4.3, C
    for top, less in ((4.85, .0), (5.35, .55), (5.8, 1.1)):
        q = inset(C, less) if less else C
        for j in range(4):
            band(masonry(p, q, y, q, top, j, M["wall"]), y, top)
        inner = inset(C, less + .55) if top < 5.8 else None
        if inner is not None:
            ledge(p, at(q, top), at(inner, top), M["trim"])
        else:
            floor(p, at(q, top), M["flags"])
        y = top
    G, H = box(-2.92, .12, -4.05, 3.25), box(-1.55, -1.25, -4.05, 3.25)
    for j in range(4):
        f = masonry(p, G, 5.8, H, 10.1, j, M["wall"])
        if j % 2:
            xs = (-2.45, -.82, .82, 2.45)
            pierced(f, 5.8, 10.1, [(x - .24, x + .24) for x in xs], 6.9, 8.3, .22, M)
            for x in (-3.3, -1.63, 0, 1.63, 3.3):
                block(f, x - .26, x + .26, 5.8, 8.7, 0, .26, M["trim"])
        else:
            band(f, 5.8, 10.1)
            f.picture(X(-.24), X(.24), Y(8.1), Y(6.8), .02, M["pane"])
            framed(f, -.24, .24, 6.8, 8.1, M, .14)
        block(f, -4, 4, 5.8, 6.3, 0, .34, M["footing"])
    for way in (-1, 1):
        low, top = np.array((-1.4 + way * 1.34, 8.42)), np.array((-1.4, 10.62))
        d = (top - low) / np.linalg.norm(top - low)
        n = np.array((d[1], -d[0])) * way * .16
        z0, z1 = -4.75, 3.95
        q = [low, low + n, top + np.array((0, .2)), top - np.array((0, .2))]
        at3 = lambda e, zz: np.array((e[0], e[1], zz))
        out = [at3(q[1], z0), at3(q[1], z1), at3(q[2], z1), at3(q[2], z0)]
        inn = [at3(q[0], z0), at3(q[0], z1), at3(q[3], z1), at3(q[3], z0)]
        eave = [at3(q[0], z0), at3(q[0], z1), at3(q[1], z1), at3(q[1], z0)]
        wide = 8.7 / TILE
        uv = [(0, .62), (wide, .62), (wide, 0), (0, 0)]
        p.face(out[::-1] if way > 0 else out, M["timber"], uv[::-1] if way > 0 else uv)
        p.face(inn if way > 0 else inn[::-1], M["under"], uv if way > 0 else uv[::-1])
        p.face(eave[::-1] if way > 0 else eave, M["beam"], ([(0, .1), (wide, .1), (wide, 0), (0, 0)])[::-way])
        for zz, end in ((z0, -1), (z1, 1)):
            e = [at3(x, zz) for x in q]
            p.face(e if way * end > 0 else e[::-1], M["beam"], [(0, .1), (0, 0), (.6, 0), (.6, .1)] if way * end > 0 else [(.6, .1), (.6, 0), (0, 0), (0, .1)])
    rafter(p, (-1.4, 10.6, -5.05), (-1.4, 10.6, 4.25), .34, .32, M["beam"])


def cvl3(s, M):
    p = Kit(s)
    T = box(-1.6, 4., -4.6, 6.6)
    for j in range(4):
        long = j % 2
        f = masonry(p, T, 3.6 if long else 1.4, T, 4.75, j, M["wall"])
        if long:
            pierced(f, 3.6, 4.75, [(x + q - .13, x + q + .13) for x in np.arange(-4.2, 4.3, 2.8) for q in (-.4, .4)], 4.18, 4.6, .2, M)
        else:
            pierced(f, 1.4, 4.75, [(-1.75, -1.35), (-.65, -.25), (.25, .65), (1.35, 1.75)], 3.45, 4.25, .3, M)
            block(f, -2.1, 2.1, 3.1, 3.3, 0, .14, M["trim"])
            block(f, -1.3, 1.3, 1.4, 1.75, 0, .3, M["trim"])
    coping(p, T, 5., .3, M, .22, .25)
    ledge(p, at(T, 5., -.3), at(T, 4.72, -.3), M["jamb"])
    floor(p, at(T, 4.72, -.3), M["flags"])
    for z in np.linspace(-3.4, 5.4, 6):
        rafter(p, (-1.95, 4.66, z), (4.35, 4.66, z), .36, .44, M["beam"])
    for x0, x1, way in ((-2., 0., -1), (2.4, 4.4, 1)):
        W = box(x0, x1, -5.6, 7.6)
        for j in range(4):
            long = j % 2
            f = masonry(p, W, 0, W, 3.85, j, M["wall"])
            if long and (j == 1) == (way > 0):
                bays = (-4.9, -1.65, 1.65, 4.9)
                pierced(f, 0, 3.85, [(x + q - .2, x + q + .2) for x in bays[1:3] for q in (-.55, .55)], 1.2, 2.5, .3, M)
                for x in (-3.3, 0., 3.3):
                    block(f, x - .42, x + .42, .7, 2.9, 0, .24, M["trim"])
            else:
                band(f, 0, 3.85)
                if not long:
                    f.picture(X(-.22), X(.22), Y(2.5), Y(1.2), .012, M["pane"])
                    framed(f, -.22, .22, 1.2, 2.5, M, .14)
            if long and (j == 1) != (way > 0):
                continue
            wide = 7. if long else 1.2
            block(f, -wide, wide, 0, .7, 0, .2, M["footing"])
            block(f, -wide, wide, 2.9, 3.3, 0, .2, M["footing"])
            rows(f, .82, .24, 3.42, 3.66, 0, .34, M["beam"])
        coping(p, W, 4.05, .3, M, .2, .22)
        floor(p, at(W, 4.05, -.3), M["footing"])
        for z0, z1 in ((-4.5, -2.3), (4.3, 6.5)):
            face = x1 if way > 0 else x0
            for reach, y0, y1, slope in ((1.4, 0, 1.5, .22), (.98, 1.5, 2.75, .18), (.6, 2.75, 3.6, .16)):
                a, b = sorted((face - way * .05, face + way * reach))
                c, d = sorted((face - way * .05, face + way * (reach - slope)))
                low, high = box(a, b, z0, z1), box(c, d, z0 + .08, z1 - .08)
                for j in range(4):
                    if j == (3 if way > 0 else 1):
                        continue
                    band(masonry(p, low, y0, high, y1, j, M["wall"]), y0, y1)
                floor(p, at(high, y1), M["trim"])
    for z, way in ((5.6, 1), (-3.6, -1)):
        a, b = (0., 2.4) if way > 0 else (2.4, 0.)
        for i in (0, 1):
            q = lambda k: a + (b - a) * k / 2
            half = flat(p, (q(i), 0, z), (q(i + 1), 0, z), (q(i + 1), 1.4, z), (q(i), 1.4, z), M["jamb"], (-X(.6), X(.6)), v=(Y(0), Y(1.4)))
            portal(half, .4, .32, 0, 1.08, .25, M, .1, .12)
        q = [np.array(x, float) for x in ((0., 1.4, z), (0., 1.4, z + way), (2.4, 1.4, z + way), (2.4, 1.4, z))]
        p.face(q if way > 0 else q[::-1], M["shadow"], [(0, 0), (0, .25), (.6, .25), (.6, 0)])


SECTORS, EACH = 8, 2


def turned(p, r0, y0, r1, y1, mat, uv=None, ang=50, only=None, scale=.25):
    n = SECTORS * EACH
    P, U = {}, {}
    for i in range(n):
        j = i // EACH
        m = mat(j) if callable(mat) else mat
        a, b = ((k / EACH - .5) * 2 * PI / SECTORS for k in (i, i + 1))
        pt = lambda r, y, q: np.array((r * math.cos(q), y, -r * math.sin(q)))
        q = [pt(r0, y0, a), pt(r0, y0, b), pt(r1, y1, b), pt(r1, y1, a)]
        if uv == "flat":
            e = [(.5 + x[0] * scale, .5 + x[2] * scale) for x in q]
        else:
            u0, u1 = (i % EACH) / EACH, (i % EACH + 1) / EACH
            e = [(u0, 1), (u1, 1), (u1, 0), (u0, 0)]
        P.setdefault(m, []).extend([[q[0], q[1], q[2]], [q[0], q[2], q[3]]])
        U.setdefault(m, []).extend([[e[0], e[1], e[2]], [e[0], e[2], e[3]]])
    for m in P:
        p.tri(np.array(P[m]), np.array(U[m]), m, ang)


def bent(p, points, r, mat, top, n=4):
    points = [np.array(q, float) for q in points]
    rings = []
    for i, c in enumerate(points):
        d = points[min(i + 1, len(points) - 1)] - points[max(i - 1, 0)]
        d /= np.linalg.norm(d)
        u = np.array((1., 0, 0))
        w = np.cross(d, u)
        rings.append(np.array([c + r * (math.cos(q) * u + math.sin(q) * w) for q in np.arange(n) * 2 * PI / n]))
    P = []
    for a, b in zip(rings, rings[1:]):
        for i in range(n):
            k = (i + 1) % n
            P += [(a[i], a[k], b[k]), (a[i], b[k], b[i])]
    P = np.array(P)
    out = np.cross(P[:, 1] - P[:, 0], P[:, 2] - P[:, 0])
    high = out[:, 1] > .35 * np.linalg.norm(out, axis=1)
    for part, m in ((P[~high], mat), (P[high], top)):
        p.tri(part, np.zeros((len(part), 3, 2)), m, 70)


def tank(s, M):
    p = Kit(s)
    for r, y0, y1, inner, top in ((3.12, 0., 2.05, 2.42, 2.28), (2.4, 2.1, 3.62, 0, 0)):
        turned(p, r + .1, y0, r, y0 + .24, M["steel"])
        badge = lambda j: M["badge" if j in (0, 4, 6) else "armour"]
        turned(p, r, y0 + .24, r - .06, y1 - .2, badge)
        turned(p, r - .06, y1 - .2, r + .08, y1 - .14, M["dark"], ang=20)
        turned(p, r + .08, y1 - .14, r + .08, y1, M["steel"])
        turned(p, r + .08, y1, r - .12, y1 + .06, M["rim"])
        if inner:
            turned(p, r - .12, y1 + .06, inner, top, M["deck"], "flat", scale=1 / 6.4)
        for j in range(8):
            q = (j - .5) * PI / 4
            c, d = np.array((math.cos(q), 0, -math.sin(q))), np.array((math.sin(q), 0, math.cos(q)))
            a = [c * (r - .02) + d * w + np.array((0, y, 0)) for w, y in ((.09, y0 + .1), (-.09, y0 + .1), (-.09, y1 - .12), (.09, y1 - .12))]
            b = [x + c * .14 for x in a]
            p.face(b, M["steel"], [(0, 1), (1, 1), (1, 0), (0, 0)])
            for i, k in ((0, 3), (2, 1)):
                p.face([a[i], b[i], b[k], a[k]], M["edge"], [(0, 1), (1, 1), (1, 0), (0, 0)])
    high = ((2.28, 3.68, 1.75, 3.93), (1.75, 3.93, .95, 4.1))
    for one in high:
        turned(p, *one, M["deck"], "flat", 60, scale=1 / 4.8)
    turned(p, .95, 4.1, .88, 4.3, M["steel"])
    n = SECTORS * EACH
    p.face([np.array((.88 * math.cos(q), 4.3, -.88 * math.sin(q))) for q in (np.arange(n) - EACH / 2) * 2 * PI / n], M["clamp"], [(0, 0)] * n)
    for j in (1, 3, 5, 7):
        q = j * PI / 4
        c, d = np.array((math.cos(q), 0, -math.sin(q))), np.array((math.sin(q), 0, math.cos(q)))
        f = flat(p, *[c * 3.05 + d * w + np.array((0, y, 0)) for w, y in ((.42, .5), (-.42, .5), (-.42, 1.72), (.42, 1.72))], M["steel"], (0, 1))
        f.box(0, 1, 0, 1, 0, .2, M["steel"], M["steel"])
        f.picture(.2, .8, .1, .9, .21, M["bacta"])
    for i in range(4):
        x = -.54 + .36 * i
        bent(p, [(x, 0, -3.3), (x, 2.0, -3.3), (x, 2.36, -3.0), (x, 2.5, -2.56), (x, 3.55, -2.56), (x, 3.86, -2.3), (x, 3.84, -1.8)], .155, *((M["pipe"], M["pipe_top"]) if i % 2 else (M["copper"], M["copper_top"])))
    for y, z in ((.7, -3.3), (1.6, -3.3), (3.1, -2.56)):
        f = flat(p, (.8, y, z - .06), (-.8, y, z - .06), (-.8, y + .16, z - .06), (.8, y + .16, z - .06), M["clamp"], (0, 1))
        f.box(0, 1, 0, 1, 0, .16, M["clamp"], M["edge"])


BUILDINGS = dict(i_bacta_cvl1=cvl1, i_bacta_cvl2=cvl2, i_bacta_cvl3=cvl3, r_bacta_hi=tank)
HEIGHTS = {"i_bacta_cvl1": 1210, "i_bacta_cvl2": 2662, "i_bacta_cvl3": 1229, "r_bacta_hi": 1056}
PICTURES = {**dict.fromkeys(("wall", "timber", "armour", "badge", "deck"), (512, 512)),
            **dict.fromkeys(("footing", "trim", "jamb", "shadow", "flags", "gate"), (256, 256)),
            **dict.fromkeys(("beam", "under"), (512, 512)), "pane": (64, 128), "bacta": (128, 256)}
SHADED = {"jamb": .5, "shadow": .25, "beam": .8, "under": .3, "copper": .8, "copper_top": .8}
DARKEST = .18
TILT = {"i_bacta_cvl1": (.53, .34, .04, -.08), "i_bacta_cvl2": (.53, .34, .04, -.08), "i_bacta_cvl3": (.6, .37, .06, -.05),
        "r_bacta_hi": (.55, .18, .13, -.07)}
OLIVE, COOL = (1, 1, .91), (.96, 1, 1.05)


def face_light(name, material, normals):
    even, *tilt = TILT[name]
    light = np.clip(even + normals @ np.array(tilt), DARKEST, .95) * SHADED.get(material, 1)
    return light[..., None] * np.array(COOL if name == "r_bacta_hi" else OLIVE)
