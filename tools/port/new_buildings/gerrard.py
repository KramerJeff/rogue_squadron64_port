from taloraan import np, math, PI, Kit, cached, Sheet, rect, at, shell, cap, pan, lerp
LEMON = [(236, 236, 190), (250, 250, 226), (206, 206, 160)]
AMBER = [(226, 222, 160), (246, 244, 210), (190, 184, 126), (150, 146, 104)]
TEAL = [(104, 240, 198), (196, 252, 232), (84, 216, 178), (140, 246, 212)]
MINT = [(170, 220, 204), (226, 248, 240), (120, 190, 172)]
ICE = [(240, 246, 250), (70, 150, 180), (150, 200, 216), (226, 204, 214), (40, 104, 134)]
CREAM = [(236, 236, 206), (252, 250, 236), (206, 200, 170), (226, 206, 196)]


S1 = [(9, 12, (236, 233, 211)), (14, 17, (236, 233, 211)), (20, 25, (219, 215, 197)), (42, 44, (202, 200, 172)), (45, 50, (199, 197, 173)), (53, 56, (219, 216, 191))]
B1 = [(6, 7, (143, 135, 135)), (7, 10, (173, 216, 200)), (13, 14, (173, 216, 200)), (14, 15, (103, 84, 82)), (21, 29, (184, 221, 208)), (29, 30, (59, 114, 97)), (32, 33, (173, 216, 200)), (36, 42, (165, 210, 196)), (42, 43, (143, 135, 135)), (43, 48, (212, 237, 228)), (48, 49, (130, 117, 116)), (50, 57, (107, 175, 156))]
B2 = [(6, 14, (197, 229, 217)), (16, 17, (143, 135, 135)), (17, 24, (197, 229, 217)), (24, 25, (101, 124, 116)), (30, 31, (143, 135, 135)), (31, 40, (179, 218, 205)), (43, 57, (192, 226, 213)), (57, 59, (136, 126, 125))]
D1 = [(0, 1, (101, 86, 85)), (1, 5, (233, 232, 200)), (12, 17, (233, 232, 202)), (21, 26, (214, 212, 182)), (29, 31, (117, 104, 100)), (35, 36, (117, 104, 100)), (43, 55, (206, 205, 171)), (57, 58, (117, 104, 100)), (58, 64, (225, 224, 188))]


def lamps(t, L, y0, y1, edge=None):
    for a, b, c in L:
        g = np.array(c, float)
        if max(c) > 150:
            g = g * 238 / max(c)
        if edge and max(c) > 150:
            t.rect(a - .5, y0 - .5, b + .5, y1 + .5, edge)
            g = g * (.86, 1, .95)
        else:
            t.rect(a, y0, b, y1, g * .72)
        t.rect(a, y0 + (y1 - y0) * .18, b, y1 - (y1 - y0) * .18, g)


def sheet(base, seed, **k):
    return Sheet(base, seed, var=.045, grain=.05, streak=0., **k)


def capsule_paint(t, x, y0, y1, r, c, lo=.5, hi=1.25, k=1.):
    n = 14
    for i in range(n):
        a = -1 + 2 * i / n
        b = -1 + 2 * (i + 1) / n
        e = r * k * (1 - math.sqrt(max(0, 1 - ((a + b) / 2) ** 2)))
        g = lo + (hi - lo) * math.cos((a + b) / 2 * PI / 2) ** 1.1
        t.rect(x + a * r, y0 + e, x + b * r, y1 - e, np.array(c, float) * g)


@cached
def w1(v=3):
    t = sheet((97, 84, 86), 1101)
    for a, b in ((5.5, 26.5), (37.5, 58.5)):
        t.plate(a, 0, b, 64, (86, 74, 76), .3, 1.12, .7)
        for y in (18, 50):
            t.mul(a, y, b, y + .35, .66)
        t.rect(a, .8, b, 5.6, (10, 9, 9))
        c = (a + b) / 2
        for i in range(26):
            x = -1 + 2 * i / 26
            t.rect(c + 3.3 * x, 5.6, c + 3.3 * (x + 2 / 26), 64, np.array((136, 119, 121)) * (.58 + .42 * math.sqrt(max(0, 1 - (x + 1 / 26) ** 2))))
    for a, b in ((0, 5.5), (26.5, 37.5), (58.5, 64)):
        t.plate(a, 0, b, 64, (134, 118, 121), .5, 1.05, .9)
        t.rect(a if a else b - .9, 0, (a if a else b - .9) + .9, 64, (158, 146, 146))
        t.mul(a, 0, b, .5, .7); t.mul(a, 32, b, 32.35, .75)
    t.rect(36.6, 0, 37.5, 64, (158, 146, 146))
    lamps(t, S1, 1.8, 4.8)
    return t.out((1, 1, 1))


@cached
def w2(v=3):
    t = sheet((78, 71, 71), 1201)
    t.rect(0, 0, 64, 11.4, (66, 61, 60))
    for i in range(32):
        t.mul(i * 2, 0, i * 2 + .8, 11.4, .74); t.mul(i * 2 + 1.1, 0, i * 2 + 1.7, 11.4, 1.16)
    t.rect(0, 11.4, 64, 12.4, (10, 9, 9)); t.pipe(0, 64, 12.4, 18.6, (58, 53, 52), False)
    t.rect(0, 18.6, 64, 23.2, (9, 11, 10)); t.wins(0, 18.9, 64, 22.6, TEAL, .95, 3.4)
    t.pipe(0, 64, 23.2, 29.6, (84, 77, 76), False)
    t.rect(0, 29.6, 64, 34, (9, 11, 10)); t.wins(0, 29.8, 64, 33.4, TEAL, .88, 3.0)
    t.pipe(0, 64, 34, 39.4, (52, 48, 47), False); t.rect(0, 39.4, 64, 40.2, (34, 32, 32))
    for a, b, c in ((0, 16.5, (80, 72, 73)), (16.5, 49.5, (86, 78, 79)), (49.5, 64, (76, 69, 69))):
        t.plate(a, 40.2, b, 64, c, .45, 1.14, .6)
        t.mul(a + 1, 55, b - 1, 55.3, .72)
    for a in (25, 38):
        t.plate(a, 43, a + 6, 50, (70, 63, 64), .3)
    return t.out((1, 1, 1))


@cached
def w3(v=3):
    t = sheet((112, 96, 95), 1301)
    t.rect(0, 0, 64, 3.4, (106, 80, 78)); t.rect(0, 3.4, 64, 5.4, (44, 28, 27))
    t.rect(0, 5.4, 64, 10.2, (9, 10, 10)); lamps(t, B1, 6.2, 9.4, (60, 184, 146))
    t.rect(0, 10.2, 64, 12.2, (150, 138, 136)); t.rect(0, 12.2, 64, 13, (26, 18, 18))
    t.rect(0, 13, 64, 29.6, (102, 74, 72)); t.grad(0, 13, 64, 29.6, 1.05, .3)
    t.rect(0, 29.6, 64, 31, (8, 7, 7))
    t.rect(0, 31, 64, 48, (156, 145, 146)); t.grad(0, 41, 64, 48, 1, .55)
    for i in range(4):
        x = i * 16
        t.mul(x, 13, x + .7, 48, .62); t.mul(x + .7, 31, x + 1.1, 44, 1.12)
        t.mul(x + 5, 36, x + 11, 36.35, .84)
    t.rect(0, 48, 64, 57, (9, 10, 10)); lamps(t, B2, 49.2, 53.4, (60, 184, 146))
    t.rect(0, 57, 64, 60.4, (72, 50, 49)); t.rect(0, 60.4, 64, 64, (146, 133, 132))
    return t.out((1, 1, 1))


@cached
def post3(v=2):
    t = sheet((116, 94, 93), 1351, w=16)
    t.plate(0, 0, 16, 64, (120, 99, 98), .8, 1.1, .7); t.rect(5, 0, 11.4, 64, (156, 146, 146))
    for y in (3, 14, 30, 47, 57):
        t.mul(0, y, 16, y + .5, .6)
    return t.out((1, 1, 1))


@cached
def w4(v=3):
    t = sheet((62, 48, 45), 1401)
    def win(y0, y1):
        t.rect(0, y0, 64, y1, (10, 8, 7)); t.wins(0, y0 + .5, 64, y1 - .3, AMBER, .46, 1.9, rows=2)
        t.mul(0, (y0 + y1) / 2, 64, (y0 + y1) / 2 + .4, .4)
    t.rect(0, 0, 64, 7.4, (42, 26, 24)); t.mul(0, 4, 64, 4.4, .7); win(7.4, 13.2); t.rect(0, 13.2, 64, 15, (24, 14, 13))
    t.plate(0, 15, 64, 25, (78, 62, 59)); t.plate(0, 25, 64, 33, (50, 36, 34)); win(33, 40.4); t.rect(0, 40.4, 64, 44, (40, 25, 23))
    t.plate(0, 44, 64, 51.4, (74, 60, 56)); t.mul(0, 47.4, 64, 47.8, .74)
    t.rect(0, 51.4, 64, 60, (56, 44, 41))
    for a, b in ((1, 30), (33, 62)):
        for y in (53, 57):
            t.rect(a, y, b, y + 1.5, (9, 7, 6)); t.rect(a, y + 1.5, b, y + 1.8, (92, 76, 70))
    t.plate(30, 51.4, 33, 60, (86, 71, 67)); t.plate(0, 60, 64, 64, (70, 56, 52))
    for i in range(12):
        x = i * 64 / 12
        t.mul(x, 15, x + .35, 33, .66)
    return t.out((1, 1, 1))


@cached
def w5(v=3):
    t = sheet((66, 57, 64), 1501)
    t.plate(0, 0, 64, 5, (92, 82, 88), .4); t.rect(0, 5, 64, 9.4, (9, 9, 11)); t.wins(0, 5.4, 64, 9.2, ICE, .9, 3)
    t.rect(0, 9.4, 64, 12, (30, 25, 29))
    for i in range(3):
        a = i * 64 / 3
        b = a + 64 / 3
        t.plate(a, 12, b, 54.6, (70, 60, 67), .55, 1.2, .45)
        c = (a + b) / 2
        t.mul(c - 5.4, 14.6, c + 5.4, 50.4, .9)
        capsule_paint(t, c, 15.6, 49.4, 4.2, (60, 50, 57), .46, 1.0)
    t.rect(0, 54.6, 64, 59, (9, 9, 11)); t.wins(0, 54.9, 64, 58.8, ICE, .9, 3); t.plate(0, 59, 64, 64, (92, 82, 88), .4)
    return t.out((1, 1, 1))


@cached
def w6(v=3):
    t = sheet((140, 124, 119), 1601)
    t.plate(0, 0, 64, 4.4, (172, 158, 154), .5); t.rect(0, 4.4, 64, 5, (30, 20, 17)); t.rect(0, 5, 64, 20.4, (132, 112, 106))
    t.poly([(4, 20), (4, 14.6), (32, 5), (60, 14.6), (60, 20)], (10, 8, 7)); t.poly([(5, 19), (5, 15.3), (32, 6.2), (59, 15.3), (59, 19)], (92, 62, 53))
    t.rect(0, 19.6, 64, 21, (10, 8, 7)); t.rect(0, 21, 64, 34, (138, 120, 114))
    for i in range(16):
        t.pipe(i * 4, i * 4 + 4, 21, 34, (150, 132, 126))
    t.mul(0, 21, 64, 22, .7); t.mul(0, 32.6, 64, 34, .62)
    t.rect(0, 34, 64, 61, (112, 90, 82))
    for a, b in ((2, 9.6), (12.4, 20), (22.6, 30.4), (33.6, 41.4), (44, 51.6), (54.4, 62)):
        t.rect(a, 34.6, b, 60, (9, 8, 8))
        for j in range(5):
            y = 36 + j * 4.8
            if t.r.random() < .84:
                c = np.array(CREAM[t.r.integers(4)]) * t.r.uniform(.75, 1)
                t.rect(a + 1.6, y, b - 1.6, y + 2.3, c); t.rect(a + 1.6, y + 2.3, b - 1.6, y + 2.7, c * .5)
            else:
                t.rect(a + 1.6, y, b - 1.6, y + 2.3, (34, 30, 30))
    t.plate(0, 61, 64, 64, (158, 142, 137), .4)
    return t.out((1, 1, 1))


@cached
def r6(v=2):
    t = sheet((104, 92, 88), 1651)
    t.rect(0, 0, 64, 38, (74, 65, 60)); t.rect(0, 38, 64, 41, (12, 10, 9)); t.wins(0, 38.3, 64, 40.8, LEMON, .55, 4.4); t.rect(0, 41, 64, 60, (106, 94, 92)); t.rect(0, 60, 64, 64, (176, 160, 148))
    for i in range(6):
        x = i * 64 / 6
        t.mul(x, 0, x + .5, 60, .62); t.mul(x + .5, 0, x + .9, 60, 1.12)
    for y in (12, 25, 50):
        t.mul(0, y, 64, y + .4, .7)
    return t.out((1, 1, 1))


@cached
def w9(v=3):
    t = sheet((112, 102, 99), 1901)
    t.rect(0, 0, 64, 23, (110, 100, 97))
    for a, b in ((0, 11.6), (52.4, 64)):
        t.plate(a, 0, b, 23, (62, 52, 46), .4)
    t.plate(11.6, 0, 27, 23, (108, 98, 96), .4); t.plate(37, 0, 52.4, 23, (108, 98, 96), .4)
    t.rect(0, 22, 64, 31, (9, 8, 7)); lamps(t, D1, 24.8, 28.2)
    t.plate(0, 31, 64, 52, (116, 106, 104), .4)
    for x in (18.5, 45.2):
        t.mul(x, 31, x + .5, 52, .7)
    t.rect(0, 52, 64, 64, (60, 48, 42)); t.mul(0, 52, 64, 53, .3); t.mul(0, 57, 64, 57.5, .6); t.grad(0, 57, 64, 64, 1, .55)
    return t.out((1, 1, 1))


@cached
def d9(v=2):
    t = sheet((14, 11, 10), 1951)
    for y in np.arange(8, 54, 3.2):
        t.rect(0, y, 64, y + 1.5, (62, 49, 43)); t.rect(0, y + 1.5, 64, y + 2, (30, 24, 21))
    return t.out((1, 1, 1))


@cached
def roof(c, edge, seed, v=2):
    t = sheet(c, seed, w=96, h=96, k=6)
    for i in range(6):
        for j in range(6):
            g = t.r.uniform(.88, 1.1)
            t.plate(i * 16, j * 16, i * 16 + 16, j * 16 + 16, tuple(np.array(c) * g), .3, 1.12, .7)
    if edge:
        for x in (0, 92):
            t.rect(x, 0, x + 4, 36, edge); t.rect(x, 60, x + 4, 96, edge); t.rect(0, x, 36, x + 4, edge); t.rect(60, x, 96, x + 4, edge)
    return t.out((1, 1, 1))


HEADROOM = 1.25
TINT = dict(w1=0.4, w2=0.46, w3=0.47, post3=0.45, w4=0.45, w5=0.42, w6=0.42, r6=0.42, w9=0.42, d9=0.45, rf1=0.4, rf2=0.56, rf3=0.5, rf5=0.42, rf6=0.42, rf9=.5)


def shade(a, g, l=.5):
    f = a[..., :3].astype(float)
    k = np.clip((f.max(2, keepdims=True) - 178) / 25, 0, 1)
    g = np.array(g, float) * np.array((1.07, .96, .93))
    r = a.copy()
    r[..., :3] = np.clip(f * (g * (1 - k) + (g * (1 - l) + l) * k) * HEADROOM, 0, 255)
    return r


def mats(s):
    m = {}
    for k, a in dict(w1=w1(), w2=w2(), w3=w3(), post3=post3(), w4=w4(), w5=w5(), w6=w6(), r6=r6(), w9=w9(), d9=d9(), rf1=roof((96, 85, 87), None, 61), rf2=roof((150, 136, 140), None, 62), rf3=roof((60, 50, 47), (112, 97, 92), 63), rf5=roof((112, 100, 107), None, 65), rf6=roof((80, 70, 66), None, 66)).items():
        m[k] = s.mat(k, (1, 1, 1), 0, .85, 0, 0, s.texture(shade(a, TINT[k], .68 if k in ("w1", "w9") else .56 if k == "w3" else .5)))
    return m


def on(poly, H, side):
    def P(u, y, d=0.):
        q = at(poly(y / H), y, d)
        return q[side] + (q[(side + 1) % len(q)] - q[side]) * u
    return P


def stack(p, poly, H, n, bands, mat, rep):
    h = H / n
    run = []
    def flush():
        if len(run) > 1:
            shell(p, [(at(poly(y / H), y, o), v) for y, o, v in run], mat, rep)
        run.clear()
    for i in range(n):
        for t, b, *o in reversed(bands):
            if not o:
                flush()
                continue
            for v, d in ((b, o[0] if len(o) == 1 else o[1]), (t, o[0])):
                y = h * (i + 1 - v)
                if not run or abs(run[-1][0] - y) > 1e-6 or abs(run[-1][1] - d) > 1e-6:
                    run.append((y, d, v - i))
    flush()


def crown(p, poly, H, o, lip, w, mat, v0, v1, rep, rmat, u=-.12):
    q = poly(1)
    shell(p, [(at(q, H, u), v1 + .01), (at(q, H, o), v1), (at(q, H + lip, o), v0), (at(q, H + lip, o - w), v0 + .01), (at(q, H, o - w), v1)], mat, rep)
    cap(p, at(q, H, o - w), rmat)


def outline(c, r, v0, v1, k):
    e = r * k
    return np.array([(c - r, v0 + e), (c - r * .55, v0), (c + r * .55, v0), (c + r, v0 + e), (c + r, v1 - e), (c + r * .55, v1), (c - r * .55, v1), (c - r, v1 - e)])


def capsule(p, P, y, c, r, v0, v1, k, d, mat, rep):
    q = outline(c, r, v0, v1, k)
    a, b = (c, v0 + r * k), (c, v1 - r * k)
    X = lambda a, e=0.: P(a[0] / rep, y(a[1]), e)
    T, U = [], []
    for i in range(8):
        j = (i + 1) % 8
        f = [a] if i in (0, 1, 2) else [b] if i in (4, 5, 6) else [b, a] if i == 3 else [a, b]
        if len(f) == 1:
            T.append([X(q[j]), X(q[i]), X(f[0], d)]); U.append([q[j], q[i], f[0]])
        else:
            T += [[X(q[j]), X(q[i]), X(f[1], d)], [X(q[j]), X(f[1], d), X(f[0], d)]]
            U += [[q[j], q[i], f[1]], [q[j], f[1], f[0]]]
    U = np.array(U, float)
    p.tri(np.array(T), U, mat, 75)


def pipe(p, P, y, c, r, v0, v1, d, mat, w):
    X = [(-1, 0), (-.72, .7), (0, 1), (.72, .7), (1, 0)]
    G = lambda i, v: P(c + r * X[i][0], y(v), X[i][1] * d)
    T, U = [], []
    for i in range(4):
        a, b = w + X[i][0] * r, w + X[i + 1][0] * r
        q = [(G(i, v1), (a, v1)), (G(i + 1, v1), (b, v1)), (G(i + 1, v0), (b, v0)), (G(i, v0), (a, v0))]
        for t in ((0, 1, 2), (0, 2, 3)):
            T.append([q[k][0] for k in t]); U.append([q[k][1] for k in t])
    p.tri(np.array(T), np.array(U, float), mat, 100)
    for v, f in ((v0, 1), (v1, -1)):
        q = [G(i, v) for i in range(5)][::f]
        p.face(q, mat, [(w, v)] * 5)


def slotted(p, P, y, v0, v1, slots, k, d, mat, rep):
    T, U = [], []
    for c, r, a, b in slots:
        q = outline(c, r, a, b, k)
        l, m = c - 1 / 6, c + 1 / 6
        C = [(l, v0), (m, v0), (m, v1), (l, v1)]
        t = []
        for i, e in enumerate(((0, 1), (2, 3), (4, 5), (6, 7))):
            n = C[(i + 1) % 4]
            t += [(C[i], n, q[e[1]]), (C[i], q[e[1]], q[e[0]]), (n, q[(e[1] + 1) % 8], q[e[1]])]
        for x in t:
            x = x[::-1]
            T.append([P(w[0] / rep, y(w[1])) for w in x]); U.append([tuple(w) for w in x])
    p.tri(np.array(T), np.array(U, float), mat, 20)
    for c, r, a, b in slots:
        capsule(p, P, y, c, r, a, b, k, d, mat, rep)


def box(x0, z0, x1, z1):
    return lerp(rect(x0, z0), rect(x1, z1))


MIRROR = (-1, 1, -1, -1)


def km1(s, M):
    p = Kit(s)
    q = box(3.32, 7.5, 2.85, 6.52)
    H, h = 5.43, 5.43 / 4
    stack(p, q, H, 4, [(0, .0875, -.05), (.0875, 1, 0)], M["w1"], MIRROR)
    for side, m in enumerate(MIRROR):
        P = on(q, H, side)
        F = (lambda u: u) if m > 0 else (lambda u: 1 - u)
        for a, b in ((0, 5.5 / 64), (26.5 / 64, 37.5 / 64), (58.5 / 64, 1)):
            a, b = sorted((F(a), F(b)))
            pan(p, q, side, max(0, a - .008), min(1, b + .008), 0, H, -.05, .13, M["w1"], [(F(a), 4), (F(b), 4), (F(b), 0), (F(a), 0)], H, ends=False)
        for i in range(4):
            for c in (16 / 64, 48 / 64):
                pipe(p, P, lambda v: h * (i + 1 - v), F(c), 3.3 / 64, .1, 1, .17, M["w1"], c)
    crown(p, q, H, .13, .12, .3, M["w1"], .1, .18, MIRROR, M["rf1"], -.05)


def km2(s, M):
    p = Kit(s)
    q = lerp(np.array([(-6.13, 2.88), (6.07, 2.88), (6.07, -2.88), (-6.13, -2.88)]), rect(4.91, 2.5))
    stack(p, q, 5.09, 4, [(0, .186, 0), (.186, .29, .05), (.29, .362, -.03), (.362, .463, .05), (.463, .531, -.03), (.531, .62, .06), (.62, 1, .02)], M["w2"], (2, 1, 2, 1))
    crown(p, q, 5.09, .08, .12, .25, M["w2"], .64, .7, (2, 1, 2, 1), M["rf2"])


def km3(s, M):
    p = Kit(s)
    q = box(3.32, 9.9, 2.85, 8.61)
    H = 7.77
    stack(p, q, H, 4, [(0, .053, .06), (.053, .16, -.03), (.16, .2, .1), (.2, .47, .1, -.1), (.47, .68, .13), (.68, .75, .13, 0), (.75, .89, -.03), (.89, 1, .06)], M["w3"], MIRROR)
    for j in range(4):
        a, b = (at(q(t), y, .3)[j] for t, y in ((0, 0), (1, H + .16)))
        i, k = (at(q(t), y, -.32)[j] * [1, 1, .94] for t, y in ((0, 0), (1, H + .16)))
        f = lambda m, n: np.array([(min(m[0], n[0]), m[1], max(m[2], n[2])), (max(m[0], n[0]), m[1], max(m[2], n[2])), (max(m[0], n[0]), m[1], min(m[2], n[2])), (min(m[0], n[0]), m[1], min(m[2], n[2]))])
        shell(p, [(f(a, i), 4), (f(b, k), 0)], M["post3"])
        cap(p, f(b, k), M["post3"])
    crown(p, q, H, .16, .1, .3, M["w3"], .56, .62, MIRROR, M["rf3"])


def km4(s, M):
    p = Kit(s)
    q = box(6.47, 10.6, 5.56, 9.22)
    stack(p, q, 18.01, 2, [(0, .116, .14), (.116, .206, -.22), (.206, .39, .14), (.39, .515, -.02), (.515, .631, -.22), (.631, .803, .14), (.803, .9375, -.1), (.9375, 1, .14)], M["w4"], (2, 4, 2, 4))
    crown(p, q, 18.01, .14, .3, .45, M["w4"], .25, .3, (2, 4, 2, 4), M["rf3"])


SLOT = [((2 * i + 1) / 6, 4.2 / 64, 15.6 / 64, 49.4 / 64) for i in range(3)]


def slots(p, q, H, n, rep, k, M):
    stack(p, q, H, n, [(0, .078, .12), (.078, .147, -.12), (.147, .1875, 0), (.1875, .84), (.84, .853, 0), (.853, .922, -.12), (.922, 1, .12)], M["w5"], rep)
    h = H / n
    for side, r in enumerate(rep):
        P = on(q, H, side)
        for i in range(n):
            slotted(p, P, lambda v: h * (i + 1 - v), .18, .848, [(c + j, *x) for j in range(r) for c, *x in SLOT], k, -.24, M["w5"], r)
    crown(p, q, H, .12, .22, .3, M["w5"], .01, .07, rep, M["rf5"])


def km5(s, M):
    q = lerp([(-1.88, 2.78), (2.06, 2.64), (3.15, -1.14), (-.12, -3.35), (-3.22, -.92)], [(-1.59, 2.36), (1.75, 2.24), (2.68, -.97), (-.1, -2.85), (-2.74, -.79)])
    slots(Kit(s), q, 19.64, 5, (1, 1, 1, 1, 1), 1., M)


def km7(s, M):
    slots(Kit(s), box(7.46, 2.57, 6.41, 2.24), 21.72, 4, (2, 1, 2, 1), 1.3, M)


def plate(p, P, y, pts, d0, d1, mat, rep, skip=()):
    pts = np.array(pts, float)
    n = len(pts)
    A = [P(u / rep, y(v), d1) for u, v in pts]
    B = [P(u / rep, y(v), d0) for u, v in pts]
    p.face(A, mat, pts, 20)
    for i in range(n):
        j = (i + 1) % n
        if i not in skip:
            p.face([A[j], A[i], B[i], B[j]], mat, [pts[j], pts[i], pts[i], pts[j]], 20)


def km6(s, M):
    p = Kit(s)
    q = lambda t: rect(2.98, 3.37)
    H, h = 19.07, 19.07 / 4
    stack(p, q, H, 4, [(0, .07, .16), (.07, .32, 0), (.32, .53, .12), (.53, .95, -.16), (.95, 1, .16)], M["w6"], 1)
    for side in range(4):
        P = on(q, H, side)
        for i in range(4):
            plate(p, P, lambda v: h * (i + 1 - v), [(.0625, .32), (.9375, .32), (.9375, .228), (.5, .078), (.0625, .228)], 0, .14, M["w6"], 1, (0,))
            for a, b in ((0, 2 / 64), (30.4 / 64, 33.6 / 64), (62 / 64, 1)):
                pan(p, q, side, a, b, h * i + h * .05, h * i + h * .47, -.16, .06, M["w6"], [(a, .95), (b, .95), (b, .53), (a, .53)], H, ends=False)
    u = lambda t: rect(2.98 - 1.7 * t, 3.37 - 1.92 * t)
    y = lambda t: H + 3.77 * t
    shell(p, [(at(q(0), H, .16), .99), (at(q(0), H + .22, .16), .94), (at(u(.06), y(.06), .04), .93), (at(u(.37), y(.37), .04), .645), (at(u(.37), y(.37), -.1), .64), (at(u(.45), y(.45), -.1), .595), (at(u(.45), y(.45), .04), .59), (at(u(1), y(1), .04), .02)], M["r6"], 1)
    cap(p, at(u(1), y(1), .04), M["rf6"])


def km9(s, M):
    p = Kit(s)
    q = box(8, 13, 6, 9.75)
    H, h = 13.98, 13.98 / 4
    stack(p, q, H, 4, [(0, .8125, -.3), (.8125, .84, .1), (.84, .89, .2), (.89, 1, .2, .02)], M["d9"], 2)
    stack(p, q, H, 4, [(0, .8125), (.8125, .84, .12), (.84, .89, .22), (.89, 1, .22, .04)], M["w9"], 2)
    stack(p, q, H, 4, [(0, .35), (.35, .351, .03, -.3), (.351, .484, .03), (.484, .485, -.3, .03), (.485, 1)], M["w9"], 2)
    lo = [(.095, .485), (.128, .625), (.16, .735), (.19, .79), (.24, .8125)]
    for side in range(4):
        P = on(q, H, side)
        for i in range(4):
            y = lambda v: h * (i + 1 - v)
            for j in range(3):
                a, b = max(0, j - .5), min(2, j + .5)
                l, r = j > 0, j < 2
                A = [(a + .062 * l, .35), (b - .062 * r, .35)] + ([(b - .042, .14), (b - .042, 0)] if r else [(b, 0)]) + ([(a + .042, 0), (a + .042, .14)] if l else [(a, 0)])
                plate(p, P, y, A, -.3, .08, M["w9"], 2)
                B = ([(b - u, v) for u, v in lo[::-1]] if r else [(b, .8125), (b, .485)]) + ([(a + u, v) for u, v in lo] if l else [(a, .485), (a, .8125)])
                plate(p, P, y, B, -.3, .08, M["w9"], 2)
            for j in range(2):
                plate(p, P, y, [(j + .542, .14), (j + .542, 0), (j + .458, 0), (j + .458, .14)], -.3, .08, M["w9"], 2)
    crown(p, q, H, .08, .2, .4, M["w9"], .3, .34, 2, M["rf3"])


BUILDINGS = dict(b_km1_hi=km1, b_km2_hi=km2, b_km3_hi=km3, b_km4_hi=km4, b_km5new_hi=km5, b_km6_hi=km6, b_km7_hi=km7, b_km9_hi=km9)
HEIGHTS = {"b_km1_hi": 1390, "b_km2_hi": 1303, "b_km3_hi": 1989, "b_km4_hi": 4610, "b_km5new_hi": 5032,
           "b_km6_hi": 5848, "b_km7_hi": 5560, "b_km9_hi": 3580}
BRIGHTNESS = {"b_km1_hi": ((0.57, 0.677, 0.759), (0.863, 0.899, 0.896)),
              "b_km2_hi": ((0.408, 0.486, 0.545), (0.817, 0.87, 0.852)),
              "b_km3_hi": ((0.468, 0.519, 0.604), (0.725, 0.716, 0.727)),
              "b_km4_hi": ((0.581, 0.672, 0.72), (0.855, 0.881, 0.852)),
              "b_km5new_hi": ((0.407, 0.449, 0.545), (0.813, 0.787, 0.826)),
              "b_km6_hi": ((0.511, 0.588, 0.636), (0.929, 0.957, 0.915)),
              "b_km7_hi": ((0.502, 0.587, 0.706), (0.955, 0.988, 1.0)),
              "b_km9_hi": ((0.54, 0.616, 0.681), (0.865, 0.886, 0.885))}
