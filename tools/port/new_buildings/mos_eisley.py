import math

import numpy as np

import base_kit
import kit
from base_kit import cached, fb, inset, metal
from kit import LV, SEG, Kit, plaster, ring

PI = math.pi

@cached
def winpic():
    n = 128
    a = np.ones((n, n, 4)) * [0.035, 0.03, 0.027, 0.6]
    a[:, 30:38, :3] = [0.17, 0.1, 0.06]
    a[:, 90:98, :3] = [0.17, 0.1, 0.06]
    a[:14, :, :3] *= 0.6
    return (a * 255).astype(np.uint8)


@cached
def louvpic():
    n = 256
    y = np.arange(n) / n * 18 % 1
    a = np.ones((n, n, 4)) * 0.6
    a[..., :3] = np.where(y < 0.55, 1, 0.18)[:, None, None] * np.array([0.24, 0.15, 0.1]) * (0.8 + 0.4 * (1 - y))[:, None, None]
    return (np.clip(a, 0, 1) * 255).astype(np.uint8)


def rect(x0, x1, z0, z1):
    return [(x0, z0), (x1, z0), (x1, z1), (x0, z1)]


def flat_top(w, h, k=0.75):

    def f(n):
        a = np.linspace(PI, 0, n - 2)
        r = w / 2
        x, y = (np.cos(a), np.sin(a))
        e = 0.45
        return np.vstack([[(-r, 0)], np.c_[r * np.sign(x) * abs(x) ** e, h * k + h * (1 - k) * y ** e], [(r, 0)]])
    return f


def mats(s, B=0.25, q=200):
    m = {}
    b = 0.05 * B

    def P(k, seed, **a):
        if k not in s.names:
            s.mat(k, (1, 1, 1), 0, 0.92, 0, 0, s.texture(plaster(seed, ppu=q, **a)))
        return s.names[k]
    A = dict(wall=P('pl1', 3), roof=P('pr1', 5, H=8, roof=True, base=(0.88, 0.79, 0.63)), h=5)
    T = dict(A, wall=P('plT', 31, H=14, dirt=0.8), h=14)
    B2 = dict(A, wall=P('pl2', 13, base=(0.9, 0.86, 0.77)))
    C = dict(A, wall=P('pl3', 23, base=(0.86, 0.78, 0.64)))
    J = dict(A, wall=P('plJ', 43, H=12, base=(0.52, 0.38, 0.26)), h=12, roof=P('prJ', 47, H=8, base=(0.55, 0.42, 0.29), roof=True))

    def M(k, base, r=0.6, mt=0.3, tex=None, e=0):
        return s.names[k] if k in s.names else s.mat(k, base if tex is None else (1, 1, 1), mt, r, e, b * 0.5 if tex is not None else 0, -1 if tex is None else s.texture(tex))
    c = dict(roofp=M('roofp', (0.68, 0.58, 0.44), 0.9, 0), dark=M('dark', (0.025, 0.022, 0.02), 0.6, 0.2), lamp=M('lamp', (1, 0.35, 0.12), 0.5, 0, None, 4.0), rust=M('rust', (0.2, 0.115, 0.07), 0.75, 0.4), wood=M('wood', (0.16, 0.095, 0.055), 0.85, 0), grey=M('grey', (0.3, 0.28, 0.25), 0.55, 0.4), pale=M('pale', (0.62, 0.57, 0.49), 0.6, 0.1), door=M('door', 0, 0.5, 0.4, metal(5, (0.34, 0.27, 0.22), 1, 2, 300, 0.6, 4)), win=M('win', 0, 0.7, 0.1, winpic()), louv=M('louv', 0, 0.7, 0.2, louvpic()), pit=M('pit', 0, 0.8, 0.1, metal(8, (0.42, 0.38, 0.33), 4, 4, 200, 0.35, 1)), blue=M('blue', (0.1, 0.18, 0.24), 0.5, 0.3), glow=M('glow', (1, 0.72, 0.38), 0.5, 0, None, 3.0))

    def cloth(k, a, d):
        if k not in s.names:
            n = 256
            x = np.arange(n) / n
            st = (x * 4 % 1 < 0.5)[None, :, None]
            t = np.where(st, np.array(a), np.array(d)) * np.ones((n, n, 1)) * (0.8 + 0.3 * fb(n, n, 6, 6, 3)[..., None])
            s.mat(k, (1, 1, 1), 0, 0.95, 0, 0, s.texture((np.dstack([np.clip(t, 0, 1), np.ones((n, n)) * 0.6]) * 255).astype(np.uint8)))
        return s.names[k]
    c.update(cloth1=cloth('cl1', (0.62, 0.27, 0.17), (0.8, 0.7, 0.54)), cloth2=cloth('cl2', (0.24, 0.36, 0.42), (0.76, 0.7, 0.58)), cloth3=cloth('cl3', (0.72, 0.5, 0.22), (0.62, 0.38, 0.18)))
    for d in (A, T, B2, C, J):
        d.update(c)
    return (A, T, B2, C, J)


@cached
def slatpic():
    n = 256
    y = np.arange(n) / n * 16 % 1
    a = np.ones((n, n, 4)) * 0.6
    a[..., :3] = np.where(y < 0.56, 1, 0.07)[:, None, None] * np.array([0.86, 0.8, 0.69]) * (0.85 + 0.25 * (1 - y))[:, None, None]
    return (np.clip(a, 0, 1) * 255).astype(np.uint8)


MOD = [(0.03, 0.1, 1), (0.12, 0.19, 1), (0.2, 0.3, 2), (0.31, 0.42, 1), (0.43, 0.64, 3), (0.66, 0.74, 1), (0.76, 0.81, 1), (0.83, 0.88, 1), (0.9, 0.98, 1)]


@cached
def vappic():
    n = 256
    a = np.ones((n, n, 4)) * 0.6
    a[..., :3] = 0.09
    for t, b, k in MOD:
        s = slice(int(t * n), int(b * n))
        a[s, :, :3] = np.array([0.8, 0.76, 0.71])
        if k == 2:
            x = np.arange(n) / n * 5 % 1 < 0.6
            a[s, :, :3] = np.where(x[None, :, None], 0.07, 0.78)
        if k == 3:
            a[int(0.5 * n):int(0.57 * n), int(0.44 * n):int(0.56 * n), :3] = 0.12
    return (np.clip(a, 0, 1) * 255).astype(np.uint8)


def mats2(s):
    T = mats(s)

    def M(k, c, r=0.7, mt=0.05, tex=None, e=0):
        return s.names[k] if k in s.names else s.mat(k, c if tex is None else (1, 1, 1), mt, r, e, 0, -1 if tex is None else s.texture(tex))
    x = dict(trim=M('trim', (0.9, 0.87, 0.8)), slat=M('slat', 0, 0.8, 0.05, slatpic()), vp=M('vp', 0, 0.75, 0.1, vappic()), vapw=M('vapw', (0.78, 0.74, 0.69), 0.7, 0.1), old=M('old', (0.016, 0.012, 0.01), 0.8, 0), old2=M('old2', (0.05, 0.029, 0.019), 0.8, 0), foot=M('foot', (0.075, 0.055, 0.034), 0.95, 0), red=M('red', (0.3, 0.03, 0.02), 0.6, 0.1), worn=M('worn', (0.6, 0.53, 0.42), 0.9, 0))
    for d in T:
        d.update(x)
    return T


def side(p, m, x0, x1, foot, n=2, skip=()):
    if LV[0] >= 2:
        return
    X = [x0] + [v for a, b in sorted(skip) for v in (a, b)] + [x1]
    for a, b in zip(X[::2], X[1::2]):
        if b - a < 0.15:
            continue
        p.face([(a, 0, foot + 0.13), (b, 0, foot + 0.13), (b, 0.14, foot + 0.11), (a, 0.14, foot + 0.11)], m['foot'])
        p.box(((a + b) / 2, 0.185, foot + 0.02), ((b - a) / 2, 0.045, 0.12), m['trim'])
        if LV[0] == 0:
            k = max(1, round((b - a) / 2.1))
            for j in range(k):
                x = a + (b - a) * (j + 0.5) / k
                p.box((x, 0.29, foot + 0.06), (0.11, 0.29, 0.12), m['trim'], taper=(0.85, 0.85))


def slit(p, m, h=0.46, w=0.17):
    if LV[0] >= 2:
        return
    p.face([(-w / 2, 0, 0.09), (w / 2, 0, 0.09), (w / 2, h, 0.09), (-w / 2, h, 0.09)], m['old'])
    if LV[0] == 0:
        p.box((0, -0.05, 0.05), (w / 2 + 0.07, 0.035, 0.1), m['trim'])
        p.box((0, h + 0.04, 0.05), (w / 2 + 0.07, 0.035, 0.1), m['roofp'])


def belt(p, m, po, d0, y, H, r=0.25, mat='trim', hh=0.05, out=0.07):
    R = lambda d, yy: np.insert(ring(po, d, r), 1, yy, 1)
    D = lambda yy: d0 * yy / H
    p.rings([R(D(y - hh), y - hh), R(D(y - hh) - out, y - hh + 0.01), R(D(y + hh) - out, y + hh - 0.01), R(D(y + hh), y + hh)] if LV[0] == 0 else [R(D(y - hh) - 0.02, y - hh), R(D(y + hh) - 0.02, y + hh)], m[mat], 5)


def crown(p, m, po, d0, H, r=0.25, y=None):
    if LV[0] >= 2:
        return
    y = H - 0.34 if y is None else y
    R = lambda d, yy: np.insert(ring(po, d, r), 1, yy, 1)
    p.rings([R(d0 * y / H - 0.03, y), R(d0 * (y + 0.1) / H - 0.03, y + 0.1)], m['old'], 5)


def me5(s, M):
    m = M[1]
    p = Kit(s)
    l = LV[0]
    hf = lambda y: 1.89 - 0.23 * y / 9.31

    def fr(a, y0, b, y1, mat, f=8, uv=None):
        for k in range(4):
            P = [(-a, y0, a), (a, y0, a), (b, y1, b), (-b, y1, b)]
            p.at((0, 0, 0), k * PI / 2, p.face, P, m[mat], [((x + k * 3.7) / f, 1 - y / m['h']) for x, y, z in P] if uv is None else uv)
    fr(1.89, 0, 1.66, 9.31, 'wall')
    p.face([(-1.66, 9.31, 1.66), (1.66, 9.31, 1.66), (1.66, 9.31, -1.66), (-1.66, 9.31, -1.66)], m['roof'])
    fr(1.2, 9.31, 1.2, 9.91, 'old')
    fr(1.68, 9.91, 1.49, 13.49, 'wall')
    p.face([(-1.68, 9.91, -1.68), (1.68, 9.91, -1.68), (1.68, 9.91, 1.68), (-1.68, 9.91, 1.68)], m['old'])
    p.face([(-1.49, 13.49, 1.49), (1.49, 13.49, 1.49), (1.49, 13.49, -1.49), (-1.49, 13.49, -1.49)], m['trim'])
    for y0 in (0, 4.655):
        a, b = (hf(y0 + 3.8) + 0.04, hf(y0 + 4.6) + 0.04)
        fr(a, y0 + 3.8, b, y0 + 4.6, 'old')
        for k in range(4):
            at = lambda f, *q: p.at((0, 0, 0), k * PI / 2, f, *q)
            d = hf(y0 + 4.2)
            if l < 2:
                at(p.box, (0, y0 + 4.58, d + 0.02), (d + 0.14, 0.07, 0.16), m['trim'])
                at(p.box, (0, y0 + 3.8, d + 0.02), (d + 0.1, 0.06, 0.13), m['trim'])
            if l == 0:
                at(p.box, (-0.35, y0 + 4.32, d + 0.06), (d * 0.72, 0.055, 0.1), m['worn'])
                at(p.box, (0.35, y0 + 4.06, d + 0.06), (d * 0.72, 0.055, 0.1), m['worn'])
                at(p.box, (-0.45, y0 + 4.18, d + 0.08), (0.22, 0.24, 0.12), m['wood'])
                D = hf(y0 + 0.5)
                for x, w, h in ((-1.55, 0.26, 0.95), (-0.98, 0.22, 0.88), (-0.42, 0.25, 0.95), (0.16, 0.24, 0.84), (0.74, 0.24, 0.95), (1.4, 0.33, 0.9)):
                    at(p.box, (x, y0 + h / 2 + 0.02, D - 0.01), (w, h / 2, 0.075), m['worn'])
                at(p.box, (-1.25, y0 + 3.35, hf(y0 + 3.3) - 0.02), (0.45, 0.3, 0.07), m['worn'])
            D = hf(y0 + 1.95)
            at(p.face, [(-0.3, y0 + 1.65, D + 0.1), (0.3, y0 + 1.65, D + 0.1), (0.3, y0 + 2.2, D + 0.1), (-0.3, y0 + 2.2, D + 0.1)], m['old'])
            if l == 0:
                at(p.box, (0, y0 + 2.27, D + 0.03), (0.42, 0.07, 0.17), m['trim'])
                at(p.box, (0, y0 + 1.6, D + 0.03), (0.4, 0.05, 0.15), m['trim'])
                for x in (-0.34, 0.34):
                    at(p.box, (x, y0 + 1.92, D + 0.02), (0.045, 0.28, 0.12), m['trim'])
                for x in (-0.1, 0.1):
                    at(p.box, (x, y0 + 1.92, D + 0.12), (0.02, 0.27, 0.02), m['worn'])
                at(p.box, (0, y0 + 1.95, D + 0.12), (0.28, 0.02, 0.02), m['worn'])
    for k in range(4):
        at = lambda f, *q: p.at((0, 0, 0), k * PI / 2, f, *q)
        h2 = lambda y: 1.68 - 0.19 * (y - 9.91) / 3.58
        at(p.face, [(-0.68, 9.95, h2(9.95) + 0.05), (0.68, 9.95, h2(9.95) + 0.05), (0.68, 13.45, h2(13.45) + 0.05), (-0.68, 13.45, h2(13.45) + 0.05)], m['slat'], [(0, 1.7), (1, 1.7), (1, 0), (0, 0)])
        if l < 2:
            for x in (-0.76, 0.76):
                at(p.bar, (x, 9.93, h2(9.93) + 0.03), (x, 13.47, h2(13.47) + 0.03), 0.13, 0.16, m['trim'], (0, 0, 1))
        if l == 0:
            for x in (-1.12, 1.12):
                at(p.face, [(x - 0.24, 11.95, h2(11.95) + 0.02), (x + 0.24, 11.95, h2(11.95) + 0.02), (x + 0.24, 12.75, h2(12.75) + 0.02), (x - 0.24, 12.75, h2(12.75) + 0.02)], m['wood'])
                at(p.box, (x, 12.8, h2(12.8) + 0.02), (0.3, 0.05, 0.08), m['trim'])
                at(p.box, (x * 1.2, 10.5, h2(10.5) + 0.0), (0.16, 0.56, 0.07), m['old'])
                at(p.box, (x * 0.82, 10.45, h2(10.5) + 0.02), (0.04, 0.54, 0.08), m['old'])
        at(p.face, [(-0.62, 13.53, 1.42), (0.62, 13.53, 1.42), (0.62, 13.53, 0.8), (-0.62, 13.53, 0.8)], m['slat'], [(0, 0.4), (1, 0.4), (1, 0), (0, 0)])
        if l == 0:
            q = 1.1
            at(p.box, (-q, 13.5, q), (0.34, 0.05, 0.34), m['worn'])
    n = (12, 8, 6)[min(l, 2)]
    t = np.arange(n + 1) * 2 * PI / n
    V = np.array([np.c_[r * np.cos(t), np.full(n + 1, y), r * np.sin(t)] for y, r in ((13.49, 0.62), (13.72, 0.56), (13.72, 0.42))])
    base_kit.Kit.grid(p, V, V[..., [0, 2]] / 8, m['trim'], 40)
    q = np.c_[0.43 * np.cos(t[:-1]), np.full(n, 13.7), 0.43 * np.sin(t[:-1])]
    p.face(q[::-1], m['old'], q[::-1][:, [0, 2]])


def vap(s, M):
    m = M[0]
    p = Kit(s)
    l = LV[0]

    def stack(a, y0, y1, ang, full):
        H = y1 - y0
        if l:
            for k in range(4):
                p.at((0, 0, 0), ang + k * PI / 2, p.face, [(-a, y0, a), (a, y0, a), (a, y1, a), (-a, y1, a)], m['vp'])
            p.at((0, 0, 0), ang, p.face, [(-a, y1, a), (a, y1, a), (a, y1, -a), (-a, y1, -a)], m['vapw'])
            return
        for k in range(4):
            p.at((0, 0, 0), ang + k * PI / 2, p.face, [(-a * 0.9, y0, a * 0.9), (a * 0.9, y0, a * 0.9), (a * 0.9, y1, a * 0.9), (-a * 0.9, y1, a * 0.9)], m['old'])
        for t, b, k in MOD:
            yc = y1 - H * (t + b) / 2
            hh = H * (b - t) / 2
            if k != 2:
                p.at((0, 0, 0), ang, p.box, (0, yc, 0), (a * (1.03 if k == 3 else 1), hh, a * (1.03 if k == 3 else 1)), m['vapw'])
            else:
                for q in range(4):
                    for x in (-0.8, -0.27, 0.27, 0.8):
                        p.at((0, 0, 0), ang + q * PI / 2, p.face, [(x * a - 0.13 * a, yc - hh, a * 0.98), (x * a + 0.13 * a, yc - hh, a * 0.98), (x * a + 0.13 * a, yc + hh, a * 0.98), (x * a - 0.13 * a, yc + hh, a * 0.98)], m['vapw'])
            if k == 3 and full:
                for q in range(4):
                    p.at((0, 0, 0), ang + q * PI / 2, p.face, [(-0.04, yc - 0.035, a * 1.05), (0.04, yc - 0.035, a * 1.05), (0.04, yc + 0.035, a * 1.05), (-0.04, yc + 0.035, a * 1.05)], m['old'])
    stack(0.2546, -0.11, 0.75, PI / 4, True)
    stack(0.2546, 0.75, 1.61, PI / 4, True)
    stack(0.15, 1.61, 2.41, 0, False)
    p.tube((0, 2.4, 0), (0, 3.8, 0), 0.05, m['vapw'], 0.025)
    if l < 2:
        for y in (2.85, 3.3):
            p.lathe_y([(y, 0.055), (y + 0.05, 0.055)], m['worn'], n=6)
        p.lathe_y([(3.72, 0.045), (3.82, 0.045)], m['red'], n=6)
    for x in (-0.5, 0.5):
        p.box((x, 1.02, 0), (0.034, 0.94, 0.034), m['vapw'])
        if l < 2:
            p.box((x, 1.99, 0), (0.045, 0.045, 0.045), m['red'])
            p.tube((0, 0.25, 0), (x, 0.25, 0), 0.022, m['grey'])
            p.tube((0, 1.25, 0), (x, 1.25, 0), 0.022, m['grey'])
        if l == 0:
            [p.box((x, y, 0), (0.046, 0.05, 0.046), m['worn']) for y in (0.14, 1.1, 1.72)]


def BODY(p, m, po):
    c = np.array((-1.28, -0.46))
    H = 4.6
    R = lambda d, y: np.insert(ring(po, d, 0.35), 1, y, 1)
    L = [R(0.5 * t, t * 4.4) for t in np.linspace(0, 1, 11)] + [R(0.38, 4.42), R(0.36, 4.55), R(0.42, H), R(0.62, H), R(0.66, 4.4)]
    p.rings(L, m['wall'], 5, lp=0.03)
    o = L[-1][:, [0, 2]] - c
    A = np.sort(np.r_[np.arange(SEG(5)) * 2 * PI / SEG(5), np.arctan2(o[:, 1], o[:, 0]) % (2 * PI)])
    A = A[np.r_[True, np.diff(A) > 0.001]]
    O = []
    for a in A:
        u = np.array((math.cos(a), math.sin(a)))
        b = 1000000000.0
        for i_ in range(len(o)):
            e0, e1 = (o[i_], o[(i_ + 1) % len(o)])
            D = np.array([u, e0 - e1]).T
            if abs(np.linalg.det(D)) > 1e-09:
                t_, s_ = np.linalg.solve(D, e0)
                if t_ > 0 and -1e-06 <= s_ <= 1 + 1e-06:
                    b = min(b, t_)
        O.append(u * b)
    O = np.array(O)
    q_ = 5.46 * math.cos(PI / SEG(5))
    I = np.c_[q_ * np.cos(A), q_ * np.sin(A)]
    V = np.array([np.c_[c[0] + X[:, 0], np.full(len(X), y_), c[1] + X[:, 1]] for X, y_ in ((O, 4.4), (I, 4.4))])
    V = np.concatenate([V, V[:, :1]], 1)
    base_kit.Kit.grid(p, V, V[..., [0, 2]] / 8, m['roof'])
    p.drum([(4.35, 5.52), (4.75, 5.46), (4.82, 5.38), (4.82, 5.05), (4.75, 4.97), (4.2, 4.95), (4.15, 4.82), (0.35, 4.75)], m, c, 120, 0.02)
    p.lathe_y([(0.3, 4.78), (0.36, 4.78)], m['pit'], c, 96)
    p.lathe_y([(0.365, 4.0), (0.375, 4.0)], m['old'], c, 64)
    p.drum([(4.7, 5.62), (4.86, 5.56), (4.9, 5.46), (4.9, 4.94), (4.7, 4.9)], m, c, 120, 0.02, m['trim'])


def mats3(s):
    T = mats2(s)
    L = s.names['ledge'] if 'ledge' in s.names else s.mat('ledge', (0.64, 0.52, 0.36), 0.02, 0.92)
    F = s.names['foot3'] if 'foot3' in s.names else s.mat('foot3', (0.22, 0.155, 0.09), 0, 0.95)
    for d in T:
        d.update(ledge=L, foot3=F)
    return T


def tan(m):
    return dict(m, trim=m['ledge'], foot=m['foot3'])


def awn(p, m, x, z, a, wall, w, d, h, cl, drop=0.35, rz=0.03):
    k = wall - 0.05
    u = lambda q: (x + math.sin(a) * q, 0, z + math.cos(a) * q)
    p.at(u(k), a, p.awning, w, d - k, h, m, cl, drop)
    if LV[0] == 0:
        p.at(u(wall), a, p.box, (0, h + 0.02, rz), (w / 2 + 0.05, 0.045, rz + 0.03), m['wood'])


def door(p, m, w, h, foot, back=-0.4, fr=0.17, out=0.26, gable=None, step=True):
    l = LV[0]
    k = (11, 7, 5)[min(l, 2)]
    t = np.linspace(PI, 0, k + 1)
    f = foot + 0.05
    c = h - w / 2
    A = lambda r, b=0.0: np.vstack([[(-r, b)], np.c_[r * np.cos(t), c + r * np.sin(t)], [(r, b)]])
    Z = lambda q, z: np.c_[q[:, 0], q[:, 1], np.full(len(q), z)]
    q = A(w / 2)
    if l >= 2:
        d = Z(q, f + 0.02)
        return p.face(d[::-1], m['old'], d[::-1][:, :2])
    o = A(w / 2 + fr)
    z1 = f + out
    V = np.array([Z(o, back), Z(o, z1), Z(q, z1), Z(q, f)])
    base_kit.Kit.grid(p, V, np.stack([V[..., 0] / 8 + V[..., 2] / 8, 1 - V[..., 1] / m['h']], -1), m['wall'], 35)
    d = Z(q, f + 0.004)
    p.face(d[::-1], m['old'], d[::-1][:, :2])
    if l == 0:
        i = Z(A(w * 0.42, 0.05), f + 0.03)
        p.face(i[::-1], m['old2'], i[::-1][:, :2])
        p.box((0, h * 0.66, f + 0.05), (w * 0.24, 0.035, 0.02), m['old'])
        p.box((w * 0.27, h * 0.45, f + 0.05), (0.03, 0.07, 0.02), m['grey'])
    p.box((0, 0.05, z1 + 0.12), (w / 2 + 0.42, 0.05, 0.2), m['trim'])
    if l == 0:
        for x in (-1, 1):
            p.box((x * (w / 2 + 0.55), 0.29, z1 + 0.02), (0.12, 0.29, 0.13), m['trim'], taper=(0.85, 0.85))


class RoundKit(Kit):

    def arch(s, w, h, n=14, flat=0.0):
        return Kit.arch(s, w, h, n + n % 2 + 2, flat)


def me1(s, M):
    A, T, B, C, J = M
    p = RoundKit(s)
    m = B
    p.drum([(0, 1.86), (0.25, 1.84), (1.0, 1.78), (1.9, 1.7), (2.02, 1.73), (2.1, 1.73), (2.14, 1.68), (2.14, 1.56), (2.06, 1.52)], m)
    p.dome(2.02, 1.52, 0.72, m)
    p.at((0, 2.7, 0), 0, p.vent, m, 0.2, 0.32)
    for a in (0, PI / 2 + PI / 6):
        p.at((0, 0, 0), PI - a if a == 0 else PI / 3, p.portal, 0.86, 1.55, m, 2.28, 0.9, 2.0, 0.2, 'door', flat_top(1.62, 2.02), 0.02, 0.07)
    for a in (PI * 0.05, -PI * 0.25, -PI * 0.55, PI * 0.62):
        p.at((1.77 * math.sin(a), 1.15, 1.77 * math.cos(a)), a, p.window, m)
    for a in ():
        p.box((1.6 * math.sin(a), 1.97, 1.6 * math.cos(a)), (0.05, 0.05, 0.05), m['dark'], 0.01)
    p.at((-1.25, 2.1, -0.35), 0.4, p.antenna, m, 1.0, True)
    p.at((-1.95, 0, 0.75), 0, p.tank, m, 0.22, 0.85)
    p.pipe([(-1.95, 0.85, 0.75), (-1.95, 1.4, 0.75), (-1.5, 1.4, 0.6)], 0.03, m['rust'])
    p.at((-0.2, 0, 2.0), 0, p.crates, m, 3, 4)


def me3(s, M):
    m = M[0]
    m = tan(m)
    p = Kit(s)
    po = rect(-2.8, 2.8, -1.77, 1.6)
    p.block(po, 4.4, 0.36, m, 0.22)
    belt(p, m, po, 0.36, 2.72, 4.4, 0.22, hh=0.06)
    crown(p, m, po, 0.36, 4.4, 0.22)
    p.at((2.8, 0, -0.08), PI / 2, door, p, m, 0.86, 1.42, 0.0)
    awn(p, m, 2.8, -0.08, PI / 2, -0.176, 2.0, 1.15, 2.15, 'cloth1')
    p.at((0, 0, 1.3), 0, p.viga, -2.1, 2.1, 3.95, 9, m)
    p.at((0, 0, -1.47), PI, p.viga, -2.1, 2.1, 3.95, 9, m)
    p.at((0, 0, 1.6), 0, side, p, m, -2.8, 2.8, 0.0)
    p.at((0, 0, -1.77), PI, side, p, m, -2.8, 2.8, 0.0)
    p.at((-2.8, 0, -0.08), -PI / 2, side, p, m, -1.6, 1.6, 0.0)
    p.at((2.8, 0, -0.08), PI / 2, side, p, m, -1.6, 1.6, 0.0, 2, [(-1.1, 1.1)])
    for a, z in ((0, 1.33), (PI, -1.5)):
        sg = math.cos(a)
        p.at((0, 3.3, z), a, slit, p, m, 0.5, 0.2)
        p.at((sg * 2.1, 0.85, z + sg * 0.18), a, slit, p, m)
    for a, x in ((PI / 2, 2.5), (-PI / 2, -2.5)):
        p.at((x, 3.3, -0.08), a, slit, p, m, 0.5, 0.2)
    p.at((-2.62, 0.85, -1.05 + 0.0), -PI / 2, slit, p, m)
    p.at((-1.2, 4.2, -0.2), 0.0, p.block, rect(-0.75, 0.75, -0.7, 0.7), 0.62, 0.08, m, 0.12, 0.1, 0.1)
    p.at((0.7, 4.2, 0.5), 0.3, p.unit, m, 1.2)
    p.at((1.8, 4.2, -0.7), 0, p.antenna, m, 1.7, True)
    p.at((-1.0, 0, 2.0), 0, p.crates, m, 9, 5)


def me4(s, M):
    m = M[1] if 0 else M[2]
    p = Kit(s)
    po = rect(-3, 3, -3, 3)
    p.block(po, 2.75, 0.3, m, 0.3)
    p.block(inset(po, -0.06), 0.35, 0.1, m, 0.3, 0.02, 0.05)
    p.drum([(2.5, 2.32), (2.95, 2.27), (3.0, 2.33), (3.1, 2.33), (3.13, 2.25)], m)
    p.dome(3.1, 2.24, 1.28, m)
    p.at((0, 4.3, 0), 0, p.vent, m, 0.26, 0.42)
    for a in np.arange(8) * PI / 4 + PI / 8:
        p.at((2.28 * math.sin(a), 2.62, 2.28 * math.cos(a)), a, p.window, m, 0.2, 0.3, False)
    for a in np.arange(8) * PI / 4:
        q = [np.array((2.25 * math.cos(t) * math.sin(a), 3.1 + 1.3 * math.sin(t), 2.25 * math.cos(t) * math.cos(a))) for t in np.linspace(0, 1.35, 9)]
        p.rib(q, 0.055, m['roofp'])
    p.block(rect(-2.2, 2.2, -3.78, -2.6), 2.08, 0.14, m, 0.2, 0.16, 0.2)
    p.at((0, 0, -3.8), PI, door, p, tan(m), 0.92, 1.58, 0.0)
    for x in (-1.55, 1.55):
        p.at((x, 0.95, -3.7), PI, p.window, m, 0.2, 0.42)
    awn(p, m, -1.62, -3.78, PI, -0.118, 1.0, 0.7, 1.75, 'cloth3', 0.25)
    for a in (0, PI / 2, -PI / 2):
        for x in (-1.8, 0, 1.8):
            p.at((2.83 * math.sin(a) + x * math.cos(a), 1.35, 2.83 * math.cos(a) - x * math.sin(a)), a, p.window, m, 0.22, 0.46)
        p.at((2.72 * math.sin(a), 0, 2.72 * math.cos(a)), a, p.viga, -2.3, 2.3, 2.3, 8, m)
    p.at((2.35, 2.55, 2.3), 0.5, p.unit, m, 1.0)
    p.at((-2.4, 2.55, 2.35), 0, p.antenna, m, 1.4)
    p.at((3.3, 0, -1.4), 0, p.tank, m, 0.3, 1.2)
    p.at((0.6, 0, 3.15), 0, p.crates, m, 21, 5)


def me6(s, M):
    m = M[2]
    m = tan(m)
    p = Kit(s)
    po = rect(-1.27, 1.27, -1.35, 1.43)
    p.block(po, 3.8, 0.3, m, 0.25, 0.2, 0.18)
    belt(p, m, po, 0.3, 2.32, 3.8, 0.25)
    crown(p, m, po, 0.3, 3.8, 0.25)
    p.dome(3.55, 0.78, 0.72, m, (0, 0.04))
    p.drum([(3.4, 0.86), (3.68, 0.84), (3.7, 0.76)], m, (0, 0.04), 40)
    p.at((0, 0, -1.35), PI, door, p, m, 0.78, 1.36, 0.0)
    awn(p, m, 0, -1.35, PI, -0.166, 1.5, 0.95, 2.1, 'cloth2', 0.3)
    p.at((0, 0, 1.43), 0, side, p, m, -1.27, 1.27, 0.0)
    p.at((1.27, 0, 0.04), PI / 2, side, p, m, -1.39, 1.39, 0.0)
    p.at((-1.27, 0, 0.04), -PI / 2, side, p, m, -1.39, 1.39, 0.0)
    for a, d in ((0, 1.17), (PI / 2, 1.03), (-PI / 2, 1.03), (PI, 1.11)):
        p.at((d * math.sin(a), 2.85, d * math.cos(a)), a, slit, p, m, 0.46, 0.18)
    p.at((0.8, 3.6, 0.85), 0, p.antenna, m, 1.1, True)
    p.at((-0.75, 0, 1.95), 0, p.tank, m, 0.24, 0.8)


def me7(s, M):
    m = M[2]
    m = tan(m)
    p = Kit(s)
    p.drum([(0, 4.35), (0.35, 4.3), (0.42, 4.22), (1.4, 4.08), (2.4, 3.95), (2.5, 4.02), (2.7, 4.02), (2.8, 3.95), (2.8, 3.72), (2.6, 3.66)], m, n=96)
    p.dome(2.45, 3.68, 1.3, m, n=96)
    p.at((0, 3.72, 0), 0, p.vent, m, 0.34, 0.42)
    n = SEG(4.35)
    t = np.arange(n + 1) * 2 * PI / n

    def hoop(P, mat):
        V = np.array([np.c_[r * np.cos(t), np.full(n + 1, y), r * np.sin(t)] for y, r in P])
        base_kit.Kit.grid(p, V, V[..., [0, 1]] / 8, m[mat], 60)
    if LV[0] < 2:
        hoop([(0, 4.52), (0.14, 4.5)], 'foot')
        hoop([(0.14, 4.3), (0.14, 4.54), (0.23, 4.52), (0.23, 4.3)], 'trim')
    if LV[0] == 0:
        for a in np.arange(12) * PI / 6 + PI / 12:
            p.at((0, 0, 0), a, p.box, (0, 0.3, 4.42), (0.13, 0.3, 0.13), m['trim'], 0, None, (0.85, 0.85))
            p.rib([np.array((3.62 * math.cos(t) * math.sin(a), 2.5 + 1.27 * math.sin(t), 3.62 * math.cos(t) * math.cos(a))) for t in np.linspace(0.05, 1.3, 8)], 0.07, m['roofp'])
    for i in range(6):
        a = i * PI / 3 + PI / 6
        for e in (-0.055, 0.055):
            p.at((4.09 * math.sin(a + e), 1.15, 4.09 * math.cos(a + e)), a, slit, p, m, 0.5, 0.18)
    q = [(-1.25, 0), (1.25, 0), (1.25, 2.05), (-1.25, 2.05)]
    p.at((0, 0, 0), PI, p.block, rect(-1.25, 1.25, 3.7, 4.75), 2.1, 0.06, m, 0.12, 0.1, 0.1)
    p.at((0, 0, -4.75), PI, door, p, m, 0.92, 1.55, 0.0)
    p.at((0, 0, -4.75), PI, side, p, m, -1.25, 1.25, 0.0, 1, [(-1.15, 1.15)])
    awn(p, m, 4.3 * math.sin(PI - 0.6), 4.3 * math.cos(PI - 0.6), PI - 0.6, -0.4, 1.8, 0.95, 2.0, 'cloth1', 0.35, 0.1)
    p.at((3.0, 0, -4.4), PI - 0.6, p.crates, m, 33, 6)
    p.at((-3.4, 0, 3.5), 0, p.tank, m, 0.36, 1.4)
    p.at((2.6, 2.7, 1.8), 0, p.antenna, m, 1.4, True)


def me8(s, M):
    m = M[0]
    m = tan(m)
    p = Kit(s)
    po = rect(-4.4, 4.4, -7, 7.4)
    p.block(po, 2.0, 0.18, m, 0.3, 0.28, 0.26)
    for z in (-4.6, -0.0, 4.8):
        for x in (-2.05, 2.05):
            p.drum([(1.6, 1.62), (1.92, 1.6), (1.97, 1.52)], m, (x, z), 48)
            p.dome(1.7, 1.55, 0.62, m, (x, z), 48)
            p.at((x, 2.28, z), 0, p.vent, m, 0.15, 0.28)
    for z0, a in ((7.4, 0), (-7.0, PI)):
        for x in (-2.2, 2.2):
            p.at((x, 0, z0), a, door, p, m, 0.86, 1.42, 0.0)
        p.at((0, 0, z0), a, side, p, m, -4.4, 4.4, 0.0, 2, [(-3.3, -1.1), (1.1, 3.3)])
        awn(p, m, 0, z0, a, -0.148, 1.9, 1.1, 1.62, 'cloth2' if a else 'cloth1', 0.27)
        p.at((0, 0, z0 - 0.12 * math.cos(a)), a, p.viga, -3.7, 3.7, 1.72, 12, m)
    for a, x0 in ((PI / 2, 4.4), (-PI / 2, -4.4)):
        p.at((x0, 0, 0.2), a, side, p, m, -7.2, 7.2, 0.0)
        for z in (-5.4, -1.8, 1.8, 5.4):
            p.at((x0 * 0.975, 0.8, z + 0.6), a, slit, p, m)
        for z, c in ((-3.4, 'cloth3'), (1.0, 'cloth1'), (4.4, 'cloth2')):
            awn(p, m, x0, z, a, -0.14, 1.7, 0.95, 1.55, c, 0.25)
            p.at((x0 * 1.03, 0, z), a, p.crates, m, int(z * 10) + 90, 5)
    p.at((0, 1.75, 2.4), 0, p.unit, m, 1.5)
    p.at((0, 1.75, -2.3), 1.57, p.unit, m, 1.5)
    p.at((0.0, 1.75, -6.2), 0, p.antenna, m, 1.6, True)


def mec(s, M):
    m = M[2]
    m = tan(m)
    p = Kit(s)
    p.block(rect(-2.95, 5.8, -0.1, 8.45), 2.75, 0.3, m, 0.35, 0.24, 0.28)
    p.drum([(2.4, 3.0), (2.85, 2.95), (2.9, 3.02), (3.0, 3.02), (3.03, 2.92)], m, (1.4, 4.2), 72)
    p.dome(2.75, 2.95, 1.0, m, (1.4, 4.2), 72)
    p.at((1.4, 3.7, 4.2), 0, p.vent, m, 0.34, 0.5)
    p.block(rect(0.03, 4.35, -6.5, 0.3), 2.75, 0.28, m, 0.3, 0.24, 0.26)
    p.drum([(2.4, 1.75), (2.75, 1.72), (2.8, 1.62)], m, (2.2, -3.2), 56)
    p.dome(2.65, 1.65, 0.75, m, (2.2, -3.2), 56)
    po = rect(-4.36, -0.24, -3.9, 0.1)
    p.block(po, 2.7, 0.42, m, 0.3, 0.24, 0.26)
    belt(p, m, po, 0.42, 2.42, 2.7, 0.3)
    p.drum([(2.3, 1.55), (3.05, 1.42), (3.12, 1.46), (3.2, 1.46), (3.22, 1.36)], m, (-2.3, -1.9), 56)
    p.dome(2.95, 1.4, 0.42, m, (-2.3, -1.9), 56)
    p.at((-2.3, 0, -3.9), PI, door, p, m, 0.92, 1.6, 0.0)
    awn(p, m, -2.3, -3.9, PI, -0.358, 2.3, 1.15, 2.25, 'cloth1', 0.38)
    p.at((-2.3, 0, -3.9), PI, side, p, m, -2.06, 2.06, 0.0, 2, [(-1.15, 1.15)])
    p.at((-4.36, 0, -1.9), -PI / 2, side, p, m, -2, 2, 0.0)
    p.at((0, 0, 8.45), 0, side, p, m, -2.95, 5.8, 0.0)
    p.at((5.8, 0, 4.17), PI / 2, side, p, m, -4.27, 4.27, 0.0)
    p.at((-2.95, 0, 4.3), -PI / 2, side, p, m, -4.1, 4.1, 0.0)
    p.at((4.35, 0, -3.2), PI / 2, side, p, m, -3.1, 3.3, 0.0)
    p.at((2.2, 0, -6.5), PI, side, p, m, -2.16, 2.16, 0.0)
    for z in (1.2, 3.1, 5.0, 6.9):
        p.at((5.66, 1.3, z), PI / 2, p.window, m, 0.28, 0.55)
    for x in (-1.8, 0.3, 2.4, 4.5):
        p.at((x, 1.3, 8.3), 0, p.window, m, 0.28, 0.55)
    for x in (1.2, 3.2):
        p.at((x, 1.3, -6.36), PI, p.window, m, 0.28, 0.55)
    for z in (2.0, 6.2):
        p.at((-2.81, 1.3, z), -PI / 2, p.window, m, 0.28, 0.55)
    p.at((0, 0, 8.18), 0, p.viga, -2.3, 5.1, 2.35, 12, m)
    p.at((4.4, 2.55, 1.0), 0, p.unit, m, 1.5)
    p.at((-2.2, 2.55, 7.4), 0, p.antenna, m, 2.0, True)
    p.at((5.0, 0, -1.2), 0, p.tank, m, 0.4, 1.6)
    p.at((-3.6, 0, 4), -PI / 2, p.crates, m, 12, 7)


def med(s, M):
    m = M[0]
    p = Kit(s)
    po = [(-7.63, -6.7), (2.34, -6.7), (4.9, -3.96), (4.9, 5.96), (-7.63, 5.96)]
    R = lambda d, y: np.insert(ring(po, d, 0.35), 1, y, 1)
    BODY(p, m, po)
    p.rings([R(-0.08, 0), R(-0.06, 0.4), R(0.06, 0.5)], m['wall'], 5)
    p.rings([R(0.33, 2.5), R(0.2, 2.54), R(0.2, 2.68), R(0.34, 2.74)], m['wall'], 5)
    for x in np.arange(-6.2, 4.2, 1.7):
        p.at((x, 3.3, 5.62), 0, p.window, m, 0.28, 0.6)
    for x in np.arange(-6.2, 2.2, 1.7):
        p.at((x, 3.3, -6.34), PI, p.window, m, 0.28, 0.6)
        p.at((x + 0.8, 0, -6.7), PI, p.bar, (0, 0, 0.16), (0, 4.2, -0.36), 0.45, 0.34, m['roofp'], (0, 0, 1), 0.07)
    for z in np.arange(-5.4, 4.6, 1.8):
        p.at((-7.25, 3.3, z), -PI / 2, p.window, m, 0.28, 0.6)
        p.at((-7.63, 0, z + 0.9), -PI / 2, p.bar, (0, 0, 0.16), (0, 4.2, -0.36), 0.45, 0.34, m['roofp'], (0, 0, 1), 0.07)
    for z in np.arange(-3.0, 2.6, 1.8):
        p.at((4.52, 3.3, z), PI / 2, p.window, m, 0.28, 0.6)
        p.at((4.9, 0, z + 0.9), PI / 2, p.bar, (0, 0, 0.16), (0, 4.2, -0.36), 0.45, 0.34, m['roofp'], (0, 0, 1), 0.07)
    p.at((-3.4, 0, 5.96), 0, door, p, tan(m), 1.9, 2.5, 0.08, -0.4, 0.26, 0.3)
    p.block([(4.4, 2.57), (6.07, 2.57), (6.07, 8.75), (0.07, 8.75), (0.07, 5.42), (4.4, 5.42)], 2.15, 0.16, m, 0.28, 0.2, 0.24)
    p.drum([(1.9, 1.8), (2.1, 1.78), (2.15, 1.7)], m, (3.0, 6.6), 56)
    p.dome(2.0, 1.72, 0.75, m, (3.0, 6.6), 56)
    p.at((3.0, 0, 8.75), 0, door, p, tan(m), 0.92, 1.45, 0.0)
    awn(p, m, 6.07, 6.6, PI / 2, -0.126, 2.6, 1.1, 1.7, 'cloth3', 0.3)
    p.at((6.2, 0, 5.0), PI / 2, p.crates, m, 55, 6)
    for x in (1.2, 4.8):
        p.at((x, 1.0, 8.66), 0, p.window, m, 0.24, 0.46)
    p.at((4.0, 4.4, -3.2), 0.6, p.antenna, m, 2.2, True)
    p.at((-6.6, 4.4, 4.9), 0, p.unit, m, 1.6)
    p.at((-6.7, 4.4, -5.8), 0, p.unit, m, 1.6)
    p.at((3.9, 4.4, 4.9), 0, p.vent, m, 0.34, 0.7)


BUILDINGS = {
    'b_me1_hi': me1,
    'b_me3_hi': me3,
    'b_me4_hi': me4,
    'b_me5_hi': me5,
    'b_me6_hi': me6,
    'b_me7_hi': me7,
    'b_me8_hi': me8,
    'b_mec_hi': mec,
    'b_med_hi': med,
    'b_vap_hi': vap,
}

HEIGHTS = {'b_me1_hi': 717, 'b_me3_hi': 1127, 'b_me4_hi': 1178, 'b_me5_hi': 3454, 'b_me6_hi': 1087, 'b_me7_hi': 973,
           'b_me8_hi': 563, 'b_mec_hi': 877, 'b_med_hi': 1178, 'b_vap_hi': 974}
