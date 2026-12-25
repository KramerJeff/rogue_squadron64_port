import math
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
import kit
from kit import Kit, cached, fb, inset
PI = math.pi
K = 8


class Sheet:
    def __init__(s, base, seed, w=64, h=64, k=K, var=.06, grain=.05, streak=.05):
        s.k, s.w, s.h, s.r = k, w, h, np.random.default_rng(seed)
        W, H = int(w * k), int(h * k)
        s.a = np.ones((H, W, 3)) * np.array(base, float) / 255
        a, b, c = fb(H, W, 3, 3, seed, 4), fb(H, W, 24, 24, seed + 9, 3), fb(H, W, 14, 1, seed + 5, 3)
        s.dirt = (1 + var * (a - .5) * 2 + grain * (b - .5) * 2 - streak * np.clip(c - .55, 0, 1) * 3)[..., None]

    def q(s, *v):
        return [int(round(x * s.k)) for x in v]

    def rect(s, x0, y0, x1, y1, c):
        a, b, d, e = s.q(x0, y0, x1, y1)
        s.a[max(b, 0):e, max(a, 0):d] = np.array(c, float) / 255

    def mul(s, x0, y0, x1, y1, m):
        a, b, d, e = s.q(x0, y0, x1, y1)
        s.a[max(b, 0):e, max(a, 0):d] *= m

    def plate(s, x0, y0, x1, y1, c=None, e=.35, hi=1.28, lo=.55):
        if c is not None:
            s.rect(x0, y0, x1, y1, c)
        s.mul(x0, y0, x1, y0 + e, hi)
        s.mul(x0, y0, x0 + e, y1, hi ** .6)
        s.mul(x0, y1 - e, x1, y1, lo)
        s.mul(x1 - e, y0, x1, y1, lo ** .7)

    def grad(s, x0, y0, x1, y1, a, b):
        l, t, r, u = s.q(x0, y0, x1, y1)
        s.a[t:u, l:r] *= np.linspace(a, b, max(u - t, 1))[:, None, None]

    def pipe(s, x0, x1, y0, y1, c, up=True):
        l, t, r, u = s.q(x0, y0, x1, y1)
        n = (r - l) if up else (u - t)
        g = .35 + .9 * np.sin(np.linspace(.25, PI - .1, n)) ** 1.2
        s.a[t:u, l:r] = np.array(c, float) / 255 * (g[None, :, None] if up else g[:, None, None])

    def wins(s, x0, y0, x1, y1, cols, lit=.6, step=1.9, back=(10, 9, 8), rows=1):
        s.rect(x0, y0, x1, y1, back)
        h = (y1 - y0) / rows
        for j in range(rows):
            x = x0 + .4
            while x < x1 - .6:
                w = step * s.r.uniform(.6, 1.5)
                e = min(x + w, x1 - .3)
                y = y0 + j * h
                if s.r.random() < lit:
                    c = np.array(cols[s.r.integers(len(cols))]) * s.r.uniform(.6, 1)
                    s.rect(x, y + h * .22, e, y + h * .82, c)
                    s.rect(x, y + h * .22, e, y + h * .34, c * .7)
                else:
                    s.rect(x, y + h * .22, e, y + h * .82, (26, 26, 26))
                x = e + .35

    def rivets(s, x0, y0, x1, y1, step, m=.6):
        n = max(1, int(round(max(x1 - x0, y1 - y0) / step)))
        for i in range(n + 1):
            x, y = x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n
            s.mul(x - .15, y - .15, x + .15, y + .15, m)

    def poly(s, pts, c):
        im = Image.new("L", (s.a.shape[1], s.a.shape[0]))
        ImageDraw.Draw(im).polygon([(x * s.k, y * s.k) for x, y in pts], fill=255)
        m = np.asarray(im.filter(ImageFilter.GaussianBlur(.7)), float)[..., None] / 255
        s.a = s.a * (1 - m) + (np.array(c, float) / 255 if isinstance(c, tuple) else s.a * c) * m

    def out(s, tint=(1, 1, 1)):
        a = np.clip(s.a * s.dirt, 0, 1)
        k = np.clip((a.mean(2, keepdims=True) - .52) / .12, 0, 1)
        a = a * (k * (.5 + .5 * np.array(tint)) + (1 - k) * np.array(tint))
        return (np.dstack([a, np.ones(a.shape[:2]) * .6]) * 255).astype(np.uint8)


WARM = [(240, 232, 170), (226, 214, 150), (250, 244, 200)]
PALE = [(214, 230, 206), (236, 242, 226), (170, 190, 170)]
GREEN = [(168, 206, 160), (214, 236, 190), (92, 132, 96)]
ROSE = [(226, 204, 196), (190, 164, 158), (240, 226, 216)]
WHITE = [(252, 250, 236), (236, 230, 206), (220, 208, 176)]


@cached
def t_tb9(v=20):
    t = Sheet((44, 30, 25), 901)
    t.rect(0, 0, 64, 4, (30, 24, 22)); t.plate(0, 1, 64, 2.4, (54, 42, 38)); t.rect(0, 4, 64, 4.6, (14, 10, 9))
    for x in (10, 31.5, 52.5):
        t.rect(x - 1.3, 5.2, x + 1.3, 8.6, (12, 9, 8)); t.plate(x - .8, 5.6, x + .8, 7.4, (40, 30, 27))
    t.plate(0, 10.6, 64, 18, (50, 29, 22))
    for x in (2.2, 60.2):
        t.rect(x, 11.8, x + 1.7, 26, (10, 7, 6))
    for x in range(8, 64, 12):
        t.mul(x, 10.6, x + .3, 18, .6)
    t.rect(0, 18, 64, 19.4, (16, 12, 12)); t.plate(0, 19.4, 64, 27, (55, 47, 47))
    for x in range(8, 64, 16):
        t.mul(x, 19.4, x + .3, 27, .65)
    t.rect(0, 27, 64, 32, (9, 7, 7)); t.wins(15, 28.6, 48, 31.4, ROSE, .75, 2.2)
    t.plate(0, 32, 64, 34.6, (112, 98, 98)); t.rect(0, 34.6, 64, 37, (38, 31, 32)); t.plate(0, 37, 64, 41.4, (52, 43, 45)); t.rect(25, 37.4, 37, 41, (24, 19, 19))
    t.rect(0, 41.4, 64, 42, (22, 17, 18)); t.plate(0, 42, 64, 48.4, (76, 65, 68)); t.rect(6, 44.4, 14, 45.4, (46, 38, 40)); t.rect(0, 48.4, 64, 50, (15, 11, 11))
    t.rect(0, 50, 64, 64, (28, 22, 23))
    for i in range(7):
        x = i * 9.7 + 1.2
        t.plate(x - 1.4, 50, x + 1.4, 63, (74, 62, 65)); t.plate(x + 2, 51.6, x + 7.6, 61.8, (38, 31, 32))
    t.rect(0, 63, 64, 64, (12, 9, 9))
    return t.out((0.84, 0.76, 0.7))


@cached
def t_tb3(v=20):
    t = Sheet((66, 53, 46), 301)
    t.plate(0, 0, 64, 3.6, (128, 114, 98)); t.rect(0, 3.6, 64, 9.6, (9, 8, 7)); t.wins(18, 6.6, 54, 9, WARM + PALE, .72, 2.1)
    for x0, x1 in ((0, 12.6), (24.4, 38.6), (50.4, 64)):
        t.plate(x0, 10, x1, 56, (72, 58, 50), .5, 1.55)
        t.mul(x0 + 1.4, 25, x1 - 1.4, 25.4, .62); t.mul(x0 + 1.4, 40, x1 - 1.4, 40.4, .62); t.rivets(x0 + 1.6, 12.4, x1 - 1.6, 12.4, 2.6); t.grad(x0, 44, x1, 56, 1, .55)
    for x0 in (12.6, 38.6):
        t.rect(x0, 9.6, x0 + 11.8, 58, (13, 11, 10)); t.plate(x0 + 1.4, 12, x0 + 10.4, 55, (27, 22, 19)); t.rect(x0 + 3.8, 20, x0 + 8, 48, (8, 7, 6))
        for y in (22.4, 25.2, 28, 34.4, 37.2, 40, 42.8):
            c = PALE[t.r.integers(3)] if t.r.random() < .8 else (40, 40, 36)
            t.rect(x0 + 4.9, y, x0 + 6.9, y + 1.5, np.array(c) * .85)
    t.rect(0, 56, 64, 64, (12, 10, 9)); t.wins(0, 60.2, 64, 62.8, ROSE, .6, 2.4)
    return t.out((0.86, 0.74, 0.6))


@cached
def t_plain(v=20):
    t = Sheet((72, 58, 50), 302)
    t.plate(0, 0, 64, 3.6, (128, 114, 98)); t.rect(0, 3.6, 64, 9.6, (9, 8, 7)); t.wins(6, 6.6, 58, 9, WARM + PALE, .72, 2.1)
    for x0, x1 in ((0, 32), (32, 64)):
        t.plate(x0, 10, x1, 56, (72, 58, 50), .4, 1.4)
    for y in (25, 40):
        t.mul(1, y, 63, y + .4, .62)
    t.grad(0, 44, 64, 56, 1, .55); t.rect(0, 56, 64, 64, (12, 10, 9)); t.wins(0, 60.2, 64, 62.8, ROSE, .6, 2.4)
    return t.out((0.86, 0.7, 0.54))


@cached
def t_tb5(v=20):
    t = Sheet((36, 39, 46), 501)
    t.rect(0, 0, 64, 1, (14, 13, 14)); t.plate(0, 1, 64, 2.6, (30, 30, 34)); t.plate(0, 3.4, 64, 28.4, (30, 35, 44), .4, 1.35)
    for x, y0, y1 in ((9, 3.4, 28.4), (25, 3.4, 16), (25, 16, 28.4), (43, 3.4, 28.4), (56, 3.4, 16)):
        t.mul(x, y0, x + .35, y1, .55); t.mul(x + .35, y0, x + .7, y1, 1.2)
    t.mul(9, 16, 43, 16.35, .6); t.plate(19, 13.4, 23, 16, (62, 48, 42))
    t.plate(0, 28.6, 64, 31, (76, 58, 50)); t.plate(0, 31, 64, 34.4, (34, 36, 44)); t.rect(0, 34.4, 64, 41, (10, 9, 9)); t.wins(0, 36.4, 64, 39.8, PALE, .72, 2.5)
    t.plate(0, 41, 64, 64, (57, 43, 37), .45, 1.45)
    for x in (12, 30, 47):
        t.mul(x, 41, x + .35, 64, .58)
    t.mul(0, 53, 64, 53.3, .7)
    return t.out((0.86, 0.78, 0.68))


@cached
def t_tb8(v=30):
    t = Sheet((104, 93, 82), 801)
    t.rect(0, 0, 64, 5, (15, 12, 9)); t.plate(0, 3, 64, 4.6, (96, 88, 78))
    for x0, x1 in ((-2, 9), (24, 40), (55, 66)):
        t.plate(max(x0, 0), .8, min(x1, 64), 4.6, (44, 37, 30))
    for x0, x1 in ((0, 28.6), (35.8, 64)):
        t.plate(x0, 5, x1, 25, (104, 92, 81), .5, 1.3); t.plate(x0, 28.8, x1, 56, (108, 95, 82), .5, 1.3); t.grad(x0, 42, x1, 56, 1, .35); t.grad(x0, 5, x1, 25, 1, .82)
        for x in (x0 + 9.5, x0 + 19):
            t.mul(x, 5, x + .35, 25, .72); t.mul(x, 28.8, x + .35, 56, .72)
        t.rivets(x0 + 1.6, 6.8, x1 - 1.6, 6.8, 2.7, .7)
    t.rect(0, 25, 64, 28.8, (12, 10, 8)); t.wins(0, 25.8, 28.4, 28, WARM, .66, 2.6); t.wins(36, 25.8, 64, 28, WARM, .66, 2.6)
    t.rect(28.6, 5, 35.8, 56, (30, 25, 20)); t.plate(26.6, 5, 37.6, 9, (70, 62, 54)); t.plate(28, 9, 36.4, 16.6, (92, 82, 72)); t.rect(30, 10.4, 34.4, 12.4, (36, 30, 25)); t.pipe(30.2, 34.2, 17, 54, (92, 82, 72))
    t.rect(0, 56, 64, 64, (12, 10, 8)); t.wins(1, 58.2, 63, 60.8, WARM, .55, 4.6)
    return t.out((0.9, 0.7, 0.53))


@cached
def t_tb11(v=20):
    t = Sheet((62, 53, 44), 1101)
    t.plate(13, 0, 50.6, 7, (76, 62, 54))
    for y in (7, 12.4, 18):
        t.rect(13, y, 50.6, y + 4, (10, 9, 9)); t.wins(13.4, y + .8, 50.2, y + 3.4, ROSE, .28, 2.6); t.plate(13, y + 4, 50.6, y + 5.6, (116, 104, 92))
    t.plate(13, 23.6, 50.6, 45.6, (64, 55, 46)); t.rect(20.4, 27, 43.6, 45.6, (20, 17, 14)); t.plate(22, 29, 42, 45.6, (58, 49, 41)); t.rect(23, 30.2, 41, 33.6, (10, 9, 8)); t.wins(27, 30.6, 38, 33.2, ROSE, .8, 2.4); t.mul(22, 39, 42, 39.4, .6)
    t.rect(13, 45.6, 50.6, 48.8, (10, 9, 9)); t.wins(13.4, 46, 50.2, 48.4, ROSE, .5, 2.6); t.plate(13, 48.8, 50.6, 64, (70, 58, 50)); t.mul(26, 48.8, 26.4, 64, .6); t.mul(38, 48.8, 38.4, 64, .6)
    for x0, x1, f in ((0, 10, 0), (54, 64, 1)):
        t.rect(x0, 0, x1, 64, (44, 38, 32)); t.plate(x0, 5, x1, 21.6, (33, 37, 46)); t.rect(x0, 21.6, x1, 24, (18, 15, 13))
        P = [(0, 27), (4.6, 29), (8.6, 63), (0, 63)]
        t.poly([(x if not f else 64 - x, y) for x, y in P], (72, 63, 53)); t.poly([(x * .7 if not f else 64 - x * .7, y + 3 - (y > 50) * 5) for x, y in P], (52, 45, 38))
    t.pipe(10, 13, 0, 64, (74, 68, 60)); t.pipe(50.6, 54, 0, 64, (74, 68, 60))
    for x in (9.6, 50.2):
        for y in (22, 45):
            t.plate(x, y, x + 4, y + 2.4, (70, 62, 54))
    return t.out((0.8, 0.72, 0.58))


@cached
def t_tb2(v=30):
    t = Sheet((82, 62, 58), 201)
    t.rect(0, 0, 64, 1.4, (24, 17, 16)); t.plate(0, 1.4, 64, 10, (84, 66, 62)); t.rect(0, 10, 64, 14.2, (13, 11, 11)); t.wins(0, 10.8, 22, 13.4, GREEN[2:] + ROSE[1:2], .5, 2.8); t.wins(43, 10.8, 64, 13.4, GREEN[2:] + ROSE[1:2], .5, 2.8)
    t.plate(0, 14.2, 64, 45, (92, 71, 65)); t.grad(0, 14.2, 64, 45, .86, 1.1); t.mul(0, 27, 64, 27.4, .72); t.mul(0, 38, 64, 38.4, .72)
    P = [(22.6, 1.4), (43, 1.4), (43, 25), (45.4, 30), (55.4, 45), (10, 45), (20.2, 30), (22.6, 25)]
    t.poly([(x + (1.1 if x > 32 else -1.1), y) for x, y in P], (126, 104, 96)); t.poly(P, (47, 32, 29)); t.poly([(24.4, 3), (41.2, 3), (41.2, 25.6), (52, 43.6), (13.4, 43.6), (24.4, 25.6)], (56, 39, 35))
    t.rect(28.6, 8.6, 35.6, 15, (18, 13, 12)); t.rect(30.6, 10.9, 33.6, 12.7, (206, 214, 172)); t.mul(24.4, 25, 41.2, 25.4, .55)
    for y in (31, 37):
        t.mul(20, y, 45, y + .3, .7)
    t.rect(0, 45, 64, 49.8, (13, 11, 10)); t.wins(0, 46.2, 64, 48.8, GREEN[:2] + WARM, .55, 3)
    t.plate(0, 49.8, 64, 53, (106, 80, 74)); t.rect(0, 53, 64, 54.2, (40, 26, 24)); t.plate(0, 54.2, 64, 59.6, (74, 52, 48)); t.rect(0, 59.6, 64, 60.6, (32, 21, 19)); t.plate(0, 60.6, 64, 64, (56, 40, 37))
    return t.out((0.8, 0.62, 0.48))


@cached
def t_tb10(v=31):
    t = Sheet((98, 84, 84), 1001)
    for y0, y1 in ((0, 14.8), (22.8, 40.8), (48.6, 64)):
        for x0, x1 in ((0, 22.8), (40.2, 64)):
            t.plate(x0, y0, x1, y1, (104, 90, 90), .45, 1.3); t.mul(x0 + 8, y0, x0 + 8.35, y1, .7)
    for y in (14.8, 40.8):
        t.plate(0, y, 64, y + 7.9, (42, 31, 29)); t.mul(0, y, 64, y + 1, .4)
    t.rect(22.8, 0, 40.2, 64, (40, 31, 30))
    for y0, y1 in ((1.4, 14), (50, 62.6)):
        for i in range(8):
            t.plate(24 + i * 2, y0, 25.1 + i * 2, y1, (72, 60, 58), .2)
    t.plate(23.4, 23.4, 39.6, 40.2, (54, 42, 40)); t.rect(29.6, 30.6, 33, 34, (22, 16, 15))
    for y in (15, 41.4):
        t.wins(23.4, y, 39.6, y + 7, PALE + ROSE, .62, 2, rows=2)
    for x in (15, 46):
        t.pipe(x, x + 3.6, 0, 64, (150, 132, 132))
        for y in (8, 31, 56):
            t.plate(x - .6, y, x + 4.2, y + 2, (92, 78, 78))
    t.grad(0, 56, 64, 64, 1, .45); t.grad(0, 0, 64, 4, .6, 1)
    return t.out((0.92, 0.72, 0.58))


def row(t, y0, y1):
    for x0, n in ((2.2, 4), (24.6, 5), (50.2, 4)):
        for i in range(n):
            x = x0 + i * 2.9
            t.rect(x, y0, x + 1.7, y1, np.array((226, 200, 176)) * (.72, 1, .86, .94, .78)[i])


@cached
def t_eave(v=2):
    t = Sheet((40, 31, 30), 611, 64, 12)
    t.plate(0, 0, 64, 1.6, (84, 72, 68)); t.rect(0, 1.6, 64, 10.4, (16, 12, 12)); row(t, 2.6, 9.4); t.plate(0, 10.4, 64, 12, (84, 72, 68))
    for x in (16.6, 41.4):
        t.pipe(x, x + 5, 0, 12, (92, 82, 80))
    return t.out((.84, .66, .52))


@cached
def t_tb6(v=40):
    t = Sheet((60, 45, 43), 601)
    t.plate(0, 0, 64, 2.4, (120, 102, 98)); t.rect(0, 2.4, 64, 4.4, (22, 16, 15))
    for x0, x1 in ((0, 15.6), (22.8, 40.4), (47.6, 64)):
        t.plate(x0, 5, x1, 26, (57, 41, 39)); t.plate(x0, 26.6, x1, 38, (76, 60, 58)); t.plate(x0, 38.6, x1, 50, (60, 45, 43)); t.mul(x0 + 1.6, 15, x1 - 1.6, 15.4, .6)
        for i in range(int((x1 - x0 - 4) / 1.7)):
            if t.r.random() < .5:
                t.rect(x0 + 2 + i * 1.7, 17.4, x0 + 3 + i * 1.7, 18.2, (34, 25, 23))
    t.plate(0, 50.4, 64, 54, (22, 16, 15)); t.plate(0, 54, 64, 60.4, (64, 54, 54)); t.rect(0, 60.4, 64, 64, (12, 9, 9)); row(t, 61, 63.2)
    for x in (16.6, 41.4):
        t.rect(x - 1.2, 4, x + 6.4, 60, (16, 12, 11)); t.pipe(x, x + 5, 5.4, 64, (92, 82, 80)); t.rect(x + 1.9, 10, x + 3.1, 54, (30, 25, 25))
        for y in (3, 57):
            t.plate(x - .8, y, x + 6, y + 3, (92, 80, 78))
    return t.out((0.84, 0.66, 0.52))


@cached
def t_roof(v=20):
    t = Sheet((48, 43, 39), 911)
    t.plate(0, 0, 64, 64, (48, 43, 39), 1)
    t.rect(2.2, 2.2, 61.8, 61.8, (22, 19, 17)); t.plate(2.8, 2.8, 61.2, 61.2, (50, 45, 40))
    for x, y in ((0, 0), (1, 0), (0, 1), (1, 1)):
        f = lambda a, b: (min(abs(a - 64 * x), abs(b - 64 * x)), max(abs(a - 64 * x), abs(b - 64 * x)))
        g = lambda a, b: (min(abs(a - 64 * y), abs(b - 64 * y)), max(abs(a - 64 * y), abs(b - 64 * y)))
        for (a, b), (c, d) in ((f(0, 24), g(0, 2.6)), (f(0, 2.6), g(0, 24))):
            t.plate(a, c, b, d, (104, 97, 84))
    for x0, y0, x1, y1 in ((8, 8, 30, 26), (34, 8, 56, 26), (8, 38, 26, 56), (38, 38, 56, 56), (28, 30, 36, 58)):
        t.plate(x0, y0, x1, y1, (54, 48, 43), .3, 1.15, .7)
    t.plate(24, 24, 40, 40, (60, 53, 47)); t.rect(27, 27, 37, 37, (34, 30, 27))
    for i in range(5):
        t.plate(27.6, 27.6 + i * 1.9, 36.4, 28.8 + i * 1.9, (60, 54, 48), .2)
    return t.out((0.88, 0.82, 0.78))


def polar(n=640):
    y, x = (np.mgrid[:n, :n] + .5) / n * 2 - 1
    return x, y


def hexd(x, y, n=6, ph=0.):
    a = np.arctan2(y, x) - ph
    s = 2 * PI / n
    b = (a % s) - s / 2
    return np.hypot(x, y) * np.cos(b) / math.cos(s / 2), b / (s / 2), np.floor((a % (2 * PI)) / s).astype(int)


@cached
def t_hexroof(kind, v=40):
    n = 640
    x, y = polar(n)
    d, e, k = hexd(x, y)
    r = np.random.default_rng(kind)
    c = np.ones((n, n, 3))
    C = lambda *q: np.array(q, float) / 255
    ln = lambda m, q: c.__setitem__(m, q)
    if kind == 6:
        c *= C(84, 63, 59); c *= (1 + .1 * np.sin(d * 34))[..., None]
        ln((d > .60) & (d < .72), C(14, 12, 11)); j = np.floor((e + 1) * 7).astype(int); f = ((e + 1) * 7) % 1; L = r.random((6, 15)) < .6
        ln((d > .63) & (d < .685) & (f > .15) & (f < .85) & L[k, np.clip(j, 0, 14)], C(214, 236, 190)); ln((d > .72) & (d < .74), C(120, 96, 90)); ln((d > .58) & (d < .60), C(120, 96, 90))
        ln((d > .30) & (d < .58) & (np.abs(e) < .05), C(44, 31, 29)); ln((d > .28) & (d < .30), C(40, 28, 26)); m = np.hypot(x, y); ln((m > .11) & (m < .15) & (np.abs(np.sin(np.arctan2(y, x) * 3)) > .8), C(222, 240, 206)); ln(m < .05, C(120, 96, 90))
        ln(d > .97, C(48, 35, 33))
    elif kind == 7:
        c *= C(96, 82, 82); ln((d > .55) & (np.abs(e) < .42), C(58, 48, 47)); ln((d > .58) & (d < .97) & (np.abs(e) < .36) & ((e * 11) % 1 < .5), C(34, 27, 26)); ln((d > .55) & (np.abs(e) > .94), C(140, 122, 122))
        ln((d > .47) & (d < .55), C(168, 152, 152)); ln(d < .47, C(126, 110, 112)); ln((d > .30) & (d < .34), C(96, 80, 82)); ln((d < .34) & (np.abs(e) < .06), C(96, 80, 82)); ln((d < .15), C(98, 80, 82)); ln(d < .10, C(146, 128, 130)); ln(d < .04, C(80, 66, 67))
    else:
        c *= C(40, 31, 31); ln((d > .52) & (np.abs(np.abs(e) - .5) > .08) & (d < .93), C(66, 54, 54)); ln((d > .60) & (d < .84) & (np.abs(np.abs(e) - .5) > .16) & (np.abs(e) < .9), C(34, 27, 27))
        ln((d > .50) & (np.abs(np.abs(e) - .5) < .075), C(112, 98, 97)); ln((d > .52) & (np.abs(np.abs(e) - .5) < .02), C(50, 42, 42)); ln((d > .46) & (d < .52), C(108, 94, 92)); ln(d < .46, C(62, 42, 39)); ln((d > .28) & (d < .30), C(42, 28, 26)); ln((d < .28) & (np.abs(e) < .04), C(42, 28, 26))
        ln(d > .95, C(20, 15, 15))
    c *= np.array({6: (.60, .60, .62), 7: (.84, .82, .84), 8: (.74, .72, .74)}[kind])
    g = fb(n, n, 6, 6, kind, 4)[..., None]
    return (np.dstack([np.clip(c * (.9 + .2 * g), 0, 1), np.full((n, n), .6)]) * 255).astype(np.uint8)


def crest(n):
    x, y = polar(n)
    r = np.hypot(x, y)
    a = np.arctan2(y, x)
    s = PI / 3
    b = (a % s) - s / 2
    w = r * np.abs(np.sin(b))
    ring = (r > .90) & (r < 1)
    q = np.abs(b) / (s / 2)
    star = .37 / (np.cos(b) * 1.0) * (1 + .85 * np.clip(q - .30, 0, 1) ** 1.0)
    tooth = (r < .82) & (r > star)
    core = (r > .80) & (r < .92) & (q > .82)
    return np.asarray(Image.fromarray(((ring | tooth | core) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(n / 90)), float) / 255


@cached
def t_tank(imp, rows, v=30):
    w, h = 64, 64
    t = Sheet((54, 43, 39), 180 + imp, w * 3, h * rows, 5, .07, .05, .10)
    W = w * 3
    for j in range(rows):
        o = j * h
        for i in range(3):
            c = np.array((54, 43, 39)) * t.r.uniform(.94, 1.06)
            t.plate(i * w, o + 1.5, i * w + w, o + 28, c, .5, 1.22, .62); t.plate(i * w + (w / 2 if 0 else 0), o + 28, i * w + w, o + 54.4, c * t.r.uniform(.95, 1.04), .5, 1.22, .62)
            t.rivets(i * w + 3, o + 3.6, i * w + w - 3, o + 3.6, 4.2, .7)
        t.rect(0, o, W, o + 1.5, (28, 25, 22))
        t.rect(0, o + 54.4, W, o + 56, (17, 16, 14))
        if imp:
            t.plate(0, o + 56, W, o + 64, (58, 47, 41), .5, 1.25)
        else:
            t.plate(0, o + 56, W, o + 64, (46, 42, 70), .5, 1.3)
        for i in range(0, W, 16):
            t.mul(i, o + 56, i + .5, o + 64, .7)
        if imp:
            rx = 13.2
            ry = rx * (.68 if rows == 1 else .62)
            for i in range(3):
                a, b, c, d = t.q(i * w + w / 2 - rx, o + 26 - ry, i * w + w / 2 + rx, o + 26 + ry)
                m = np.asarray(Image.fromarray((crest(400) * 255).astype(np.uint8)).resize((c - a, d - b), 1), float)[..., None] / 255
                t.a[b:d, a:c] = t.a[b:d, a:c] * (1 - m) + np.array((172, 162, 166)) / 255 * m
    return t.out()


@cached
def t_shoulder(v=7):
    t = Sheet((54, 43, 39), 188, 192, 64, 5, .07, .05, .1)
    for i in range(6):
        t.plate(i * 32, 0, i * 32 + 32, 64, np.array((54, 43, 39)) * t.r.uniform(.95, 1.05), .5, 1.2, .62)
    t.mul(0, 40, 192, 40.6, .68)
    return t.out()


@cached
def t_cap(v=7):
    n = 384
    x, y = polar(n)
    r = np.hypot(x, y)
    a = np.arctan2(y, x)
    c = np.ones((n, n, 3)) * np.array((54, 43, 39)) / 255 * (.92 + .16 * fb(n, n, 6, 6, 77, 4))[..., None]
    c[(r > .93)] *= 1.25
    c[(np.abs(r - .62) < .012) | ((r > .3) & (np.abs(np.sin(a * 3)) * r < .012))] *= .55
    c[(r < .3)] *= .8
    c[(r < .3) & (r > .27)] *= 1.6
    c[(np.abs(r - .78) < .015) & (np.sin(a * 24) > .6)] *= .55
    return (np.dstack([np.clip(c, 0, 1), np.full((n, n), .6)]) * 255).astype(np.uint8)


@cached
def t_top(v=30):
    t = Sheet((62, 51, 47), 2001, 64, 64)
    t.rect(0, 0, 64, 5, (34, 27, 25)); t.plate(0, 5, 64, 14, (44, 35, 32)); t.rect(11, 6.4, 38, 12.6, (28, 22, 20)); t.plate(0, 14, 64, 21, (70, 58, 54))
    for i in range(4):
        t.plate(i * 16, 21, i * 16 + 16, 38, np.array((68, 56, 52)) * t.r.uniform(.92, 1.06))
    t.rect(0, 38, 64, 53, (14, 11, 9)); t.wins(0, 39.6, 64, 45.4, WHITE, .88, 3.4); t.wins(0, 46, 64, 51.8, WHITE, .72, 3.8)
    t.plate(0, 53, 64, 57, (92, 78, 70)); t.plate(0, 57, 64, 64, (54, 44, 41))
    return t.out((0.74, 0.7, 0.74))


@cached
def t_bot(v=30):
    t = Sheet((62, 53, 55), 2401, 64, 64)
    for x0, x1, k in ((0, 4, .8), (4, 20, 1), (20, 24, .8), (24, 43, 1), (43, 48.6, .8), (48.6, 64, 1)):
        t.plate(x0, 0, x1, 38.6, np.array((64, 55, 57)) * k, .4)
        if x1 - x0 > 9:
            t.mul(x0 + 1.4, 14, x1 - 1.4, 14.4, .6); t.mul(x0 + 1.4, 26, x1 - 1.4, 26.4, .6)
    t.plate(0, 38.6, 64, 47, (96, 82, 82)); t.rect(4, 47.4, 60, 55, (15, 12, 12)); t.wins(6, 48.4, 57, 54, WHITE, .86, 2.8); t.plate(0, 55, 64, 64, (52, 45, 46))
    return t.out((0.74, 0.7, 0.74))


@cached
def t_side(v=31):
    t = Sheet((92, 80, 76), 2501, 256, 64, 5)
    for j, y in enumerate((3, 32)):
        x = 0
        while x < 256:
            w = min(t.r.choice((16, 24, 32)), 256 - x)
            t.plate(x, y, x + w, (32, 57)[j], np.array((92, 79, 75)) * t.r.uniform(.86, 1.08), .5, 1.2, .62)
            x += w
    t.rect(0, 0, 256, 3, (30, 26, 25)); t.plate(0, 1, 256, 2.4, (118, 106, 98)); t.rect(0, 57, 256, 58.4, (24, 20, 20)); t.plate(0, 58.4, 256, 64, (74, 64, 62))
    for x in (18, 146):
        t.rect(x, 10, x + 17, 64, (16, 14, 14)); t.plate(x + 3, 21, x + 13, 64, (84, 72, 68)); t.mul(x + 7.8, 21, x + 8.2, 64, .5)
    for x in (64, 100, 192, 226):
        t.rect(x, 40, x + 5, 47, (150, 140, 126)); t.rect(x + 7, 58.6, x + 11, 64, (12, 10, 10))
    for x in (44, 122, 180, 244):
        for i in range(4):
            t.rect(x + i * 2, 44, x + i * 2 + .9, 57, (32, 27, 26))
    return t.out((0.74, 0.7, 0.74))


@cached
def t_under(v=30):
    t = Sheet((104, 91, 86), 2201, 128, 64, 6)
    t.plate(0, 0, 128, 12, (54, 47, 40)); t.plate(0, 12, 128, 22, (108, 96, 88))
    for x in (0, 26, 64, 90):
        t.rect(x + 4, 0, x + 22, 11, (34, 30, 25))
    t.rect(0, 22, 128, 25.4, (16, 14, 14))
    x = 0
    while x < 128:
        w = min(t.r.choice((13, 19, 26)), 128 - x)
        t.plate(x, 25.4, x + w, 60, np.array((104, 91, 86)) * t.r.uniform(.88, 1.06), .5, 1.2, .62)
        x += w
    for x, y in ((9, 36), (44, 45), (90, 32), (108, 31)):
        t.rect(x, 25.4, x + 6.4, y, (17, 15, 15))
    for x, c in ((27, (250, 250, 240)), (32, (250, 250, 240)), (96, (224, 40, 28)), (99.4, (224, 40, 28))):
        t.rect(x, 53.6, x + 2.8, 56.6, c)
    t.rect(0, 60, 128, 64, (48, 41, 40))
    return t.out((0.74, 0.7, 0.74))


@cached
def t_deck(v=30):
    n = 1024
    x, y = polar(n)
    r = np.hypot(x, y)
    a = np.arctan2(y, x)
    s = PI / 6
    b = np.abs((a % s) - s / 2)
    c = np.ones((n, n, 3)) * np.array((21, 20, 22)) / 255
    q = np.random.default_rng(5)
    P = np.array((62, 58, 60)) / 255
    M = np.array((42, 38, 42)) / 255
    def pipe(w, h, p, m=1):
        k = np.clip(1 - (w / h) ** 2, 0, 1) * m
        g = k > 0
        c[g] = (p * (.45 + .75 * np.sqrt(k))[..., None])[g]
        c[(~g) & (w < h * 1.6) & (m > 0)] *= .6
    for R in (.24, .36, .50, .565, .70, .83, .90):
        pipe(np.abs(r * np.cos(b) - R * math.cos(s / 2) * 1.02), .007, M)
    for o, h, p, r0, r1 in ((0, .011, P, .20, .94), (.055, .007, M, .30, .92), (.105, .009, P, .46, .86), (.165, .007, M, .62, .95)):
        w = np.abs(r * np.sin(b) - o)
        pipe(w, h, p, ((r > r0) & (r < r1)) * 1)
    for R in (.42, .62, .77):
        c[(np.abs(r * np.cos(b) - R) < .02) & (r * np.sin(b) < .13) & (r * np.sin(b) > .02)] = np.array((46, 42, 43)) / 255
    c[r * np.cos(b) > .945 * math.cos(s / 2)] = np.array((44, 39, 40)) / 255
    c[np.abs(r * np.cos(b) - .945 * math.cos(s / 2)) < .004] = np.array((68, 60, 60)) / 255
    g = fb(n, n, 9, 9, 21, 4)[..., None]
    return (np.dstack([np.clip(c * (.8 + .4 * g), 0, 1), np.full((n, n), .6)]) * 255).astype(np.uint8)


@cached
def t_plating(base, seed, rings, segs, v=30, n=1024):
    x, y = polar(n)
    r = np.hypot(x, y)
    a = (np.arctan2(y, x) / (2 * PI)) % 1
    q = np.random.default_rng(seed)
    c = np.ones((n, n, 3)) * np.array(base) / 255
    E = np.linspace(0, 1.02, rings + 1)
    for i in range(rings):
        m = (r >= E[i]) & (r < E[i + 1])
        k = max(6, int(segs * (i + 1) / rings / 6) * 6)
        j = np.floor(a * k).astype(int) % k
        f = (a * k) % 1
        t = 1 + q.uniform(-.08, .08, k)
        c[m] *= t[j[m]][:, None]
        w = np.minimum(f, 1 - f) / k * 2 * PI * np.maximum(r, .01)
        c[m & (w < .0016)] *= .6
        c[m & (r - E[i] < .003)] *= .6
        c[m & (r - E[i] > .003) & (r - E[i] < .006)] *= 1.2
    g = fb(n, n, 5, 5, seed, 5)[..., None]
    return (np.dstack([np.clip(c * (.88 + .24 * g), 0, 1), np.full((n, n), .6)]) * 255).astype(np.uint8)


@cached
def t_wall1(v=32):
    t = Sheet((66, 57, 55), 3201, 256, 64, 5)
    x = 0
    while x < 256:
        w = min(t.r.choice((12, 16, 24, 32)), 256 - x)
        t.plate(x, 0, x + w, 20, np.array((64, 55, 53)) * t.r.uniform(.88, 1.1), .4, 1.18, .66); t.plate(x, 20, x + w, 39, np.array((66, 57, 55)) * t.r.uniform(.88, 1.1), .4, 1.18, .66)
        x += w
    for i in range(4):
        for x0, x1 in ((4, 21), (35, 60)):
            t.rect(i * 64 + x0, 9.4, i * 64 + x1, 13.4, (14, 11, 11))
            if i != 2:
                t.wins(i * 64 + x0 + 1, 10, i * 64 + x1 - 1, 12.8, [(150, 128, 104), (112, 92, 76), (176, 156, 128)], .7, 2.8)
    t.rect(0, 39, 256, 41, (20, 16, 16)); t.plate(0, 41, 256, 58, (50, 43, 42), .4, 1.2)
    for x in range(20, 256, 23):
        t.rect(x, 41.6, x + 1.4, 48.4, (12, 10, 10))
    t.grad(0, 50, 256, 64, 1, .6)
    return t.out((1.0, 0.82, 0.68))


@cached
def t_slope(v=2):
    t = Sheet((66, 50, 39), 2801, 256, 64, 5)
    for j in range(3):
        x = 0
        while x < 256:
            w = min(t.r.choice((16, 24, 32, 40)), 256 - x)
            t.plate(x, j * 21.4, x + w, j * 21.4 + 21.4, np.array((66, 50, 39)) * t.r.uniform(.88, 1.08), .4, 1.18, .66)
            x += w
    return t.out()


@cached
def t_city1(v=4):
    t = Sheet((62, 45, 38), 2901, 128, 64, 6)
    for o in (0, 64):
        t.plate(o, 0, o + 64, 6, (66, 48, 41)); t.rect(o, 6, o + 64, 29, (24, 16, 14))
        for i in range(7):
            t.plate(o, 7 + i * 3.1, o + 15, 8.8 + i * 3.1, (60, 43, 36), .2); t.plate(o + 33, 7 + i * 3.1, o + 64, 8.8 + i * 3.1, (60, 43, 36), .2)
        t.wins(o + 5, 21.4, o + 14, 23.2, WHITE, .5, 2.4); t.wins(o + 58, 21.4, o + 63, 23.2, WHITE, .6, 2)
        t.plate(o + 16, 5, o + 33, 28.6, (44, 31, 27)); t.wins(o + 21, 15.4, o + 31, 18, WHITE, .5, 2.4); t.wins(o + 22, 26, o + 28, 28.4, WHITE, .6, 2)
        t.rect(o, 27.4, o + 64, 31.6, (13, 9, 8)); t.wins(o + 3, 28, o + 18, 31, WHITE, .9, 2.8); t.wins(o + 48, 28, o + 63, 31, WHITE, .9, 2.8)
        t.plate(o, 31.6, o + 64, 38, (80, 58, 49)); t.rect(o, 38, o + 64, 44.6, (12, 9, 8)); t.wins(o, 39.4, o + 64, 43.4, WHITE, .42, 3.2); t.plate(o, 44.6, o + 64, 50, (78, 57, 48))
        t.plate(o, 50, o + 64, 64, (60, 43, 37)); t.rect(o + 4, 50.6, o + 48, 54.8, (14, 10, 9)); t.wins(o + 6, 51.4, o + 46, 54, WHITE, .2, 3)
    return t.out()


@cached
def t_city2(v=4):
    t = Sheet((66, 53, 42), 3001, 128, 64, 6)
    A = [(255, 226, 178), (232, 184, 132), (208, 150, 104)]
    t.rect(0, 0, 128, 9, (32, 23, 17)); t.plate(0, 2.4, 128, 4.4, (52, 39, 29)); t.rect(0, 9, 128, 15, (20, 14, 10)); t.wins(0, 11, 128, 14, A, .7, 3)
    t.plate(0, 15, 128, 18, (72, 56, 44)); t.wins(0, 18, 128, 29.4, A, .74, 2.2, (18, 11, 8), 3); t.plate(0, 29.4, 128, 31, (84, 66, 52)); t.wins(0, 31, 128, 38.6, A, .5, 2.4, (18, 11, 8), 2)
    t.plate(0, 38.6, 128, 41.6, (78, 62, 48)); t.rect(0, 41.6, 128, 43, (22, 16, 12)); t.plate(0, 43, 128, 52, (88, 70, 54))
    t.rect(0, 52, 128, 64, (54, 40, 30))
    x = 1.
    while x < 124:
        w, h = t.r.uniform(2, 6), t.r.uniform(3, 9)
        if t.r.random() < .72:
            t.rect(x, 53, x + w, 53 + h, np.array(A[t.r.integers(3)]) * t.r.uniform(.6, 1))
        else:
            t.plate(x, 53, x + w, 63, (72, 55, 42))
        x += w + 1.4
    return t.out()


@cached
def t_low(v=30):
    t = Sheet((64, 54, 51), 3601, 256, 64, 5)
    x = 0
    while x < 256:
        w = min(t.r.choice((16, 24, 32)), 256 - x)
        for y0, y1 in ((0, 18), (30, 51), (55, 64)):
            t.plate(x, y0, x + w, y1, np.array((64, 54, 51)) * t.r.uniform(.9, 1.08), .4, 1.18, .66)
        x += w
    t.rect(0, 18, 256, 20, (26, 25, 28)); t.wins(0, 18.2, 256, 19.8, [(110, 110, 124)], .4, 2)
    t.rect(0, 24, 256, 30, (17, 16, 18)); t.wins(0, 24.8, 256, 29.4, [(250, 238, 226), (226, 206, 194), (150, 156, 180)], .85, 2.2)
    t.rect(0, 51, 256, 55, (17, 16, 18)); t.wins(0, 51.8, 256, 54.2, [(150, 150, 164), (200, 186, 178)], .5, 2)
    return t.out((1.0, 0.82, 0.68))


@cached
def t_lights(v=30):
    n = 1024
    x, y = polar(n)
    r = np.hypot(x, y)
    a = (np.arctan2(y, x) / (2 * PI)) % 1
    c = np.ones((n, n, 3)) * np.array((30, 22, 20)) / 255 * (.8 + .4 * fb(n, n, 6, 6, 31, 4))[..., None]
    f = (a * 12) % 1
    c[(np.abs(((a * 24) % 1) - .5) > .49)] *= .5
    for u, l in ((.12, .06), (.33, .11), (.56, .19), (.86, .06)):
        w = np.abs(f - u) * 2 * PI / 12 * r
        g = np.exp(-(w / .018) ** 2) * np.clip((r - .735) / .012, 0, 1) * np.clip(1 - (r - .745) / (l * 1.05), 0, 1)
        c += g[..., None] * np.array((150, 126, 98)) / 255 * 1.1
    return (np.dstack([np.clip(c, 0, 1), np.full((n, n), .6)]) * 255).astype(np.uint8)


@cached
def t_rod(v=30):
    t = Sheet((52, 44, 45), 3301, 64, 64)
    for y0, y1 in ((3, 26), (28.4, 51)):
        t.plate(0, y0 - 1.6, 64, y1 + 1.4, (54, 46, 47))
        for i in range(12):
            t.rect(3 + i * 5.1, y0 + 1, 4.4 + i * 5.1, y1 - 2, (13, 11, 12))
    t.rect(0, 0, 64, 1.4, (20, 17, 17)); t.rect(0, 26.8, 64, 28.4, (14, 12, 12)); t.plate(0, 52, 64, 56, (62, 53, 54)); t.wins(0, 56, 64, 58.6, [(120, 96, 88)], .5, 2.4, (18, 14, 14)); t.plate(0, 58.6, 64, 64, (50, 42, 43))
    return t.out((1, 0.88, 0.8))


@cached
def t_axis(v=4):
    t = Sheet((96, 88, 70), 3401, 16, 64, 12)
    t.plate(0, 0, 3.4, 64, (92, 83, 65), .2); t.plate(3.8, 0, 12, 64, (104, 95, 76), .2); t.plate(12.4, 0, 16, 64, (88, 80, 62), .2)
    for y in (20, 33, 48, 58):
        t.rect(0, y, 16, y + .5, (40, 35, 27)); t.mul(0, y + .5, 16, y + .9, 1.25)
    t.rect(7, 13, 10, 41, (150, 70, 24)); t.mul(7, 13, 7.4, 41, .6); t.mul(9.6, 13, 10, 41, .6)
    return t.out()


@cached
def t_domec(v=1):
    t = Sheet((142, 137, 127), 406, 64, 64)
    return t.out((.80, .72, .62))


@cached
def t_canvas(v=40):
    t = Sheet((128, 104, 74), 3801, 64, 64, 8, .035, .03, 0)
    for x in (0, 32):
        t.rect(x, 0, x + .8, 64, (96, 78, 54)); t.mul(x + .8, 0, x + 1.6, 64, 1.08)
    t.rect(0, 20, 64, 21.4, (96, 78, 54)); t.mul(0, 21.4, 64, 22.4, 1.08)
    return t.out()


@cached
def t_ribs(v=40):
    t = Sheet((138, 112, 80), 4301, 64, 64, 10, .035, .03, 0)
    x = (np.arange(t.a.shape[1]) + .5) / t.k
    t.a *= (.60 + .46 * np.abs(np.sin(PI * x / 8)) ** .6)[None, :, None]
    t.mul(0, 0, 64, 1.4, .6); t.mul(0, 62.4, 64, 64, .55)
    return t.out()


def flag(c, seed):
    t = Sheet(c, seed, 32, 32, 8, .06, .05, 0)
    x = (np.arange(t.a.shape[1]) + .5) / t.k
    t.a *= (.88 + .16 * np.sin(x * .55 + 1))[None, :, None]
    t.mul(0, 0, 32, 3, .72); t.mul(0, 3, 32, 3.6, 1.2)
    return t.out()


@cached
def t_flagr(v=2):
    return flag((158, 62, 34), 71)


@cached
def t_flago(v=2):
    return flag((176, 92, 38), 72)


@cached
def t_gond(v=4):
    t = Sheet((88, 68, 54), 3901, 64, 64)
    for x in (0, 16, 36, 50):
        t.plate(x, 0, min(x + 20, 64), 19, np.array((88, 68, 54)) * t.r.uniform(.9, 1.1))
    t.plate(0, 19, 64, 22.4, (156, 116, 96)); t.rect(0, 22.4, 64, 46.4, (8, 14, 12)); t.wins(0, 25, 64, 33, GREEN[:2], .75, 6, (8, 14, 12)); t.wins(0, 34, 64, 37.6, GREEN, .7, 3, (8, 18, 14)); t.wins(0, 38, 64, 44, GREEN, .6, 4.6, (8, 14, 12))
    t.plate(0, 46.4, 64, 49.6, (152, 114, 94)); t.plate(0, 49.6, 64, 64, (82, 62, 49))
    return t.out()


@cached
def t_tside(v=30):
    t = Sheet((78, 72, 64), 401, 64, 64)
    t.plate(0, 0, 64, 23.6, (72, 66, 58), .5); t.rect(12, 7, 52, 20, (54, 49, 43)); t.plate(13.4, 8.4, 50.6, 23.6, (76, 70, 61)); t.rect(22, 13, 25, 15.6, (36, 32, 28)); t.rect(39, 13, 42, 15.6, (36, 32, 28))
    t.rect(0, 23.6, 64, 25.4, (12, 11, 10)); t.rect(0, 25.4, 64, 51, (44, 41, 38))
    t.plate(0, 26, 11, 50.4, (78, 74, 66)); t.plate(53, 26, 64, 50.4, (78, 74, 66)); t.rect(12, 26, 52, 50.4, (26, 25, 24)); t.plate(14, 28, 30, 38, (92, 88, 80)); t.plate(34, 27, 50, 34, (72, 69, 63)); t.rect(24, 25.6, 40, 29, (14, 13, 12))
    t.pipe(15, 19, 38, 50, (104, 100, 92)); t.pipe(47, 50.6, 34, 50, (104, 100, 92)); t.plate(24, 38.6, 40, 42, (62, 59, 54)); t.plate(26, 46, 44, 50, (80, 76, 69))
    t.plate(23, 36, 41, 45, (84, 80, 73))
    for y in (36, 43.4):
        t.rect(22, y, 42, y + 1, (160, 72, 44))
    t.rect(0, 50.6, 64, 52.4, (10, 9, 8)); t.plate(0, 52.4, 64, 64, (150, 144, 134), .5)
    for x in (2, 55):
        t.rect(x, 55.4, x + 7, 62, (150, 62, 40)); t.rect(x + 1.8, 57, x + 5.2, 60.4, (150, 144, 134))
    for x in (14, 24, 36, 45):
        t.rect(x, 55, x + 6, 56.4, (44, 40, 37)); t.rect(x, 58, x + 4, 59.4, (60, 55, 50)); t.rect(x + 4.6, 58, x + 6, 62, (44, 40, 37))
    t.a *= np.array((.60, .54, .48))
    return t.out()


@cached
def t_dome(v=31):
    t = Sheet((148, 142, 132), 402, 64, 64)
    t.plate(0, 0, 64, 40, (152, 146, 136), .4, 1.15); t.rect(31.6, 0, 32.4, 40, (70, 66, 60)); t.plate(5, 8, 27, 32, (142, 137, 127), .35, .8, 1.25); t.plate(37, 8, 59, 32, (142, 137, 127), .35, .8, 1.25)
    t.rect(0, 0, 64, 1.8, (44, 40, 34))
    t.rect(0, 40, 64, 42.6, (190, 186, 174)); t.rect(0, 42.6, 64, 64, (38, 41, 36))
    for i in range(16):
        t.plate(i * 4 + .3, 44 + (i * 7 % 5), i * 4 + 3.4, 52 + (i * 5 % 9), np.array((78, 80, 72)) * t.r.uniform(.6, 1.2), .25)
    t.a *= np.array((.80, .72, .62))
    return t.out()


@cached
def t_guard(v=5):
    t = Sheet((104, 98, 88), 403, 32, 32, 12)
    t.plate(0, 0, 32, 32, (78, 70, 61), .4); t.rect(0, 0, 32, 6, (44, 46, 40))
    for i in range(8):
        t.plate(i * 4 + .4, 1, i * 4 + 3.2, 5, np.array((120, 128, 114)) * t.r.uniform(.5, 1.1), .2)
    t.rect(15.6, 6, 16.4, 32, (48, 44, 40))
    for y in (20, 23, 26, 29):
        t.rect(0, y, 32, y + 1, (56, 52, 47))
    return t.out()


def mats(s):
    m = {}
    def T(k, a, r=.8):
        m[k] = s.mat(k, (1, 1, 1), 0, r, 0, 0, s.texture(a))
    for k, f in dict(tb9=t_tb9, tb3=t_tb3, plain=t_plain, tb5=t_tb5, tb8=t_tb8, tb11=t_tb11, tb2=t_tb2, tb10=t_tb10, tb6=t_tb6, roof=t_roof, shoulder=t_shoulder, cap=t_cap, topb=t_top, botb=t_bot, side=t_side, under=t_under, deck=t_deck, wall1=t_wall1, city1=t_city1, city2=t_city2, low=t_low, slope=t_slope, eave=t_eave, domec=t_domec, flagr=t_flagr, flago=t_flago, lights=t_lights, rod=t_rod, axis=t_axis, canvas=t_canvas, ribs=t_ribs, gond=t_gond, tside=t_tside, dome=t_dome, guard=t_guard).items():
        T(k, f())
    for i in (6, 7, 8):
        T(f"hr{i}", t_hexroof(i))
    T("tank1", t_tank(0, 1)); T("tank2", t_tank(0, 2)); T("itank1", t_tank(1, 1)); T("itank2", t_tank(1, 2))
    T("plat", t_plating((42, 38, 40), 41, 5, 48)); T("basket", t_plating((42, 38, 40), 41, 5, 48)); T("top", t_plating((66, 50, 39), 42, 9, 96)); T("belly", t_plating((52, 38, 31), 43, 9, 72))
    for k, c in dict(dark=(20, 17, 16), brown=(58, 46, 40), pipe=(84, 74, 74), pipe2=(58, 51, 52), slate=(36, 41, 52), ledge=(108, 95, 90), rope=(112, 98, 76), ropeb=(74, 60, 42), steel=(62, 54, 53), gun=(74, 64, 60), hole=(8, 8, 8), blue=(46, 42, 70), tank=(54, 43, 39), dkred=(47, 32, 29), cream=(150, 143, 132), mauve=(66, 54, 54)).items():
        m[k] = s.mat(k, tuple((np.array(c) / 255) ** 2.2), 0, .75)
    return m


def ngon(n, r, ph=0.):
    t = -np.arange(n) * 2 * PI / n + ph
    return np.c_[r * np.cos(t), r * np.sin(t)]


def rect(x, z):
    return np.array([(-x, z), (x, z), (x, -z), (-x, -z)], float)


def at(poly, y, off=0.):
    q = inset(poly, -off) if off else np.asarray(poly, float)
    return np.insert(q, 1, y, 1)


def shell(p, rows, mat, rep=1, ang=20, sides=None, u0=0., total=None):
    n = len(rows[0][0])
    for j in range(n):
        if sides is not None and j not in sides:
            continue
        k = (j + 1) % n
        a, b = (u0 + j * total / n, u0 + (j + 1) * total / n) if total else (0, rep if np.isscalar(rep) else rep[j])
        P, U = [], []
        for (r0, v0), (r1, v1) in zip(rows[:-1], rows[1:]):
            P += [[r0[j], r0[k], r1[k]], [r0[j], r1[k], r1[j]]]
            U += [[(a, v0), (b, v0), (b, v1)], [(a, v0), (b, v1), (a, v1)]]
        m = mat if np.isscalar(mat) else mat[j]
        if total:
            p.pool.setdefault(m, [[], [], ang]); p.pool[m][0] += P; p.pool[m][1] += U
        else:
            p.tri(np.array(P), np.array(U, float), m, ang)
    if total:
        for m, (P, U, g) in p.pool.items():
            p.tri(np.array(P), np.array(U, float), m, g)
        p.pool.clear()


def storeys(p, poly, y0, y1, n, bands, mat, rep=1, flip=False):
    h = (y1 - y0) / n
    R = []
    for i in range(n):
        for t, b, o in (bands if flip else reversed(bands)):
            for v in ((t, b) if flip else (b, t)):
                y = y0 + h * (i + (v if flip else 1 - v))
                q = (round(y, 4), o, v + (i if flip else -i))
                if not R or R[-1][:2] != q[:2]:
                    R.append(q)
    keep = [r for i, r in enumerate(R) if not (0 < i < len(R) - 1 and R[i - 1][1] == r[1] == R[i + 1][1])]
    shell(p, [(at(poly((y - y0) / (y1 - y0)), y, o), v) for y, o, v in keep], mat, rep)


def cap(p, ring, mat, scale=None, ph=0., down=False):
    r = np.asarray(ring, float)
    e = np.abs(r[:, [0, 2]]).max(0) if scale is None else np.array((scale, scale), float)
    c, s = math.cos(ph), math.sin(ph)
    q = r[:, [0, 2]] / e
    U = np.c_[c * q[:, 0] - s * q[:, 1], s * q[:, 0] + c * q[:, 1]] * .5 + .5
    p.face(r[::-1] if down else r, mat, U[::-1] if down else U)


def pan(p, poly, side, u0, u1, y0, y1, d0, d1, mat, uv=None, H=None, base=0., ends=True):
    def P(u, y, d):
        q = at(poly((y - base) / H), y, d)
        a, b = q[side], q[(side + 1) % len(q)]
        return a + (b - a) * u
    A = [P(u0, y0, d1), P(u1, y0, d1), P(u1, y1, d1), P(u0, y1, d1)]
    B = [P(u0, y0, d0), P(u1, y0, d0), P(u1, y1, d0), P(u0, y1, d0)]
    U = uv or [(0, 1), (1, 1), (1, 0), (0, 0)]
    p.face(A, mat, U)
    e = [(0, 3)] if 0 else None
    p.face([B[0], A[0], A[3], B[3]], mat, [U[0], U[0], U[3], U[3]]); p.face([A[1], B[1], B[2], A[2]], mat, [U[1], U[1], U[2], U[2]])
    if ends:
        p.face([A[3], A[2], B[2], B[3]], mat, [U[3], U[2], U[2], U[3]])


def raised(p, poly, side, H, pts, y0, h, d, mat):
    pts = pts[::-1]

    def P(u, v, o):
        y = y0 + h * v
        q = at(poly(y / H), y, o)
        a, b = q[side], q[(side + 1) % len(q)]
        return a + (b - a) * u
    A = [P(u, v, d) for u, v in pts]
    B = [P(u, v, 0) for u, v in pts]
    n = len(pts)
    c = P(.51, .55, d)
    T = [(A[(i + 1) % n], A[i], c) for i in range(n)]
    p.tri(np.array(T), np.array([(pts[(i + 1) % n], pts[i], (.51, .55)) for i in range(n)], float), mat, 20)
    for i in range(n):
        j = (i + 1) % n
        if pts[i][1] == pts[j][1] == min(q[1] for q in pts):
            continue
        p.face([A[i], A[j], B[j], B[i]], mat, [pts[i], pts[j], pts[j], pts[i]])


def lerp(a, b):
    a, b = np.asarray(a, float), np.asarray(b, float)
    return lambda t: a + (b - a) * t


def tb1(s, M):
    p = Kit(s)
    q = lambda t: rect(4.72, 4.72)
    storeys(p, q, 0, 9.88, 4, [(0, .42, 0), (.42, .5, -.2), (.5, .55, .1), (.55, .78, 0), (.78, 1, -.13)], M["tb9"])
    r = [(at(q(0), 9.88), .40), (at(rect(2.9, 2.9), 10.55), .77)]
    shell(p, r, M["tb9"])
    shell(p, [(at(rect(2.9, 2.9), 10.55), .5), (at(rect(2.9, 2.9), 10.72), .54), (at(rect(2.6, 2.6), 10.72), .5), (at(rect(2.6, 2.6), 10.6), .5)], M["tb9"])
    cap(p, at(rect(2.6, 2.6), 10.6), M["roof"])


def tb2(s, M):
    p = Kit(s)
    lo = np.array([(0, 7.5), (5.2, 6.25), (5.2, -6.25), (0, -7.5), (-5.2, -6.25), (-5.2, 6.25)])
    hi = np.array([(0, 5.62), (3.89, 4.68), (3.89, -4.68), (0, -5.62), (-3.89, -4.68), (-3.89, 4.68)])
    q = lerp(lo, hi)
    m = [M["plain"], M["tb3"], M["plain"], M["plain"], M["tb3"], M["plain"]]
    storeys(p, q, 0, 4.5, 2, [(0, .055, .1), (.055, .15, -.1), (.15, .88, 0), (.88, 1, -.1)], m, (1, 2, 1, 1, 2, 1))
    for side in (1, 4):
        for j in (0, 1):
            for a, b in ((0, .197), (.381, .603), (.788, 1.197), (1.381, 1.603), (1.788, 2)):
                pan(p, q, side, a / 2, b / 2, j * 2.25 + 2.25 * .12, j * 2.25 + 2.25 * .85, 0, .12, M["tb3"], [(a, .88), (b, .88), (b, .15), (a, .15)], 4.5)
    d = at(hi, 4.5, .1)
    p.face(d, M["roof"], np.c_[d[:, 0] / 8 + .5, d[:, 2] / 8 + .5])
    u = lambda t: rect(3 - .6 * t, 4.25 - .85 * t)
    shell(p, [(at(u(0), 4.5, .06), .72), (at(u(.05), 4.56, .06), .66), (at(u(.05), 4.56, -.05), .64), (at(u(.17), 4.70, -.05), .54), (at(u(.17), 4.70, .06), .5), (at(u(1), 5.7), .04)], M["tb5"], (1, 2, 1, 2))
    shell(p, [(at(u(1), 5.7), .0), (at(u(1), 5.82), .03), (at(u(1), 5.82, -.25), .02), (at(u(1), 5.72, -.25), .01)], M["tb5"], (1, 2, 1, 2))
    t = at(u(1), 5.72, -.25)
    p.face(t, M["tb5"], [(a, .1 + .3 * b) for a, b in ((0, 1), (1, 1), (1, 0), (0, 0))])


def tb3(s, M):
    p = Kit(s)
    q = lambda t: ngon(6, 5 - 1.24 * t, PI / 2)
    H = 17.91
    storeys(p, q, 0, H, 4, [(0, .078, -.2), (.078, .39, 0), (.39, .45, -.12), (.45, .875, 0), (.875, 1, -.2)], M["tb8"])
    h = H / 4
    for side in range(6):
        for j in range(4):
            pan(p, q, side, .44, .565, j * h + h * .125, j * h + h * .92, -.1, .12, M["tb8"], [(.44, .875), (.565, .875), (.565, .08), (.44, .08)], H, ends=False)
    c = ngon(6, 2.95, PI / 2)
    shell(p, [(at(q(1), H, -.2), 1), (at(q(1), H, .06), 1), (at(q(1), H + .12, .06), .98), (at(c, 18.89), .87)], M["tb8"])
    shell(p, [(at(c, 18.89), .1), (at(c, 19.0), .07), (at(c, 19.0, -.2), .07), (at(c, 18.92, -.2), .07)], M["tb8"])
    cap(p, at(c, 18.92, -.2), M["roof"])


def tb4(s, M):
    p = Kit(s)
    q = lambda t: ngon(4, 6 - 2.4 * t, 0)
    storeys(p, q, 0, 7.2, 4, [(0, .535, .06), (.535, .645, -.14), (.645, 1, 0)], M["tb5"])
    d = ngon(4, 1.8, 0)
    shell(p, [(at(q(1), 7.2, .06), .02), (at(q(1), 7.32, .06), .05), (at(d, 7.6), .5)], M["tb5"])
    e = lambda t: ngon(4, 1.8 - .6 * t, 0)
    shell(p, [(at(e(0), 7.6), .66), (at(e(.06), 7.66), .645), (at(e(.06), 7.66, -.06), .64), (at(e(.2), 7.8, -.06), .54), (at(e(.2), 7.8, .03), .53), (at(e(1), 8.6), .05)], M["tb5"], .4)
    cap(p, at(e(1), 8.6), M["roof"], 1.4, PI / 4)


def tb5(s, M):
    p = Kit(s)
    q = lambda t: rect(3.6 - 1.56 * t, 4.2 - .52 * t)
    H, h = 6.4, 1.6
    storeys(p, q, 0, H, 4, [(0, .11, 0), (.11, .345, -.1), (.345, .71, 0), (.71, .765, -.1), (.765, 1, 0)], M["tb11"], (1, 2, 1, 2))
    for side, n in ((0, 1), (1, 2), (2, 1), (3, 2)):
        for i in range(n):
            for a, b in ((.15, .21), (.785, .85)):
                pan(p, q, side, (i + a) / n, (i + b) / n, 0, H, -.1, .1, M["tb11"], [(a, 4), (b, 4), (b, 0), (a, 0)], H, ends=False)
    c = rect(2.7, 4.2)
    p.face(at(c, 6.4)[::-1], M["dark"])
    shell(p, [(at(c, 6.4), .02), (at(c, 7.24), .53), (at(c, 7.24, -.1), .54), (at(c, 7.42, -.1), .64), (at(c, 7.42), .65), (at(c, 8.0), .98), (at(c, 8.0, -.22), .97), (at(c, 7.9, -.22), .97)], M["tb5"], (1, 2, 1, 2))
    t = at(c, 7.9, -.22)
    for z0, z1 in ((-1, 0), (0, 1)):
        g = rect(2.48, 1.99)
        g[:, 1] += (z0 + .5) * 3.98
        cap2 = at(g, 7.9)
        p.face(cap2, M["roof"], [(0, 1), (1, 1), (1, 0), (0, 0)])


KEY = [(.353, .02), (.353, .39), (.156, .705), (.866, .705), (.672, .39), (.672, .02)]


def tb6(s, M):
    p = Kit(s)
    q = lambda t: ngon(6, 4.85, 0)
    H, h = 11.1, 11.1 / 4
    storeys(p, q, 0, H, 4, [(0, .705, 0), (.705, .778, -.12), (.778, .845, .1), (.845, 1, .02)], M["tb2"], 1, True)
    for side in range(6):
        for j in range(4):
            raised(p, q, side, H, KEY, j * h, h, .14, M["tb2"])
    c = ngon(6, 2.4, 0)
    shell6 = [at(q(0), H, .04), at(q(0), H + .12, .04), at(c, 11.7), at(c, 11.82), at(c, 11.82, -.25), at(c, 11.74, -.25)]
    shell(p, [(shell6[0], .02), (shell6[1], .1)], M["tb2"])
    hexcap(p, shell6[1:], M["hr6"], 4.9)


def hexcap(p, rings, mat, r):
    uv = lambda q: np.c_[q[:, 0] / r * .5 + .5, q[:, 2] / r * .5 + .5]
    for a, b in zip(rings[:-1], rings[1:]):
        for j in range(len(a)):
            k = (j + 1) % len(a)
            P = np.array([a[j], a[k], b[k], b[j]])
            p.face(P, mat, uv(P))
    p.face(rings[-1], mat, uv(rings[-1]))


def tb7(s, M):
    p = Kit(s)
    q = lambda t: ngon(6, 3.23, 0)
    H = 14.8
    storeys(p, q, 0, H, 4, [(0, .232, 0), (.232, .355, -.1), (.355, .638, 0), (.638, .762, -.1), (.762, 1, 0)], M["tb10"])
    for side in range(6):
        pan(p, q, side, .356, .628, 0, H, -.1, .1, M["tb10"], [(.356, 4), (.628, 4), (.628, 0), (.356, 0)], H, ends=False)
        for a, b in ((.234, .291), (.719, .775)):
            pan(p, q, side, a, b, 0, H, -.1, .09, M["tb10"], [(a, 4), (b, 4), (b, 0), (a, 0)], H, ends=False)
    c = ngon(6, 1.6, 0)
    R = [at(q(0), H, .12), at(q(0), H + .14, .12), at(c, 15.6), at(c, 15.76), at(c, 15.76, -.18), at(c, 15.66, -.18)]
    shell(p, [(at(q(0), H, -.1), .02), (R[0], .03), (R[1], .1)], M["tb10"])
    hexcap(p, R[1:], M["hr7"], 3.4)


def tb8(s, M):
    p = Kit(s)
    q = lambda t: ngon(6, 4.85, 0)
    H = 11.1
    storeys(p, q, 0, H, 4, [(0, .038, .1), (.038, .785, 0), (.785, .845, -.1), (.845, 1, .1)], M["tb6"], 1, True)
    for side in range(6):
        for a, b in ((.26, .338), (.647, .725)):
            pan(p, q, side, a, b, 0, H + .3, 0, .2, M["tb6"], [(a, 0), (b, 0), (b, 4), (a, 4)], H, ends=False)
    c = ngon(6, 2.4, 0)
    T = H + .3
    shell(p, [(at(q(0), H - .4, .1), 1), (at(q(0), H - .4, .14), 1), (at(q(0), T, .14), 0)], M["eave"])
    R = [at(q(0), T, .1), at(q(0), T, .22), at(q(0), T + .07, .22), at(c, 11.8), at(c, 11.94), at(c, 11.94, -.25), at(c, 11.82, -.25)]
    hexcap(p, R, M["hr8"], 5.0)


def lathe(p, prof, n, mat, total=6., ph=0., ang=40, u0=0.):
    p.pool = {}
    shell(p, [(np.insert(ngon(n, r, ph), 1, y, 1), v) for y, r, v in prof], mat, total=total, ang=ang, u0=u0)


def fan(p, r, y, y1, n, mat, ph=0., down=False, scale=None):
    q = np.insert(ngon(n, r, ph), 1, y, 1)
    c = np.array((0, y1, 0.))
    e = (scale or r) * 2
    T = [(q[j], q[(j + 1) % n], c) if not down else (q[(j + 1) % n], q[j], c) for j in range(n)]
    p.tri(np.array(T), np.array([[(x[0] / e + .5, x[2] / e + .5) for x in t] for t in T]), mat, 45)


def wide(s, M, imp):
    p = Kit(s)
    m = M["itank1" if imp else "tank1"]
    n = 20
    lathe(p, [(0, 3.2, 1), (.62, 3.2, .878), (.68, 3.08, .86), (5.09, 3.08, .0)], n, m, 2, 0, 40)
    lathe(p, [(5.0, 3.2, 1), (6.25, 2.6, .5), (7.28, 1.94, .02)], n, M["shoulder"], 2, 0, 50)
    ann(p, 3.2, 3.08, 5.0, n, M["shoulder"], 6)
    fan(p, 1.94, 7.28, 7.28, n, M["cap"])


def tall(s, M, imp):
    p = Kit(s)
    m = M["itank2" if imp else "tank2"]
    n = 18
    b, t = -2.77, 2.86
    y = lambda v: t - (t - b) * v / 2
    lathe(p, [(-4.11, .02, .98), (b, 1.62, .02)], n, M["shoulder"], 2, PI / 2, 60)
    lathe(p, [(b, 1.62, 1), (y(1.87), 1.62, .935), (y(1.85), 1.56, .925), (t, 1.56, 0)], n, m, 2, PI / 2, 30)
    lathe(p, [(t, 1.56, 1), (4.02, .02, .0)], n, M["shoulder"], 2, PI / 2, 60)


def tc1(s, M):
    tall(s, M, 0)


def tc2(s, M):
    wide(s, M, 0)


def imperial_tc1(s, M):
    tall(s, M, 1)


def imperial_tc2(s, M):
    wide(s, M, 1)


def mast(p, M, y0, y1, r, n=6, core=1.0):
    lathe(p, [(y0, core, 0), (y1, core, 1)], 6, M["dark"], 6, 0, 40)
    rng = np.random.default_rng(int(abs(y0 * 10)) + n)
    for i in range(n):
        a = i * 2 * PI / n + PI / n
        q = np.array((math.cos(a), 0, math.sin(a))) * r * (.92 + .08 * (i % 2))
        w = (.24, .16, .30, .18)[i % 4]
        tub(p, q + (0, y0, 0), q + (0, y1, 0), w, M[("pipe", "pipe2", "pipe", "steel")[i % 4]], 3)
    for t in (.22, .5, .78):
        y = y0 + (y1 - y0) * t
        lathe(p, [(y - .14, r + .1, 0), (y + .14, r + .1, 0)], 6, M["steel"], 8, 0, 30)


def tub(p, a, b, r, m, n=4, r2=None):
    a, b = np.array(a, float), np.array(b, float)
    d = b - a
    d /= np.linalg.norm(d)
    u = np.cross(d, (0, 1, 0) if abs(d[1]) < .9 else (1, 0, 0))
    u /= np.linalg.norm(u)
    w = np.cross(d, u)
    t = np.arange(n) * 2 * PI / n
    g = np.cos(t)[:, None] * u + np.sin(t)[:, None] * w
    p.loft([a + g * r, b + g * (r if r2 is None else r2)], m, 100, None, (False, False))


def trp(s, M):
    p = Kit(s)
    n = 24
    fan(p, 21.6, .0, .0, n, M["deck"], PI / 24 * 0, scale=22)
    lathe(p, [(0, 21.6, .06), (.35, 21.6, .04), (.35, 22, .03), (-.02, 22, .06), (-1.4, 21, 1)], n, M["side"], 3, 0, 25)
    ann(p, 21, 11.4, -1.4, n, M["deck"], 21)
    lathe(p, [(-1.4, 11.5, 0), (-2.1, 11.4, .36), (-2.1, 11.1, .38), (-2.2, 11.1, .4), (-2.2, 11.4, .41), (-3.4, 11, 1)][::-1], 12, M["under"], 4, 0, 25)
    ann(p, 11, 1.5, -3.4, 12, M["plat"], 14)
    mast(p, M, -11.4, -3.4, 1.85)
    lathe(p, [(-13.6, 7.0, 1), (-13.2, 7.2, .87), (-13.2, 7.02, .86), (-13.02, 7.02, .74), (-13.02, 7.25, .73), (-11.4, 7.4, 0)], 12, M["botb"], 8, 0, 25)
    fan(p, 7.4, -11.4, -11.4, 12, M["plat"])
    ann(p, 7.0, 3.9, -13.6, 12, M["plat"], 9)
    lathe(p, [(-15.4, 3, 1), (-15.1, 3.15, .87), (-15.1, 3.02, .86), (-14.9, 3.12, .74), (-14.9, 3.3, .73), (-13.6, 4, 0)], 12, M["botb"], 6, 0, 25)
    fan(p, 3, -15.4, -15.8, 12, M["plat"], down=True)
    spire(p, M, -15.6, -32.6, .9)
    mast(p, M, 0, 12.8, 1.65)
    lathe(p, [(12.8, 6, 1), (13.2, 5.95, .84), (13.2, 5.76, .83), (13.78, 5.7, .6), (13.78, 5.9, .59), (15.2, 5.6, 0)], 12, M["topb"], 8, 0, 25)
    fan(p, 6, 12.8, 12.8, 12, M["plat"], down=True)
    fan(p, 5.6, 15.2, 15.9, 12, M["plat"])
    lathe(p, [(17.6, 3.3, .98), (17.75, 3.4, .9), (18.85, 3.2, .08), (19, 3.1, 0)], 12, M["side"], 1, 0, 25)
    fan(p, 3.3, 17.6, 17.6, 12, M["plat"], down=True)
    fan(p, 3.1, 19, 19.05, 12, M["plat"])
    spire(p, M, 15.8, 42, .8)


def ann(p, r1, r0, y, n, mat, scale, up=False, y1=None):
    a, b = np.insert(ngon(n, r1), 1, y, 1), np.insert(ngon(n, r0), 1, y if y1 is None else y1, 1)
    P = []
    for j in range(n):
        k = (j + 1) % n
        T = [(a[k], a[j], b[j]), (a[k], b[j], b[k])]
        P += [t[::-1] for t in T] if up else T
    P = np.array(P)
    p.tri(P, P[..., [0, 2]] / scale * .5 + .5, mat, 30)


def spire(p, M, y0, y1, r):
    d = y1 - y0
    f = 1 if d > 0 else -1
    lathe(p, [(y0, r * .34, 0), (y0 + d * .62, r * .2, .5), (y1, .03, 1)][::f], 5, M["steel"], 5, 0, 60)
    for i in range(3):
        a = i * 2 * PI / 3 + .5
        q = np.array((math.cos(a), 0, math.sin(a)))
        tub(p, q * r * .72 + (0, y0, 0), q * .12 + (0, y0 + d * .72, 0), .13, M["pipe" if i else "pipe2"], 3, .06)
    for t, k in ((.14, .74), (.32, .56), (.5, .40), (.66, .25)):
        y = y0 + d * t
        lathe(p, [(y - .12, r * k + .12, 0), (y + .12, r * k + .12, 0)], 6, M["steel"], 6, 0, 30)


def tsp(s, M):
    p = Kit(s)
    n = 24
    L = lambda prof, m, tot, k=n, a=25: lathe(p, prof, k, M[m], tot, 0, a)
    fan(p, 38.4, 1.58, 1.58, n, M["top"], scale=39)
    L([(1.58, 38.4, .02), (1.95, 38.5, .02), (1.95, 39.1, .02), (1.5, 39.2, .05), (-1.9, 50.4, .30), (-1.9, 51.75, .32), (-2.42, 51.75, .36)], "slope", 6)
    ann(p, 51.75, 46.8, -2.42, n, M["belly"], 60)
    L([(-5.8, 45.9, 1), (-4.72, 46.2, .69), (-4.72, 45.8, .68), (-4.44, 45.9, .60), (-4.44, 46.3, .59), (-4.05, 46.4, .49), (-4.05, 46, .48), (-3.85, 46.1, .43), (-3.85, 46.6, .42), (-2.42, 46.9, 0)], "city1", 12)
    ann(p, 60, 45.8, -5.8, n, M["top"], 66, True)
    L([(-19.8, 69.7, 1), (-19.3, 69.9, .94), (-16.2, 68.9, .64), (-16.2, 68.4, .635), (-15.8, 68.3, .61), (-15.8, 68.7, .60), (-11.1, 67.2, .21), (-11.1, 66.7, .205), (-10.4, 66.4, .148), (-10.4, 66.9, .143), (-8.8, 65.7, .0)], "wall1", 6)
    L([(-8.8, 65.7, 1), (-5.8, 60, .5)], "slope", 6)
    ann(p, 69.7, 51, -19.8, n, M["lights"], 70)
    L([(-25.6, 49.9, 1), (-24.55, 50.1, .82), (-24.55, 50.7, .81), (-23.7, 50.8, .67), (-23.7, 50.2, .66), (-21.55, 50.6, .29), (-21.55, 51.1, .28), (-21.3, 51.1, .24), (-21.3, 50.7, .23), (-19.8, 51, 0)], "city2", 12)
    ann(p, 65.55, 49.8, -25.6, n, M["lights"], 66, True)
    L([(-35, 53.6, 1), (-30.1, 59.8, .48), (-30.1, 59.2, .47), (-29.2, 60.4, .38), (-29.2, 61, .37), (-25.9, 65.55, .02), (-25.6, 65.55, 0)], "low", 6)
    fan(p, 53.6, -35, -37.6, n, M["belly"], down=True)
    L([(-44.4, 4.25, 1), (-41.4, 6.0, .7), (-36.7, 11.6, 0)], "wall1", 1, 12, 40)
    lathe(p, [(-102.6, 2, 4), (-88, 2.55, 3), (-88, 2.95, 3), (-87.2, 2.95, 2.94), (-87.2, 2.6, 2.94), (-73.4, 3.1, 2), (-73.4, 3.55, 2), (-72.6, 3.55, 1.94), (-72.6, 3.15, 1.94), (-58.8, 3.7, 1), (-58.8, 4.15, 1), (-58, 4.15, .94), (-58, 3.75, .94), (-44.4, 4.25, 0)], 12, M["rod"], 3, 0, 40)
    lathe(p, [(-105.2, 1.25, 1), (-104.1, 3.8, .6), (-103.5, 4, .5), (-102.6, 2, 0)], 12, M["wall1"], 1, 0, 40)
    lathe(p, [(-117.6, .03, 1), (-105.2, 1.25, 0)], 6, M["axis"], 3, 0, 60)


def twp(s, M):
    p = Kit(s)
    n = 18
    lathe(p, [(7.0, 3.7, 1), (8.0, 3.28, .66), (8.65, 2.45, .34)], n, M["canvas"], 8, 0, 60)
    lathe(p, [(8.65, 2.45, .30), (9.15, .02, .0)], n, M["canvas"], 8, 0, 60)
    lathe(p, [(4.4, 3.6, 1), (7.0, 3.7, 0)], n, M["ribs"], 8, 0, 60)
    fan(p, 3.6, 4.4, 4.75, 8, M["brown"], down=True)
    lathe(p, [(-.35, .03, 1), (4.15, .34, 0), (4.75, .6, 0)], 5, M["axis"], 3, 0, 60)
    lathe(p, [(1.66, 2.74, 0), (1.84, 2.74, 0), (1.84, 2.56, 0), (1.66, 2.74, 0)], 12, M["rope"], 16, 0, 30)
    rope = lambda a: 5.78 - .20 * abs(math.sin(4 * a))
    P = []
    for i in range(32):
        a, b = i * PI / 16, (i + 1) * PI / 16
        u, v = (np.array((math.cos(t) * 3.79, rope(t), math.sin(t) * 3.79)) for t in (a, b))
        w = np.array((0, .035, 0))
        P += [[v - w, u - w, u + w], [v - w, u + w, v + w]]
    p.tri(np.array(P), np.zeros((64, 3, 2)), M["ropeb"], 60)
    for i in range(24):
        a = (i + .5) * PI / 12
        c = np.array((math.cos(a), 0, math.sin(a)))
        t = np.array((-math.sin(a), 0, math.cos(a))) * .29
        big = i % 3 != 2
        A, B, C = c * 3.81 + t, c * 3.81 - t, c * 3.88
        q = np.array([A + (0, rope(a - .077) + .02, 0), B + (0, rope(a + .077) + .02, 0), C + (0, 4.62 if big else 4.82, 0)])
        q[0][1] = rope(a + .077) + .02; q[1][1] = rope(a - .077) + .02
        u = np.array([(0, 0), (1, 0), (.5, 1)], float)
        p.tri(np.array([q, q[::-1]]), np.array([u, u[::-1]]), M["flagr" if big else "flago"], 1)
    for i in range(32):
        rib(p, (i + .5) * PI / 16, 1.75, 2.7, 4.42, 3.56, .07, M["rope"], i % 2)
    for i in range(8):
        rib(p, i * PI / 4, 1.78, 2.68, 4.55, .3, .04, M["rope"])
    for i in range(4):
        a = i * PI / 2 + PI / 4
        d = np.array((math.cos(a), 0, math.sin(a)))
        t = np.array((-d[2], 0, d[0])) * .06
        q = np.array([d * 1.5 - t, d * 1.5 + t, d * 2.66 + t, d * 2.66 - t]) + (0, 1.74, 0)
        p.face(q, M["rope"], np.zeros((4, 2)))
        p.face(q[::-1] - (0, .02, 0), M["rope"], np.zeros((4, 2)))
    lathe(p, [(1.2, 1.4, 1), (1.7, 1.7, .3), (2.4, 2.09, .0)], 10, M["gond"], 8, 0, 30)
    lathe(p, [(2.4, 2.09, 0), (1.72, 1.6, .29)], 10, M["gond"], 8, 0, 30)
    fan(p, 1.6, 1.72, 1.72, 10, M["basket"])
    fan(p, 1.4, 1.2, 1.12, 10, M["basket"], down=True)
    lathe(p, [(-.05, .1, 1), (.15, .5, .1)], 6, M["gun"], 8, 0, 30)
    fan(p, .5, .15, .24, 6, M["steel"])
    for x in (-.23, .23):
        tub(p, (x, -.275, .15), (x, -.275, -.4), .11, M["gun"], 4, .055)
        for z, r, f in ((.15, .11, 1), (-.4, .055, -1)):
            p.face(np.array([(x + r * math.cos(f * t), -.275 + r * math.sin(f * t), z) for t in np.arange(4) * PI / 2]), M["steel" if f > 0 else "hole"], np.zeros((4, 2)))


def rib(p, a, y0, r0, y1, r1, w, mat, up=True):
    d, t = np.array((math.cos(a), 0, math.sin(a))), np.array((-math.sin(a), 0, math.cos(a)))
    A, B = d * r0 + (0, y0, 0), d * r1 + (0, y1, 0)
    q = np.array([A, B - t * w, B + t * w] if up else [B, A + t * w, A - t * w])
    p.tri(np.array([q, q[::-1]]), np.zeros((2, 3, 2)), mat, 1)


def turret_base(s, M):
    p = Kit(s)
    n = 16
    y = lambda v: 21 * (1 - v)
    R = [(1, .15), (.82, .15), (.79, -.35), (.41, -.35), (.38, .1), (.365, 0), (0, 0)]
    lathe(p, [(y(v), 8.6 - .95 * (1 - v) + o, v) for v, o in R], n, M["tside"], 6, 0, 30)
    lathe(p, [(21, 7.65, .02), (21, 7.9, .02), (21.25, 7.9, .04), (21.25, 7.3, .05)], n, M["tside"], 6, 0, 30)


def turret_dome(s, M):
    p = Kit(s)
    n = 16
    lathe(p, [(21.25, 7.4, .98), (22.2, 7.2, .67), (23.8, 6.7, .34), (24.95, 5.85, .035), (25.1, 5.6, .0)], n, M["dome"], 6, 0, 40)
    lathe(p, [(25.1, 5.6, .48), (26.35, 3.2, .3)], n, M["domec"], 6, 0, 60)
    lathe(p, [(26.35, 3.2, .3), (27, .02, .12)], n, M["domec"], 6, 0, 60)
    k = lambda x, z: (x, 25.12 + (5.6 - abs(z)) * .52 + .07, z)
    p.face(np.array([k(.95, -5.3), k(-.95, -5.3), k(-.95, -4.2), k(-.55, -3.6), k(.55, -3.6), k(.95, -4.2)]), M["dark"], np.zeros((6, 2)))


def turret_gun(s, M):
    p = Kit(s)
    b = np.array([(-3, 21.0, -4.85), (3, 21.0, -4.85), (3, 25.0, -4.85), (-3, 25.0, -4.85)])
    f = np.array([(-3, 22, -9.0), (3, 22, -9.0), (3, 24, -9.0), (-3, 24, -9.0)])
    for i in range(4):
        j = (i + 1) % 4
        p.face([b[j], b[i], f[i], f[j]], M["guard"], [(1, 0), (0, 0), (0, 1), (1, 1)])
    g = f * [.97, 1, 1]
    p.face(f[[1, 0, 3, 2]], M["guard"], [(0, .9), (1, .9), (1, .3), (0, .3)])
    for x in (-1.5, 1.5):
        T = lambda z0, z1, r0, r1, m: p.loft([np.array([(x + r0 * math.cos(t), 23 + r0 * math.sin(t), z0) for t in np.arange(8) * PI / 4]), np.array([(x + r1 * math.cos(t), 23 + r1 * math.sin(t), z1) for t in np.arange(8) * PI / 4])], M[m], 60, None, (False, False))
        T(-9.0, -9.6, .82, .82, "steel"); T(-9.6, -9.6, .82, .55, "steel"); T(-9.6, -9.1, .55, .5, "hole")
        p.face(np.array([(x + .5 * math.cos(-t), 23 + .5 * math.sin(-t), -9.1) for t in np.arange(8) * PI / 4]), M["hole"], np.zeros((8, 2)))
    p.box((0, 23, -9.05), (.35, .5, .12), M["steel"])


BUILDINGS = {
    "b_tb1_hi": tb1,
    "b_tb2_hi": tb2,
    "b_tb3_hi": tb3,
    "b_tb4_hi": tb4,
    "b_tb5_hi": tb5,
    "b_tb6_hi": tb6,
    "b_tb7_hi": tb7,
    "b_tb8_hi": tb8,
    "b_trp_hi": trp,
    "b_tsp_hi": tsp,
    "b_tc1_hi": tc1,
    "b_tc2_hi": tc2,
    "i_tc1_hi": imperial_tc1,
    "i_tc2_hi": imperial_tc2,
    "b_twp_hi": twp,
    "b_ttu_hi": turret_base,
    "b_ttu_hi/1": turret_dome,
    "b_ttu_hi/2": turret_gun,
}


HEIGHTS = {"b_tb1_hi": 2701, "b_tb2_hi": 1459, "b_tb3_hi": 4836, "b_tb4_hi": 2202, "b_tb5_hi": 2048, "b_tb6_hi": 2995,
           "b_tb7_hi": 3994, "b_tb8_hi": 2995, "b_trp_hi": 10752, "b_tsp_hi": 404, "b_tc1_hi": 1028, "b_tc2_hi": 1864,
           "i_tc1_hi": 1028, "i_tc2_hi": 1863, "b_twp_hi": 2342, "b_ttu_hi": 5376, "b_ttu_hi/1": 6912, "b_ttu_hi/2": 6397}


PICTURES = {"lights": (512, 512)}
BRIGHTNESS = {"b_tb6_hi": (0.86, 0.87, 0.95), "b_tb7_hi": (0.86, 0.85, 0.91),
              "b_trp_hi": (0.72, 0.66, 0.7), "b_tc1_hi": (0.84, 0.75, 0.78), "b_tc2_hi": (0.94, 0.94, 0.95),
              "i_tc1_hi": (0.83, 0.74, 0.75), "i_tc2_hi": (0.89, 0.89, 0.89), "b_ttu_hi": (0.92, 0.91, 0.91),
              "b_ttu_hi/1": (0.92, 0.91, 0.91), "b_ttu_hi/2": (0.92, 0.91, 0.91)}
CELLS = {
    "flagr": (8, 8, 256, 256, (0, 0, 1, 1)),
    "flago": (280, 8, 256, 256, (0, 0, 1, 1)),
    "cap": (552, 8, 240, 240, (0, 0, 1, 1)),
    "guard": (808, 8, 208, 240, (0, 0, 1, 1)),
    "gond": (8, 280, 448, 224, (0, 0, 2, 1)),
    "basket": (472, 280, 160, 224, (0, 0, 1, 1)),
    "domec": (648, 280, 168, 224, (0, 0, 1.5, 1)),
    "axis": (832, 280, 88, 224, (0, 0, 2, 1)),
    "eave": (936, 280, 80, 64, (0, 0, 1, 1)),
    "white": (936, 376, 32, 32, (0, 0, 1, 1)),
}
