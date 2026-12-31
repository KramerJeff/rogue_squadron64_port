import random

FOOT, TOP, HIGH = 8.79, 6.98, 11.6
AREA = (-8.8, 0.0, 8.8, 11.6)


def half(z):
    return FOOT - (FOOT - TOP) * z / HIGH


def layout(seed, area=AREA, small=5.0):
    chance = random.Random(seed)

    def split(x0, z0, x1, z1, depth):
        wide, high = x1 - x0, z1 - z0
        if depth > 1 and (wide * high < small or min(wide, high) < 1.1 or (depth > 4 and chance.random() < 0.3)):
            return [(x0, z0, x1, z1)]
        upright = wide > high * chance.uniform(0.6, 1.5)
        long = wide if upright else high
        at = round(long * chance.uniform(0.3, 0.7) * 5) / 5
        strip = 0.4 if long > 3 and chance.random() < 0.3 else 0.0
        if upright:
            pieces = [(x0, z0, x0 + at, z1), (x0 + at + strip, z0, x1, z1)]
            thin = (x0 + at, z0, x0 + at + strip, z1)
        else:
            pieces = [(x0, z0, x1, z0 + at), (x0, z0 + at + strip, x1, z1)]
            thin = (x0, z0 + at, x1, z0 + at + strip)
        found = [cell for piece in pieces for cell in split(*piece, depth + 1)]
        return found + ([thin] if strip else [])

    return split(*area, 0)


def inside(cell, gap=0.35):
    x0, _, x1, z1 = cell
    return max(abs(x0), abs(x1)) < half(z1) - gap


def raised_cells(seed, share=0.3, **how):
    chance = random.Random(seed + 1000)
    return [cell for cell in layout(seed, **how) if inside(cell) and min(cell[2] - cell[0], cell[3] - cell[1]) > 0.35 and chance.random() < share]


def tabs(seed, **how):
    chance = random.Random(seed + 2000)
    found = []
    for x0, z0, x1, z1 in layout(seed, **how):
        spot = (x0 + 0.42, z1 - 0.45) if chance.random() < 0.5 else (x1 - 0.42, z0 + 0.45)
        if chance.random() < 0.4 and abs(spot[0]) < half(spot[1]) - 0.8 and x1 - x0 > 1 and z1 - z0 > 1:
            found.append((*spot, chance.random() < 0.5))
    return found
