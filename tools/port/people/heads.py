import numpy as np

from sculpt import Piece, ball, band, crease, fuzz, noise, rod, smax, smin, soft

PLACE = np.array([0.0, -0.016, 1.712])
LOW, HIGH = np.array([-0.17, -0.20, 1.44]), np.array([0.17, 0.19, 1.90])
PLAIN = dict(wide=1.0, jaw=1.0, chin=1.0, nose=1.0, brow=1.0, lips=1.0, cheek=1.0, old=0.0, woman=0.0, skin=(0.72, 0.50, 0.385), hair=(0.12, 0.08, 0.05), eyes=(0.20, 0.14, 0.09), style="short", beard=0.0, stubble=0.0, hat=None)


def over(base, colour, mask):
    return base * (1 - mask[..., None]) + np.asarray(colour) * mask[..., None]


def whiskers(p, k, skull):
    x, y, z = np.abs(p[..., 0]), p[..., 1], p[..., 2]
    a = np.arctan2(x, -(y - 0.004))
    size = k["beard"]
    top = -0.050 + 0.060 * soft(a, 0.45, 1.25)
    d = skull - (0.006 + 0.010 * size * soft(-z, 0.060, 0.115)) - 0.0025 * crease(noise(np.stack([a * 22, z * 26, 0 * x], -1), 3))
    d = smax(d, z - top, 0.006)
    d = smax(d, (-0.118 - 0.020 * size) - z, 0.012)
    d = smax(d, a - 1.45, 0.02)
    mouth = ball(p, (0, -0.088, -0.0595), (0.021, 0.030, 0.0085))
    return smax(d, -mouth, 0.004)


def hair_paint(k, seed=0):
    def paint(s, n):
        p = s.p - PLACE
        a = np.arctan2(p[:, 0], -p[:, 1])
        strands = noise(np.stack([a * 34, p[:, 2] * 22, p[:, 1] * 22], -1), 2 + seed) * 0.5 + noise(np.stack([a * 80, p[:, 2] * 30, p[:, 1] * 30], -1), 7 + seed) * 0.5
        base = np.asarray(k["hair"], float)
        shine = np.exp(-((n[:, 2] - 0.72) / 0.16) ** 2)
        return base * (1 + 0.42 * strands + 0.28 * shine)[:, None]
    return paint


def cloth_paint(colour, seed=0, rough=0.10):
    def paint(s, n):
        weave = 1 + rough * fuzz(s.p, 26, seed) + 0.05 * noise(s.p * 420, seed + 1)
        return np.asarray(colour, float) * weave[:, None]
    return paint


def crown(s, k):
    p = (s.p - PLACE).astype(np.float32)
    return p, s.skin("skull")


def cap(colour, trim):
    def make(k):
        def form(s):
            p, skull = crown(s, k)
            x, y, z = p[..., 0], p[..., 1], p[..., 2]
            edge = 0.046 - 0.10 * y
            d = smax(skull - 0.016 - 0.008 * soft(z, 0.06, 0.12) - 0.0018 * noise(p * 45, 4), edge - z, 0.008)
            brim = smax(np.abs(z - (0.050 + 0.10 * (y + 0.10))) - 0.0035, np.hypot(x / 1.0, (y + 0.065) / 1.05) - 0.072, 0.004)
            return np.minimum(d, smax(brim, y + 0.055, 0.004))
        def paint(s, n):
            p = s.p - PLACE
            c = cloth_paint(colour, 5)(s, n)
            return over(c, trim, band(p[:, 2] + 0.10 * p[:, 1], 0.040, 0.060))
        return [Piece("cap", LOW, HIGH, form, paint, "head", 0.0025)]
    return make


def liner(colour):
    def make(k):
        def form(s):
            p, skull = crown(s, k)
            x, y, z = p[..., 0], p[..., 1], p[..., 2]
            a = np.abs(np.arctan2(x, -(y - 0.004)))
            edge = 0.052 - 0.145 * soft(a, 0.72, 1.20)
            d = smax(skull - 0.013 - 0.003 * soft(np.abs(x), 0.06, 0.08), edge - z, 0.008)
            d = d + 0.0022 * np.exp(-((np.abs(x) - 0.022) / 0.0025) ** 2) * (z > 0.03)
            cups = ball(p * np.array([1, 1, 1]), (0, 0, 0), (1, 1, 1)) * 0 + ball(np.stack([np.abs(x), y, z], -1), (0.088, 0.012, -0.010), (0.015, 0.030, 0.036))
            strap = smax(np.abs(y + 0.018 + 0.25 * (z + 0.11)) - 0.008, skull - 0.005, 0.003)
            strap = smax(smax(strap, z + 0.03, 0.003), -0.119 - z, 0.003)
            return np.minimum(smin(d, cups, 0.008), strap)
        def paint(s, n):
            p = s.p - PLACE
            c = cloth_paint(colour, 5, 0.06)(s, n)
            c = over(c, np.multiply(colour, 0.55), np.exp(-((np.abs(p[:, 0]) - 0.022) / 0.002) ** 2) * (p[:, 2] > 0.03))
            return over(c, (0.10, 0.10, 0.11), (np.abs(p[:, 0]) > 0.097).astype(float) * (np.hypot(p[:, 1] - 0.012, p[:, 2] + 0.010) < 0.018))
        return [Piece("liner", LOW, HIGH, form, paint, "head", 0.0025)]
    return make


def scarf(colour, drape=0.0):
    def make(k):
        def form(s):
            p, skull = crown(s, k)
            x, y, z = p[..., 0], p[..., 1], p[..., 2]
            a = np.abs(np.arctan2(x, -(y - 0.004)))
            wrap = noise(np.stack([z * 42 + 0.9 * np.sin(a * 2 + 0.4) + y * 14, a * 1.5, 0 * x], -1), 8)
            edge = 0.055 - 0.25 * soft(a, 0.62, 1.10)
            d = smax(skull - 0.019 - 0.005 * crease(wrap), edge - z, 0.010)
            fall = rod(p, (0, 0.045, -0.02), (0, 0.055, -0.20), 0.085, 0.118 + 0.02 * drape) - 0.005 * crease(wrap)
            fall = smax(fall, -(y + 0.030 - 0.30 * np.clip(-0.13 - z, 0, 1)), 0.016)
            fall = smax(fall, z - 0.03, 0.03)
            low = ball(p, (0, 0.000, -0.158), (0.098, 0.098, 0.045)) - 0.006 * crease(wrap)
            return smin(smin(d, fall, 0.03), low, 0.02)
        return [Piece("scarf", LOW, HIGH, form, cloth_paint(colour, 6), "head", 0.0025)]
    return make
