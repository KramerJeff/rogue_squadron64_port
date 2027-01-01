import math

import numpy as np

from heads import PLACE, cloth_paint, over
from sculpt import Piece, ball, band, block, crease, fuzz, noise, rod, smax, smin, soft, yaw

ARM = np.array([0.0, 0.067, 1.441])
WIDE = (np.array([-0.93, -0.30, -0.01]), np.array([0.93, 0.32, 1.62]))
TORSO = (np.array([-0.36, -0.28, 0.75]), np.array([0.36, 0.30, 1.62]))
LEGS = (np.array([-0.26, -0.30, -0.01]), np.array([0.26, 0.26, 1.06]))
WHITE, INK, GREY = (0.90, 0.90, 0.885), (0.035, 0.036, 0.04), (0.42, 0.43, 0.44)


def round_arm(s):
    return np.hypot(s.y - ARM[1], s.z - ARM[2])


def arm_folds(s, seed, much):
    turn = np.arctan2(s.z - ARM[2], s.y - ARM[1])
    way = np.stack([s.ax * 30 + 1.1 * np.sin(turn + seed), np.cos(turn) * 1.2, np.sin(turn) * 1.2 + np.sign(s.x) * 3], -1)
    strong = 0.45 + 0.9 * np.exp(-((s.ax - 0.46) / 0.07) ** 2) + 0.8 * np.exp(-((s.ax - 0.68) / 0.05) ** 2)
    return much * strong * crease(noise(way, seed))


def leg_folds(s, seed, much):
    turn = np.arctan2(s.y, s.ax - 0.089)
    way = np.stack([s.z * 27 + 1.0 * np.sin(turn * 1 + seed) + 0.6 * np.sign(s.x), np.cos(turn) * 1.1, np.sin(turn) * 1.1 + np.sign(s.x) * 3], -1)
    strong = 0.4 + 1.0 * np.exp(-((s.z - 0.53) / 0.07) ** 2) + 1.0 * np.exp(-((s.z - 0.36) / 0.06) ** 2) + 0.7 * np.exp(-((s.z - 0.82) / 0.06) ** 2)
    return much * strong * crease(noise(way, seed + 2))


def body_folds(s, seed, much):
    way = np.stack([s.x * 15 + 5 * s.z, s.y * 15, s.z * 7 + 3 * np.abs(s.x)], -1)
    waist = np.stack([s.x * 7, s.y * 7, s.z * 34 + 1.2 * np.sin(s.x * 16 + seed)], -1)
    return much * (0.8 * crease(noise(way, seed + 4)) + 1.0 * np.exp(-((s.z - 1.08) / 0.07) ** 2) * crease(noise(waist, seed + 5)))


def hands(colour, glove=False, cuff=0.0):
    def form(s):
        d = s.skin("soft") + (0.0005 if glove else 0.0035)
        d = np.minimum(d, s.skin("raw") - (0.003 if glove else 0.0))
        d = smax(d, (0.700 if glove else 0.690) - s.ax, 0.004)
        if cuff:
            around = round_arm(s) - (0.040 + 0.20 * np.clip(0.735 - s.ax, 0, 0.1))
            d = smin(d, smax(around, np.abs(s.ax - 0.690) - cuff, 0.008), 0.008)
        return d
    def paint(s, n):
        c = cloth_paint(colour, 9, 0.05)(s, n)
        between = soft(s.skin("raw"), -0.0005, 0.0035) * (s.ax > 0.80)
        c = c * (1 - 0.45 * between)[:, None]
        if not glove:
            nail = (s.ax > 0.90) * (n[:, 2] > 0.5)
            c = over(c, np.multiply(colour, 1.12), 0.3 * nail)
        return c
    return Piece("hands", (-0.99, -0.06, 1.32), (0.99, 0.19, 1.54), form, paint)


def boots(colour, top=0.34, sole=(0.07, 0.055, 0.045), wraps=None, bulk=0.012):
    def form(s):
        ax = s.ax - 0.089
        d = s.skin("soft") - bulk - 0.004 * soft(s.z, top - 0.05, top)
        p = np.stack([s.ax, s.y, s.z], -1)
        foot = smin(ball(p, (0.090, 0.040, 0.045), (0.043, 0.060, 0.052)), ball(p, (0.093, -0.105, 0.030), (0.052, 0.085, 0.042)), 0.045)
        foot = smin(foot, rod(p, (0.089, 0.030, 0.075), (0.091, -0.060, 0.050), 0.042, 0.036), 0.04)
        d = smin(smax(d, 0.05 - s.z, 0.02), foot, 0.025)
        d = d - 0.0035 * crease(noise(np.stack([s.z * 40 + np.sin(ax * 40), s.y * 9, s.x * 9], -1), 11)) * band(s.z, 0.07, 0.20, 0.03)
        rim = smax(s.skin("soft") - bulk - 0.008, np.abs(s.z - top + 0.010) - 0.010, 0.004)
        d = np.minimum(smax(d, s.z - top, 0.006), rim)
        if wraps:
            d = np.minimum(d, smax(smax(s.skin("soft") - bulk - 0.004, np.abs((s.z * 17 + 0.35 * np.sin(np.arctan2(s.y, ax))) % 1 - 0.5) * 0.058 - 0.010, 0.003), np.abs(s.z - 0.235) - 0.100, 0.004))
        pad = smax(foot - 0.005, s.z - 0.016, 0.003)
        return smax(np.minimum(d, pad), 0.001 - s.z, 0.004)
    def paint(s, n):
        c = cloth_paint(colour, 12, 0.16)(s, n)
        if wraps:
            lit = np.abs((s.z * 17 + 0.35 * np.sin(np.arctan2(s.y, s.ax - 0.089))) % 1 - 0.5) * 0.058 < 0.012
            c = over(c, wraps, (lit & (np.abs(s.z - 0.235) < 0.102)).astype(float))
        c = over(c, np.add(np.multiply(colour, 0.5), (0.16, 0.13, 0.09)), 0.45 * (1 - soft(s.z, 0.03, 0.12)))
        return over(c, sole, 1 - soft(s.z, 0.014, 0.019))
    return Piece("boots", (-0.17, -0.27, 0.0), (0.17, 0.15, top + 0.02), form, paint)


def trousers(colour, loose=0.016, top=1.03, low=0.30, folds=0.006, seed=1, extra=None):
    def form(s):
        bag = loose + 0.010 * band(s.z, low + 0.01, 0.48, 0.06)
        d = s.skin("soft") - bag
        d = smin(d, ball(s.p, (0, 0.012, 0.865), (0.105, 0.082, 0.065)), 0.05)
        d = d - leg_folds(s, seed, folds)
        return smax(smax(d, s.z - top, 0.01), low - s.z, 0.012)
    def paint(s, n):
        c = cloth_paint(colour, seed)(s, n)
        c = c * (1 - 0.25 * np.exp(-((s.y - 0.004) / 0.0025) ** 2) * (s.ax > 0.09) * (s.z > 0.3))[:, None]
        c = over(c, np.add(np.multiply(colour, 0.6), (0.13, 0.11, 0.08)), 0.35 * (1 - soft(s.z, 0.30, 0.50)))
        return extra(c, s, n) if extra else c
    return Piece("trousers", LEGS[0] + (0, 0, low - 0.02), LEGS[1], form, paint)


def top(colour, hem=0.90, loose=0.016, sleeve=0.70, arm=0.016, folds=0.006, seed=2, neck=1.515, belly=0.0, marks=None, flare=0.0, open_=None):
    def form(s):
        out = soft(s.ax, 0.19, 0.27)
        bag = (loose + 0.010 * np.exp(-((s.z - 1.07) / 0.08) ** 2)) * (1 - out) + (arm + 0.008 * band(s.ax, 0.50, 0.68, 0.04)) * out
        d = s.skin("soft") - bag
        trunk = ball(s.p, (0, 0.000, 1.27), (0.158 + loose * 0.6, 0.118 + loose * 0.5, 0.235))
        d = smin(d, trunk, 0.05)
        if belly:
            d = smin(d, ball(s.p, (0, -0.045, 1.08), (0.15, 0.115 * belly, 0.16)), 0.06)
        if flare or hem < 0.88:
            d = smin(d, skirt(s, hem, flare, seed, folds), 0.03)
            d = smin(d, smax(s.skin("soft") - 0.036, 0.72 - s.z, 0.02), 0.03)
        d = d - arm_folds(s, seed, folds) * out - body_folds(s, seed, folds) * (1 - out)
        d = smax(smax(d, hem - s.z, 0.008), s.ax - sleeve, 0.008)
        d = smax(d, s.z - neck - 0.10 * np.maximum(s.ax - 0.05, 0), 0.010) if neck < 1.6 else d
        return d
    def paint(s, n):
        c = cloth_paint(colour, seed)(s, n)
        return marks(c, s, n) if marks else c
    return Piece("top", (-sleeve - 0.01, -0.28, hem - 0.01), (sleeve + 0.01, 0.30, 1.60), form, paint, "skirt" if hem < 0.80 else None)


def skirt(s, hem, flare, seed, folds):
    t = np.clip((1.02 - s.z) / max(1.02 - hem, 0.01), 0, 1)
    turn = np.arctan2(s.x, -s.y)
    wave = 1 + (0.035 + 0.05 * t) * t * np.sin(turn * 7 + 2.0 * np.sin(turn * 2 + seed) + 1.5 * s.z)
    rx, ry = (0.150 + flare * t) * wave, (0.118 + flare * 1.05 * t) * wave
    d = (np.hypot(s.x / rx, (s.y - 0.005 - 0.02 * t) / ry) - 1) * np.minimum(rx, ry) * 0.95
    return smax(d, s.z - 1.04, 0.02)


def belt(colour, z=1.0, wide=0.022, out=0.040, buckle=(0.45, 0.38, 0.22), pouches=(), flare=0.0):
    def form(s):
        trunk = smin(s.skin("soft") - out, ball(s.p, (0, 0, 1.0), (0.148 + out * 0.6, 0.112 + out * 0.6, 0.30)), 0.03)
        d = smax(trunk - 0.004, np.abs(s.z - z) - wide, 0.004)
        d = smin(d, block(s.p, (0, -0.120 - out, z), (0.020, 0.010, wide * 0.8), 0.003), 0.003)
        for x, y, turn in pouches:
            d = smin(d, block(s.p, (x, y, z - 0.014), (0.026, 0.016, 0.034), 0.006, yaw(turn)), 0.004)
        return smax(d, s.ax - 0.24, 0.01)
    def paint(s, n):
        c = cloth_paint(colour, 21, 0.14)(s, n)
        c = c * (1 - 0.35 * band(np.abs(s.z - z), wide * 0.72, wide * 0.80, 0.0008))[:, None]
        return over(c, buckle, (s.ax < 0.021) * (s.y < -0.10) * band(np.abs(s.z - z), -1, wide * 0.85))
    return Piece("belt", (-0.24, -0.22, z - 0.07), (0.24, 0.20, z + 0.05), form, paint, "hips")


def vest(colour, over_, hem=0.97, seed=7, lining=(0.16, 0.12, 0.09), gap=0.030):
    def form(s):
        d = smin(s.skin("soft") - 0.040, ball(s.p, (0, 0, 1.27), (0.180, 0.141, 0.250)), 0.05) - body_folds(s, seed, 0.004)
        d = smin(d, over_.form(s) - 0.008, 0.012)
        d = smax(d, s.ax - 0.150 - 0.06 * np.clip(1.30 - s.z, 0, 0.1), 0.008)
        d = smax(d, hem - s.z, 0.006)
        front = gap + 0.16 * np.clip(s.z - 1.20, 0, 1) + 0.06 * np.clip(1.08 - s.z, 0, 1)
        d = smax(d, np.where(s.y < 0.03, front - s.ax, -1).astype(np.float32), 0.006)
        return smax(d, s.z - 1.525, 0.008)
    def paint(s, n):
        c = cloth_paint(colour, seed, 0.14)(s, n)
        front = gap + 0.16 * np.clip(s.z - 1.20, 0, 1) + 0.06 * np.clip(1.08 - s.z, 0, 1)
        c = over(c, np.multiply(colour, 0.66), band(s.ax - front, 0.008, 0.0105, 0.0008) * (s.y < 0.03))
        pocket = (s.y < 0) * (np.maximum(np.abs(s.ax - 0.090) / 0.032, np.abs(s.z - 1.065) / 0.036))
        return over(c, np.multiply(colour, 0.60), (s.y < 0) * band(pocket, 0.93, 1.02, 0.02))
    return Piece("vest", (-0.20, -0.22, hem - 0.01), (0.20, 0.24, 1.56), form, paint)


def shawl(colour, seed=3, drop=0.0):
    def form(s):
        wrap = noise(np.stack([s.z * 30 + 4 * s.y + 1.4 * np.sin(np.arctan2(s.x, -s.y) + 1), s.x * 7, s.y * 7], -1), seed)
        d = smin(ball(s.p, (0, 0.022, 1.500), (0.108, 0.105, 0.050)), s.skin("soft") - 0.030, 0.03) - 0.008 * crease(wrap)
        d = smax(d, s.ax - 0.170 - 0.02 * noise(s.p * 10, 3), 0.02)
        low = 1.405 - drop + 0.35 * np.maximum(s.ax - 0.05, 0) * (s.y < 0.06) + 0.02 * noise(s.p * 12, 8)
        return smax(smax(d, low - s.z, 0.015), s.z - 1.560, 0.01)
    return Piece("shawl", (-0.22, -0.20, 1.24), (0.22, 0.25, 1.60), form, cloth_paint(colour, seed))


def collar(colour, high=1.555):
    def form(s):
        d = rod(s.p, (0, 0.030, 1.46), (0, 0.018, high), 0.074, 0.067)
        return smax(d, s.z - high, 0.006) - 0.002 * noise(s.p * 30, 3)
    return Piece("collar", (-0.10, -0.08, 1.42), (0.10, 0.13, 1.58), form, cloth_paint(colour, 2))


def flight_suit(colour, seed):
    strap, vest_white, steel = (0.80, 0.79, 0.75), (0.84, 0.83, 0.78), (0.50, 0.51, 0.52)
    orange = np.asarray(colour, float)

    def suit_marks(c, s, n):
        c = c * (1 - 0.35 * np.exp(-(s.x / 0.003) ** 2) * (s.y < 0) * (s.z < 1.5))[:, None]
        ribs = (s.ax > 0.24) * (s.ax < 0.40) * (s.z > 1.44)
        return c * (1 - 0.22 * ribs * (np.abs((s.ax * 62) % 1 - 0.5) < 0.16))[:, None]

    def leg_marks(c, s, n):
        pocket = (np.maximum(np.abs(s.y + 0.01) / 0.045, np.abs(s.z - 0.755) / 0.050)) * 1.0
        return over(c, orange * 0.55, (s.ax > 0.13) * band(pocket, 0.95, 1.03, 0.015))

    def harness(s):
        skin = s.skin("soft") - 0.030
        loops = smax(skin, np.abs(s.z - 0.655 - 0.16 * (s.ax - 0.089) - 0.25 * s.y) - 0.014, 0.003)
        down = smax(smax(skin - 0.002, np.abs(s.ax - 0.075 - 0.25 * np.clip(0.97 - s.z, 0, 0.3) * 0.15) - 0.012, 0.003), np.maximum(s.z - 0.99, 0.640 - s.z), 0.003)
        return np.minimum(loops, down) - leg_folds(s, seed, 0.004)

    shirt = top(orange, 0.95, 0.024, 0.700, 0.024, 0.0080, seed + 1, 1.52, marks=suit_marks)

    def flak(s):
        d = smin(s.skin("soft") - 0.036, ball(s.p, (0, 0.002, 1.33), (0.158, 0.140, 0.20)), 0.05)
        d = smin(d, shirt.form(s) - 0.008, 0.012)
        d = d - 0.0030 * np.abs(np.sin(s.z * math.pi / 0.021)) ** 0.6 * (s.z < 1.46)
        side = 0.138 + 0.10 * np.clip(1.33 - s.z, 0, 0.12) - 0.03 * np.exp(-((s.z - 1.40) / 0.05) ** 2)
        d = smax(d, s.ax - side, 0.010)
        d = smax(d, 1.170 - s.z, 0.008)
        scoop = np.hypot(s.x, (s.z - 1.560) * 0.95) - 0.078
        d = smax(d, np.where(s.y < 0.06, -scoop, -1).astype(np.float32), 0.010)
        return smax(d, s.z - 1.535, 0.01)

    def flak_paint(s, n):
        c = cloth_paint(vest_white, 4, 0.07)(s, n)
        c = c * (1 - 0.18 * (np.abs((s.z / 0.021) % 1 - 0.0) < 0.10) * (s.z < 1.46))[:, None]
        web = band(s.ax, 0.078, 0.102) * (n[:, 2] < 0.95)
        return over(c, (0.40, 0.41, 0.42), np.maximum(web, band(s.z, 1.180, 1.200)))

    def chest(s):
        d = block(s.p, (0.0, -0.172, 1.305), (0.066, 0.026, 0.080), 0.007)
        d = np.minimum(d, block(s.p, (-0.026, -0.200, 1.330), (0.020, 0.006, 0.026), 0.003))
        return np.minimum(d, block(s.p, (0.030, -0.200, 1.282), (0.017, 0.006, 0.030), 0.003))

    def chest_paint(s, n):
        c = np.broadcast_to(np.array([0.34, 0.37, 0.41]), s.p.shape).copy()
        c = over(c, (0.74, 0.74, 0.72), (s.y < -0.197) * ((np.abs(s.x + 0.026) < 0.019) * (np.abs(s.z - 1.330) < 0.025) + (np.abs(s.x - 0.030) < 0.016) * (np.abs(s.z - 1.282) < 0.029)))
        for x, z, r, colour_ in ((-0.033, 1.322, 0.0055, (0.65, 0.10, 0.08)), (-0.018, 1.322, 0.0055, (0.15, 0.25, 0.55)), (-0.026, 1.300, 0.008, (0.08, 0.08, 0.09)), (0.030, 1.278, 0.006, (0.08, 0.08, 0.09)), (0.030, 1.262, 0.006, (0.65, 0.10, 0.08)), (0.030, 1.246, 0.006, (0.08, 0.08, 0.09)),
                                 (0.030, 1.325, 0.011, (0.10, 0.10, 0.11)), (-0.028, 1.248, 0.011, (0.10, 0.10, 0.11))):
            c = over(c, colour_, (s.y < -0.19) * (np.hypot(s.x - x, s.z - z - 0.020) < r))
        return c

    def hose(s):
        d = rod(s.p, (0.040, -0.178, 1.215), (0.075, -0.176, 1.130), 0.011)
        d = np.minimum(d, rod(s.p, (0.075, -0.176, 1.130), (0.140, -0.120, 1.060), 0.011))
        d = np.minimum(d, rod(s.p, (0.140, -0.120, 1.060), (0.172, -0.030, 1.020), 0.011))
        return d - 0.0016 * np.sin((s.z + s.x * 0.6) * 520)

    def flares(s):
        lift = np.stack([s.x, s.y, s.z], -1)
        d = smax(s.skin("soft") - 0.034, np.abs(s.z - 0.400) - 0.030, 0.004)
        turn = np.arctan2(s.y - 0.012, s.x - 0.089)
        bars = smax(s.skin("soft") - 0.044, np.maximum(np.abs(s.z - 0.400) - 0.026, (np.abs((turn / (2 * math.pi) * 14) % 1 - 0.5) - 0.34) * 0.05), 0.003)
        return smax(np.minimum(d, bars), 0.01 - s.x, 0.005)

    def flares_paint(s, n):
        turn = np.arctan2(s.y - 0.012, s.x - 0.089)
        lit = np.abs((turn / (2 * math.pi) * 14) % 1 - 0.5) < 0.33
        return over(np.broadcast_to(np.array([0.09, 0.09, 0.10]), s.p.shape).copy(), (0.78, 0.78, 0.76), lit * (np.abs(s.z - 0.400) < 0.027))

    gloves = (0.50, 0.47, 0.42) if seed % 2 else (0.20, 0.20, 0.205)
    pieces = [hands(gloves, True, 0.030), boots((0.115, 0.11, 0.11), 0.345, wraps=strap if seed % 2 else None, bulk=0.015),
              trousers(orange, 0.026, 1.04, 0.315, 0.0085, seed, leg_marks), shirt, collar(orange * 0.95, 1.560)]
    pieces += [Piece("harness", (-0.24, -0.20, 0.60), (0.24, 0.20, 1.01), harness, cloth_paint(strap, 3, 0.06)), Piece("flak", (-0.20, -0.24, 1.15), (0.20, 0.26, 1.56), flak, flak_paint, "spine.003"),
               Piece("chest", (-0.08, -0.22, 1.20), (0.08, -0.13, 1.37), chest, chest_paint, "spine.003"), Piece("hose", (0.02, -0.20, 1.00), (0.20, 0.0, 1.23), hose, cloth_paint((0.13, 0.13, 0.14), 1)),
               belt((0.17, 0.165, 0.16), 1.005, 0.026, 0.046, steel, ((0.10, -0.125, 0.5), (-0.10, -0.125, -0.5), (0.0, 0.150, 0.0)))]
    if seed % 2 == 0:
        pieces.append(Piece("flares", (0.0, -0.11, 0.36), (0.19, 0.14, 0.44), flares, flares_paint, "shin.L"))
    return pieces


def armour(marks=None, tone=1.0):
    def paint(s, n):
        c = np.broadcast_to(np.multiply(WHITE, tone), s.p.shape) * (1 + 0.012 * fuzz(s.p, 20, 3)[:, None])
        return marks(c, s, n) if marks else c
    return paint


def trooper_body():
    def under(s):
        d = s.skin("soft") - 0.004
        return d - 0.0025 * crease(noise(np.stack([s.p[..., 0] * 36, s.p[..., 1] * 20, s.p[..., 2] * 40], -1), 2))

    def chest(s):
        d = smin(s.skin("smooth") - 0.026, ball(s.p, (0, -0.012, 1.330), (0.186, 0.156, 0.225)), 0.07)
        low = 1.225 + 0.9 * s.ax ** 2 * (s.y < 0.03) - 0.012 * (s.y >= 0.03)
        side = 0.172 - 0.020 * soft(s.z, 1.33, 1.47)
        d = smax(d, s.ax - side, 0.010)
        scoop = np.hypot(s.x, (s.z - 1.575) * 0.9) - 0.066
        d = smax(d, -scoop, 0.008)
        d = smax(d, np.maximum(low - s.z, s.z - 1.530), 0.010)
        back = block(s.p, (0, 0.180, 1.372), (0.072, 0.020, 0.068), 0.008)
        inner = block(s.p, (0, 0.204, 1.372), (0.058, 0.010, 0.054), 0.004)
        d = smax(smin(d, back, 0.008), -inner, 0.003)
        ring = np.abs(np.hypot(s.x - 0.024, s.z - 1.372) - 0.017) - 0.0045
        dots = smax(np.minimum(ring, np.maximum(np.abs(np.abs(s.x + 0.028) - 0.010) - 0.006, np.abs(s.z - 1.372) - 0.019)), np.abs(s.y - 0.192) - 0.010, 0.002)
        return np.minimum(d, dots)

    def straps(s):
        d = smin(s.skin("smooth") - 0.034, ball(s.p, (0, -0.012, 1.330), (0.194, 0.164, 0.233)), 0.07)
        d = d - 0.0035 * (np.abs(((s.y + s.z * 0.2) * 48) % 1 - 0.5) < 0.30)
        return smax(smax(d, np.abs(s.ax - 0.103) - 0.021, 0.004), np.maximum(np.abs(s.y - 0.035) - 0.072, np.abs(s.z - 1.520) - 0.035), 0.006)

    def belly(s):
        d = smin(s.skin("smooth") - 0.020, ball(s.p, (0, 0.004, 1.13), (0.148, 0.122, 0.26)), 0.05)
        d = smax(d, np.maximum(1.015 - s.z, s.z - 1.235), 0.006)
        for x, wide in ((-0.050, 0.030), (0.050, 0.022), (0.0, 0.0)):
            if wide:
                d = smin(d, block(s.p, (x, -0.124, 1.135), (wide, 0.014, 0.038), 0.005), 0.005)
        return d

    def belly_paint(c, s, n):
        front = s.y < -0.05
        for x, z, r, colour in [(0.050 + dx, 1.110 + 0.0165 * i, 0.0052, INK if (i + j) % 2 else (0.13, 0.20, 0.42)) for i in range(4) for j, dx in enumerate((-0.010, 0.010))]:
            c = over(c, colour, front * (np.hypot(s.x - x, s.z - z) < r))
        for i in range(4):
            c = over(c, (0.45, 0.46, 0.47), front * (np.abs(s.x + 0.058) < 0.014) * (np.abs(s.z - 1.110 - 0.0165 * i) < 0.0042))
            c = over(c, (0.13, 0.20, 0.42), front * (np.hypot(s.x + 0.033, s.z - 1.110 - 0.0165 * i) < 0.0050))
        return c

    def belt_(s):
        trunk = smin(s.skin("smooth") - 0.030, ball(s.p, (0, 0.0, 1.0), (0.160, 0.128, 0.30)), 0.03)
        d = smax(trunk, np.abs(s.z - 1.000) - 0.026, 0.004)
        turn = np.arctan2(s.x, -s.y)
        lump = smax(trunk - 0.012, np.maximum(np.abs(s.z - 1.000) - 0.022, (np.abs((turn / (2 * math.pi) * 16 + 0.5) % 1 - 0.5) - 0.40) * 0.055), 0.004)
        d = np.minimum(d, lump)
        return np.minimum(d, block(s.p, (0, -0.145, 0.990), (0.024, 0.010, 0.030), 0.004))

    def brief(s):
        p = np.stack([s.ax, s.y, s.z], -1)
        d = smin(s.skin("smooth") - 0.018, ball(s.p, (0, 0.010, 0.915), (0.118, 0.108, 0.095)), 0.04)
        leg = 0.825 + 1.05 * np.maximum(s.ax - 0.040, 0) * soft(-s.y, -0.06, 0.02) + 0.55 * np.maximum(s.ax - 0.04, 0) * soft(s.y, 0.0, 0.06)
        return smax(smax(d, (leg - s.z) * 0.72, 0.008), s.z - 0.985, 0.006)

    def can(s):
        d = rod(s.p, (-0.072, 0.168, 1.000), (0.072, 0.168, 1.000), 0.029)
        return smax(d, s.ax - 0.088, 0.004)

    def can_paint(c, s, n):
        c = over(c, GREY, band(s.ax, 0.046, 0.060))
        return over(c, GREY, (s.ax > 0.0865).astype(float))

    def sleeve(a, b, out, wide=0.0, edge=0.006, ridge=False):
        def form(s):
            r = round_arm(s)
            base = s.skin("smooth") - out
            if wide:
                t = np.clip((s.ax - a) / (b - a), 0, 1)
                base = smin(base, r - (wide[0] + (wide[1] - wide[0]) * t), 0.02)
            if ridge:
                base = smin(base, smax(np.abs(s.y - ARM[1]) - 0.010, r - (wide[0] + (wide[1] - wide[0]) * t) - 0.006, 0.003), 0.004)
            return smax(base, np.maximum(a - s.ax, s.ax - b), edge)
        return form

    def bell(s):
        p = np.stack([s.ax, s.y, s.z], -1)
        d = ball(p, (0.226, 0.066, 1.446), (0.106, 0.092, 0.100))
        d = smin(d, smax(round_arm(s) - 0.082, np.maximum(0.23 - s.ax, s.ax - 0.315), 0.01), 0.02)
        return smax(d, np.maximum(0.146 + 0.25 * np.maximum(1.44 - s.z, 0) - s.ax, s.ax - 0.318), 0.006)

    def thigh(s):
        slant = 0.800 + 0.45 * (s.ax - 0.06)
        t = np.clip((s.z - 0.585) / 0.24, 0, 1)
        cone = (np.hypot(s.ax - 0.090, s.y - 0.000) - (0.078 + 0.022 * t)) * 0.97
        d = smin(s.skin("smooth") - 0.012, cone, 0.02)
        ridge = smax(np.hypot(s.ax - 0.089, s.y + 0.02) - 0.098, np.abs(s.ax - 0.089) - 0.012, 0.004)
        d = smax(smax(d, np.maximum(0.585 - s.z, s.z - slant), 0.006), 0.006 - s.ax, 0.004)
        rim = smax(smax(cone - 0.005, np.abs(s.z - 0.603) - 0.016, 0.004), 0.006 - s.ax, 0.004)
        return np.minimum(d, rim)

    def shin(s):
        top_ = 0.470 + 0.035 * (s.x > 0) * soft(-s.y, 0.0, 0.05)
        t = np.clip((s.z - 0.145) / 0.33, 0, 1)
        cone = (np.hypot((s.ax - 0.089) * 1.05, s.y - 0.040 + 0.040 * t) - (0.056 + 0.020 * soft(t, 0.1, 0.75) + 0.006 * soft(t, 0.8, 1.0))) * 0.97
        d = smin(s.skin("smooth") - 0.012, cone, 0.02)
        seam = 0.004 * np.exp(-((s.ax - 0.089) / 0.004) ** 2) * (s.y < 0.03)
        d = smax(smax(d - seam, np.maximum(0.145 - s.z, s.z - top_), 0.006), 0.006 - s.ax, 0.004)
        knee = smax(block(s.p, (0.089, -0.100, 0.485), (0.046, 0.018, 0.030), 0.010), -(s.y + 0.14), 0.004)
        return np.minimum(d, knee)

    def palm(s):
        return block(np.stack([s.ax, s.y, s.z], -1), (0.795, 0.066, 1.470), (0.040, 0.034, 0.008), 0.005)

    def line_marks(c, s, n):
        return c * (1 - 0.30 * np.exp(-((s.y - 0.012) / 0.0022) ** 2) * (s.z < 1))[:, None]

    def arm_marks(c, s, n):
        return c * (1 - 0.28 * np.exp(-((s.z - ARM[2]) / 0.0022) ** 2))[:, None]

    low, high = TORSO
    legs = (np.array([-0.24, -0.16, 0.10]), np.array([0.24, 0.18, 0.92]))
    arm = (np.array([-0.90, -0.06, 1.30]), np.array([0.90, 0.20, 1.58]))
    return [Piece("under", WIDE[0], WIDE[1] + (0, 0, 0.02), under, cloth_paint(INK, 3)), hands(INK, True), Piece("chest", low, high, chest, armour(), "spine.003"), Piece("straps", low, high, straps, armour(tone=0.95), "spine.003"),
            Piece("belly", low, high, belly, armour(belly_paint), "spine.001"), Piece("belt", low, high, belt_, armour(tone=0.97), "hips"), Piece("brief", low, high, brief, armour(), "hips"), Piece("can", (-0.10, 0.12, 0.95), (0.10, 0.21, 1.05), can, armour(can_paint, 0.95), "hips"),
            Piece("bell", *arm, bell, armour(), "upper_arm"), Piece("bicep", *arm, sleeve(0.305, 0.410, 0.018, (0.064, 0.062)), armour(arm_marks), "upper_arm"), Piece("forearm", *arm, sleeve(0.505, 0.725, 0.018, (0.066, 0.046), ridge=True), armour(arm_marks), "forearm"),
            Piece("palm", *arm, palm, armour(), "hand"), Piece("thigh", *legs, thigh, armour(line_marks), "thigh"), Piece("shin", *legs, shin, armour(line_marks), "shin"), boots(WHITE, 0.150, (0.06, 0.06, 0.06), bulk=0.014)]


def inside(points, x, z):
    out = None
    for (ax, az), (bx, bz) in zip(points, points[1:] + points[:1]):
        long = math.hypot(bx - ax, bz - az)
        d = ((bx - ax) * (z - az) - (bz - az) * (x - ax)) / long
        out = d if out is None else np.minimum(out, d)
    return out


EYE = [(0.020, 0.057), (0.039, 0.039), (0.066, 0.025), (0.077, 0.026), (0.092, 0.057)]
TEAR = [(-0.0745, -0.016), (-0.0475, 0.001), (-0.0475, 0.020), (-0.0570, 0.036), (-0.0790, 0.006)]
SIDE_VENT = [(-0.048, 0.084), (0.007, 0.084), (0.000, 0.112), (-0.038, 0.112)]
BACK_VENT = [(0.036, 0.070), (0.095, 0.070), (0.083, 0.112), (0.036, 0.112)]


def helmet():
    low, high = np.array([-0.18, -0.22, 1.50]), np.array([0.18, 0.20, 1.90])
    place = PLACE + (0, 0.004, 0.004)
    blue, lens, steel = (0.06, 0.16, 0.50), (0.016, 0.018, 0.021), (0.34, 0.38, 0.42)

    def lip(x):
        return 0.002 - 0.043 * np.clip((x - 0.012) / 0.052, 0, 2)

    def frown(x, z):
        deep = 0.019 - 0.013 * np.clip(x / 0.066, 0, 1)
        return np.minimum(np.minimum(lip(x) - z, z - lip(x) + deep), 0.066 - x)

    def grille(x, z):
        steps = np.minimum(0.0250 - x, np.minimum(-0.090 - z, z + 0.115))
        for wide, top_, bottom in ((0.0185, -0.076, -0.120), (0.0125, -0.061, -0.130)):
            steps = np.maximum(steps, np.minimum(wide - x, np.minimum(top_ - z, z - bottom)))
        return steps

    def brow(y, z):
        return np.abs(z - 0.0765 + 0.009 * soft(-y, 0.05, 0.11)) - 0.0100

    def cups(x, z):
        return np.hypot((x - 0.056) / 1.25, z + 0.105) - 0.0165

    def floor(y):
        return -0.090 + 0.08 * np.maximum(y + 0.03, 0) - 0.056 * soft(-y, 0.036, 0.074)

    def strap(y, z):
        t = np.clip((0.010 - z) / 0.096, 0, 1)
        fall = np.maximum(np.abs(y - 0.018 - 0.016 * t) - 0.019 + 0.008 * np.sin(t * math.pi) ** 2 * (t < 0.999), z - 0.02)
        return np.minimum(np.hypot(y - 0.018, z - 0.036) - 0.031, fall)

    def split(s):
        p = (s.p - place).astype(np.float32)
        return np.abs(p[..., 0]), p[..., 1], p[..., 2]

    def form(s):
        x, y, z = split(s)
        p = np.stack([x, y, z], -1)
        front = y < 0
        around = (x / 0.113) ** 2.3 + (np.abs(y - 0.004) / (0.115 + 0.007 * soft(-z, -0.05, 0.02) * (y > 0))) ** 2.3
        up = np.clip((z - 0.056) / 0.101, 0, 3)
        dome = ((around + up ** 2.15) ** (1 / 2.3) - 1) * 0.113
        shell = smax(dome, np.where(front, 0.062 - z - 1.6 * np.maximum(y + 0.072, 0), -1).astype(np.float32), 0.005)
        ring = np.hypot((np.hypot(x / 0.121, y / 0.116) - 1) * 0.118, (z + 0.052) * 0.86) - 0.0275
        d = smin(shell, smax(ring, -0.030 - y, 0.020), 0.016)
        jaw = smin(rod(p, (0.1185, 0.004, -0.050), (0.104, -0.050, -0.058), 0.0290, 0.0290), rod(p, (0.104, -0.050, -0.058), (0.078, -0.088, -0.082), 0.0290, 0.0270), 0.012)
        face = smin(ball(p, (0, -0.026, 0.014), (0.106, 0.099, 0.090)), ball(p, (0, -0.058, -0.008), (0.090, 0.073, 0.050)), 0.030)
        face = smin(face, rod(p, (0, -0.104, 0.046), (0, -0.120, 0.006), 0.012, 0.015), 0.030)
        d = smin(d, smax(face, z - 0.066, 0.004), 0.022)
        d = smin(d, jaw, 0.014)
        snout = smin(ball(p, (0, -0.074, -0.050), (0.090, 0.077, 0.046)), ball(p, (0.049, -0.080, -0.100), (0.063, 0.057, 0.045)), 0.020)
        under_lip = lip(x) - 0.017 + 0.013 * np.clip(x / 0.066, 0, 1)
        d = smin(d, smax(snout, (z - under_lip) * 0.78, 0.007), 0.006)
        brim = np.interp(x, [0, 0.030, 0.055, 0.078, 0.100], [0.046, 0.033, 0.014, 0.010, 0.026])
        d = d + 0.0036 * np.exp(-((z - brim) / 0.0045) ** 2) * front * soft(x, 0.018, 0.034) * (1 - soft(x, 0.088, 0.100)) * (y < -0.05)
        d = d + 0.0085 * soft(inside(EYE, x, z), -0.001, 0.0035) * front * (y < -0.045)
        d = d + 0.0060 * soft(frown(x, z), -0.001, 0.0030) * front * (y < -0.05)
        rim = grille(x, z)
        d = d + (0.0035 * soft(rim, -0.010, -0.003) - 0.0075 * soft(rim, -0.002, 0.002)) * front * (y < -0.06)
        d = d + 0.0130 * (1 - soft(cups(x, z), -0.006, 0.002)) * front * (y < -0.06)
        d = np.minimum(d, smax(rod(p, (0.055, -0.090, -0.103), (0.056, -0.134, -0.106), 0.0115, 0.0115), -0.134 - y, 0.003))
        d = np.minimum(d, smax(smax(dome - 0.0060, brow(y, z), 0.002), y - 0.011, 0.003))
        base = np.minimum(shell, ring)
        d = np.minimum(d, smax(smax(base - 0.0060, strap(y, z), 0.005), 0.05 - x, 0.01))
        d = np.minimum(d, smax(block(p, (0.118, 0.018, 0.036), (0.010, 0.0185, 0.0115), 0.003), 0.05 - x, 0.01))
        return smax(d, floor(y) + 0.014 * np.exp(-(x / 0.014) ** 2) * (y < -0.07) - z, 0.006)

    def paint(s, n):
        x, y, z = split(s)
        front = (y < 0).astype(float)
        gloss = 0.94 + 0.10 * soft(n[:, 2], -0.2, 0.9)
        c = np.asarray(WHITE, float) * gloss[:, None]
        eye = inside(EYE, x, z)
        c = over(c, lens, front * (y < -0.045) * soft(eye, 0.0000, 0.0012) * (z < 0.064))
        c = over(c, (0.11, 0.13, 0.15), front * (y < -0.045) * soft(eye, 0.004, 0.009) * soft(z, 0.034, 0.052) * 0.6)
        mouth = front * (y < -0.05) * soft(frown(x, z), 0.0000, 0.0010)
        c = over(c, (0.045, 0.048, 0.055), mouth)
        c = over(c, (0.56, 0.60, 0.64), mouth * (np.abs((x / 0.0165 + 0.5) % 1 - 0.5) < 0.34) * soft(frown(x, z), 0.0008, 0.0018))
        vent = soft(grille(x, z), -0.0005, 0.0008) * front * (y < -0.06)
        c = over(c, (0.030, 0.031, 0.035), vent)
        c = over(c, (0.15, 0.155, 0.165), vent * (np.abs((x / 0.0066 + 0.5) % 1 - 0.5) < 0.17) * 0.8)
        c = c * (1 - 0.55 * front * (y < -0.06) * (1 - soft(cups(x, z), -0.007, -0.001)))[:, None]
        mic = np.hypot(x - 0.056, z + 0.106)
        c = over(c, (0.05, 0.05, 0.055), front * (y < -0.085) * (1 - soft(mic, 0.0118, 0.0128)))
        c = over(c, (0.50, 0.51, 0.52), front * (y < -0.120) * (1 - soft(mic, 0.0078, 0.0088)))
        along = np.interp(y, [-0.087, -0.060, -0.020, 0.003], [-0.060, -0.045, -0.038, -0.038])
        c = over(c, blue, (x > 0.07) * band(y, -0.086, 0.004) * (np.abs(z - along) < 0.0080) * (np.abs(((y + 0.35 * (z - along)) / 0.0130) % 1 - 0.5) < 0.27))
        tear = inside(TEAR, y, z)
        c = over(c, INK, (x > 0.06) * soft(tear, -0.0016, -0.0008))
        c = over(c, steel, (x > 0.06) * soft(tear, 0.0004, 0.0012) * (0.60 + 0.40 * (np.abs(((y - 0.45 * z) / 0.0066) % 1 - 0.5) < 0.30)))
        for shape, along_, where, lines in ((SIDE_VENT, y, x > 0.05, False), (BACK_VENT, x, y > 0.03, True)):
            hole = inside(shape, along_, z)
            c = over(c, INK, where * soft(hole, -0.0016, -0.0008))
            c = over(c, steel, where * soft(hole, 0.0004, 0.0012) * ((0.60 + 0.40 * (np.abs((along_ / 0.0075) % 1 - 0.5) < 0.30)) if lines else 1.0))
        c = over(c, (0.045, 0.046, 0.05), (1 - soft(brow(y, z), -0.0006, 0.0006)) * (y < 0.013))
        knob = np.maximum(np.abs(y - 0.018) / 0.0185, np.abs(z - 0.036) / 0.0115)
        c = over(c, np.multiply(steel, 0.72), (x > 0.06) * (1 - soft(knob, 0.98, 1.04)) * (0.70 + 0.30 * (np.abs(((y - 0.018) / 0.0074) % 1 - 0.5) < 0.30)))
        edge = smax(np.abs(strap(y, z) + 0.0008) - 0.0010, 0.07 - x, 0.001)
        c = c * (1 - 0.30 * (1 - soft(edge, -0.0004, 0.0012)))[:, None]
        return over(c, INK, (1 - soft(z - floor(y), 0.0055, 0.0075)) * (y > -0.072))

    def neck(s):
        return rod(s.p, (0, 0.030, 1.47), (0, 0.008, 1.64), 0.070, 0.078)

    return [Piece("neck", (-0.10, -0.09, 1.45), (0.10, 0.12, 1.68), neck, cloth_paint(INK, 3), "neck"), Piece("helmet", low, high, form, paint, "head")]
