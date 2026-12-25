import math

import numpy as np

import base_kit
from base_kit import cached, fb, inset, smooth


LV = [0]


TOL = (0.045, 0.13)


def plaster(seed, W=8, H=5, ppu=200, base=(0.88, 0.82, 0.7), dirt=1.0, roof=False):
    return plaster4(seed, W, H, ppu, tuple(base), dirt, roof)


@cached
def plaster4(seed, W, H, ppu, base, dirt, roof):
    w, h = (int(W * ppu), int(H * ppu))
    y = (H * (1 - (np.arange(h) + 0.5) / h))[:, None]
    big = fb(h, w, W * 0.5, H * 0.5, seed)
    mid = fb(h, w, W * 2, H * 2, seed + 20)
    fine = fb(h, w, W * 14, H * 14, seed + 40, 3)
    st = fb(h, w, W * 5, H * 0.35, seed + 60, 4)
    base = np.array(base)
    c = base[None, None] * np.ones((h, w, 1)) * (0.95 + 0.07 * big[..., None] + 0.05 * (mid[..., None] - 0.5) + 0.05 * (fine[..., None] - 0.5))
    if roof:
        k = 0.26 * smooth(big, 0.45, 0.9)[..., None]
        c = c * (1 - k) + np.array([0.78, 0.63, 0.43]) * k
    else:
        k = dirt * 0.32 * smooth(1 - y / (0.35 + 0.9 * mid + 0.4 * st), 0, 1)[..., None]
        c = c * (1 - k) + np.array([0.66, 0.54, 0.38]) * k
        s = dirt * 0.09 * smooth(st, 0.55, 0.95)[..., None]
        c = c * (1 - s * np.array([0.7, 1, 1.35]))
        ch = smooth(fb(h, w, W * 1.2, H * 1.2, seed + 80) * 0.62 + mid * 0.38 + 0.08 * np.clip(1 - y / 1.2, 0, 1), 0.785, 0.815)[..., None] * 0.42
        c = c * (1 - ch) + np.array([0.72, 0.59, 0.42]) * (0.9 + 0.2 * fine[..., None]) * ch
    r = np.abs(fb(h, w, W * 0.9, H * 0.9, seed + 90, 6, 0.62) - 0.5)
    cr = (1 - smooth(r, 0.0, 0.005)) * smooth(big, 0.5, 0.65)
    c = c * (1 - 0.18 * cr[..., None])
    return (np.dstack([np.clip(c, 0, 1), np.full((h, w), 0.6)]) * 255).astype(np.uint8)


XF = lambda: LV[0] >= 2


def lump(p, a=0, f=0, k=0):
    return np.asarray(p, float)


def ring(poly, d, r, k=2, step=1000000000.0):
    return base_kit.ring(poly, d, r, 2, 1000000000.0) if not LV[0] else np.array(inset(np.array(poly, float), d))


SEG = lambda r: (6 if r < 2 else 8 if r < 3.2 else 10) if LV[0] >= 2 else ((10, 8), (12, 8), (16, 10), (20, 12))[0 if r < 1.2 else 1 if r < 2 else 2 if r < 3.2 else 3][min(LV[0], 1)]


def keep(V, tol):
    n = len(V)
    K = {0, n - 1}
    S = [(0, n - 1)]
    while S:
        a, b = S.pop()
        if b - a < 2:
            continue
        A, B = (V[a], V[b])
        d = B - A
        t = np.arange(a + 1, b)[:, None, None]
        L = (d * d).sum(-1)
        q = V[a + 1:b] - A
        u = np.where(L > 1e-12, (q * d).sum(-1) / np.maximum(L, 1e-12), 0)
        e = np.linalg.norm(q - np.clip(u, 0, 1)[..., None] * d, axis=-1).max(1)
        i = int(e.argmax())
        if e[i] > tol:
            K.add(a + 1 + i)
            S += [(a, a + 1 + i), (a + 1 + i, b)]
    return sorted(K)


class Kit(base_kit.Kit):

    def grid(s, V, U, mat, ang=50, tol=None):
        V = np.asarray(V, float)
        U = np.asarray(U, float)
        tol = tol or TOL[min(LV[0], 1)]
        i = keep(V, tol * 0.8)
        V, U = (V[i], U[i])
        j = keep(np.swapaxes(V, 0, 1), tol)
        V, U = (V[:, j], U[:, j])
        base_kit.Kit.grid(s, V, U, mat, max(ang, 50))

    def cap(s, r, mat, rise=0.0, lp=0.0, tw=8, n=1):
        s.face(r[::-1], mat, r[::-1][:, [0, 2]] / tw)

    def rings(s, R, mat, th, tw=8, lp=0.0, ang=50, uoff=0.0):
        R = np.array([np.vstack([r, r[:1]]) for r in R])
        R = R[keep(R, TOL[min(LV[0], 1)])]
        b = R[0]
        L = np.r_[0, np.cumsum(np.linalg.norm(np.diff(b[:, [0, 2]], axis=0), axis=1))]
        per = max(1, round(L[-1] / tw)) * tw if L[-1] > tw * 0.7 else L[-1]
        base_kit.Kit.grid(s, R, np.stack([np.broadcast_to(L / L[-1] * per / tw + uoff, R.shape[:2]), 1 - R[..., 1] / th], -1), mat, 50)

    def block(s, poly, H, bat, mt, r=0.25, par=0.22, tw=0.24, lp=0, y0=0.0, uoff=0.0, lip=0.0):
        R = lambda d, y: np.insert(ring(poly, d, r), 1, y, 1)
        L = [R(0, y0), R(bat, y0 + H - 0.06), R(bat + 0.07, y0 + H)] + ([] if LV[0] else [R(bat + tw, y0 + H), R(bat + tw + 0.02, y0 + H - par)])
        s.rings(L, mt['wall'], mt['h'], uoff=uoff)
        s.cap(L[-1], mt['roof'])

    def dome(s, y, r, h, mt, c=(0, 0), n=64, lp=0, k=14, a0=0.0, sq=0, mat=None):
        m = SEG(r)
        A = np.linspace(a0, math.pi / 2, (5 if r >= 2 else 4, 3)[min(LV[0], 1)])
        t = np.arange(m) * 2 * np.pi / m
        V = []
        for a in A:
            q = np.c_[c[0] + r * math.cos(a) * np.cos(t), np.full(m, y + h * math.sin(a)), c[1] + r * math.cos(a) * np.sin(t)]
            V.append(np.vstack([q, q[:1]]))
        V = np.array(V)
        base_kit.Kit.grid(s, V, V[..., [0, 2]] / 8 + np.stack([V[..., 1] / 8] * 2, -1) * 0.7, mt['roof'] if mat is None else mat, 60)

    def drum(s, prof, mt, c=(0, 0), n=64, lp=0, mat=None, uo=0.0, th=None, sq=0):
        r = max((q for _, q in prof))
        m = SEG(r)
        P = np.array(prof, float)
        P = P[keep(P[:, None], 0.3 if XF() else 0.13 if LV[0] else 0.06)]
        t = np.arange(m) * 2 * np.pi / m
        R = [np.c_[c[0] + q * np.cos(t), np.full(m, y), c[1] + q * np.sin(t)] for y, q in P]
        R = [np.vstack([q, q[:1]]) for q in R]
        b = R[0]
        L = np.r_[0, np.cumsum(np.linalg.norm(np.diff(b[:, [0, 2]], axis=0), axis=1))]
        per = max(1, round(L[-1] / 8)) * 8 if L[-1] > 5.6 else L[-1]
        V = np.array(R)
        U = np.stack([np.broadcast_to(L / L[-1] * per / 8 + uo, V.shape[:2]), 1 - V[..., 1] / (th or mt['h'])], -1)
        base_kit.Kit.grid(s, V, U, mt['wall'] if mat is None else mat, 50)

    def face(s, P, mat, U=None, ang=30):
        P = np.array(P, float)
        U = np.array(U if U is not None else [(0, 1), (1, 1), (1, 0), (0, 0)][:len(P)], float)
        n = len(P)
        s.tri(np.array([P[[0, i, i + 1]] for i in range(1, n - 1)]), np.array([U[[0, i, i + 1]] for i in range(1, n - 1)]), mat, ang)

    def box(s, c, h, mat, b=0, uv=None, taper=(1, 1), R=None, skip=(2,)):
        c, h = (np.array(c, float), np.array(h, float))
        if h.max() < 0.075 and LV[0]:
            if XF():
                return
            skip = (0, 1, 2, 4, 5)
        Q = np.array([(x, y, z) for y in (-1, 1) for x, z in ((-1, -1), (1, -1), (1, 1), (-1, 1))], float) * h
        Q[4:, 0] *= taper[0]
        Q[4:, 2] *= taper[1]
        Q = (Q if R is None else Q @ R.T) + c
        F = [(0, 4, 5, 1), (2, 6, 7, 3), (0, 1, 2, 3), (4, 7, 6, 5), (1, 5, 6, 2), (3, 7, 4, 0)]
        w = s.tf(np.zeros((1, 3)))[0]
        sm = np.sort(h)
        if R is None and sm[1] < 0.075 and (sm[2] > 0.4):
            skip = (0, 2, 4, 5) if h[1] < h[0] else (0, 2, 3)
        for i, f in enumerate(F):
            if i in skip:
                continue
            P = Q[list(f)]
            s.mesh(P, [(0, 1, 2, 3)], mat, 20, uv)

    def bar(s, a, b, w, h, mat, up=(0, 1, 0), bev=0, uv=None, ends=(0, 1)):
        if XF() and s.s.names.get('roofp') == mat and (max(w, h) <= 0.5):
            return
        a, b = (np.array(a, float), np.array(b, float))
        d = b - a
        L = np.linalg.norm(d)
        d /= L
        r = np.cross(up, d)
        r /= np.linalg.norm(r)
        u = np.cross(d, r)
        s.box((a + b) / 2, (w / 2, h / 2, L / 2), mat, 0, uv, R=np.c_[r, u, d], skip=(0, 1, 4, 5) if h <= 0.06 else (2,) + (() if ends[0] else (0,)) + (() if ends[1] else (1,)))

    def tube(s, a, b, r, mat, r2=None, n=14):
        a, b = (np.array(a, float), np.array(b, float))
        d = b - a
        d /= np.linalg.norm(d)
        u = np.cross(d, (0, 1, 0) if abs(d[1]) < 0.9 else (1, 0, 0))
        u /= np.linalg.norm(u)
        w = np.cross(d, u)
        t = np.arange(3) * 2 * np.pi / 3
        g = np.cos(t)[:, None] * u + np.sin(t)[:, None] * w
        s.loft([a + g * r * 1.15, b + g * (r if r2 is None else r2) * 1.15], mat, 130, None, (False, False))

    def lathe_y(s, prof, m, c=(0, 0), n=24, ang=60, cap=True):
        r = max((q for _, q in prof))
        n = min(n, (5 if r < 1 else 8) if XF() else (6 if r < 0.3 else 8 if r < 1 else 16 if r < 3 else 20) if not LV[0] else 6 if r < 1 else 12)
        P = np.array(prof, float)
        P = P[keep(P[:, None], 0.03)]
        t = np.arange(n) * 2 * np.pi / n
        s.loft([np.c_[c[0] + r * np.cos(t), np.full(n, y), c[1] + r * np.sin(t)] for y, r in P], m, 60, None, (False, cap and P[-1][1] > 0.02))

    def ball(s, p, r, m):
        t = np.arange(4) * np.pi / 2
        s.loft([np.c_[p[0] + q * np.cos(t), np.full(4, p[1] + y), p[2] + q * np.sin(t)] for y, q in ((-r, 0.001), (0, r * 1.1), (r, 0.001))], m, 120, None, (False, False))

    def portal(s, w, h, mt, z1, z0, zd, fr=0.16, door='door', outer=None, lp=0, sill=0.0):
        if XF() and z1 - z0 < 0.9:
            q = w / 2
            return s.face([(-q, 0, z1), (q, 0, z1), (q, h * 0.9, z1), (-q, h * 0.9, z1)], mt[door])
        k = (7, 5)[min(LV[0], 1)]
        i = s.arch(w, h, k)
        n = len(i)
        o = s.arch(w + 2 * fr, h + fr, k) if outer is None else outer(n)
        Z = lambda q, z: np.c_[q[:, 0], q[:, 1], np.full(len(q), z)]
        V = np.array([Z(o, z0), Z(o, z1), Z(i, z1), Z(i, zd)])
        U = np.stack([V[..., 0] / 8 + V[..., 2] / 8, 1 - V[..., 1] / mt['h']], -1)
        base_kit.Kit.grid(s, V if not LV[0] else V[1:], U if not LV[0] else U[1:], mt['wall'], 35) if z1 - z0 < 0.9 or not LV[0] else base_kit.Kit.grid(s, V, U, mt['wall'], 35)
        d = Z(i, zd + 0.004)
        s.face(d, mt[door], np.c_[d[:, 0] / w + 0.5, 1 - d[:, 1] / h])
        if sill and (not LV[0]):
            s.box((0, -0.02 + sill / 2, z1 + 0.12), (w / 2 + fr, sill / 2, 0.16), mt['roofp'])

    def window(s, mt, w=0.2, h=0.42, shade=True):
        if XF():
            return
        z = 0.09
        a = np.array([(-w / 2, 0), (w / 2, 0), (w / 2, h * 0.75), (w * 0.25, h), (-w * 0.25, h), (-w / 2, h * 0.75)]) if not LV[0] else np.array([(-w / 2, 0), (w / 2, 0), (w / 2, h), (-w / 2, h)])
        s.face(np.c_[a, np.full(len(a), z)], mt['win'], np.c_[a[:, 0] / w + 0.5, 1 - a[:, 1] / h])
        if LV[0]:
            return
        q = w * 0.5 + 0.08
        s.face([(-q, 0, 0.15), (q, 0, 0.15), (q, 0, -0.05), (-q, 0, -0.05)], mt['roofp'])
        s.face([(-q, -0.06, 0.15), (q, -0.06, 0.15), (q, 0, 0.15), (-q, 0, 0.15)], mt['roofp'])
        if shade:
            q = w * 0.5 + 0.07
            s.face([(-q, h + 0.08, 0.2), (q, h + 0.08, 0.2), (q, h + 0.13, -0.02), (-q, h + 0.13, -0.02)], mt['rust'])

    def viga(s, x0, x1, y, n, mt, ln=0.16):
        if LV[0]:
            return
        for x in np.linspace(x0, x1, n):
            for F in ([(-1, 1, -0.1), (-1, 1, ln), (1, 1, ln), (1, 1, -0.1)], [(-1, -1, ln), (1, -1, ln), (1, 1, ln), (-1, 1, ln)], [(-1, -1, -0.1), (-1, -1, ln), (-1, 1, ln), (-1, 1, -0.1)], [(1, -1, ln), (1, -1, -0.1), (1, 1, -0.1), (1, 1, ln)]):
                s.face([(x + a * 0.04, y + b * 0.04, c) for a, b, c in F], mt['wood'])

    def pipe(s, pts, r, m):
        if LV[0]:
            return
        for a, b in zip(pts[:-1], pts[1:]):
            s.tube(a, b, r, m)

    def unit(s, mt, k=1.0):
        if XF():
            return
        s.box((0, 0.17 * k, 0), (0.26 * k, 0.17 * k, 0.2 * k), mt['grey'])
        if not LV[0]:
            s.face([(-0.2 * k, 0.05 * k, 0.203 * k), (0.2 * k, 0.05 * k, 0.203 * k), (0.2 * k, 0.3 * k, 0.203 * k), (-0.2 * k, 0.3 * k, 0.203 * k)], mt['louv'], [(0, 0.4), (1, 0.4), (1, 0), (0, 0)])

    def vent(s, mt, r=0.2, h=0.42):
        if XF():
            return
        n = (8 if r > 0.22 else 6) if not LV[0] else 4
        t = np.arange(n) * 2 * np.pi / n
        s.loft([np.c_[q * np.cos(t), np.full(n, y), q * np.sin(t)] for y, q in ((0, r * 0.9), (h * 0.68, r * 0.9), (h * 0.72, r * 1.3), (h, 0.01))], mt['grey'], 60, None, (False, False))

    def antenna(s, mt, h=1.2, dish=False):
        if LV[0]:
            return
        s.tube((0, 0, 0), (0, h, 0), 0.022, mt['grey'], 0.01)
        for i, y in enumerate((0.55, 0.72, 0.9)):
            q = 0.16 - 0.035 * i
            s.face([(-q, h * y - 0.012, 0), (q, h * y - 0.012, 0), (q, h * y + 0.012, 0), (-q, h * y + 0.012, 0)], mt['grey'])
        if dish:
            n = 7
            t = np.arange(n) * 2 * np.pi / n
            d = np.array((0.5, 0.62, 0.6))
            d /= np.linalg.norm(d)
            u = np.cross(d, (0, 1, 0))
            u /= np.linalg.norm(u)
            w = np.cross(d, u)
            o = np.array((0, h * 0.4, 0))
            s.loft([o + d * (0.22 * q * q) + 0.26 * q * (np.cos(t)[:, None] * u + np.sin(t)[:, None] * w) for q in (0.02, 1.0)], mt['pale'], 80, None, (False, False))

    def tank(s, mt, r=0.24, h=0.7):
        if XF():
            return
        n = 8 if not LV[0] else 6
        t = np.arange(n) * 2 * np.pi / n
        s.loft([np.c_[q * np.cos(t), np.full(n, y), q * np.sin(t)] for y, q in ((0, r), (h - 0.1, r), (h, r * 0.35))], mt['pale'], 50, None, (False, True))

    def awning(s, w, d, h, mt, cl='cloth1', drop=0.35):
        X = np.linspace(-w / 2, w / 2, 2)
        m = (3, 2)[min(LV[0], 1)]
        V = np.zeros((m, 2, 3))
        for i, t in enumerate(np.linspace(0, 1, m)):
            V[i, :, 0] = X
            V[i, :, 1] = h - drop * t - 0.09 * np.sin(np.pi * t)
            V[i, :, 2] = d * t
        base_kit.Kit.grid(s, V, np.stack([V[..., 0] / 1.2, V[..., 2] / 1.2], -1), mt[cl], 70)
        if LV[0]:
            return
        e = V[-1].copy()
        f = e.copy()
        f[:, 1] -= 0.12
        base_kit.Kit.grid(s, np.array([e, f]), np.stack([np.array([X, X]) / 1.2, np.array([[0, 0], [0.1, 0.1]])], -1), mt[cl], 70)
        for x in (-w / 2, w / 2):
            s.tube((x, 0, d), (x, h - drop + 0.03, d), 0.028, mt['wood'])

    def crates(s, mt, seed, n=5):
        if LV[0]:
            return
        r = np.random.default_rng(seed)
        for i in range(n):
            x, z = (r.uniform(-0.6, 0.6), r.uniform(0, 0.45))
            k = r.uniform(0.11, 0.2)
            w = r.random() < 0.5
            m = mt[['wood', 'grey', 'rust'][r.integers(3)]]
            if i < 3:
                s.box((x, k, z), (k, k, k) if w else (k * 0.8, k * 1.2, k * 0.8), m)

    def rib(s, q, w, m):
        if LV[0]:
            return
        q = np.array(q)[np.linspace(0, len(q) - 1, 4).round().astype(int)]
        d = q[-1] - q[0]
        r = np.cross(d, (0, 1, 0))
        r /= np.linalg.norm(r)
        o = np.array((0, 0.05, 0))
        out = (q[0] - q[-1]) * [1, 0, 1]
        out /= np.linalg.norm(out)
        for a, b, i in zip(q[:-1], q[1:], range(3)):
            f = lambda p, t: p + out * 0.07 * (1 - t) + [0, 0.05 + 0.03 * t, 0]
            s.face([f(a, i / 3) + r * w, f(a, i / 3) - r * w, f(b, (i + 1) / 3) - r * w, f(b, (i + 1) / 3) + r * w], m, ang=60)
