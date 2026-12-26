from kile import PI, Face, Kit, at, blended, cached, flat, math, np, side, t
from chandrila import ledge, pentagon, sheet

TEAL = [(10, 30, 34), (22, 62, 64), (40, 92, 90), (14, 44, 50), (84, 128, 126), (6, 14, 18)]
SPECKS = [(6, 6, 6), (26, 66, 42), (214, 220, 217), (8, 12, 8), (196, 204, 200), (10, 14, 12), (132, 146, 138)]
HULL = [(45.8, 14.5, 3.5), (13.5, 47, 2.3), (45.5, 47, 4.5)]
OVALS = [8.5, 24.5, 40.5, 56.5]
COLUMNS = [(0, 10, 20), (20, 29.5, 39), (39, 48.5, 64)]


def oval(s, x, y, rx, ry, c, n=40):
    a = np.arange(n) * 2 * PI / n
    s.poly([(x + rx * math.cos(i), y + ry * math.sin(i)) for i in a], c)


def pill(s, x, y, rx, ry, c):
    r = min(rx, ry)
    a = np.linspace(0, 2 * PI, 40, endpoint=False)
    s.poly([(x + math.copysign(rx - r, math.cos(i)) + r * math.cos(i), y + math.copysign(ry - r, math.sin(i)) + r * math.sin(i)) for i in a], c)


def specks(s, x0, y0, x1, y1, w, h, colours):
    for y in np.arange(y0, y1 - .01, h):
        x = x0
        while x < x1 - .01:
            e = min(x + w * s.r.uniform(.6, 1.5), x1)
            s.rect(x + .08, y + .08, e - .08, min(y + h, y1) - .08, colours[s.r.integers(len(colours))])
            x = e


@cached
def hull(holes=True):
    s = sheet((160, 158, 168), 901, k=10)
    for x0, y0, x1, y1, c in ((24, 6, 40, 22, (150, 148, 160)), (9, 24, 28, 44, (170, 165, 173)), (40, 0, 60, 12, (171, 166, 173)), (30, 28, 40, 40, (149, 149, 158)), (48, 24, 64, 42, (154, 152, 163)),
                              (0, 20, 9, 45, (148, 146, 160)), (9, 53, 40, 60, (142, 140, 156)), (40, 42, 50, 52, (170, 165, 173)), (50, 50, 64, 64, (163, 161, 170))):
        s.rect(x0, y0, x1, y1, c)
    blended(s, 902, .3, .9)
    if holes:
        s.rect(29.8, 32, 30.3, 60, (126, 125, 138))
        s.rect(0, 25, 28, 25.4, (138, 136, 149))
    for x, y, r in HULL if holes else ():
        oval(s, x, y, r * .75 + 1, r * 1.1 + 1.9, (186, 182, 189))
        oval(s, x, y + .2, r * .75 + .2, r * 1.1 + .4, (118, 117, 128))
        oval(s, x, y, r * .75, r * 1.1, (8, 22, 26))
        for i in range(3):
            s.rect(x - r * .4, y - r * .55 + i * r * .42, x + r * .4, y - r * .4 + i * r * .42, TEAL[1 + i % 3])
    return s.out()


@cached
def tower(v=1):
    s = sheet((160, 161, 170), 903, k=12)
    for x0, y0, x1, y1, c in ((10, 12, 30, 20, (172, 174, 180)), (34, 28, 56, 36, (168, 171, 178)), (12, 45, 42, 52, (178, 186, 187)), (50, 44, 62, 60, (152, 152, 160))):
        s.rect(x0, y0, x1, y1, c)
    blended(s, 904, .2, .7)
    s.rect(0, 0, 64, 1, (108, 110, 106))
    for x in (0, 63):
        s.rect(x, 0, x + 1, 64, (110, 112, 108))
    for y in OVALS:
        pill(s, 32.5, y, 24.6, 6.4, (128, 129, 128))
        pill(s, 32.5, y + .35, 23.8, 6., (176, 178, 184))
    return s.out()


@cached
def star(v=1):
    s = sheet((172, 174, 182), 905, k=12)
    for x0, y0, x1, y1, c in ((10, 2, 24, 12, (180, 181, 190)), (41, 0, 60, 19, (180, 182, 191)), (0, 26, 10, 46, (156, 166, 178)), (40, 36, 60, 52, (168, 170, 168)), (12, 36, 26, 50, (180, 181, 190))):
        s.rect(x0, y0, x1, y1, c)
    blended(s, 906, .2, .7)
    q = [(32, -4), (33.6, 16), (36, 28), (42, 30.6), (57, 32), (42, 33.6), (36, 36), (33.6, 50), (32, 66), (30.4, 50), (28, 36), (22, 33.6), (6, 32), (22, 30.6), (28, 28), (30.4, 16)]
    s.poly([(32 + (x - 32) * 1.25, 32 + (y - 32) * 1.12) for x, y in q], (70, 72, 82))
    s.poly(q, (8, 9, 13))
    for y in np.arange(6, 58, 2.6):
        s.rect(31.5, y, 32.5, y + 1.6, [(12, 44, 58), (6, 20, 44), (70, 120, 130)][s.r.integers(3)])
    for x in (20, 24, 27, 36, 39, 43):
        s.rect(x, 31.6, x + 1.8, 32.5, (20, 62, 78))
    return s.out()


@cached
def scallops(v=1):
    s = sheet((166, 176, 192), 907, k=12)
    tint = [(190, 194, 204), (142, 162, 188), (160, 164, 184)]
    for i, x in enumerate((0, 21.33, 42.66, 64)):
        c = np.array(tint[i % 3], float)
        for y, r, way in ((21, 18.5, -1), (43, 18.5, 1)):
            for k, m in ((1., .74), (.93, 1.), (.62, 1.05)):
                a = np.linspace(0, PI, 28)
                q = [(x + 9.6 * k * math.cos(b), y + way * r * k * math.sin(b)) for b in a]
                s.poly(q + [(x - 9.6 * k, y - way * 9), (x + 9.6 * k, y - way * 9)], tuple(np.minimum(c * m, 255)))
    s.rect(0, 27, 64, 28.6, (112, 120, 144))
    s.rect(0, 35.2, 64, 36.8, (104, 112, 136))
    return s.out()


@cached
def crown(v=1):
    s = sheet((196, 203, 216), 908, k=10)
    for y, w, c in ((7, 17, (188, 196, 212)), (19.5, 25, (206, 211, 221)), (32, 30, (184, 195, 214)), (44.5, 25, (206, 211, 221)), (57, 17, (188, 196, 212))):
        pill(s, 32, y, w, 5.2, (146, 158, 184))
        pill(s, 32, y, w - .7, 4.5, c)
    return s.out()


@cached
def eaves(v=1):
    s = sheet((208, 208, 213), 917, 64, 32, k=8)
    for y, c in ((22, (192, 193, 186)), (25, (168, 170, 156)), (28, (140, 143, 126)), (30.5, (110, 113, 98))):
        s.rect(0, y, 64, 32, c)
    blended(s, 918, 0, .8)
    return s.out()


@cached
def walls(v=1):
    s = sheet((172, 164, 164), 909, k=12)
    for x0, y0, x1, y1, c in ((0, 2, 22, 14, (188, 179, 171)), (58, 14, 64, 50, (164, 156, 146)), (16, 22, 20, 50, (194, 186, 176)), (36, 4, 48, 8, (184, 176, 170)), (30, 58, 60, 64, (168, 160, 150))):
        s.rect(x0, y0, x1, y1, c)
    blended(s, 910, .2, .6)
    for a, x, b in COLUMNS:
        pill(s, x, 31, 6.2, 25.6, (134, 120, 118))
        pill(s, x, 31.3, 5.7, 25, (156, 148, 140))
    return s.out()


@cached
def socket(v=1):
    s = sheet((170, 170, 178), 911, k=12)
    for x0, y0, x1, y1, c in ((8, 0, 30, 14, (184, 176, 184)), (46, 2, 62, 12, (180, 172, 176)), (0, 14, 8, 44, (146, 146, 154)), (54, 14, 64, 44, (148, 148, 156)), (10, 51, 28, 57, (142, 142, 150)), (30, 52, 60, 62, (180, 174, 178))):
        s.rect(x0, y0, x1, y1, c)
    blended(s, 912, .2, .6)
    for k, g in ((25, 150), (23.5, 128), (22.3, 104)):
        oval(s, 32, 31, k, k * .98, (g, g, g + 6))
    for x in (0, 57):
        s.rect(x, 28.4, x + 7, 30, (92, 92, 97))
    for x in (4.5, 59.5):
        s.rect(x - 1.1, 3, x + 1.1, 5, (62, 64, 68))
    return s.out()


def lights(seed, colours, back, w, h):
    s = sheet(back, seed, 32, 32, k=10)
    specks(s, 0, 0, 32, 32, w, h, colours)
    return s.out()


@cached
def porthole(v=1):
    return lights(913, TEAL, (6, 14, 18), 3.4, 4.)


@cached
def eye_glass(v=1):
    return lights(914, SPECKS, (6, 4, 5), 2.4, 1.6)


@cached
def slit(v=1):
    return lights(915, [(10, 12, 8), (34, 42, 20), (24, 84, 46), (190, 200, 194), (14, 18, 12), (120, 132, 116)], (12, 14, 8), 2.6, 8.)


@cached
def ribbon(v=1):
    return lights(916, [(14, 34, 42), (30, 58, 68), (74, 106, 118), (18, 42, 50), (150, 164, 176), (10, 24, 30)], (14, 30, 38), 1.5, 8.)


@cached
def pane(v=1):
    return lights(919, [(8, 24, 20), (14, 42, 38), (10, 14, 12), (30, 62, 56), (108, 112, 104), (12, 30, 26)], (24, 18, 16), 2.2, 8.)


def mats(s):
    m = {}
    for k, a in dict(hull=hull(), sail=hull(False), eaves=eaves(), tower=tower(), star=star(), scallops=scallops(), crown=crown(), walls=walls(), socket=socket(), porthole=porthole(), eye=eye_glass(), slit=slit(), ribbon=ribbon(), pane=pane()).items():
        m[k] = s.mat(k, (1, 1, 1), 0, .85, 0, 0, s.texture(a))
    for k, a in dict(hull_low=hull(), scallops_low=scallops()).items():
        m[k] = s.mat(k, (.6, .6, .61), 0, .85, 0, 0, s.texture(a))
    for k, c in dict(rim=(188, 183, 191), rim_low=(160, 157, 163), lid=(186, 184, 191), pale=(206, 206, 206), edge=(134, 136, 122), sill=(106, 107, 110), warm=(88, 80, 72), dark=(26, 27, 32), top=(202, 194, 201), shade=(96, 96, 106)).items():
        m[k] = s.mat(k, tuple((np.array(c) / 255) ** 2.2), 0, .85)
    return m


def strips(p, loops, mats, ang=50):
    for (a, one), (b, two), mat in zip(loops, loops[1:], mats):
        n = len(a)
        P, U = [], []
        for i in range(n):
            j = (i + 1) % n
            P += [(a[i], a[j], b[j]), (a[i], b[j], b[i])]
            U += [(one[i], one[j], two[j]), (one[i], two[j], two[i])]
        p.tri(np.array(P), np.array(U), mat, ang)


def eye(p, f, u, v, ru, rv, rows, rim, glass, n=12):
    a = np.arange(n) * 2 * PI / n
    ring = lambda k, d: np.array([f.at(u + ru * k * math.cos(i), v + rv * k * math.sin(i), d)[0] for i in a])
    spot = lambda k: np.array([(.5 + .5 * k * math.cos(i), .5 + .5 * k * math.sin(i)) for i in a])
    loops = [(ring(k, d), spot(k)) for k, d in rows]
    out = f.at(u, v, 1)[0] - f.at(u, v, 0)[0]
    q = loops[-1][0]
    if np.cross(q[n // 3] - q[0], q[2 * n // 3] - q[0]) @ out < 0:
        loops = [(x[::-1], y[::-1]) for x, y in loops]
    strips(p, loops, [rim] * (len(rows) - 1), 70)
    q, w = loops[-1]
    fan = [(0, i, i + 1) for i in range(1, n - 1)]
    p.tri(np.array([q[list(i)] for i in fan]), np.array([w[list(i)] for i in fan]), glass, 20)


def lozenge(x, y, rx, ry):
    r = min(rx, ry)
    a = np.radians((-90, -30, 30, 90, 90, 150, 210, 270))
    if rx >= ry:
        return [(x + (rx - r) * (1 if i < 4 else -1) + r * math.cos(b), y + r * math.sin(b)) for i, b in enumerate(a)]
    a = np.radians((0, 60, 120, 180, 180, 240, 300, 360))
    return [(x + r * math.cos(b), y + (ry - r) * (1 if i < 4 else -1) + r * math.sin(b)) for i, b in enumerate(a)]


def cut(f, cell, outer, inner, depth, reveal, glass):
    u0, u1, v0, v1 = cell
    corner = [(u1, v0), (u1, v1), (u0, v1), (u0, v0)] if abs(outer[3][0] - outer[0][0]) < 1e-9 else [(u1, v1), (u0, v1), (u0, v0), (u1, v0)]
    put = lambda q, *m, **k: f.put(q[::-1], *m, **k)
    use = [0, 1, 1, 2, 2, 3, 3, 0]
    n = len(outer)
    for i in range(n):
        j = (i + 1) % n
        c = corner[use[i]]
        put([(*outer[j], 0), (*outer[i], 0), (*c, 0)])
        before = corner[use[i - 1]]
        if before != c:
            put([(*before, 0), (*c, 0), (*outer[i], 0)])
        put([(*outer[i], 0), (*outer[j], 0), (*inner[j], -depth), (*inner[i], -depth)], reveal, ang=50)
    u, v = zip(*inner)
    P = np.array([f.at(*q, -depth)[0] for q in inner])[::-1]
    U = np.array([((a - min(u)) / (max(u) - min(u)), (b - min(v)) / (max(v) - min(v)) * .25) for a, b in inner])[::-1]
    if max(v) - min(v) > max(u) - min(u):
        U = np.c_[U[:, 1] * 4, U[:, 0] * .25]
    if (f.a[1] < f.a[0]) != (f.v[1] > f.v[0]):
        P, U = P[::-1], U[::-1]
    fan = [(0, i, i + 1) for i in range(1, n - 1)]
    f.p.tri(np.array([P[list(i)] for i in fan]), np.array([U[list(i)] for i in fan]), glass, 20)


class Shell:
    def __init__(s, rings, corners, top):
        s.rings, s.corners, s.top = [np.array(r, float) for r in rings], corners, np.array(top, float)
        s.u = np.array([j + k for j, (f, n) in enumerate(corners) for k in (np.linspace(-f, f, n) if n > 1 else [0.])])

    def plain(s, i):
        if i >= len(s.rings):
            return np.repeat(s.top[None], len(s.u), 0)
        ring, out = s.rings[i], []
        for j, (f, n) in enumerate(s.corners):
            c, a, b = ring[j], ring[j - 1], ring[(j + 1) % len(ring)]
            for q in np.linspace(0, 1, n) if n > 1 else [.5]:
                out.append((1 - q) ** 2 * (c + (a - c) * f) + 2 * q * (1 - q) * c + q * q * (c + (b - c) * f) if n > 1 else c)
        return np.array(out)

    def at(s, h, w=.12, rise=0.):
        i = int(math.floor(h + 1e-9))
        k = h - i
        if k < 1e-6 and 0 < i < len(s.rings):
            return .25 * s.at(i - w, 0) + .5 * s.plain(i) + .25 * s.at(i + w, 0)
        if k < 1e-6:
            return s.plain(i)
        q = s.plain(i) * (1 - k) + s.plain(i + 1) * k
        if i == len(s.rings) - 1:
            q[:, 1] += rise * math.sin(PI * k)
        return q

    def out(s, h, d):
        q = s.at(h)
        n = np.cross(np.roll(q, -1, 0) - np.roll(q, 1, 0), s.at(h + .05, 0) - s.at(h - .05, 0))
        return q + n / np.linalg.norm(n, axis=1, keepdims=True) * d


def loft(p, s, rows, around, flat_uv=None, ang=45):
    pool = {}
    n = len(s.u)
    for (h0, v0, d0), (h1, v1, d1), mat in rows:
        a = s.out(h0, d0) if d0 else s.at(h0, rise=.12)
        b = s.out(h1, d1) if d1 else s.at(h1, rise=.12)
        P, U, _ = pool.setdefault(mat, ([], [], 0))
        for i in range(n):
            j = (i + 1) % n
            u0, u1 = s.u[i] * around, (s.u[j] + (len(s.corners) if j == 0 else 0)) * around
            q = [a[i], a[j], b[j], b[i]]
            e = [(u0, v0), (u1, v0), (u1, v1), (u0, v1)] if v0 is not None else [flat_uv(x) for x in q]
            for one in ([0, 1, 2], [0, 2, 3]) if q[0][2] + q[1][2] < 0 else ([0, 1, 3], [1, 2, 3]):
                P.append([q[k] for k in one])
                U.append([e[k] for k in one])
    for mat, (P, U, _) in pool.items():
        p.tri(np.array(P), np.array(U), mat, ang)


def cal1(s, M):
    p = Kit(s)
    ring = lambda x, z, nose, y, back, wide: [(x, y, z), (back, y, 0), (x, y, -z), (-wide, y, -z), (-nose, y, 0), (-wide, y, z)]
    rings = [ring(7, 4.33, 14.01, 0, 5.71, 7), ring(6.07, 3.75, 12.13, 1.88, 5.13, 6.07), ring(6, 2.16, 7, 3.25, 7, 3.5)]
    whole = Shell(rings, [(.06, 2), (0, 1), (.06, 2), (.2, 4), (.17, 4), (.2, 4)], (0, 3.75, 0))
    v = lambda k: .86 - .84 * k
    rows = [((a, v(a - i), 0), (b, v(b - i), 0), M["hull" if i else "hull_low"]) for i, a, b in ((0, 0, .88), (0, .88, 1), (1, 1, 1.12), (1, 1.12, 1.88), (1, 1.88, 2))]
    rows += [((a, None, 0), (b, None, 0), M["hull"]) for a, b in ((2, 2.12), (2.12, 3))]
    loft(p, whole, rows, 2, lambda q: (.96 + q[2] * .44, q[0] * .16))
    for i, (low, high) in enumerate(zip(rings, rings[1:])):
        for j in (2, 3, 4, 5):
            a, b, c, d = low[j], low[(j + 1) % 6], high[(j + 1) % 6], high[j]
            f = flat(p, a, b, c, d, M["hull"], (0, 2), v=(.86, .02))
            wide = np.linalg.norm(np.subtract(a, b)) / 2
            for k in (0, 1):
                eye(p, f, k + t(14.5) + .04, t(17), .46 / wide, .155, [(1.42, -.05), (1.14, .07), (.92, .015)], M["rim" if i else "rim_low"], M["porthole"], 10)


def cal2(s, M):
    p = Kit(s)
    A = np.array([(-3.12, 3.), (3.12, 3.), (3.12, -3.25), (-3.12, -3.25)])
    B = np.array([(-1.6, 1.47), (1.6, 1.47), (1.6, -1.72), (-1.6, -1.72)])
    for j in range(4):
        f = side(p, A, 0, B, 12.93, j, M["tower"], (0, 1), (.14, .86), v=(1, -2))
        for k in (-2, -1, 0):
            for y in OVALS:
                cut(f, (0, 1, k + t(y - 8.5), k + t(y + 7.5)), lozenge(t(32.5), k + t(y), t(20.5), t(4.6)), lozenge(t(32.5), k + t(y + .3), t(13), t(2.2)), .2, M["sill"], M["slit"])
    p.face(at(B, 12.93), M["lid"], [(0, 1), (1, 1), (1, 0), (0, 0)])
    r = 2.6
    outline = [(-r, 12.6), (0, 11.9), (r, 12.6), (r, 14.2), (-r, 14.2)]
    for x, z in ((1, 0), (0, 1)):
        for way in (1, -1):
            place = lambda a, y: np.array((a * way * x + .09 * way * z, y, a * way * z - .09 * way * x))
            q = [place(a, y) for a, y in outline][::-1]
            e = [(.5 + a / 5.5, 1 - (y - 11.66) / 6.94) for a, y in outline][::-1]
            n = np.cross(q[1] - q[0], q[2] - q[0])
            if n @ np.array((z * way, 0, -x * way)) < 0:
                q, e = q[::-1], e[::-1]
            p.face(q, M["star"], e)
            for a in (r, -r):
                if way == 1:
                    ends = [np.array((a * x + g * z, y, a * z - g * x)) for g, y in ((-.09, 12.6), (.09, 12.6), (.09, 14.2), (-.09, 14.2))]
                    n = np.cross(ends[1] - ends[0], ends[2] - ends[0])
                    p.face(ends if n @ np.array((a * x, 0, a * z)) > 0 else ends[::-1], M["lid"], [(0, 1), (1, 1), (1, 0), (0, 0)])
    diamond = lambda r, y: np.array([(0, y, r), (r, y, 0), (0, y, -r), (-r, y, 0)], float)
    def loops(*rows):
        return [(diamond(a, y), np.array([(k, v) for k in (0, 1, 0, 1)], float)) for a, y, v in rows]
    strips(p, loops((.4, 14.3, 0), (2.68, 14.16, 0), (2.78, 14.24, 0), (2.75, 14.4, 0)), [M["shade"], M["edge"], M["edge"]], 20)
    strips(p, loops((2.75, 14.4, .98), (1.75, 15.17, .5), (.56, 16.01, .02)), [M["eaves"]] * 2, 20)
    strips(p, loops((.56, 16.01, 0), (.5, 16.08, 0), (0, 18.6, 0)), [M["dark"]] * 2, 20)


def cal3(s, M):
    p = Kit(s)
    ring = lambda x, z, y: [(x, y, 0), (x / 2, y, -z), (-x / 2, y, -z), (-x, y, 0), (-x / 2, y, z), (x / 2, y, z)]
    whole = Shell([ring(7, 6.5, 0), ring(6.07, 5.62, 1.88), ring(3.5, 3.25, 3.25)], [(.22, 4)] * 6, (0, 3.75, 0))
    v = lambda k: .99 - .98 * k
    rows = []
    for i in (0, 1):
        for a, b, d0, d1, m in ((0, .45, 0, 0, "scallops"), (.45, .55, 0, -.17, "ribbon"), (.55, .551, -.17, 0, "lid"), (.55, .88 if i == 0 else 1, 0, 0, "scallops"), (.88, 1, 0, 0, "scallops")):
            if i and a == .88:
                continue
            if i and a == 0:
                rows.append(((1, .99, 0), (1.12, v(.12), 0), M[m]))
                a = .12
            glass = m == "ribbon"
            rows.append(((i + a, .25 if glass else v(a), d0), (i + b, 0 if glass else v(b), d1), M[m + "_low" if m == "scallops" and not i else m]))
    rows += [((a, None, 0), (b, None, 0), M["crown"]) for a, b in ((2, 2.5), (2.5, 3))]
    loft(p, whole, rows, 2, lambda q: (.5 + q[2] / 6.9, .5 + q[0] / 7.4), 40)


def height(P, x, z):
    for a, b, c in P:
        k = (b[0] - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (b[2] - a[2])
        if abs(k) < 1e-9:
            continue
        u = ((x - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (z - a[2])) / k
        v = ((b[0] - a[0]) * (z - a[2]) - (x - a[0]) * (b[2] - a[2])) / k
        if min(u, v, 1 - u - v) >= -1e-6:
            return a[1] + (b[1] - a[1]) * u + (c[1] - a[1]) * v
    return None


def cal4(s, M):
    p = Kit(s)
    A = [(5.25, 0, 4.33), (4.28, 0, 0), (5.25, 0, -4.33), (-5.25, 0, -4.33), (-9.38, 0, 0), (-5.25, 0, 4.33)]
    B = [(4.55, 5, 3.75), (3.85, 5, 0), (4.55, 5, -3.75), (-4.55, 5, -3.75), (-7.97, 11.4, 0), (-4.55, 5, 3.75)]
    for j in range(6):
        k = (j + 1) % 6
        f = flat(p, A[j], A[k], B[k], B[j], M["walls"], (0, 2), v=(1, -1))
        for row in (-1, 0):
            for tile in (0, 1):
                for a, x, b in COLUMNS:
                    cut(f, (tile + t(a), tile + t(b), row, row + 1), lozenge(tile + t(x), row + t(31.3), t(4.6), t(20.5)), lozenge(tile + t(x), row + t(32), t(2.1), t(13.5)), .2 if j in (2, 5) else .11, M["warm"], M["pane"])
    n = 7
    sag = lambda k: .75 * math.sin(PI * k)
    uv = lambda q: (q[0] * .16, .5 + abs(q[2]) * .24)
    for way in (1, -1):
        turned = lambda q: q if way > 0 else [q[0], q[2], q[1]]
        ridge = [np.array((3.85 + (-7.97 - 3.85) * k, 5 + 6.4 * k - sag(k), 0)) for k in np.linspace(0, 1, n)]
        lip = [np.array((4.55 - 9.1 * min(k * 1.5, 1) - 3.42 * max(k * 3 - 2, 0), 5 + 6.4 * max(k * 3 - 2, 0), way * (3.75 - 3.75 * max(k * 3 - 2, 0)))) for k in np.linspace(0, 1, n)]
        P = []
        for i in range(n - 1):
            m = [(ridge[i] + lip[i]) / 2, (ridge[i + 1] + lip[i + 1]) / 2]
            for g in m:
                g[1] -= .18 * (abs(g[2]) / 1.9)
            for a, b, c, d in ((ridge[i], lip[i] * 0 + m[0], m[1], ridge[i + 1]), (m[0], lip[i], lip[i + 1], m[1])):
                P += [turned([a, b, c]), turned([a, c, d])]
        P = np.array(P)
        if np.cross(P[0][1] - P[0][0], P[0][2] - P[0][0])[1] < 0:
            P = P[:, ::-1]
        p.tri(P, np.array([[uv(q) for q in one] for one in P]), M["sail"], 50)
        for i, k, r in ((.8, .3, .42), (.75, .75, .3), (1.9, .55, .3), (2.35, .22, .34), (2.75, .7, .56), (3.75, .3, .26), (3.8, .72, .34), (4.55, .42, .5), (5.2, .7, .22), (5.35, .3, .2)):
            a, e = int(i), i - int(i)
            point = lambda x, y: (lambda m, h: (ridge[m] * (1 - h) + ridge[m + 1] * h) * (1 - y) + (lip[m] * (1 - h) + lip[m + 1] * h) * y)(min(max(int(x), 0), n - 2), x - min(max(int(x), 0), n - 2))
            c = point(i, k)
            round_it = [c + (x * r * 1.4, 0, z * r * 1.4) for x, z in ((0, 0), (1, 0), (.7, .7), (0, 1), (-.7, .7), (-1, 0), (-.7, -.7), (0, -1), (.7, -.7))]
            found = np.array([(q[0], h, q[2]) for q in round_it for h in [height(P, q[0], q[2])] if h is not None])
            fit = np.linalg.lstsq(np.c_[found[:, 0], found[:, 2], np.ones(len(found))], found[:, 1], rcond=None)[0]
            c[1] = fit @ (c[0], c[2], 1)
            c[1] += max(0, (found[:, 1] - np.c_[found[:, 0], found[:, 2], np.ones(len(found))] @ fit).max() - .03)
            normal = np.array((-fit[0], 1, -fit[1])) / math.hypot(1, fit[0], fit[1])
            du = np.array((1, fit[0], 0.))
            du /= np.linalg.norm(du)
            dv = np.cross(normal, du)

            class Spot:
                def at(_, x, y, d):
                    return (c + du * x + dv * y + normal * d,)
            eye(p, Spot(), 0, 0, r, r * .85, [(1.4, -.16), (1.12, .13), (.92, .04)], M["rim"], M["porthole"], 12 if r > .4 else 8)


def cal5(s, M):
    p = Kit(s)
    A, B = pentagon(3.23, 2.35, -1.23, 3.8, -4.), pentagon(1.62, 1.18, -.62, 1.9, -2.)
    for j in range(5):
        f = side(p, A, 0, B, 15.4, j, M["socket"], (.01, .99), (.14, .81), v=(1, -2.97))
        f.bands([(-2.97, 1, 0)])
        for k in range(-3, 1):
            wide = (f.limits(k + .48)[1] - f.limits(k + .48)[0])
            eye(p, f, .5 - .025 * (.48 - k) / 3.5, k + t(31), t(20), t(21), [(1.06, -.04), (.86, .24), (.6, .04)], M["rim"], M["eye"], 14)
    q = [at(B, 15.4, .05), at(B, 15.45, .05), at(pentagon(.81, .59, -.31, .95, -1.), 16.1)]
    no = np.zeros((5, 2))
    strips(p, [(at(B, 15.4, 0), no)] + [(x, no) for x in q], [M["shade"], M["lid"], M["top"]], 20)
    for j in range(5):
        p.face([q[2][j], q[2][(j + 1) % 5], np.array((0, 16.6, 0.))], M["top"], [(0, 1), (1, 1), (.5, 0)])


BUILDINGS = dict(b_cal_01=cal1, b_cal_02=cal2, b_cal_03=cal3, b_cal_04=cal4, b_cal_05=cal5)
