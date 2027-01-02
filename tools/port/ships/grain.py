from concurrent.futures import ThreadPoolExecutor

import numpy as np


def ramp(x, a, b):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def band(x, low, high, soft=0.01):
    return ramp(x, low - soft, low + soft) * (1 - ramp(x, high - soft, high + soft))


def line(distance, wide, soft=0.01):
    return 1 - ramp(np.abs(distance), wide / 2, wide / 2 + soft)


def dice(*cells):
    h = np.zeros(np.shape(cells[0]), np.uint32)
    with np.errstate(over="ignore"):
        for cell, k in zip(cells, (374761393, 668265263, 2147483647, 1274126177)):
            h = (h ^ (np.asarray(cell).astype(np.int64) & 0xFFFFFFFF).astype(np.uint32)) * np.uint32(k)
            h ^= h >> np.uint32(15)
        h = (h ^ (h >> np.uint32(13))) * np.uint32(1274126177)
    return (h ^ (h >> np.uint32(16))) / 4294967295.0


def noise(points, size, seed=0, octaves=4, rough=0.5):
    total, weight = np.zeros(len(points)), 0.0
    for o in range(octaves):
        q = points * (2 ** o / np.asarray(size, float)) + 17.3 * (o + 1)
        cell = np.floor(q).astype(np.int64)
        t = q - cell
        t = t * t * (3 - 2 * t)
        value = np.zeros(len(points))
        for corner in range(8):
            step = np.array([corner & 1, corner >> 1 & 1, corner >> 2 & 1])
            share = np.prod(np.where(step, t, 1 - t), 1)
            value += share * dice(*(cell + step).T, np.full(len(points), seed + o))
        total += value * rough ** o
        weight += rough ** o
    return total / weight


def cells(points, size, seed=0):
    q = points / np.asarray(size, float)
    best, second, owner = np.full(len(points), 9.0), np.full(len(points), 9.0), np.zeros(len(points))
    base = np.floor(q).astype(np.int64)
    for x in (-1, 0, 1):
        for y in (-1, 0, 1):
            for z in (-1, 0, 1):
                cell = base + (x, y, z)
                spot = cell + np.stack([dice(*cell.T, np.full(len(q), seed + k)) for k in range(3)], 1)
                away = np.linalg.norm(q - spot, axis=1)
                near = away < best
                second = np.where(near, best, np.minimum(second, away))
                owner = np.where(near, dice(*cell.T, np.full(len(q), seed + 9)), owner)
                best = np.where(near, away, best)
    return best, second - best, owner


class Coat:
    def __init__(self, points, ways, close, part):
        self.p, self.n, self.close, self.part = points, ways, close, part
        self.colour = np.zeros((len(points), 3))

    def painted(self, paint, size=65536, workers=6):
        def one(start):
            cut = slice(start, start + size)
            part = Coat(self.p[cut], self.n[cut], self.close[cut], self.part[cut])
            paint(part)
            self.colour[cut] = part.colour
        with ThreadPoolExecutor(workers) as pool:
            list(pool.map(one, range(0, len(self.p), size)))
        return self

    def over(self, mask, colour):
        mask = np.clip(mask, 0, 1)[:, None]
        self.colour = self.colour * (1 - mask) + np.asarray(colour) * mask

    def times(self, mask, amount):
        self.colour *= 1 - np.clip(mask, 0, 1)[:, None] * (1 - np.asarray(amount))
