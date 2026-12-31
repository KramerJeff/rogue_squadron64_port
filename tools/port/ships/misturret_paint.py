import random

from atat_paint import drips
from atpt_paint import smoke, worn
from paint import Sheet, draw
from turret_paint import skin, wall


def pale():
    s = Sheet((-9, 9), (-9, 9), 50, (0.47, 0.475, 0.475), seed=711)
    chance = random.Random(712)
    s.patches(50, ((-9, -9), (9, 9)), amount=0.12, smallest=0.4, largest=1.6, step=0.2)
    smoke(s, *((chance.uniform(-8, 8), chance.uniform(-8, 8), 2.8, 2.0, 0.45) for _ in range(38)))
    drips(s, [(chance.uniform(-8.5, 8.5), chance.uniform(-7, 8.5)) for _ in range(34)], wide=0.2, long=1.6, amount=0.3)
    return worn(s, (0.6, 3), 0.22, 0.18)


def works():
    s = Sheet((-9, 9), (-9, 9), 50, (0.105, 0.108, 0.115), seed=713)
    s.patches(260, ((-9, -9), (9, 9)), amount=0.5, smallest=0.3, largest=1.2, step=0.1)
    return worn(s, (1, 2), 0.25, 0.2)


SHEETS = {"front": lambda: wall(41, small=9.0), "flank": lambda: wall(45, small=9.0), "skin": skin, "pale": pale, "works": works}


if __name__ == "__main__":
    draw(SHEETS)
