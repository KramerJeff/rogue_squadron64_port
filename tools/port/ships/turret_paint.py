import random

import numpy as np

import turret_plates as plates
from atpt_paint import PIT, SOOT, smoke, worn
from atat_paint import drips
from paint import Sheet, box, stain

HULL = (0.36, 0.366, 0.372)
PALE, DEEP = (0.47, 0.475, 0.475), (0.235, 0.24, 0.245)
BLUE, RUST = (0.20, 0.208, 0.224), (0.25, 0.228, 0.216)
AREA = ((-8.8, 8.8), (0.0, 11.6))


def wall(seed, density=70, area=AREA, **how):
    s = Sheet(*area, density, HULL, seed=seed * 7)
    chance = random.Random(seed + 3000)
    cells = plates.layout(seed, **how)
    for x0, z0, x1, z1 in cells:
        pick = chance.random()
        tint = PALE if pick < 0.10 else DEEP if pick < 0.18 else BLUE if pick < 0.23 else RUST if pick < 0.27 else None
        shape = box(x0, z0, x1, z1)
        if tint and (x1 - x0) * (z1 - z0) < 9:
            s.blend(s.area(shape) * 0.85, tint)
        else:
            s.tone(shape, chance.uniform(-0.10, 0.07))
    s.outline(*[box(*cell) for cell in cells], width=0.075, dark=0.85)
    dots = [(x, z) for x0, z0, x1, z1 in cells for x, z in ((x0, z0), (x1, z1)) if chance.random() < 0.45]
    for x, z in dots:
        s.blend(s.round_area((x, z), 0.075), PIT)
    drips(s, [(chance.uniform(-7, 7), chance.uniform(3, 11.4)) for _ in range(30)], wide=0.35, long=3.2, amount=0.45)
    smoke(s, *((chance.uniform(-7, 7), chance.uniform(1, 11), chance.uniform(1.6, 4.5), chance.uniform(1.2, 3.2), 0.5) for _ in range(20)))
    stain(s, box(-8.8, 0, 8.8, 0.9), SOOT, 0.4, 0.5)
    stain(s, box(-8.8, 11.2, 8.8, 11.6), SOOT, 0.5, 0.3)
    return worn(s, (0.6, 4), 0.2, 0.16)


def burnt():
    s = wall(11)
    high = np.linspace(11.6, 0, s.high)[:, None] + (s.noise(2.2) - 0.5) * 7
    s.blend(np.clip((high - 3.2) / 4.5, 0, 0.93), (0.028, 0.026, 0.025))
    return s


def head():
    area = ((-7.0, 7.0), (12.5, 22.8))
    s = Sheet(*area, 60, HULL, seed=705)
    cells = plates.layout(44, area=(-7.0, 12.5, 7.0, 22.8), small=16.0)
    chance = random.Random(706)
    for cell in cells:
        s.tone(box(*cell), chance.uniform(-0.09, 0.06))
    s.outline(*[box(*cell) for cell in cells], width=0.06, dark=0.7)
    smoke(s, *((chance.uniform(-6, 6), chance.uniform(13, 22), chance.uniform(1.6, 4.0), chance.uniform(1.2, 3.0), 0.48) for _ in range(14)))
    drips(s, [(chance.uniform(-6, 6), chance.uniform(15, 22.5)) for _ in range(20)], wide=0.3, long=3.0, amount=0.4)
    return worn(s, (0.6, 4), 0.2, 0.15)


def skin():
    s = Sheet((-9, 9), (-9, 9), 60, HULL, seed=701)
    chance = random.Random(702)
    smoke(s, *((chance.uniform(-8, 8), chance.uniform(-8, 8), 3.0, 2.2, 0.42) for _ in range(34)))
    drips(s, [(chance.uniform(-8.5, 8.5), chance.uniform(-6, 8.5)) for _ in range(30)], wide=0.2, long=1.8, amount=0.25)
    return worn(s, (0.6, 3), 0.2, 0.14)


def gun():
    s = Sheet((0, 6), (0, 19), 45, (0.150, 0.152, 0.155), seed=703, repeat=True)
    s.patches(50, ((0, 0), (6, 19)), amount=0.25, smallest=0.4, largest=2.0, step=0.2)
    return worn(s, (1, 3), 0.2, 0.18)
