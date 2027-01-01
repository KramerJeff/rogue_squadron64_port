from figure import unit
import numpy as np

import figure as f
from figure import soft, unit

CAPE, VEST, TROUSERS, SHIRT, LEATHER = (0.56, 0.47, 0.32), (0.27, 0.19, 0.13), (0.225, 0.21, 0.195), (0.60, 0.55, 0.45), (0.16, 0.11, 0.075)


def grain(P, scale, amount, seed=0):
    v = sum(np.sin(P[..., 0] * s * (1 + 0.3 * i) + seed + i * 1.7) * np.sin(P[..., 1] * s * 0.9 + i * 2.3) * np.sin(P[..., 2] * s * 1.1 + seed * 2 + i)
            for i, s in enumerate((scale, scale * 2.1, scale * 4.3)))
    return 1 + amount * v[..., None]


def flat(colour):
    return lambda P, N: np.broadcast_to(np.asarray(colour, float), P.shape).copy()


def cloth(colour, folds=0.0, scale=40, seed=0):
    def paint(P, N):
        c = np.broadcast_to(np.asarray(colour, float), P.shape) * grain(P, scale, 0.055, seed)
        if folds:
            c = c * (1 + folds * np.sin(P[..., 2] * 60 + 2.2 * np.sin(P[..., 0] * 30 + P[..., 1] * 22 + seed)))[..., None]
        return c
    return paint


def gun(body, size=(40, 24)):
    at, metal, grip = len(body.bones), f"{'gun'}", (0.075, 0.077, 0.082)
    weightless = body.bones + ["DEF-gun"]
    parts = []
    dark = lambda w, h: np.full((h, w, 3), 0.085) * np.linspace(1.25, 0.75, h)[:, None, None]
    black = lambda w, h: np.full((h, w, 3), 0.045) * np.linspace(1.2, 0.8, h)[:, None, None]
    parts.append(f.tube(body, "barrel", (0, 0.10, 0.045), (0, -0.265, 0.045), 0.0185, 7, "hand.R", (48, 32), flat(grip)))
    for name, low, high, paint in (("receiver", (-0.021, -0.07, 0.020), (0.021, 0.09, 0.060), dark), ("grip", (-0.014, -0.02, -0.075), (0.014, 0.025, 0.03), black),
                                   ("sight", (-0.012, -0.075, 0.056), (0.012, 0.07, 0.096), black), ("magazine", (0.018, -0.115, 0.030), (0.075, -0.075, 0.058), dark)):
        parts.append(f.box(body, name, low, high, "hand.R", size, paint))
    return parts


def cape(body, swing):
    wide, long = 11, 9
    u = np.linspace(-1, 1, wide)
    rows = []
    for j in range(long):
        d = j / (long - 1)
        spreadout = 0.175 + 0.20 * d
        back = 0.125 + 0.03 * np.cos(u * 1.4)
        fall = 1.470 - 0.03 * u * u - 0.84 * d * (1 - 0.06 * u * u)
        rows.append(np.stack([u * spreadout, 0.115 + back * np.cos(u * 1.05) * (0.75 + 0.25 * d), fall], 1))
    shade = lambda P, N: cloth(CAPE, 0.0, 22, 3)(P, N) * (1 + 0.16 * np.sin(P[..., 0] / np.maximum(0.175 + 0.20 * (1.470 - P[..., 2]) / 0.84, 0.1) * 11 + 1.0))[..., None]
    weights = f.rigid(body, wide * long, "spine.003")
    one = f.grid_part("cape", rows, weights, (160, 160), shade)
    other = f.grid_part("cape lining", rows, weights, (64, 64), lambda P, N: shade(P, N) * 0.55, flip=True)
    for p in (one, other):
        p.cloth = (long, wide)
    return [one, other]


def blown(rows, phase, speed):
    rows = rows.copy()
    long, wide = rows.shape[:2]
    top = rows[0].copy()
    step = np.linalg.norm(np.diff(rows, axis=0), axis=2)
    u = np.linspace(-1, 1, wide)
    at = top
    out = [top]
    for j in range(1, long):
        d = j / (long - 1)
        lift = 0.34 + 0.75 * (1 - d) ** 3 + 0.50 * speed * d + 0.20 * d * np.sin(2 * phase - 3.4 * d) + 0.14 * d * np.sin(phase - 2.5 * d + 2.2 * u)
        side = 0.05 * d * np.sin(phase - 2.0 * d) + 0.16 * u
        way = unit(np.stack([side * np.ones(wide), np.sin(lift), -np.cos(lift)], 1))
        at = at + way * step[j - 1][:, None]
        out.append(at)
    return np.array(out)


