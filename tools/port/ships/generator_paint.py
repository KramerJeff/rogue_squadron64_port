import math
import random

from atat_paint import drips
from atpt_paint import PIT, SOOT, smoke, worn
from paint import Sheet, box, draw, stain

LENGTH = 1.44 + math.pi * 2.88
HULL, PALE = (0.40, 0.406, 0.412), (0.50, 0.506, 0.508)
LEG = 0.72


def shell():
    s = Sheet((0, LENGTH), (0, 12), 60, HULL, seed=811)
    chance = random.Random(812)
    for k in range(4):
        low = 3 * k
        cuts = [0.0]
        while cuts[-1] < LENGTH - 1.6:
            cuts.append(cuts[-1] + chance.uniform(0.85, 1.75))
        cuts.append(LENGTH)
        for a, b in zip(cuts, cuts[1:]):
            s.tone(box(a, low + 1.0, b, low + 2.0), chance.uniform(-0.12, 0.08))
            s.outline(box(a, low + 1.0, b, low + 2.0), width=0.045, dark=0.8)
            if chance.random() < 0.5:
                middle = (a + b) / 2
                s.outline(box(middle - 0.25, low + 1.3, middle + 0.25, low + 1.7), width=0.035, dark=0.65)
            s.rivets((a + 0.1, low + 1.12), (a + 0.1, low + 1.88), radius=0.035)
        for i in range(12):
            for y in (low + 0.36, low + 2.64):
                s.groove([(LENGTH * i / 12, y - 0.16), (LENGTH * i / 12, y + 0.16)], width=0.045, dark=0.75)
        for foot in (0.0, LENGTH):
            stain(s, box(foot - 0.7, low, foot + 0.7, low + 3), SOOT, 0.55, 0.35)
        smoke(s, *((chance.uniform(0.5, LENGTH - 0.5), low + chance.uniform(0.6, 2.4), chance.uniform(0.6, 1.8), chance.uniform(0.5, 1.2), 0.42) for _ in range(9)))
    return worn(s, (3, 0.6), 0.2, 0.16)


def rim():
    s = Sheet((-3, 3), (0, 3.7), 110, HULL, seed=813)
    for i in range(-10, 11):
        t = math.radians(9 * i)
        out, side = (math.sin(t), math.cos(t)), (math.cos(t) * 0.055, -math.sin(t) * 0.055)
        s.blend(s.area([(out[0] * r + side[0] * k, LEG + out[1] * r + side[1] * k) for r, k in ((2.02, -1), (2.33, -1), (2.33, 1), (2.02, 1))]), PIT)
    for i in range(-3, 4):
        t = math.radians(27 * i + 13.5)
        s.groove([(math.sin(t) * 1.9, LEG + math.cos(t) * 1.9), (math.sin(t) * 2.45, LEG + math.cos(t) * 2.45)], width=0.035, dark=0.7)
        smoke(s, (math.sin(t) * 2.2, LEG + math.cos(t) * 2.2 - 0.2, 0.7, 0.8, 0.42))
    stain(s, box(-3, 0, 3, 0.35), SOOT, 0.6, 0.25)
    return worn(s, (0.5, 3), 0.2, 0.16)


def plain(colour, seed):
    s = Sheet((-9, 9), (-9, 9), 50, colour, seed=seed)
    chance = random.Random(seed + 1)
    smoke(s, *((chance.uniform(-8, 8), chance.uniform(-8, 8), 1.6, 1.2, 0.40) for _ in range(70)))
    drips(s, [(chance.uniform(-8.5, 8.5), chance.uniform(-7, 8.5)) for _ in range(40)], wide=0.16, long=0.9, amount=0.25)
    return worn(s, (0.5, 2), 0.2, 0.16)


def works():
    s = Sheet((-9, 9), (-9, 9), 60, (0.115, 0.118, 0.124), seed=821)
    s.patches(420, ((-9, -9), (9, 9)), amount=0.5, smallest=0.18, largest=0.8, step=0.08)
    return worn(s, (1, 2), 0.2, 0.18)


def pipe():
    s = Sheet((-9, 9), (-9, 9), 60, (0.185, 0.186, 0.190), seed=823)
    s.patches(120, ((-9, -9), (9, 9)), amount=0.2, smallest=0.2, largest=1.0, step=0.1)
    return worn(s, (1, 2), 0.25, 0.2)


SHEETS = {"shell": shell, "rim": rim, "skin": lambda: plain(HULL, 815), "pale": lambda: plain(PALE, 817), "works": works, "pipe": pipe}


if __name__ == "__main__":
    draw(SHEETS)
