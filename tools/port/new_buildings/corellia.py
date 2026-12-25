import math

import numpy as np
from PIL import Image

from base_kit import cached, metal
from kit import LV, Kit

PI = math.pi
N = 1024
EMF = 0.89


@cached
def windows(seed, lit, cols, dark=(0.03, 0.045, 0.06), nx=48, ny=32, px=22, py=26, gx=0.12, gy=0.14, rowp=0.5, split=1):
    r = np.random.default_rng(seed)
    im = np.zeros((ny * py, nx * px, 3))
    row = r.random(ny)
    for j in range(ny):
        run = 0
        on = False
        c = cols[0]
        for i in range(nx):
            if run <= 0:
                run = r.integers(1, 7)
                on = r.random() < lit * (1.7 if row[j] < rowp else 0.35)
                c = np.array(cols[r.integers(len(cols))]) * r.uniform(0.45, 1.0)
            run -= 1
            x0, y0 = (i * px, j * py)
            a, b = (int(px * gx), int(py * gy))
            yy = np.linspace(0, 1, py - 2 * b)[:, None, None]
            cell = (c * (0.55 + 0.45 * (1 - yy)) if on else np.array(dark) * (1.5 - yy)) * np.ones((py - 2 * b, px - 2 * a, 1))
            if on:
                if r.random() < 0.45:
                    k = int((py - 2 * b) * r.uniform(0.2, 0.6))
                    cell[:k] *= 0.55
                if r.random() < 0.6:
                    q = r.integers(1, px - 2 * a - 4)
                    cell[int((py - 2 * b) * 0.45):, q:q + 4] *= 0.3
            im[y0 + b:y0 + py - b, x0 + a:x0 + px - a] = cell
            if split > 1:
                im[y0:y0 + py, x0 + px // 2 - 1:x0 + px // 2 + 1] = 0.01
    return (np.dstack([np.clip(im, 0, 1), np.ones(im.shape[:2])]) * 255).astype(np.uint8)


def cmats(s):
    m = {}
    b = 0
    WL = {}
    WN = {}

    def T(k, a, r=0.6, mt=0.1, e=0.0):
        (WN if e else WL)[k] = a
        m[k] = s.mat(k, (1, 1, 1), mt, r, e, 0 if e else b, s.texture(a))

    def F(k, c, r=0.5, mt=0.2, e=0.0):
        m[k] = s.mat(k, c, mt, r, e)
    for k, c in dict(slate=(0.47, 0.51, 0.56), umber=(0.42, 0.39, 0.39), teal=(0.38, 0.47, 0.48), grey=(0.54, 0.55, 0.56), blue=(0.46, 0.49, 0.535), stone=(0.7, 0.66, 0.65)).items():
        T(k, metal(len(k) * 7, c, 8, 8, 96, 0.12, 3), 0.55, 0.15)
    W = [(1, 0.78, 0.48), (1, 0.88, 0.66), (1, 0.66, 0.36)]
    K = [(0.8, 0.92, 1), (0.95, 0.97, 1), (1, 0.88, 0.66)]
    G = [(1, 0.93, 0.75), (0.75, 1, 0.93), (1, 0.8, 0.5)]
    T('wS', windows(1, 0.42, W + K), 0.12, 0, 0.95)
    T('wU', windows(2, 0.42, W, gx=0.08), 0.15, 0, 0.95)
    T('wT', windows(3, 0.3, G, gx=0.03), 0.12, 0, 0.95)
    T('wG', windows(4, 0.4, G + K), 0.15, 0, 0.95)
    T('wB', windows(5, 0.24, K + W, dark=(0.085, 0.105, 0.14), gx=0.02), 0.08, 0, 0.95)
    T('wO', windows(7, 0.8, W, gx=0.14, rowp=1), 0.15, 0, 0.95)
    F('dark', (0.03, 0.032, 0.036), 0.5, 0.3)
    F('steel', (0.3, 0.32, 0.35), 0.35, 0.7)
    F('red', (1, 0.05, 0.02), 0.5, 0, 3.0)
    F('cyan', (0.45, 0.8, 1), 0.5, 0, 0.98)
    F('warm', (1, 0.62, 0.28), 0.5, 0, 1.3)
    F('white', (0.9, 0.95, 1), 0.5, 0, 1.1)
    F('green', (0.05, 0.1, 0.045), 0.95, 0)
    m['_'] = (WL, WN, s)
    return m


def pick(M, i):
    return next((k for k, v in M.items() if v == i and k != '_'))


def facade(M, wall, win, sp, pier):
    a, b = (pick(M, wall), pick(M, win))
    k = f'fc_{a}_{b}_{sp}_{pier}'
    if k in M:
        return M[k]
    WL, WN, s = M['_']
    im = WN[b][..., :3].astype(float) / 255
    nx, ny, px, py = (48, 32, 22, 32)
    w = np.asarray(Image.fromarray(WL[a][..., :3]).resize((nx * px, ny * py)), float) / 255 * 0.8
    o = w.copy()
    h = int(round(py * (1 - sp)))
    for j in range(ny):
        c = np.asarray(Image.fromarray((im[j * 26:(j + 1) * 26] * 255).astype(np.uint8)).resize((nx * px, h), Image.BILINEAR), float) / 255
        c[:4] *= 0.6
        o[j * py:j * py + h] = c
        o[j * py + h:j * py + h + 2] *= 1.05
        o[(j + 1) * py - 3:(j + 1) * py] *= 0.7
    if pier:
        for q in range(0, nx, 2):
            x = q * px
            e = max(3, int(pier * px))
            o[:, x:x + e] = w[:, x:x + e] * 1.05
            o[:, x + e:x + e + 3] *= 0.55
    a = (np.dstack([np.clip(o, 0, 1), np.ones(o.shape[:2])]) * 255).astype(np.uint8)
    M[k] = s.mat(k, (1, 1, 1), 0.1, 0.4, EMF, 0, s.texture(a))
    return M[k]


def uv8(P, n):
    k = np.abs(n).argmax(1)
    U = np.zeros((len(P), 3, 2))
    for i, (a, d) in enumerate(((2, 1), (0, 2), (0, 1))):
        w = k == i
        U[w] = P[w][..., [a, d]] / 8
    return U


def box2(p, x0, x1, y0, y1, z0, z1, m, b=0, tex=True):
    p.box(((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2), ((x1 - x0) / 2, (y1 - y0) / 2, (z1 - z0) / 2), m, 0, uv8)


def quad(p, A, uv, m):
    p.face(A, m, uv)


def tower(p, M, hb, ht, H, fl, wall, win, o=(0, 0), y0=0, rec=0.1, sp=0.34, fin=0, finw=0.1, find=0.12, corner=0.0, cell=None, glass=None, band=0, bandh=2, roof=True, seed=1, power=1.0, fins_to=1.0, crown=None):
    far = LV[0]
    hb, ht = (np.array(hb, float), np.array(ht, float))
    hs = lambda y: hb + (ht - hb) * ((y - y0) / H) ** power
    f = H / fl
    cell = cell or f * 0.9
    r = np.random.default_rng(seed)
    ox, oz = o
    rc = lambda y, d=0: np.array([(ox - hs(y)[0] + d, y, oz - hs(y)[1] + d), (ox + hs(y)[0] - d, y, oz - hs(y)[1] + d), (ox + hs(y)[0] - d, y, oz + hs(y)[1] - d), (ox - hs(y)[0] + d, y, oz + hs(y)[1] - d)])
    mat = facade(M, wall, win, sp, round(min(0.5, finw / cell), 2) if fin else 0)
    T = y0 + H
    seg = []
    a = 0
    if band and (not far):
        for i in range(band, fl + 1, band):
            seg += [(a, i - bandh, 0), (i - bandh, i, 1)]
            a = i
    if a < fl:
        seg.append((a, fl, 0))
    for a, b, solid in seg:
        g0, g1 = (rc(y0 + a * f), rc(y0 + b * f))
        for k in range(4):
            j = (k + 1) % 4
            ax = 0 if k % 2 == 0 else 2
            P = [g0[k], g0[j], g1[j], g1[k]]
            if solid:
                p.face(P, wall, [(q[ax] / 8, q[1] / 8) for q in P])
                continue
            L = 2 * hb[0 if ax == 0 else 1]
            n = max(2, 2 * round(L / cell / 2))
            u0 = int(r.integers(24)) / 24
            ro = int(r.integers(32))
            p.face(P, mat, [(u0, (ro - a) / 32), (u0 + n / 48, (ro - a) / 32), (u0 + n / 48, (ro - b) / 32), (u0, (ro - b) / 32)])
    t = rc(T)
    p.face(t, M['dark'])
    par = min(0.5, f * 0.7)
    for k in range(4):
        j = (k + 1) % 4
        e = t[j] - t[k]
        n = np.array([e[2], 0, -e[0]])
        n = n / np.linalg.norm(n)
        if not far:
            p.bar(t[k], t[j], par * 0.4, par * 2, wall, (0, 1, 0), ends=(0, 0))
        if corner and corner >= (9 if far > 1 else 0.34 if far else 0):
            A = rc(y0)
            p.bar(A[k], t[k] + [0, par * 0.8, 0], corner, corner, wall, n, ends=(0, 1))
    if roof:
        h = ht * 0.8
        box2(p, ox - h[0] * 0.55, ox + h[0] * 0.5, T, T + f * 1.3, oz - h[1] * 0.5, oz + h[1] * 0.45, wall)
        if not far:
            for i in range(3):
                x, z = (ox + r.uniform(-h[0], h[0]), oz + r.uniform(-h[1], h[1]))
                k = f * r.uniform(0.35, 0.6)
                box2(p, x - k, x + k, T, T + k * r.uniform(0.8, 2.2) + f * 0.2, z - k * 0.7, z + k * 0.7, M['steel' if i % 2 else 'dark'])
        if far > 1:
            return
        a = T + f * 1.3
        L = f * r.uniform(3, 6)
        p.tube((ox, a, oz), (ox, a + L, oz), 0.05, M['steel'], 0.015)
        p.ball((ox, a + L, oz), 0.09 + 0.02 * f, M['red'])


def podium(p, M, hx, hz, h, wall, win, strip='warm'):
    box2(p, -hx, hx, 0, h * 0.3, -hz, hz, wall)
    for k, (a, w, d) in enumerate(((0, hx, hz), (PI / 2, hz, hx), (PI, hx, hz), (-PI / 2, hz, hx))):
        p.at((0, 0, 0), a, p.face, [(-w, h * 0.3, d + 0.02), (w, h * 0.3, d + 0.02), (w, h * 0.38, d - 0.02), (-w, h * 0.38, d - 0.02)], M[strip])


class Tile:

    def __init__(s, base, seed, var=0.1, cols=6, rows=8):
        s.r = np.random.default_rng(seed)
        s.a = np.ones((N, N, 3)) * np.array(base)
        ys = np.r_[0, np.sort(s.r.choice(np.arange(1, rows * 2), rows - 1, False)) * N // (rows * 2), N]
        for y0, y1 in zip(ys[:-1], ys[1:]):
            xs = np.r_[0, np.sort(s.r.choice(np.arange(1, cols * 2), cols - 1, False)) * N // (cols * 2), N]
            for x0, x1 in zip(xs[:-1], xs[1:]):
                s.a[y0:y1, x0:x1] *= 1 + var * s.r.uniform(-1, 1)
                s.a[y0:y0 + 3, x0:x1] *= 0.8
                s.a[y0:y1, x0:x0 + 3] *= 0.84
        s.a *= 1 + 0.035 * s.r.standard_normal((N, N, 1))
        s.base = np.array(base)

    def px(s, *q):
        return [int(round(v * N)) for v in q]

    def rect(s, x0, y0, x1, y1, c):
        a, b, d, e = s.px(x0, y0, x1, y1)
        s.a[max(b, 0):e, max(a, 0):d] = c

    def mul(s, x0, y0, x1, y1, k):
        a, b, d, e = s.px(x0, y0, x1, y1)
        s.a[max(b, 0):e, max(a, 0):d] *= k

    def ledge(s, x0, y0, x1, y1, k=1.18):
        s.mul(x0, y0, x1, y1, k)
        s.mul(x0, y0, x1, y0 + 0.006, 1.25)
        s.mul(x0, y1 - 0.006, x1, y1, 0.55)

    def band(s, x0, y0, x1, y1, dark, cols, lit, w, rows=1, gap=0.18, mull=None):
        s.rect(x0, y0, x1, y1, dark)
        s.rect(x0, y0, x1, y0 + 0.004, np.array(dark) * 0.4)
        h = (y1 - y0) / rows
        for j in range(rows):
            x = x0 + w * 0.15
            on = s.r.random() < lit
            while x < x1 - w * 0.4:
                k = w * s.r.choice([0.7, 1, 1, 1.5])
                e = min(x + k * 0.86, x1 - w * 0.1)
                if s.r.random() < 0.35:
                    on = s.r.random() < lit
                c = np.array(cols[s.r.integers(len(cols))]) * s.r.uniform(0.72, 1.0) if on else np.array(dark) * s.r.uniform(1.4, 2.6) + 0.012
                s.rect(x, y0 + (j + gap) * h, e, y0 + (j + 1 - gap) * h, c)
                x += k
        if mull:
            for x in np.arange(x0, x1, mull):
                s.rect(x, y0, x + 0.005, y1, s.base * 0.7)

    def ribs(s, x0, y0, x1, y1, n, w, c):
        for i in range(n):
            x = x0 + (x1 - x0) * (i + 0.5) / n
            s.rect(x - w / 2, y0, x + w / 2, y1, c)
            s.rect(x + w / 2, y0, x + w / 2 + 0.005, y1, np.array(c) * 0.45)

    def slot(s, x0, x1, y0, y1, dark, cols, lit, w, rows):
        k = s.a.copy()
        s.band(0, y0, 1, y1, dark, cols, lit, w, rows)
        X = (np.arange(N) + 0.5) / N
        Y = (np.arange(N) + 0.5) / N
        r = min((y1 - y0) / 2, 0.05)
        m = np.zeros((N, N), bool)
        for q in (-1, 0, 1):
            dx = np.maximum(np.maximum(x0 + q + r - X, X - (x1 + q - r)), 0)[None]
            dy = np.maximum(np.maximum(y0 + r - Y, Y - (y1 - r)), 0)[:, None]
            m |= dx ** 2 + dy ** 2 < r * r
        s.a = np.where(m[..., None], s.a, k)

    def out(s):
        m = s.a.max(2, keepdims=True)
        s.a = s.a * np.minimum(1, (0.55 + (m - 0.55) * 0.45) / np.maximum(m, 0.01))
        return (np.dstack([np.clip(s.a, 0, 1), np.ones((N, N))]) * 255).astype(np.uint8)


CW = [(0.9, 0.97, 1), (1, 1, 0.98), (0.78, 0.9, 1)]
PE = [(1, 0.86, 0.72), (1, 0.93, 0.84), (1, 0.74, 0.52)]
WA = [(1, 0.9, 0.66), (1, 0.82, 0.55)]
TE = [(0.62, 0.95, 0.95), (1, 0.9, 0.66), (0.85, 1, 0.98)]


@cached
def t02():
    t = Tile((0.315, 0.355, 0.45), 2, 0.13, 7, 7)
    D = (0.02, 0.028, 0.035)
    for y, h, l, c, w in ((0.115, 0.034, 0.22, TE, 0.05), (0.345, 0.038, 0.5, WA + CW, 0.07), (0.36 + 0.18, 0.034, 0.92, CW, 0.052), (0.715, 0.022, 0.22, TE, 0.06), (0.878, 0.024, 0.25, CW, 0.07)):
        t.band(0, y, 1, y + h, D, c, l, w)
    return t.out()


@cached
def t05():
    t = Tile((0.215, 0.235, 0.265), 5, 0.08)
    B = t.base
    t.rect(0, 0.045, 1, 0.055, B * 1.7)
    for x0, x1 in ((0.095, 0.325), (0.405, 0.63), (0.69, 0.915)):
        t.rect(x0 - 0.012, 0.155, x1 + 0.012, 0.975, B * 0.4)
        for y0, y1 in ((0.185, 0.305), (0.345, 0.46), (0.505, 0.62), (0.655, 0.77), (0.812, 0.955)):
            for i in range(6):
                a = x0 + (x1 - x0) * i / 6
                c = np.array(CW[t.r.integers(3)]) * (t.r.uniform(0.8, 1) if t.r.random() < 0.93 else 0.25)
                t.rect(a + 0.004, y0, a + (x1 - x0) / 6 - 0.008, y1, c)
    for a, b in ((0.0, 0.07), (0.342, 0.388), (0.647, 0.673), (0.935, 1)):
        t.mul(a, 0.15, b, 0.98, 1.55)
    for x in (0.04, 0.365, 0.66, 0.965):
        t.rect(x - 0.016, 0.105, x + 0.016, 0.137, (1, 1, 1))
    return t.out()


@cached
def t09():
    t = Tile((0.6, 0.61, 0.65), 9, 0.03, 9, 3)
    W = np.array((0.68, 0.69, 0.73))
    t.rect(0, 0.2, 1, 0.79, (0.03, 0.035, 0.055))
    t.band(0, 0.2, 1, 0.79, (0.03, 0.035, 0.055), CW, 0.16, 0.075, 9)
    t.ribs(0, 0.195, 1, 0.795, 16, 0.024, W)
    for i in range(10):
        t.rect(i * 0.1, 0.04, i * 0.1 + 0.004, 0.19, W * 0.55)
    t.rect(0, 0.19, 1, 0.2, W)
    t.rect(0, 0.79, 1, 0.8, W)
    t.rect(0, 0.895, 1, 0.905, W * 0.45)
    return t.out()


@cached
def t10():
    t = Tile((0.6, 0.6, 0.58), 10, 0.03, 5, 5)
    W = np.array((0.68, 0.67, 0.63))
    O = [(1, 0.62, 0.24), (1, 0.78, 0.42), (1, 0.9, 0.66), (0.95, 0.5, 0.16)]
    for x0, x1 in ((0.03, 0.425), (0.54, 0.965)):
        t.rect(x0 - 0.008, 0.035, x1 + 0.008, 0.565, W * 0.45)
        t.band(x0, 0.045, x1, 0.555, (0.1, 0.115, 0.13), O, 0.62, 0.05, 7, 0.08)
        t.ribs(x0, 0.045, x1, 0.555, 11, 0.011, W)
    t.rect(0.445, 0.0, 0.525, 0.565, (0.05, 0.05, 0.055))
    for j in range(12):
        t.rect(0.453, 0.02 + j * 0.045, 0.517, 0.045 + j * 0.045, np.array(O[j % 4]) if j % 3 else W * 0.8)
    Y, X = np.mgrid[0:N, 0:N] / N
    d = np.abs(X - 0.5) * 2
    vis = (Y > 0.575 + 0.105 * d) & (Y < 0.995 - 0.105 * d)
    blue = np.array((0.22, 0.28, 0.34))
    t.a[vis] = blue * (1 + 0.03 * t.r.standard_normal((vis.sum(), 1)))
    k = t.a.copy()
    for x0, x1 in ((0, 0.44), (0.56, 1)):
        t.band(x0, 0.67, x1, 0.885, (0.03, 0.045, 0.06), CW + PE, 0.34, 0.045, 3)
        t.ribs(x0, 0.67, x1, 0.885, 9, 0.01, blue * 1.5)
    t.a = np.where(vis[..., None], t.a, k)
    t.rect(0.462, 0.575, 0.538, 1, (0.045, 0.06, 0.07))
    return t.out()


@cached
def t11():
    t = Tile((0.55, 0.55, 0.56), 11, 0.02, 3, 3)
    r = t.r
    G = [(0.42, 0.45, 0.435), (0.35, 0.33, 0.365), (0.39, 0.38, 0.4), (0.45, 0.47, 0.46), (0.32, 0.31, 0.345)]
    g = np.zeros((12, 12), int)
    for y in range(12):
        for x in range(12):
            if g[y, x]:
                continue
            w = int(r.integers(1, 4))
            h = int(r.integers(1, 5))
            w = min(w, 12 - x)
            h = min(h, 12 - y)
            while g[y, x:x + w].any():
                w -= 1
            g[y:y + h, x:x + w] = 1
            c = np.array(G[r.integers(5)]) * r.uniform(0.94, 1.05)
            t.rect(x / 12, y / 12, (x + w) / 12, (y + h) / 12, c)
            t.rect(x / 12, y / 12, (x + w) / 12, y / 12 + 0.005, c * 0.62)
            t.rect(x / 12, y / 12, x / 12 + 0.005, (y + h) / 12, c * 0.68)
    t.a *= 1 + 0.03 * r.standard_normal((N, N, 1))
    return t.out()


TILES = {2: t02, 4: t05, 6: t11, 7: t09, 8: t10}


def mats(s):
    m = cmats(s)
    for i, f in TILES.items():
        m[i] = s.mat(f'c2_{i}', (1, 1, 1), 0.05, 0.45, EMF, 0, s.texture(f()))
    m['darkw'] = s.mat('darkw', (0.075, 0.085, 0.105), 0.2, 0.5)
    return m


def ring4(ox, oz, a, b, y):
    return np.array([(ox - a, y, oz - b), (ox + a, y, oz - b), (ox + a, y, oz + b), (ox - a, y, oz + b)])


def body(p, mat, H, half, uz, ux, vy, vc, bands, o=(0, 0), tiles=3, skip=()):
    if LV[0]:
        bands = [(0, 1, 0)]
    seg = []
    T = 1 / vy
    for k in range(tiles):
        for a, b, d in bands:
            seg.append(((k + 1 - b) * T + (vc - 1) * T, (k + 1 - a) * T + (vc - 1) * T, d))
    seg.sort()
    seg = [(max(0, a), min(H, b), d) for a, b, d in seg if b > 0.01 and a < H - 0.01]
    seg[-1] = (seg[-1][0], H, seg[-1][2])
    seg[0] = (0,) + seg[0][1:]
    R = lambda y, d: ring4(*o, *np.array(half(y)) + d, y)

    def face(g0, g1):
        for k in range(4):
            if k in skip:
                continue
            j = (k + 1) % 4
            P = np.array([g0[k], g0[j], g1[j], g1[k]])
            h = P[:, 0] - o[0] if k % 2 == 0 else P[:, 2] - o[1]
            u, c = uz if k % 2 == 0 else ux
            p.face(P, mat, np.c_[u * h + c, vc - vy * P[:, 1]])
    last = None
    for a, b, d in seg:
        g0, g1 = (R(a, d), R(b, d))
        if last is not None and np.abs(last - g0).max() > 0.01:
            face(last, g0)
        face(g0, g1)
        last = g1
    return last


def cap(p, M, t, wall, par=0.35):
    p.face(t, M['dark'])
    if LV[0]:
        return
    for k in range(4):
        j = (k + 1) % 4
        e = t[j] - t[k]
        n = np.array([e[2], 0, -e[0]])
        n = n / np.linalg.norm(n)
        p.bar(t[k] + [0, par / 2, 0], t[j] + [0, par / 2, 0], 0.18, par, wall, (0, 1, 0), ends=(1, 1))


def lin(b, t, H):
    return lambda y: np.array(b) + (np.array(t) - np.array(b)) * y / H


def cr2(s, M):
    p = Kit(s)
    podium(p, M, 2.95, 1.8, 1.6, M['slate'], M['wO'])
    tower(p, M, (2.5, 1.42), (1.75, 1.0), 21.2, 44, M['slate'], M['wS'], fin=6, finw=0.13, find=0.16, corner=0.34, roof=False, rec=0.09, cell=0.32, band=11, bandh=1, seed=3)
    tower(p, M, (1.35, 0.74), (1.12, 0.6), 3.1, 7, M['slate'], M['wS'], y0=21.2, rec=0.06, cell=0.3, roof=False, seed=4)
    for x in (-1.75, 1.75):
        p.bar((x, 20.6, 0), (x * 0.62, 25.2, 0), 0.34, 1.1, M['slate'], (0, 0, 1), 0.06)
    box2(p, -0.6, 0.6, 24.3, 25.0, -0.4, 0.4, M['dark'], 0.05)
    p.box((0, 24.55, 0), (0.64, 0.05, 0.44), M['cyan'], 0.01)
    p.tube((0, 25, 0), (0, 28.2, 0), 0.09, M['steel'], 0.02, 8)
    p.ball((0, 28.2, 0), 0.12, M['red'])


def cr4(s, M):
    p = Kit(s)
    podium(p, M, 7.95, 2.8, 1.9, M['umber'], M['wO'])
    tower(p, M, (7.5, 2.35), (6.95, 1.85), 19.3, 32, M['umber'], M['wU'], fin=24, finw=0.07, find=0.1, corner=0.5, rec=0.14, cell=0.42, band=8, bandh=1, seed=5)
    for sgn in (1, -1):
        for x in (-2.55, 2.55):
            p.bar((x * 1.0, 0, sgn * 2.55), (x * 0.95, 20.1, sgn * 2.0), 0.85, 0.7, M['umber'], (0, 0, 1), 0.08)
            p.bar((x, 2, sgn * 2.93), (x * 0.95, 19.6, sgn * 2.38), 0.1, 0.03, M['warm'], (0, 0, 1), 0.005)


def cr5(s, M):
    p = Kit(s)
    hb, ht, H = (np.array((3.87, 3.58)), np.array((2.4, 2.2)), 7.8)
    n = 4
    f = lambda t: hb + (ht - hb) * t
    for i in range(n):
        a, b = (i / n, (i + 1) / n)
        y = a * H
        tower(p, M, f(a + 0.02), f(a + 0.1), H / n, 4, M['teal'], M['wT'], y0=y, rec=0.12, sp=0.42, cell=0.5, roof=i == n - 1, fin=8 if i % 2 else 0, finw=0.07, find=0.07, corner=0.24, seed=10 + i)
        q = f(a + 0.03)
        box2(p, -q[0] - 0.05, q[0] + 0.05, y - 0.02, y + 0.13, -q[1] - 0.05, q[1] + 0.05, M['grey'], 0.03)
        if i < n - 1 and (not LV[0]):
            w = f(b + 0.1)
            g = f(b + 0.0)
            for k, (an, l, d) in enumerate(((0, w[0], w[1]), (PI / 2, w[1], w[0]), (PI, w[0], w[1]), (-PI / 2, w[1], w[0]))):
                p.at((0, (i + 1) * H / n + 0.16, 0), an, p.box, (0, 0.0, d + 0.17), (l * 0.9, 0.07, 0.07), M['green'], 0.03)
                p.at((0, (i + 1) * H / n + 0.14, 0), an, p.box, (0, 0, d + 0.29), (l * 0.95, 0.015, 0.015), M['warm'], 0.004)
    p.lathe_y([(H + 0.3, 1.15), (H + 0.42, 1.2), (H + 0.46, 1.12)], M['grey'], (0.8, 0.5), 32)
    for t in np.arange(8) * PI / 4:
        p.box((0.8 + 1.05 * math.cos(t), H + 0.48, 0.5 + 1.05 * math.sin(t)), (0.04, 0.03, 0.04), M['cyan'], 0.01)


def cr6(s, M):
    p = Kit(s)
    H = 5.28
    f = lin((11.04, 1.68), (10.32, 1.2), H)
    t = body(p, M[4], H, f, (-0.136, 1.5), (-0.4885, 1.5), 0.3773, 0.994, [(0, 0.15, 0.1), (0.15, 0.98, -0.04), (0.98, 1, 0.1)], tiles=2)
    cap(p, M, t, M['slate'], 0.25)
    podium(p, M, 11.3, 1.95, 0.28, M['slate'], M['wO'], 'white')
    if not LV[0]:
        for k in range(2):
            y0, y1 = (k / 0.3773 + 0.03, (k + 0.85) / 0.3773)
            for sg in (-1, 1):
                for u in (0, 0.365, 0.66, 1, 1.365, 1.66, 2, 2.365, 2.66, 3):
                    x = (1.5 - u) / 0.136
                    w = 0.95 if u == int(u) else 0.3
                    if abs(x) < f(y1)[0] - 0.2:
                        p.bar((x, y0, sg * (f(y0)[1] + 0.02)), (x, y1, sg * (f(y1)[1] + 0.02)), w, 0.2, M['darkw'], (0, 0, sg), ends=(0, 1))
    for x in np.linspace(-8.4, 8.4, 5):
        box2(p, x - 0.7, x + 0.7, H, H + 0.35, -0.55, 0.55, M['steel'])


def cr7(s, M):
    p = Kit(s)
    podium(p, M, 3.95, 9.3, 1.5, M['grey'], M['wO'])
    H = 12.6
    n = 3
    for i in range(n):
        a, b = (i / n, (i + 1) / n)
        q = np.array((3.6, 8.85)) + (np.array((3.05, 8.0)) - np.array((3.6, 8.85))) * a
        e = q - [0.12, 0.2]
        tower(p, M, q, e, H / n, 7, M['grey'], M['wG'], y0=a * H, rec=0.13, cell=0.48, fin=0, corner=0.3, band=7, bandh=1, roof=i == n - 1, seed=20 + i)
        box2(p, -e[0] - 0.16, e[0] + 0.16, b * H - 0.42, b * H - 0.18, -e[1] - 0.16, e[1] + 0.16, M['grey'], 0.05)
    for z in (-5.6, 0, 5.6):
        for sx in (-1, 1):
            p.bar((sx * 3.7, 0, z), (sx * 3.12, H + 0.3, z), 0.9, 0.55, M['grey'], (sx, 0, 0), 0.08)
            p.bar((sx * 4.0, 1.6, z), (sx * 3.42, H - 0.3, z), 0.09, 0.03, M['cyan'], (sx, 0, 0), 0.005)
    p.lathe_y([(H + 0.0, 1.5), (H + 0.5, 1.5), (H + 0.56, 1.4)], M['steel'], (0, 5.2), 36)
    for t in np.arange(12) * PI / 6:
        p.box((1.35 * math.cos(t), H + 0.6, 5.2 + 1.35 * math.sin(t)), (0.05, 0.03, 0.05), M['white'], 0.01)


def cr8(s, M):
    p = Kit(s)
    podium(p, M, 4.85, 2.5, 1.2, M['blue'], M['wO'], 'cyan')
    tower(p, M, (4.6, 2.2), (2.25, 1.1), 14.3, 32, M['blue'], M['wB'], fin=0, corner=0.0, rec=0.07, sp=0.16, cell=0.3, roof=False, seed=31)
    for sgn in (1, -1):
        for x0, x1 in ((-4.6, -2.25), (4.6, 2.25), (-1.5, -0.75), (1.5, 0.75)):
            p.bar((x0, 0, sgn * 2.24), (x1, 15.0, sgn * 1.08), 0.17, 0.24, M['steel'], (0, 0, 1), 0.03)
        p.bar((-1.5, 0.4, sgn * 2.36), (-0.75, 15.1, sgn * 1.2), 0.05, 0.03, M['cyan'], (0, 0, 1), 0.004)
        p.bar((1.5, 0.4, sgn * 2.36), (0.75, 15.1, sgn * 1.2), 0.05, 0.03, M['cyan'], (0, 0, 1), 0.004)
    for sx in (-1, 1):
        p.bar((sx * 2.2, 14.2, 0), (sx * 1.75, 15.4, 0), 0.3, 2.1, M['blue'], (0, 0, 1), 0.05)
    box2(p, -1.2, 1.2, 14.3, 14.9, -0.7, 0.7, M['dark'], 0.05)
    p.tube((0, 14.9, 0), (0, 17.4, 0), 0.05, M['steel'], 0.012, 7)
    p.ball((0, 17.4, 0), 0.09, M['red'])


def sb20(s, M):
    p = Kit(s)
    for sx in (-1, 1):
        tower(p, M, (4.75, 6.7), (4.6, 6.55), 26.0, 44, M['blue'], M['wB'], (sx * 12.1, 0), rec=0.12, sp=0.18, cell=0.45, seed=40 + sx, fin=8, finw=0.09, find=0.12, corner=0.4)
    tower(p, M, (7.4, 7.5), (7.2, 7.3), 31.4, 46, M['umber'], M['wU'], rec=0.2, cell=0.5, fin=12, finw=0.12, find=0.16, corner=0.9, band=9, bandh=1, seed=44)
    for sz in (-1, 1):
        for y0, y1 in ((1.8, 4.6), (6.6, 9.3)):
            q = [(-18.9, y0 + 0.5), (18.9, y0 + 0.5)]
            box2(p, -18.9, 18.9, y0, y1, min(sz * 7.6, sz * 9.3), max(sz * 7.6, sz * 9.3), M['teal'], 0.3)
            for k in range(2):
                quad(p, [(-18.5, y0 + 0.6 + k * 1.0, sz * 9.32), (18.5, y0 + 0.6 + k * 1.0, sz * 9.32), (18.5, y0 + 1.25 + k * 1.0, sz * 9.32), (-18.5, y0 + 1.25 + k * 1.0, sz * 9.32)], [(0, (k + 1) / 32), (1.6, (k + 1) / 32), (1.6, k / 32), (0, k / 32)], M['wO'])
            p.box((0, y1 + 0.06, sz * 9.0), (18.6, 0.04, 0.06), M['cyan'], 0.01)
    for x in (-5.2, -1.7, 1.7, 5.2):
        p.bar((x, 9.4, 7.75), (x * 0.98, 31.9, 7.55), 0.1, 0.05, M['warm'], (0, 0, 1), 0.01)


def tapered(p, mat, low, high, wide, cx=0, cz=0, tall=1.0, turned=False, skip=()):
    x0, x1, z0, z1, y0 = low
    X0, X1, Z0, Z1, y1 = high
    a = np.array([(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)], float)
    b = np.array([(X0, y1, Z0), (X1, y1, Z0), (X1, y1, Z1), (X0, y1, Z1)], float)
    for k in range(4):
        if k in skip:
            continue
        j = (k + 1) % 4
        along = 0 if k % 2 == 0 else 2
        P = np.array([a[k], a[j], b[j], b[k]])
        u = (P[:, along] - (cx if along == 0 else cz)) / wide[along // 2] + 0.5
        p.face(P, mat, np.c_[u, tall * (y1 - P[:, 1]) / (y1 - y0)])
    return b


def around(p, mat, a, b, y, w, h):
    t = ring4(0, 0, a, b, y)
    for k in range(4):
        p.bar(t[k], t[(k + 1) % 4], w, h, mat, (0, 1, 0), ends=(1, 1))


def tec(s, M):
    p = Kit(s)
    tapered(p, M[8], (-7.3, 7.3, -8.7, 8.7, 0), (-6, 6, -7.15, 7.15, 2.27), (7.3, 8.7))
    tapered(p, M[8], (-5.35, 5.35, -6.4, 6.4, 2.25), (-4.4, 4.4, -5.25, 5.25, 3.92), (5.35, 6.4))
    p.face(ring4(0, 0, 6, 7.15, 2.27), M[6], ring4(0, 0, 6, 7.15, 0)[:, [0, 2]] / 6 + 0.5)
    p.face(ring4(0, 0, 4.4, 5.25, 3.92), M[6], ring4(0, 0, 4.4, 5.25, 0)[:, [0, 2]] / 6 + 0.5)
    for x, z in ((1.9, 2.3), (-1.9, -2.3)):
        t = tapered(p, M[7], (x - 1.8, x + 1.8, z - 2.1, z + 2.1, 3.87), (x - 0.9, x + 0.9, z - 1.75, z + 1.75, 5.23), (3.6, 4.2), x, z)
        p.face(t, M[6], (t[:, [0, 2]] - [x, z]) / 6 + 0.5)
    t = tapered(p, M[6], (-6, 6, -6, 6, 8.33), (-6, 6, -6, 6, 9.13), (6, 6), tall=0.13)
    p.face(t, M[6], t[:, [0, 2]] / 6)
    p.face(ring4(0, 0, 6, 6, 8.33)[::-1], M[6], ring4(0, 0, 6, 6, 0)[::-1][:, [0, 2]] / 6)
    for sx in (-1, 1):
        for sz in (-1, 1):
            low = sorted((sx * 6.05, sx * 9.15)) + sorted((sz * 2.17, sz * 5.0)) + [0]
            high = sorted((sx * 4.45, sx * 5.9)) + sorted((sz * 2.93, sz * 4.24)) + [12.14]
            t = tapered(p, M[6], low, high, (5, 5), sx * 6.8, sz * 3.6, 2.0)
            p.face(t, M[6], t[:, [0, 2]] / 3)
            low = sorted((sx * 1.9, sx * 5.0)) + sorted((sz * 3.04, sz * 4.1)) + [9.1]
            high = sorted((sx * 3.7, sx * 5.0)) + sorted((sz * 3.14, sz * 4.0)) + [10.44]
            t = tapered(p, M[2], low, high, (3.1, 3.1), sx * 3.45, sz * 3.57)
            p.face(t, M[2], (t[:, [0, 2]] - [sx * 4.35, sz * 3.57]) / 3 + 0.5)
    if LV[0]:
        return
    around(p, M['stone'], 6.02, 7.18, 2.28, 0.34, 0.3)
    around(p, M['stone'], 4.42, 5.26, 3.92, 0.3, 0.26)
    around(p, M['grey'], 7.36, 8.76, 0.04, 0.3, 0.22)
    around(p, M['stone'], 6.86, 8.18, 0.92, 0.24, 0.13)
    around(p, M['stone'], 5.05, 6.0, 3.01, 0.24, 0.13)
    around(p, M['steel'], 5.98, 5.98, 9.2, 0.16, 0.22)
    around(p, M['white'], 5.99, 5.99, 8.36, 0.1, 0.1)
    for sx in (-1, 1):
        for sz in (-1, 1):
            box2(p, sx * 5.2 - 0.62, sx * 5.2 + 0.62, 12.16, 12.36, sz * 3.6 - 0.6, sz * 3.6 + 0.6, M['steel'])
            p.ball((sx * 5.2, 12.5, sz * 3.6), 0.13, M['red'])


BUILDINGS = {
    'b_cr2_hi': cr2,
    'b_cr4_hi': cr4,
    'b_cr5_hi': cr5,
    'b_cr6_hi': cr6,
    'b_cr7_hi': cr7,
    'b_cr8_hi': cr8,
    'b_20sb_hi': sb20,
    'b_tec_hi': tec,
}


WALLS = ('slate', 'umber', 'teal', 'grey', 'blue', 'stone')
SMALL = ('c2_2', 'c2_6', 'c2_7')


HEIGHTS = {'b_cr2_hi': 6624, 'b_cr4_hi': 5008, 'b_cr5_hi': 2002, 'b_cr6_hi': 1355, 'b_cr7_hi': 3298, 'b_cr8_hi': 3889,
           'b_20sb_hi': 8211, 'b_tec_hi': 3108}
