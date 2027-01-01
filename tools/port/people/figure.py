import math

import numpy as np


def unit(v):
    v = np.asarray(v, float)
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


def soft(x, a, b):
    t = np.clip((np.asarray(x, float) - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


class Body:
    def __init__(s, path):
        found = np.load(path)
        s.bones = [str(b) for b in found["bones"]]
        s.rest, s.tails = found["rest"], found["tails"]
        s.corners, s.faces, s.weights = found["corners"].astype(float), found["faces"], found["weights"]
        s.clips = {k: found[k] for k in ("run", "sprint", "aim", "shoot")}
        s.main = s.weights.argmax(1)

    def at(s, name):
        return s.bones.index("DEF-" + name)

    def borrowed(s, points, names=None):
        pool = np.arange(len(s.corners)) if names is None else np.where(np.isin(s.main, [s.at(n) for n in names]))[0]
        out = np.zeros((len(points), len(s.bones)), np.float32)
        for i, p in enumerate(points):
            d = np.linalg.norm(s.corners[pool] - p, axis=1)
            near = np.argpartition(d, 5)[:5]
            w = 1 / (d[near] + 0.004) ** 2
            out[i] = (s.weights[pool[near]] * w[:, None]).sum(0) / w.sum()
        return out


class Part:
    def __init__(s, name, corners, faces, sheet, weights, size, grid=None, paint=None):
        s.name, s.corners, s.faces, s.sheet, s.weights = name, np.asarray(corners, float), np.asarray(faces, int), np.asarray(sheet, float), weights
        s.size, s.grid, s.paint = size, grid, paint
        s.away, s.cap = np.zeros(3), None


def rigid(body, count, bone):
    w = np.zeros((count, len(body.bones)), np.float32)
    w[:, body.at(bone) if isinstance(bone, str) else bone] = 1
    return w


def grid_part(name, rows, weights, size, paint, flip=False, loop=True):
    rows = np.asarray(rows, float)
    m, k = rows.shape[:2]
    corners = rows.reshape(-1, 3)
    faces, sheet = [], []
    for i in range(m - 1):
        for j in range(k - 1):
            a, b, c, d = i * k + j, i * k + j + 1, (i + 1) * k + j + 1, (i + 1) * k + j
            ua, ub, va, vb = j / (k - 1), (j + 1) / (k - 1), i / (m - 1), (i + 1) / (m - 1)
            for t, u in (((a, b, c), ((ua, va), (ub, va), (ub, vb))), ((a, c, d), ((ua, va), (ub, vb), (ua, vb)))):
                p = corners[list(t)]
                if np.linalg.norm(np.cross(p[1] - p[0], p[2] - p[0])) > 1e-8:
                    faces.append(t[::-1] if flip else t)
                    sheet.append(u[::-1] if flip else u)
    return Part(name, corners, faces, sheet, weights, size, rows, paint)


def turned(axis, start, angles):
    axis, start = unit(axis), np.asarray(start, float)
    u = unit(start - axis * np.dot(start, axis))
    v = np.cross(axis, u)
    return np.cos(angles)[:, None] * u + np.sin(angles)[:, None] * v


def box(body, name, low, high, bone, size, paint, turn=None, taper=1.0):
    low, high = np.asarray(low, float), np.asarray(high, float)
    mid, half = (low + high) / 2, (high - low) / 2
    signs = np.array([(x, y, z) for z in (-1, 1) for y, x in ((-1, -1), (-1, 1), (1, 1), (1, -1))], float)
    p = signs * half
    p[4:, :2] *= taper
    p = (p if turn is None else p @ np.asarray(turn).T) + mid
    faces, sheet, corners = [], [], []
    for quad in ((3, 2, 1, 0), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)):
        n = len(corners)
        corners += [p[i] for i in quad]
        faces += [(n, n + 1, n + 2), (n, n + 2, n + 3)]
        sheet += [((0, 1), (1, 1), (1, 0)), ((0, 1), (1, 0), (0, 0))]
    return Part(name, corners, faces, sheet, rigid(body, len(corners), bone), size, None, paint)


def tube(body, name, a, b, wide, sides, bone, size, paint, ends=True):
    a, b = np.asarray(a, float), np.asarray(b, float)
    start = (0, 0, 1) if abs(unit(b - a)[2]) < 0.9 else (1, 0, 0)
    ways = turned(b - a, start, np.linspace(0, 2 * math.pi, sides + 1))
    rows = [a + ways * 0, a + ways * wide, b + ways * wide, b + ways * 0] if ends else [a + ways * wide, b + ways * wide]
    return grid_part(name, rows, rigid(body, len(rows) * (sides + 1), bone), size, paint)


def spread(grid, wide, high):
    m, k = grid.shape[:2]
    v = (np.arange(high) + 0.5) / high * (m - 1)
    u = (np.arange(wide) + 0.5) / wide * (k - 1)
    i, j = np.minimum(v.astype(int), m - 2), np.minimum(u.astype(int), k - 2)
    fv, fu = (v - i)[:, None, None], (u - j)[None, :, None]
    g = lambda a, b: grid[np.ix_(a, b)]
    return (g(i, j) * (1 - fu) + g(i, j + 1) * fu) * (1 - fv) + (g(i + 1, j) * (1 - fu) + g(i + 1, j + 1) * fu) * fv


def facing(points):
    du = np.gradient(points, axis=1)
    dv = np.gradient(points, axis=0)
    return unit(np.cross(du, dv))
