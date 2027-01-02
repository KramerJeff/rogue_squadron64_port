import numpy as np

from grain import band, cells, line, noise, ramp

SAND, PINK, RED, DEEP = (0.52, 0.25, 0.135), (0.45, 0.165, 0.10), (0.29, 0.042, 0.032), (0.20, 0.035, 0.027)
PRIMER, PRIMED = (0.215, 0.245, 0.155), (0.34, 0.30, 0.19)
STEEL, SOOT, BLACK, LEATHER = (0.20, 0.195, 0.18), (0.035, 0.032, 0.03), (0.018, 0.018, 0.02), (0.055, 0.056, 0.055)


def hull(c):
    x, y, z = c.p.T
    on, side, up = c.part == "paint", np.abs(c.p[:, 0]), c.n[:, 2]
    mix = noise(c.p, 2.2, 3)
    c.over(on, SAND)
    c.over(on * ramp(mix, 0.42, 0.66) * 0.8, PINK)
    worn = noise(c.p, (0.5, 0.9, 0.5), 11, 5, 0.6)
    chip = lambda much: ramp(worn, 0.5 - much, 0.53 - much)
    top = ramp(up, 0.45, 0.7)
    hood = np.hypot(x / 1.52, (y - 0.15) / 1.72)
    ahead = ramp(y, -0.9, -0.5)
    c.over(on * top * ahead * band(hood, 1.02, 1.17, 0.01) * chip(0.18), RED)
    c.over(on * top * line(x, 0.10, 0.02) * band(y, 1.95, 3.95, 0.05) * chip(0.16), RED)
    fork = band(y, 3.75, 4.15, 0.04) * line(side - (y - 3.75) * 0.9, 0.12, 0.02)
    c.over(on * top * fork * chip(0.16), RED)
    c.over(on * band(z, 1.03, 1.29, 0.012) * band(y, -4.4, 4.5, 0.1) * chip(0.05 + 0.09 * ramp(-y, -3, 1)), RED)
    c.over(on * (1 - ramp(z, 0.34, 0.37)) * (z > 0.02) * chip(0.22), DEEP)
    c.over(on * top * band(y, -2.95, -1.0, 0.1) * ramp(side, 1.45, 1.55) * chip(0.08), RED)
    wing = on * ramp(-y, 2.7, 3.0) * ramp(side, 1.35, 1.5)
    c.over(wing * top * chip(0.16), RED)
    c.over(wing * (1 - top) * ramp(z, 0.3, 0.9) * chip(0.1) * 0.8, RED)
    c.over(on * top * band(y, -4.7, -4.1, 0.02) * (side < 1.3) * chip(0.0) * 0.7, RED)
    fin = on * (side < 0.16) * ramp(-y, 5.03, 5.07) * (z < 1.3) + on * (z > 1.45) * (side < 0.17) * ramp(-y - 0.45 * z, 4.62, 4.68)
    c.over(np.clip(fin, 0, 1) * chip(0.25), RED)
    spots = noise(c.p, (0.25, 0.32, 0.25), 29, 3, 0.5)
    where = ramp(y, 1.0, 4.3) * (0.35 + 0.65 * ramp(side, 0.7, 1.7)) + 0.9 * ramp(y, 4.0, 4.8) + 0.25 * band(z, 1.0, 1.35, 0.05)
    patch = on * ramp(spots + 0.20 * np.clip(where, 0, 1.2), 0.70, 0.71) * (z > 0.35)
    c.over(patch, PRIMED)
    c.over(patch * ramp(spots + 0.20 * np.clip(where, 0, 1.2), 0.715, 0.73), PRIMER)
    dent = np.hypot((x + 0.42) / 0.55, (y - 4.62) / 0.5) + (spots - 0.5) * 1.4
    c.over(on * (1 - ramp(dent, 0.55, 0.8)) * ramp(z, 0.75, 0.9), (0.10, 0.085, 0.07))
    c.times(on * (1 - ramp(dent, 0.3, 0.9)) * ramp(z, 0.75, 0.9) * ramp(noise(c.p, 0.1, 5), 0.45, 0.6), 0.4)
    return on, side, up, worn


def grille(c, on, side):
    x, y, z = c.p.T
    about = on * band(z, 0.395, 0.875, 0.008) * ramp(y, -0.55, -0.53) * ramp(side, 0.50, 0.53)
    c.over(about, (0.15, 0.125, 0.11))
    slat = (z - 0.40) / 0.0535 % 1
    c.times(about * (1 - ramp(np.abs(slat - 0.55), 0.18, 0.42)) * 0 + about * (1 - band(slat, 0.28, 0.86, 0.1)), 0.16)
    c.over(about * band(slat, 0.45, 0.8, 0.08) * 0.75, (0.40, 0.37, 0.32))
    c.over(about * ramp(noise(c.p, 0.5, 41), 0.55, 0.65) * 0.4, (0.25, 0.10, 0.06))
    c.over(about * band(y, 1.02, 1.20, 0.01) * band(z, 0.48, 0.60, 0.01), BLACK)


def seams(c, on, side, up):
    x, y, z = c.p.T
    top = on * ramp(up, 0.45, 0.7)
    nose = np.hypot(x / 1.34, (y - 1.9) / 2.5)
    c.times(top * line(nose - 1, 0.012, 0.008) * ramp(y, 1.3, 1.5), 0.25)
    for at in (-3.35, -4.72):
        c.times(top * line(y - at, 0.02, 0.012), 0.3)
    c.times(on * line(side - 1.42, 0.02, 0.012) * ramp(-y, 3.35, 3.37) * ramp(up, 0.45, 0.7), 0.3)
    c.times(on * line(z - 0.385, 0.015, 0.012), 0.35)
    c.times(on * line(z - 0.89, 0.02, 0.012) * ramp(y, -2.9, -2.8), 0.35)


def engines(c):
    x, y, z = c.p.T
    top = z > 1.72
    along = np.where(top, y + 4.08, y + 2.62)
    middle = np.stack([np.where(top, 0, np.sign(x) * 3.28), y * 0, np.where(top, 2.5, 0.93)], 1)
    around = np.arctan2(c.p[:, 2] - middle[:, 2], c.p[:, 0] - middle[:, 0])
    worn = noise(c.p, (0.35, 0.7, 0.35), 51, 5, 0.6)
    cowl = c.part == "cowl"
    c.over(cowl, STEEL)
    c.over(cowl * ramp(noise(c.p, 0.9, 53), 0.45, 0.6) * 0.6, PRIMED)
    sweep = along + 0.55 * np.sin(around * 2 + 0.6)
    c.over(cowl * ramp(sweep, -1.25, -1.20) * ramp(worn, 0.36, 0.42), (0.30, 0.055, 0.032))
    c.over(cowl * band(sweep, -1.55, -1.27, 0.02) * ramp(worn, 0.44, 0.5), SAND)
    for at in (-0.34, -0.72, -1.60):
        c.times(cowl * line(along - at, 0.02, 0.012), 0.25)
    for at in (-2.75, -1.18, 0.39, 1.96):
        off = np.abs((around - at + np.pi) % (2 * np.pi) - np.pi)
        slot = cowl * ramp(-along, 1.32, 1.36) * (1 - ramp(-along, 1.90, 1.93)) * (1 - ramp(off - 0.17 * ramp(-along, 1.20, 1.90), -0.02, 0.02))
        c.over(slot, np.stack([0.02 + 0.13 * ramp(-along, 1.40, 1.90)] * 3, 1))
    for at in (-2.0, -0.6, 0.8, 2.2):
        c.times(cowl * line((around - at + np.pi) % (2 * np.pi) - np.pi, 0.035, 0.03) * band(along, -1.6, -0.72, 0.01), 0.35)
    c.over(c.part == "lip", (0.33, 0.06, 0.035))
    c.over((c.part == "lip") * ramp(worn, 0.56, 0.62), STEEL)
    c.over(c.part == "intake", SOOT)
    c.over(c.part == "dark", BLACK)
    burnt = c.part == "burnt"
    c.over(burnt, (0.065, 0.06, 0.055))
    reach = np.hypot(c.p[:, 0] - middle[:, 0], c.p[:, 2] - middle[:, 2])
    c.times(burnt * (reach > 0.30) * band(along, -2.30, -2.22, 0.008) * (np.cos(around * 12) > 0.45), 0.15)
    c.times(burnt * band(reach, 0.13, 0.27, 0.01) * (along > -2.36), 0.30)
    c.over(burnt * (along < -2.38) * (reach < 0.20), (0.11, 0.10, 0.09))
    c.times(burnt * (reach < 0.085), 0.1)
    pipes = c.part == "pipes"
    c.over(pipes, (0.035, 0.033, 0.03))
    for k, (turn, tone) in enumerate(((3.0, (0.20, 0.18, 0.15)), (-4.0, (0.11, 0.10, 0.09)), (1.4, (0.24, 0.22, 0.19)), (5.5, (0.15, 0.07, 0.045)))):
        wave = np.sin(3 * around + turn * along + k * 1.7 + 1.5 * np.sin(along * 3 + k))
        c.over(pipes * ramp(wave, 0.72, 0.90), tone)
        c.times(pipes * band(wave, 0.45, 0.72, 0.08), 0.5)


def inside(c):
    x, y, z = c.p.T
    fine = noise(c.p, 0.18, 61)
    c.over(c.part == "tub", (0.15, 0.045, 0.032))
    c.over((c.part == "tub") * (z > 1.0) * ramp(noise(c.p, 0.6, 63), 0.45, 0.6), SAND)
    c.over((c.part == "tub") * (c.n[:, 2] > 0.7), (0.05, 0.035, 0.03))
    seat = c.part == "seat"
    c.over(seat, LEATHER)
    c.over(seat * ramp(noise(c.p, 0.5, 65, 5, 0.6), 0.55, 0.68) * 0.6, (0.19, 0.18, 0.16))
    across = np.where(np.abs(c.n[:, 2]) > 0.7, y / 0.26, z / 0.21)
    c.times(seat * (1 - ramp(np.abs(across % 1 - 0.5), 0.05, 0.14)) * (np.abs(c.n[:, 0]) < 0.6), 0.35)
    c.over(c.part == "black", BLACK)
    dash = c.part == "dash"
    c.over(dash, (0.14, 0.05, 0.035))
    face = dash * (c.n[:, 1] < -0.5) * band(z, 0.90, 1.22, 0.005)
    c.over(face * (np.abs(x) < 1.1), (0.04, 0.04, 0.045))
    key = (np.floor(x / 0.12) * 7 + np.floor(z / 0.10) * 13) % 5
    c.over(face * (np.abs(x / 0.12 % 1 - 0.5) < 0.32) * (np.abs(z / 0.10 % 1 - 0.5) < 0.3) * (key < 2), (0.20, 0.19, 0.17))
    for part, size in (("patch", 0.11), ("metal", 0.16)):
        on = c.part == part
        _, edge, owner = cells(c.p * (1, 1, 1.01), size, 71)
        c.over(on, (0.075, 0.07, 0.065))
        c.over(on * ramp(edge, 0.10, 0.16) * 0.8, np.stack([0.05 + 0.17 * owner] * 3, 1) * (1, 0.95, 0.88))
        c.times(on * (1 - ramp(edge, 0.03, 0.12)), 0.25)
    vent, works, frame = c.part == "vent", c.part == "works", c.part == "frame"
    c.over(vent, (0.030, 0.029, 0.028))
    rib = np.abs(np.where(np.abs(c.n[:, 1]) > 0.7, x, z) / 0.075 % 1 - 0.5)
    edge = (np.abs(np.abs(x) - 0.72) > 0.37) + (np.abs(c.n[:, 1]) < 0.7)
    c.over(vent * (edge > 0) * ramp(rib, 0.22, 0.30), (0.085, 0.082, 0.077))
    c.over(works, (0.21, 0.205, 0.195))
    c.times(works * (z > 0.80) * (np.abs(x / 0.06 % 1 - 0.5) < 0.2), 0.3)
    c.times(works * (z < 0.80) * (np.abs(z - 0.68) < 0.012), 0.3)
    c.times(works * (fine > 0.58), 0.6)
    c.over(frame, (0.17, 0.155, 0.135))
    c.over(frame * ramp(noise(c.p, 0.5, 67, 5, 0.6), 0.50, 0.58), (0.27, 0.075, 0.045))
    c.over((c.part == "metal") * (y > -4.6) * 0.7, (0.10, 0.045, 0.035))
    c.over(c.part == "red", RED)
    c.over(c.part == "scoop", (0.24, 0.045, 0.035))
    c.times((c.part == "scoop") * (np.abs(x) < 1.62), 0.55)
    c.times(np.ones(len(x)), 0.9 + 0.2 * fine[:, None])


def paint(c):
    on, side, up, worn = hull(c)
    grille(c, on, side)
    seams(c, on, side, up)
    engines(c)
    inside(c)
    streak = noise(c.p, (0.35, 2.4, 0.5), 81, 4)
    grime = noise(c.p, 0.8, 83, 5, 0.6)
    c.times(ramp(streak, 0.45, 0.75) * 0.5, (0.66, 0.62, 0.58))
    c.times(ramp(grime, 0.48, 0.72) * 0.55, (0.62, 0.58, 0.53))
    c.over(on * ramp(-c.p[:, 1], 3.9, 5.0) * ramp(grime, 0.35, 0.65) * 0.5, SOOT)
    c.over(on * (1 - ramp(c.p[:, 2], 0.0, 0.5)) * 0.35 * ramp(grime, 0.3, 0.6), (0.24, 0.165, 0.11))
    c.times(1 - ramp(c.close, 0.25, 0.95), (0.34, 0.31, 0.30))
