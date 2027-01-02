import numpy as np

from grain import band, dice, line, noise, ramp

WHITE, RED, BLUE, TAN = (0.60, 0.585, 0.54), (0.36, 0.060, 0.045), (0.16, 0.19, 0.20), (0.40, 0.32, 0.21)
SOOT, BLACK, METAL = (0.05, 0.047, 0.043), (0.012, 0.012, 0.014), (0.21, 0.205, 0.19)


def sheets(c):
    way = np.abs(c.n).argmax(1)
    across = np.where(way == 0, c.p[:, 2], c.p[:, 0])
    along = np.where(way == 1, c.p[:, 2], c.p[:, 1])
    return way, across, along


def plates(c, on, long, wide, seed, deep=0.30):
    way, across, along = sheets(c)
    row = np.floor(across / wide)
    shift = dice(row, way, row * 0 + seed) * long
    column = np.floor((along + shift) / long)
    half = np.floor(((along + shift) / long - column) * 2) * (dice(row, column, way, row * 0 + seed) > 0.5)
    tone = dice(row, column * 2 + half, way, row * 0 + seed + 1)
    c.times(on, 1 - 0.12 * (1 - tone[:, None]) ** 2)
    u, v = (along + shift) / long - column, across / wide - row
    gap = np.minimum(np.minimum(u, 1 - u) * long, np.minimum(v, 1 - v) * wide)
    gap = np.where(half > 0, np.minimum(gap, np.abs(u - 0.5) * long), gap)
    c.times(on * line(gap, 0.07, 0.05) * ramp(noise(c.p, 3.0, seed + 5, 2), 0.35, 0.6), 1 - deep)
    return tone


def works(c, on, size, seed, base=(0.30, 0.29, 0.265), top=(0.60, 0.58, 0.53)):
    way, across, along = sheets(c)
    c.over(on, base)
    for k, (long, wide, much) in enumerate(((2.6, 1.5, 0.75), (1.1, 1.3, 0.55), (0.75, 0.5, 0.42))):
        row = np.floor(across / (wide * size) + 0.37 * k)
        at = along / (long * size) + 5 * dice(row, way, row * 0 + seed + k)
        column = np.floor(at)
        own = dice(row, column, way, row * 0 + seed + k)
        u, v = at - column, across / (wide * size) + 0.37 * k - row
        gap = np.minimum(np.minimum(u, 1 - u) * long, np.minimum(v, 1 - v) * wide) * size
        there = on * (own < much)
        c.times(there * (1 - ramp(gap, 0.02, 0.16 * size)), 0.50)
        c.over(there * ramp(gap, 0.10 * size, 0.17 * size), np.asarray(base) + (np.asarray(top) - base) * (0.45 + 0.55 * (own / much))[:, None])


def worn(c, size=(1.6, 3.2, 1.6), seed=11):
    return noise(c.p, size, seed, 5, 0.62)


def paint(c):
    x, y, z = c.p.T
    side, chip = np.abs(x), worn(c)
    hull = c.part == "hull"
    c.over(np.ones(len(x)), WHITE)
    tone = plates(c, hull, 7.5, 4.2, 21)
    fine = plates(c, hull * (y < -46) * 1.0, 4.0, 2.2, 31, 0.2)
    patch = ramp(noise(c.p, 1.1, 41, 4, 0.6), 0.47, 0.50)
    c.over(hull * (tone > 0.965) * patch, BLUE)
    c.over(hull * (tone < 0.030) * patch, TAN)
    c.over(hull * (fine > 0.975) * (y < -46) * patch, BLUE)
    red = lambda mask, much=0.34: c.over(mask * ramp(chip, much, much + 0.03), RED)
    top = c.n[:, 2] > -0.3
    red(hull * (y > 52) * band(side, 9.3, 11.0, 0.05))
    red(hull * (y > 37) * (y < 52.5) * line(z - 0.3, 1.5, 0.08) * (side > 2.5))
    red(hull * (y < 32) * (y > -11.5) * band(z, -0.28, 1.05, 0.06) * (side > 5))
    barrel = np.hypot(y + 15, z)
    red(hull * (np.abs(y + 15) < 5.6) * band(side, 12.4, 15, 0.05) * (barrel > 3.9) * (barrel < 5.6))
    red(hull * band(side, 15.0, 18.6, 0.06) * band(y, -27.5, -23.5, 0.1) * (np.abs(z) < 10) * (z > 3), 0.44)
    near = lambda ex, ez: np.hypot(x - ex, z - ez) < 4.4
    red(hull * band(y, -58.6, -56.2, 0.06) * near(-15.6, 9.3), 0.30)
    red(hull * band(y, -58.6, -56.8, 0.06) * near(10.4, 0.0), 0.50)
    red((c.part == "red") * 1.0, 0.30)
    c.over((c.part == "window") * 1.0, BLACK)
    slot = hull * (y > 60.6) * band(z, -2.2, -0.5, 0.05) * band(side, 4.9, 10.6, 0.05)
    works(c, slot, 0.75, 51, (0.06, 0.058, 0.052), (0.34, 0.33, 0.30))
    for hatch in (-2.2, 2.2):
        hole = np.hypot(x - hatch, z + 3.9) + (y < 59) * 9
        c.over(hull * (1 - ramp(hole, 0.75, 0.85)), (0.10, 0.10, 0.095))
    for part, size, seed, base, high in (("works", 1.0, 61, (0.30, 0.29, 0.265), (0.60, 0.585, 0.53)), ("channel", 0.9, 63, (0.10, 0.095, 0.088), (0.44, 0.425, 0.385)), ("cap", 1.0, 65, (0.22, 0.215, 0.20), (0.54, 0.525, 0.48))):
        works(c, c.part == part, size, seed, base, high)
    drum = hull * (y < -33) * (y > -43) * (side > 19.5) * np.where(np.abs(np.abs(c.n[:, 0]) > 0.8), 1, 0)
    rows = np.where(np.abs(z) < 4.65, z, np.abs(z) - 9.3)
    round_ = np.hypot(y + 38.5, rows)
    works(c, drum * (round_ < 2.5), 0.9, 67, (0.24, 0.235, 0.22), (0.57, 0.55, 0.51))
    c.times(drum * line(round_ - 2.6, 0.2, 0.05), 0.35)
    boxes = hull * band(y, -45.5, -33.0, 0.05) * (np.abs(c.n[:, 1]) < 0.3)
    side_on = boxes * (np.abs(c.n[:, 0]) > 0.7)
    works(c, side_on * (noise(c.p, 2.6, 71, 2) > 0.52) * (round_ > 3.4), 1.1, 73, (0.36, 0.35, 0.32), (0.60, 0.585, 0.54))
    vents = hull * band(y, -45.2, -42.5, 0.05) * (np.abs(c.n[:, 0]) > 0.7)
    c.times(vents * (np.sin(z * 7) > 0.1), 0.35)
    spots = np.array([(ex, ez) for ez, row in ((9.3, (-15.6, -5.2, 5.2, 15.6)), (0.0, (-10.4, 0.0, 10.4)), (-9.3, (-15.6, -5.2, 5.2, 15.6))) for ex in row])
    gaps = np.hypot(x[:, None] - spots[:, 0], z[:, None] - spots[:, 1])
    own = gaps.argmin(1)
    turn = np.arctan2(z - spots[own, 1], x - spots[own, 0])
    tube = hull * (y < -46.8)
    for at in (-48.4, -52.0, -57.2, -60.8):
        c.times(tube * line(y - at, 0.16, 0.06), 0.45)
    c.times(tube * (np.abs((turn * 12 / (2 * np.pi)) % 1 - 0.5) < 0.05) * (y < -55.6), 0.55)
    fins = c.part == "fins"
    c.over(fins, (0.40, 0.385, 0.35))
    c.times(fins * (np.sin(turn * 28) < -0.15), 0.22)
    c.over(c.part == "dark", BLACK)
    c.over((c.part == "dark") * (y > -20) * ramp(chip, 0.45, 0.6), (0.07, 0.068, 0.065))
    c.over(c.part == "gun", (0.44, 0.43, 0.395))
    round_top = np.hypot(x, y - 35.5)
    c.times(hull * (np.abs(z) > 7) * line(round_top - 3.9, 0.12, 0.05), 0.7)
    for ey, ex in ((26.0, 6.9), (18.4, 7.1)):
        far = np.hypot(side - ex - 1.0, y - ey)
        c.times(hull * (z > 2.5) * (line(far - 3.25, 0.35, 0.1) + line(far - 1.5, 0.15, 0.06)), 0.6)
    grime = noise(c.p, 4.5, 81, 5, 0.6)
    flow = noise(c.p, (0.9, 7.0, 1.3), 83, 4)
    c.times(ramp(grime, 0.48, 0.75) * 0.6, (0.74, 0.70, 0.62))
    c.times(ramp(flow, 0.52, 0.78) * 0.5, (0.66, 0.62, 0.55))
    c.over(hull * ramp(-y, 57, 63.5) * 0.45 * ramp(grime, 0.3, 0.6), SOOT)
    c.times(1 - ramp(c.close, 0.20, 0.95), (0.36, 0.345, 0.33))
