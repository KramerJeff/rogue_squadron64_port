import math
import struct

import numpy as np
from PIL import Image

def cached(f):
    kept = {}

    def get(*args, **named):
        key = repr((args, sorted(named.items())))
        if key not in kept:
            kept[key] = f(*args, **named)
        return kept[key]

    return get



TD = np.dtype([('p', '<f4', (3, 3)), ('n', '<f4', (3, 3)), ('uv', '<f4', (3, 2)), ('m', '<i4')])


class Scene:

    def __init__(s):
        s.t = []
        s.mats = []
        s.tex = []
        s.names = {}

    def texture(s, im):
        a = np.asarray(im.convert('RGBA') if hasattr(im, 'convert') else im, np.uint8)
        s.tex.append(a)
        return len(s.tex) - 1

    def mat(s, name, base=(1, 1, 1), metal=0.0, rough=0.5, emit=0.0, bump=0.0, tex=-1):
        if name in s.names:
            return s.names[name]
        s.mats.append(struct.pack('<7fif', *base, metal, rough, emit, bump, tex, 0))
        s.names[name] = len(s.mats) - 1
        return s.names[name]

    def add(s, p, n, uv, m):
        a = np.zeros(len(p), TD)
        a['p'] = p
        a['n'] = n
        a['uv'] = uv
        a['m'] = m
        s.t.append(a)


def fillet(poly, r, k=4):
    p = np.array(poly, float)
    n = len(p)
    o = []
    r = np.broadcast_to(r, (n,))
    for i in range(n):
        a, b, c = (p[i - 1], p[i], p[(i + 1) % n])
        la, lc = (np.linalg.norm(a - b), np.linalg.norm(c - b))
        ra = min(r[i], 0.48 * la, 0.48 * lc)
        s, e = (b + (a - b) / la * ra, b + (c - b) / lc * ra)
        for t in np.linspace(0, 1, k):
            o.append((1 - t) ** 2 * s + 2 * t * (1 - t) * b + t * t * e)
    return np.array(o)


def smooth(x, a, b):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


class Part:

    def __init__(s, sc):
        s.s = sc
        s.stack = []

    def tf(s, p):
        for f in reversed(s.stack):
            p = f(p)
        return p

    def mesh(s, V, F, mat, ang=32, uv=None):
        V = np.asarray(V, float)
        T = []
        for f in F:
            for i in range(1, len(f) - 1):
                T.append((f[0], f[i], f[i + 1]))
        if not T:
            return
        T = np.array(T)
        P = V[T]
        n = np.cross(P[:, 1] - P[:, 0], P[:, 2] - P[:, 0])
        l = np.linalg.norm(n, axis=1)
        k = l > 1e-10
        T, P, n, l = (T[k], P[k], n[k], l[k])
        fn = n / l[:, None]
        if not len(T):
            return
        U = uv(P, fn) if uv else np.zeros((len(P), 3, 2))
        W = s.tf(P.reshape(-1, 3)).reshape(-1, 3, 3)
        n = np.cross(W[:, 1] - W[:, 0], W[:, 2] - W[:, 0])
        l = np.linalg.norm(n, axis=1)
        wn = n / l[:, None]
        key = np.round(W.reshape(-1, 3) * 20000.0).astype(np.int64)
        _, inv = np.unique(key, axis=0, return_inverse=True)
        inv = inv.reshape(-1)
        fi = np.repeat(np.arange(len(T)), 3)
        order = np.argsort(inv, kind='stable')
        st = np.flatnonzero(np.r_[True, np.diff(inv[order]) != 0, True])
        N = np.zeros((len(T) * 3, 3))
        c = math.cos(math.radians(ang))
        for a, b in zip(st[:-1], st[1:]):
            ix = order[a:b]
            f = fi[ix]
            m = wn[f] @ wn[f].T > c
            N[ix] = m @ n[f]
        N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-12)
        s.s.add(W, N.reshape(-1, 3, 3), U, mat)

    def loft(s, secs, mat, ang=32, uv=None, cap=(True, True)):
        n = len(secs[0])
        V = np.concatenate(secs)
        F = []
        for i in range(len(secs) - 1):
            for j in range(n):
                k = (j + 1) % n
                F.append((i * n + j, i * n + k, (i + 1) * n + k, (i + 1) * n + j))
        if cap[0]:
            F.append(tuple(range(n)))
        if cap[1]:
            F.append(tuple(((len(secs) - 1) * n + j for j in range(n))))
        s.mesh(V, F, mat, ang, uv)

    def lathe(s, prof, mat, c=(0, 0), n=40, ang=32, uv=None, sq=0.0, a0=0, cap=False):
        t = np.arange(n) * 2 * np.pi / n + a0
        e = 2 / (2 + sq * 6)
        cs = np.sign(np.cos(t)) * np.abs(np.cos(t)) ** e
        sn = np.sign(np.sin(t)) * np.abs(np.sin(t)) ** e
        s.loft([np.c_[c[0] + r * cs, c[1] + r * sn, np.full(n, z)] for z, r in prof], mat, ang, uv, (cap, cap))

    def tube(s, a, b, r, mat, r2=None, n=14):
        a, b = (np.array(a, float), np.array(b, float))
        d = b - a
        d /= np.linalg.norm(d)
        u = np.cross(d, (0, 1, 0) if abs(d[1]) < 0.9 else (1, 0, 0))
        u /= np.linalg.norm(u)
        w = np.cross(d, u)
        t = np.arange(n) * 2 * np.pi / n
        ring = np.cos(t)[:, None] * u + np.sin(t)[:, None] * w
        s.loft([a + ring * r, b + ring * (r if r2 is None else r2)], mat)

    def box(s, c, h, mat, b=0.01, uv=None, taper=(1, 1), R=None):
        c, h = (np.array(c, float), np.array(h, float))
        b = min(b, 0.45 * h.min())
        S = []

        def sec(y, k):
            x, z = (h[0] - b * k, h[2] - b * k)
            m = b
            return np.array([(-x + m, y, -z), (x - m, y, -z), (x, y, -z + m), (x, y, z - m), (x - m, y, z), (-x + m, y, z), (-x, y, z - m), (-x, y, -z + m)])
        for y, k, t in ((-h[1], 1, 1), (-h[1] + b, 0, 1), (h[1] - b, 0, 0), (h[1], 1, 0)):
            q = sec(y, k)
            if t == 0:
                q[:, 0] *= taper[0]
                q[:, 2] *= taper[1]
            S.append(q if R is None else q @ R.T)
        s.loft([q + c for q in S], mat, 25, uv)

    def bar(s, a, b, w, h, mat, up=(0, 1, 0), bev=0.006, uv=None):
        a, b = (np.array(a, float), np.array(b, float))
        d = b - a
        L = np.linalg.norm(d)
        d /= L
        r = np.cross(up, d)
        r /= np.linalg.norm(r)
        u = np.cross(d, r)
        s.box((a + b) / 2, (w / 2, h / 2, L / 2), mat, bev, uv, R=np.c_[r, u, d])

    def plate(s, poly, y0, y1, mat, b=0.01, uv=None, inset=None):
        p = np.array(poly, float)
        c = p.mean(0)
        q = p + (c - p) / np.linalg.norm(c - p, axis=1, keepdims=True) * b * 1.4
        f = lambda a, y: np.c_[a[:, 0], np.full(len(a), y) if np.isscalar(y) else y, a[:, 1]]
        s.loft([f(q, y0), f(p, y0 + b), f(p, y1 - b), f(q, y1)], mat, 25, uv)

    def greeble(s, x, z, y, n, mats, seed, h=(0.01, 0.05), sz=(0.03, 0.14), normal='y'):
        r = np.random.default_rng(seed)
        for _ in range(n):
            a, b, c = (r.uniform(*sz), r.uniform(*h), r.uniform(*sz))
            u, v = (r.uniform(*x), r.uniform(*z))
            yy = y(u, v) if callable(y) else y
            m = mats[r.integers(len(mats))]
            p, q = {'y': ((u, yy, v), (a / 2, b, c / 2)), 'x': ((yy, u, v), (b, a / 2, c / 2)), 'z': ((u, v, yy), (a / 2, c / 2, b))}[normal]
            s.box(p, q, m, 0.006)


def pn(h, w, kx, ky, seed):
    kx, ky = (max(1, int(kx)), max(2, int(ky)))
    g = np.random.default_rng(seed).random((ky, kx)).astype(np.float32)
    g = np.hstack([g[:, -2 % kx:] if kx > 1 else np.repeat(g, 2, 1), g, g[:, :2] if kx > 1 else np.repeat(g, 2, 1)]) if kx > 2 else np.hstack([g] * 5)
    p = 2 if kx > 2 else 2 * kx
    n = g.shape[1]
    W = int(round(w * n / kx))
    a = np.asarray(Image.fromarray(g).resize((W, h), 3))
    o = int(round(w * p / kx))
    return a[:, o:o + w] if a.shape[1] >= o + w else np.resize(a, (h, w))


def fb(h, w, kx, ky, seed, n=5, g=0.55):
    o = 0
    a = 1
    t = 0
    for i in range(n):
        o = o + a * pn(h, w, kx * 2 ** i, ky * 2 ** i, seed + i)
        t += a
        a *= g
    o = o / t
    return np.clip((o - 0.5) * 2.2 + 0.5, 0, 1)


@cached
def metal(seed, base, W=2, H=2, ppu=256, rust=0.5, lines=0, vert=False):
    w, h = (int(W * ppu), int(H * ppu))
    a = fb(h, w, W * 2, H * 2, seed)
    b = fb(h, w, W * 10, H * 10, seed + 9, 3)
    st = fb(h, w, W * 8, H * 0.8, seed + 19, 3)
    c = np.array(base)[None, None] * (0.8 + 0.3 * a[..., None] + 0.12 * (b[..., None] - 0.5))
    hg = np.full((h, w), 0.6)
    if lines:
        q = np.arange(w if vert else h) / ppu * lines % 1
        m = (q < 0.1).astype(float)
        m = np.broadcast_to(m[None] if vert else m[:, None], (h, w))
        c = c * (1 - 0.6 * m[..., None])
        hg = hg - 0.4 * m
    r = rust * smooth(a * 0.5 + st * 0.5, 0.55, 0.72)[..., None]
    c = c * (1 - r) + np.array([0.36, 0.2, 0.11]) * (0.7 + 0.6 * b[..., None]) * r
    return (np.dstack([np.clip(c, 0, 1), np.clip(hg + 0.05 * (b - 0.5), 0, 1)]) * 255).astype(np.uint8)


def lump(p, a=0.03, f=1.7, k=0.0):
    p = np.asarray(p, float)
    x, y, z = (p[..., 0] * f + k, p[..., 1] * f, p[..., 2] * f - k)
    d = np.stack([np.sin(1.3 * y + 2.1 * z + 0.7) + 0.6 * np.sin(2.7 * y - 1.9 * z + k), 0.35 * np.sin(1.7 * x + 1.1 * z), np.sin(1.1 * y - 2.3 * x + 1.9) + 0.6 * np.sin(2.3 * x + 2.9 * y + k)], -1)
    return p + a * 0.6 * d


def inset(poly, d):
    p = np.array(poly, float)
    n = len(p)
    A = np.sum(p[:, 0] * np.roll(p[:, 1], -1) - np.roll(p[:, 0], -1) * p[:, 1])
    o = []
    for i in range(n):
        a, b, c = (p[i - 1], p[i], p[(i + 1) % n])
        e1 = (b - a) / np.linalg.norm(b - a)
        e2 = (c - b) / np.linalg.norm(c - b)
        n1 = np.array([-e1[1], e1[0]]) * np.sign(A)
        n2 = np.array([-e2[1], e2[0]]) * np.sign(A)
        o.append(b + d * (n1 + n2) / (1 + n1 @ n2))
    return np.array(o)


def ring(poly, d, r, k=6, step=0.35):
    q0 = np.array(poly, float)
    q = inset(q0, d)
    f0 = fillet(q0, r, k)
    f = fillet(q, max(r - d * 0.3, 0.02), k)
    o = []
    for i in range(len(f0)):
        j = (i + 1) % len(f0)
        m = max(1, int(np.linalg.norm(f0[j] - f0[i]) / step))
        o += [f[i] + (f[j] - f[i]) * t / m for t in range(m)]
    return np.array(o)


class Kit(Part):

    def grid(s, V, U, mat, ang=40):
        V = np.asarray(V, float)
        U = np.asarray(U, float)
        a, b = V.shape[:2]
        F = []
        for i in range(a - 1):
            for j in range(b - 1):
                q = i * b + j
                F += [(q, q + 1, q + b + 1), (q, q + b + 1, q + b)]
        T = np.array(F)
        P = V.reshape(-1, 3)[T]
        UU = U.reshape(-1, 2)[T]
        s.tri(P, UU, mat, ang)

    def tri(s, P, U, mat, ang=40):
        n = np.cross(P[:, 1] - P[:, 0], P[:, 2] - P[:, 0])
        l = np.linalg.norm(n, axis=1)
        k = l > 1e-09
        P, U, n, l = (P[k], U[k], n[k], l[k])
        W = s.tf(P.reshape(-1, 3)).reshape(-1, 3, 3)
        n = np.cross(W[:, 1] - W[:, 0], W[:, 2] - W[:, 0])
        wn = n / np.linalg.norm(n, axis=1, keepdims=True)
        key = np.round(W.reshape(-1, 3) * 20000.0).astype(np.int64)
        _, inv = np.unique(key, axis=0, return_inverse=True)
        inv = inv.reshape(-1)
        fi = np.repeat(np.arange(len(W)), 3)
        od = np.argsort(inv, kind='stable')
        st = np.flatnonzero(np.r_[True, np.diff(inv[od]) != 0, True])
        N = np.zeros((len(W) * 3, 3))
        c = math.cos(math.radians(ang))
        for a, b in zip(st[:-1], st[1:]):
            ix = od[a:b]
            f = fi[ix]
            N[ix] = (wn[f] @ wn[f].T > c) @ n[f]
        N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-12)
        s.s.add(W, N.reshape(-1, 3, 3), U, mat)

    def rings(s, R, mat, th, tw=8, lp=0.0, ang=40, uoff=0.0):
        R = [np.vstack([r, r[:1]]) for r in R]
        b = R[0]
        L = np.r_[0, np.cumsum(np.linalg.norm(np.diff(b[:, [0, 2]], axis=0), axis=1))]
        per = max(1, round(L[-1] / tw)) * tw if L[-1] > tw * 0.7 else L[-1]
        u = L / L[-1] * per / tw + uoff
        V = np.array(R)
        U = np.stack([np.broadcast_to(u, V.shape[:2]), 1 - V[..., 1] / th], -1)
        s.grid(lump(V, lp) if lp else V, U, mat, ang)

    def cap(s, r, mat, rise=0.0, lp=0.0, tw=8, n=5):
        c = r.mean(0)
        V = []
        for i in range(n + 1):
            t = i / n
            q = c + (r - c) * (1 - t)
            q[:, 1] = r[:, 1] + rise * (1 - (1 - t) ** 2)
            V.append(np.vstack([q, q[:1]]))
        V = np.array(V)
        s.grid(lump(V, lp) if lp else V, V[..., [0, 2]] / tw, mat)

    def block(s, poly, H, bat, mt, r=0.25, par=0.22, tw=0.24, lp=0.03, y0=0.0, uoff=0.0, lip=0.0):
        R = lambda d, y: np.insert(ring(poly, d, r), 1, y, 1)
        hs = np.linspace(0, 1, max(3, int((H - par) / 0.45)))
        L = [R(bat * t, y0 + t * (H - 0.1)) for t in hs]
        if lip:
            L += [R(bat - lip, y0 + H - 0.1 + 0.01), R(bat - lip - 0.02, y0 + H - 0.05)]
        b = bat - lip
        L += [R(b + 0.03, y0 + H - 0.03), R(b + 0.09, y0 + H), R(b + tw - 0.05, y0 + H), R(b + tw, y0 + H - 0.05), R(b + tw + 0.02, y0 + H - par)]
        s.rings(L, mt['wall'], mt['h'], lp=lp, uoff=uoff)
        s.cap(L[-1], mt['roof'], 0.03, lp)

    def drum(s, prof, mt, c=(0, 0), n=64, lp=0.03, mat=None, uo=0.0, th=None, sq=0):
        t = np.arange(n) * 2 * np.pi / n
        e = 1 / (1 + sq)
        cs, sn = (np.sign(np.cos(t)) * abs(np.cos(t)) ** e, np.sign(np.sin(t)) * abs(np.sin(t)) ** e)
        s.rings([np.c_[c[0] + r * cs, np.full(n, y), c[1] + r * sn] for y, r in prof], mt['wall'] if mat is None else mat, th or mt['h'], lp=lp, uoff=uo)

    def dome(s, y, r, h, mt, c=(0, 0), n=64, lp=0.04, k=14, a0=0.0, sq=0, mat=None):
        P = [(y + h * math.sin(a), max(0.001, r * math.cos(a) ** 1.0)) for a in np.linspace(a0, math.pi / 2, k)]
        t = np.arange(n) * 2 * np.pi / n
        V = []
        for yy, rr in P:
            e = 1 / (1 + sq)
            q = np.c_[c[0] + rr * np.sign(np.cos(t)) * abs(np.cos(t)) ** e, np.full(n, yy), c[1] + rr * np.sign(np.sin(t)) * abs(np.sin(t)) ** e]
            V.append(np.vstack([q, q[:1]]))
        V = np.array(V)
        s.grid(lump(V, lp), V[..., [0, 2]] / 8 + np.stack([V[..., 1] / 8] * 2, -1) * 0.7, mt['roof'] if mat is None else mat)

    def at(s, p, ang, f, *a, **k):
        c, q = (math.cos(ang), math.sin(ang))
        M = np.array([[c, 0, q], [0, 1, 0], [-q, 0, c]])
        o = np.array(p, float)
        s.stack.append(lambda x: np.asarray(x) @ M.T + o)
        f(*a, **k)
        s.stack.pop()

    def arch(s, w, h, n=14, flat=0.0):
        a = np.linspace(math.pi, 0, n)
        r = w / 2
        k = 0.92 if not flat else flat
        return np.vstack([[(-r, 0)], np.c_[r * np.cos(a), h - r * k + r * k * np.sin(a)], [(r, 0)]])

    def portal(s, w, h, mt, z1, z0, zd, fr=0.16, door='door', outer=None, lp=0.012, sill=0.0):
        i = s.arch(w, h)
        n = len(i)
        o = s.arch(w + 2 * fr, h + fr) if outer is None else outer(n)
        Z = lambda q, z: np.c_[q[:, 0], q[:, 1], np.full(len(q), z)]
        mid = lambda t: i + (o - i) * t
        V = np.array([Z(o, z0), Z(o, z1 - 0.05), Z(mid(0.85), z1), Z(mid(0.18), z1), Z(i, z1 - 0.05), Z(i, zd)])
        L = np.r_[0, np.cumsum(np.linalg.norm(np.diff(o, axis=0), axis=1))]
        U = np.stack([V[..., 0] / 8 + V[..., 2] / 8, 1 - V[..., 1] / mt['h']], -1)
        s.grid(lump(V, lp), U, mt['wall'], 35)
        d = Z(i, zd + 0.004)
        c = np.array([0, h * 0.45, zd + 0.004])
        P = np.array([[d[j], d[(j + 1) % n], c] for j in range(n)])
        s.tri(P, np.stack([P[..., 0] / w + 0.5, 1 - P[..., 1] / h], -1), mt[door])
        if door == 'door':
            for y in (0.3, 0.62):
                s.box((0, h * y, zd + 0.03), (w * 0.46, 0.02, 0.022), mt['dark'], 0.006)
            s.box((w * 0.5 + fr * 0.5, h * 0.55, z1 + 0.01), (0.04, 0.07, 0.02), mt['dark'], 0.006)
            s.box((w * 0.5 + fr * 0.5, h * 0.57, z1 + 0.03), (0.018, 0.018, 0.008), mt['lamp'], 0.003)
        if sill:
            s.box((0, -0.02 + sill / 2, z1 + 0.12), (w / 2 + fr, sill / 2, 0.16), mt['roofp'], 0.02)

    def window(s, mt, w=0.2, h=0.42, shade=True):
        s.portal(w, h, mt, 0.05, -0.3, -0.0, 0.06, 'dark', lp=0.004)
        s.box((0, -0.03, 0.05), (w * 0.5 + 0.08, 0.03, 0.06), mt['roofp'], 0.012)
        for x in (-0.25, 0.25):
            s.box((x * w, h * 0.45, 0.015), (0.008, h * 0.42, 0.008), mt['rust'], 0.003)
        if shade:
            s.box((0, h + 0.1, 0.09), (w * 0.5 + 0.07, 0.012, 0.09), mt['rust'], 0.005)

    def viga(s, x0, x1, y, n, mt, ln=0.16):
        for x in np.linspace(x0, x1, n):
            s.tube((x, y, -0.2), (x, y - 0.01, ln), 0.045, mt['wood'], n=9)

    def pipe(s, pts, r, m):
        for a, b in zip(pts[:-1], pts[1:]):
            s.tube(a, b, r, m, n=10)
        for p in pts[1:-1]:
            s.ball(p, r * 1.25, m)

    def ball(s, p, r, m):
        s.lathe_y([(p[1] + r * math.sin(a), max(0.001, r * math.cos(a))) for a in np.linspace(-1.57, 1.57, 7)], m, (p[0], p[2]), 12)

    def lathe_y(s, prof, m, c=(0, 0), n=24, ang=32, cap=True):
        t = np.arange(n) * 2 * np.pi / n
        s.loft([np.c_[c[0] + r * np.cos(t), np.full(n, y), c[1] + r * np.sin(t)] for y, r in prof], m, ang, None, (cap, cap))

    def unit(s, mt, k=1.0):
        s.box((0, 0.17 * k, 0), (0.26 * k, 0.17 * k, 0.2 * k), mt['grey'], 0.02)
        for i in range(5):
            s.box((0, (0.07 + 0.05 * i) * k, 0.205 * k), (0.2 * k, 0.012 * k, 0.012 * k), mt['dark'], 0.004)
        s.lathe_y([(0.34 * k, 0.13 * k), (0.38 * k, 0.13 * k), (0.38 * k, 0.1 * k)], mt['dark'], n=18)
        s.pipe([(0.26 * k, 0.08 * k, 0), (0.42 * k, 0.08 * k, 0), (0.42 * k, -0.1 * k, 0)], 0.025 * k, mt['rust'])

    def vent(s, mt, r=0.2, h=0.42):
        s.lathe_y([(0, r), (h * 0.55, r), (h * 0.55, r * 0.75), (h * 0.68, r * 0.75), (h * 0.68, r * 1.3), (h * 0.76, r * 1.3), (h, r * 0.35), (h, 0.01)], mt['grey'], n=20)
        for a in np.linspace(0, 2 * np.pi, 9)[:-1]:
            s.box((r * 0.78 * math.cos(a), h * 0.61, r * 0.78 * math.sin(a)), (0.012, h * 0.07, 0.012), mt['dark'], 0.004)

    def antenna(s, mt, h=1.2, dish=False):
        s.tube((0, 0, 0), (0, h, 0), 0.022, mt['grey'], 0.01, 8)
        for i, y in enumerate((0.55, 0.68, 0.8, 0.92)):
            s.tube((-0.16 + 0.03 * i, h * y, 0), (0.16 - 0.03 * i, h * y, 0), 0.008, mt['grey'], n=6)
        if dish:
            n = 20
            t = np.arange(n) * 2 * np.pi / n
            d = np.array((0.5, 0.62, 0.6))
            d /= np.linalg.norm(d)
            u = np.cross(d, (0, 1, 0))
            u /= np.linalg.norm(u)
            w = np.cross(d, u)
            o = np.array((0, h * 0.4, 0))
            s.loft([o + d * (0.22 * q * q) + 0.26 * q * (np.cos(t)[:, None] * u + np.sin(t)[:, None] * w) for q in (0.02, 0.3, 0.55, 0.8, 1.0)], mt['pale'], 40, None, (False, False))
            s.tube(o, o + d * 0.24, 0.012, mt['dark'], n=6)

    def tank(s, mt, r=0.24, h=0.7):
        s.lathe_y([(0, r * 0.9), (0.04, r), (h - 0.12, r), (h - 0.03, r * 0.7), (h, r * 0.2), (h + 0.05, r * 0.2), (h + 0.05, 0.01)], mt['pale'], n=24)
        for y in (0.12, h * 0.45, h * 0.75):
            s.lathe_y([(y, r * 1.03), (y + 0.03, r * 1.03)], mt['rust'], n=24)

    def awning(s, w, d, h, mt, cl='cloth1', drop=0.35):
        n = 12
        m = 8
        X = np.linspace(-w / 2, w / 2, n)
        V = np.zeros((m, n, 3))
        for i, t in enumerate(np.linspace(0, 1, m)):
            V[i, :, 0] = X
            V[i, :, 1] = h - drop * t - 0.09 * np.sin(np.pi * t) * (1 - 0.5 * np.cos(4 * np.pi * (X / w + 0.5)))
            V[i, :, 2] = d * t
        s.grid(V, np.stack([V[..., 0] / 1.2, V[..., 2] / 1.2], -1), mt[cl], 70)
        e = V[-1].copy()
        f = e.copy()
        f[:, 1] -= 0.12 + 0.02 * np.sin(X * 9)
        s.grid(np.array([e, f]), np.stack([np.array([X, X]).reshape(2, -1) / 1.2, np.array([np.zeros(n), np.ones(n) * 0.1])], -1), mt[cl], 70)
        for x in (-w / 2, w / 2):
            s.tube((x, 0, d), (x, h - drop + 0.03, d), 0.028, mt['wood'], n=8)

    def crates(s, mt, seed, n=5):
        r = np.random.default_rng(seed)
        for i in range(n):
            x, z = (r.uniform(-0.6, 0.6), r.uniform(0, 0.45))
            k = r.uniform(0.11, 0.2)
            if r.random() < 0.5:
                s.box((x, k, z), (k, k, k * r.uniform(0.8, 1.3)), mt[['wood', 'grey', 'rust'][r.integers(3)]], 0.02)
            else:
                s.lathe_y([(0, k * 0.7), (0.03, k * 0.8), (k * 1.2, k * 0.86), (k * 2.3, k * 0.8), (k * 2.35, k * 0.7)], mt[['grey', 'rust', 'pale'][r.integers(3)]], (x, z), 18)
