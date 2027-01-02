import functools

from PIL import Image, ImageFilter

import kit
from taloraan import np, math, PI, Kit, cached, Sheet, at, cap, inset

LIT = (226, 236, 210)
LAMP = .95
WINDOW = {True: [(3, 4), (5, 11), (12, 16), (26, 33), (42, 48), (50, 51), (66, 73), (77, 87), (101, 109), (114, 117)],
          False: [(6, 10), (40, 48), (50, 55), (69, 77), (101, 106), (108, 115)]}
DIM = {True: {(5, 11): .66, (42, 48): .5, (50, 51): .45, (66, 73): .52, (101, 109): .46, (114, 117): .5}, False: {}}
BAND = [(2, 7, .62), (10, 12, .28), (22, 24, .4), (25, 27, .3), (30, 38, .52), (39, 44, .68), (54, 57, .55)]


def sheet(base, seed, w=64, h=64, **k):
    return Sheet(base, seed, w, h, var=.045, grain=.05, streak=0., **k)


def lamp(t, x0, x1, y0, y1, k=1.):
    c = np.array(LIT, float) * k
    t.rect(x0, y0, x1, y1, c * .72)
    t.rect(x0 + .2, y0 + (y1 - y0) * .16, x1 - .2, y1 - (y1 - y0) * .16, c)


@cached
def concrete(v=1):
    t = sheet((150, 150, 151), 701)
    for x0, y0, x1, y1, g in ((0, 0, 9, 11, 100), (9, 14, 22, 23, 124), (22, 3, 39, 30, 146), (39, 0, 64, 18, 160), (39, 18, 50, 30, 142), (50, 18, 64, 44, 158),
                              (0, 23, 18, 50, 150), (18, 44, 36, 64, 148), (36, 50, 44, 64, 126), (44, 44, 64, 64, 163), (0, 50, 18, 64, 134), (18, 30, 26, 44, 134), (37, 30, 50, 44, 146)):
        t.plate(x0, y0, x1, y1, (g, g, g + 1), .25, 1.1, .78)
    t.rect(28, 0, 35, 3, (74, 74, 75))
    t.plate(24.5, 33.5, 38.5, 44, (156, 156, 157), .3, 1.1, .7)
    t.rect(26, 35, 37, 42, (62, 62, 63))
    for y in np.arange(35.5, 42, 1.3):
        t.rect(26, y, 37, y + .55, (86, 86, 88))
    t.rect(9, 51, 16, 53.6, (80, 80, 81))
    return t.out()


@cached
def windows(v=1):
    t = sheet((101, 111, 112), 702, 128, 32)
    for k in (0, 64):
        for x0, x1, a in ((0, 14, 1.12), (14, 24, .94), (24, 30, .84), (30, 42, 1.), (42, 51, 1.05), (51, 64, 1.03)):
            t.plate(k + x0, 0, k + x1, 10, tuple(np.array((101, 111, 112)) * a), .2, 1.12, .75)
        for x0, x1, a in ((0, 12, .97), (12, 20, 1.), (20, 36, 1.13), (36, 45, 1.), (45, 57, 1.12), (57, 64, .92)):
            t.plate(k + x0, 22, k + x1, 32, tuple(np.array((104, 112, 116)) * a), .2, 1.12, .75)
    t.plate(0, 14, 128, 17, (110, 118, 125), .2, 1.15, .8)
    for low, y0, y1 in ((False, 10, 14), (True, 17, 22)):
        t.rect(0, y0, 128, y1, (5, 9, 7))
        for a, b in WINDOW[low]:
            lamp(t, a, b, y0 + 1, y1 - 1, DIM[low].get((a, b), 1.) if low else .48)
    return t.out()


LILAC, SLATE = (129, 126, 141), (112, 119, 125)
PLATES = [(24, 2, 36, 12), (0, 18, 17, 29), (0, 31, 8, 47), (18.5, 31, 24.5, 47), (36.5, 31, 41.5, 47), (43, 31, 56, 47), (17, 48.5, 41.5, 53.5), (43, 18, 49, 29), (1, 48.5, 9, 53.5), (51, 48.5, 62, 53.5)]
VENTS = [(9.2, 11), (29.6, 10.8), (51, 10.8)]


@cached
def walls(v=1):
    t = sheet(SLATE, 703)
    for x0, y0, x1, y1, g in ((0, 0, 17, 17, 1.03), (17, 0, 42, 29, .96), (43, 0, 64, 17, .98), (17, 18, 42, 29, .9), (56, 31, 64, 47, .95), (25, 31, 36, 47, 1.02), (9, 31, 18, 47, 1.02), (49, 18, 64, 29, 1.)):
        t.plate(x0, y0, x1, y1, tuple(np.array(SLATE) * g), .2, 1.08, .82)
    for x0, y0, x1, y1 in PLATES:
        t.plate(x0, y0, x1, y1, LILAC, .3, 1.1, .74)
    t.plate(25, 36, 36, 40, (98, 105, 113), .3, .85, 1.1)
    t.plate(49, 22, 61, 26, (92, 96, 106), .3, .85, 1.1)
    for x, y in VENTS:
        t.plate(x - 1.6, y - 1.4, x + 1.6, y + 1.5, (122, 128, 134), .25)
        t.rect(x - 1, y - .7, x + 1, y + .7, (16, 17, 18))
    t.rect(42, 0, 42.6, 54, (72, 78, 82))
    t.rect(0, 29.4, 17, 30.1, (78, 84, 88)); t.rect(43, 29.4, 64, 30.1, (78, 84, 88))
    t.rect(0, 54, 64, 64, (34, 36, 37))
    for y0, y1, g in ((54, 55, 96), (56.4, 58.6, 74), (59.4, 61, 92), (61.8, 63.2, 66)):
        t.pipe(0, 64, y0, y1, (g, g + 3, g + 4), False)
    for x in (7, 21, 33, 46, 58):
        t.plate(x, 55.6, x + 1.6, 63.6, (88, 92, 94), .25)
    return t.out()


def blended(t, seed, wander=.12, soft=.32):
    h, w = t.a.shape[:2]
    y, x = np.mgrid[:h, :w]
    dx, dy = (((kit.fb(h, w, 9, 9, seed + i, 3) - .5) * 2 * wander * t.k).astype(int) for i in (0, 7))
    a = t.a[np.clip(y + dy, 0, h - 1), (x + dx) % w]
    n = int(4 * soft * t.k)
    a = np.pad(np.pad(a, ((0, 0), (n, n), (0, 0)), "wrap"), ((n, n), (0, 0), (0, 0)), "edge")
    im = Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(soft * t.k))
    t.a = np.asarray(im, float)[n:-n, n:-n] / 255


@cached
def soft_walls(v=1):
    t = sheet(SLATE, 731)
    lilac = tuple(np.array(SLATE) * .3 + np.array(LILAC) * .7)
    for x0, y0, x1, y1, g in ((0, 0, 17, 17, 1.02), (17, 0, 42, 29, .97), (43, 0, 64, 17, .98), (17, 18, 42, 29, .94), (56, 31, 64, 47, .97)):
        t.rect(x0, y0, x1, y1, tuple(np.array(SLATE) * g))
    for x0, y0, x1, y1 in PLATES:
        t.rect(x0, y0, x1, y1, lilac)
    t.rect(25, 36, 36, 40, (105, 111, 119))
    t.rect(49, 22, 61, 26, (101, 106, 114))
    t.rect(42, 0, 42.8, 64, (92, 98, 103))
    t.rect(0, 29.4, 17, 30.1, (98, 104, 109))
    t.rect(43, 29.4, 64, 30.1, (98, 104, 109))
    blended(t, 732)
    for x, y in VENTS:
        t.plate(x - 1.6, y - 1.4, x + 1.6, y + 1.5, (122, 128, 134), .25)
        t.rect(x - 1, y - .7, x + 1, y + .7, (16, 17, 18))
    t.rect(0, 54, 64, 64, (34, 36, 37))
    for y0, y1, g in ((54, 55, 96), (56.4, 58.6, 74), (59.4, 61, 92), (61.8, 63.2, 66)):
        t.pipe(0, 64, y0, y1, (g, g + 3, g + 4), False)
    for x in (7, 21, 33, 46, 58):
        t.plate(x, 55.6, x + 1.6, 63.6, (88, 92, 94), .25)
    return t.out()


@cached
def soft_concrete(v=1):
    t = sheet((152, 152, 153), 733)
    for x0, y0, x1, y1, g in ((0, 0, 9, 11, 112), (9, 14, 22, 23, 128), (22, 3, 39, 30, 148), (39, 0, 64, 18, 158), (39, 18, 50, 30, 145), (50, 18, 64, 44, 157),
                              (18, 44, 36, 64, 149), (36, 50, 44, 64, 132), (44, 44, 64, 64, 161), (0, 50, 18, 64, 138), (18, 30, 26, 44, 138)):
        t.rect(x0, y0, x1, y1, (g, g, g + 1))
    t.rect(28, 0, 35, 3, (92, 92, 93))
    t.rect(9, 51, 16, 53.6, (96, 96, 97))
    blended(t, 734)
    t.plate(24.5, 33.5, 38.5, 44, (156, 156, 157), .3, 1.1, .7)
    t.rect(26, 35, 37, 42, (62, 62, 63))
    for y in np.arange(35.5, 42, 1.3):
        t.rect(26, y, 37, y + .55, (86, 86, 88))
    return t.out()


GREEN, PALE = (96, 104, 104), (145, 149, 155)
PANELS = [(4, 19), (25, 40.5), (45.5, 61)]
SLOTS = [(-4, 3), (19, 25), (39.2, 45.4)]


@cached
def ribbed(v=1):
    t = sheet(PALE, 704)
    for a, b, c in ((3, 13, (136, 142, 149)), (13, 19, (143, 147, 154)), (25, 39.2, (154, 163, 164)), (45.4, 60, (141, 146, 153))):
        t.plate(a, 0, b, 14.6, c, .3, 1.1, .76)
    for a, b in SLOTS + [(60, 67)]:
        t.plate(a, 0, b, 14.6, (89, 92, 97), .25, .8, .9)
    t.rect(0, 14.8, 64, 19.2, (20, 26, 26))
    for a, b, k in BAND:
        lamp(t, a, b, 15.8, 18.2, k + .12)
    t.plate(0, 19.4, 64, 21, (140, 145, 151), .2)
    for a, b in PANELS:
        t.plate(a, 21, b, 61, GREEN, .35, .8, 1.12)
        for y in (30.8, 50.6):
            t.mul(a, y, b, y + .3, .72)
    t.plate(27, 36.4, 38, 40.6, (84, 88, 94), .3, .85, 1.1)
    t.plate(47.5, 22.4, 60, 27, (88, 92, 98), .3, .85, 1.1)
    return t.out()


SPOTS = (11.5, 25.5, 39.5, 53.5)


@cached
def pad(v=1):
    t = sheet((88, 94, 103), 705, k=16)
    n = t.a.shape[0]
    y, x = (np.mgrid[:n, :n] + .5) / 16
    r, a = np.hypot(x - 32, y - 32), np.arctan2(y - 32, x - 32)
    for k in range(4):
        for i in range(4):
            g = t.r.uniform(.9, 1.1)
            t.plate(i * 16, k * 16, i * 16 + 16, k * 16 + 16, tuple(np.array((88, 94, 103)) * g), .2, 1.08, .84)
    t.rect(0, 0, 64, 1.4, (56, 62, 70)); t.rect(0, 62.6, 64, 64, (56, 62, 70)); t.rect(0, 0, 1.4, 64, (56, 62, 70)); t.rect(62.6, 0, 64, 64, (56, 62, 70))
    t.a[(r < 26.4) & (r > 25.9)] *= .6
    for q, w in ((25.2, .5), (9, .42)):
        k = np.clip((w + .06 - np.abs(r - q)) / .12, 0, 1)[..., None]
        t.a = t.a * (1 - k) + np.array((158, 168, 176)) / 255 * k
    for s in (-1, 1):
        t.rect(32 + s * 11 - .9, 31.3, 32 + s * 11 + .9, 32.7, (170, 180, 188))
    t.plate(27, 2, 38, 3.4, (150, 160, 168), .2)
    for s in SPOTS:
        for x0, y0 in ((s - 1.1, 0), (s - 1.1, 62.9), (0, s - 1.1), (62.9, s - 1.1)):
            w, h = (2.2, 1.1) if y0 in (0, 62.9) else (1.1, 2.2)
            t.rect(x0, y0, x0 + w, y0 + h, (240, 242, 244))
    for x0 in (1.8, 60.8):
        for y0 in (1.8, 60.8):
            t.rect(x0, y0, x0 + 1.4, y0 + 1.4, (220, 104, 108))
    return t.out()


@cached
def command(v=1):
    a, b = (139, 142, 150), (135, 135, 148)
    t = sheet(a, 706)
    for k in (0, 32):
        t.plate(k + 4, 0, k + 14, 14, (138, 146, 154), .3, 1.08, .8)
        t.plate(k + 14, 0, k + 27, 14, b, .3, 1.08, .8)
        t.rect(k - 4, 0, k + 4, 14, (164, 166, 172))
        t.plate(k - 1.7, 0, k + 1.7, 14, (92, 90, 92), .3)
        t.plate(k + 30.3, 0, k + 33.7, 14, (92, 90, 92), .3)
    t.rect(0, 14, 64, 27, (12, 12, 13))
    for k in (16, 48):
        for x in np.arange(-10.5, 10.6, 3):
            t.pipe(k + x - .55, k + x + .55, 14, 22.6, (128, 132, 138))
        t.pipe(k - 12.6, k + 12.6, 17.9, 18.8, (112, 116, 122), False)
    t.plate(0, 22.6, 64, 25.2, (164, 172, 176), .3, 1.2, .7)
    t.plate(0, 25.6, 64, 27.6, (196, 206, 208), .3, 1.1, .8)
    t.rect(0, 27.6, 64, 28.6, (84, 84, 90))
    for x0, y0, x1, y1, c, g in ((0, 28.6, 16, 46, a, 1.), (16, 28.6, 24, 42, b, 1.), (16, 42, 37, 48, a, .98), (37, 28.6, 50, 46, a, 1.02), (50, 28.6, 62, 41, (152, 160, 168), 1.), (0, 46, 16, 64, b, 1.02),
                                 (16, 48, 27, 55, (152, 160, 168), 1.), (27, 48, 37, 55, (158, 168, 176), 1.), (16, 55, 24, 64, a, 1.), (24, 55, 44, 64, b, 1.), (37, 46, 50, 55, b, .99), (50, 41, 64, 55, a, 1.)):
        t.plate(x0, y0, x1, y1, tuple(np.array(c) * g), .25, 1.08, .8)
    t.plate(25, 36, 37, 41, (112, 116, 130), .3, .85, 1.1)
    t.plate(49, 48, 56, 52, (114, 115, 128), .3, .85, 1.1)
    for x0, y0, x1, y1 in ((45.6, 37.6, 49, 42.8), (44, 57, 48, 62.5), (49, 57, 55, 60)):
        t.plate(x0 - .6, y0 - .6, x1 + .6, y1 + .6, (156, 158, 166), .3)
        t.rect(x0, y0, x1, y1, (58, 55, 54))
        for y in np.arange(y0 + .5, y1 - .3, 1.1):
            t.rect(x0, y, x1, y + .4, (92, 90, 92))
    return t.out()


@cached
def corridor(v=1):
    t = sheet((146, 146, 146), 707)
    for x0, y0, x1, y1, g in ((0, 0, 14, 13, 150), (14, 1, 31, 18, 126), (31, 0, 37, 23, 148), (42, 0, 64, 23, 154), (0, 13, 12, 19, 112), (0, 42.5, 19, 64, 148), (19, 53, 32, 64, 128), (19, 42.5, 37, 53, 146), (41, 42.5, 64, 56, 150), (41, 56, 64, 64, 138)):
        t.plate(x0, y0, x1, y1, (g, g, g), .25, 1.1, .78)
    for x0, y0, x1, y1 in ((37, 5, 41.5, 23), (37, 42.5, 41, 53)):
        t.pipe(x0, x1, y0, y1, (124, 124, 124))
    for x0, y0, x1, y1 in ((43, 8, 51, 10.6), (10, 43.2, 19, 45.2)):
        t.rect(x0, y0, x1, y1, (66, 66, 66))
    t.rect(0, 23, 64, 40.4, (30, 30, 30))
    for x0, y0, x1, y1, g in MACHINES:
        t.plate(x0, y0, x1, y1, (g, g, g), .35, 1.25, .6)
    for x0, x1, y in ((16.5, 22.5, 24.6), (16.5, 22.5, 28), (37, 41, 25), (1, 17, 37.4), (21, 25, 37.4), (47, 62, 24.4)):
        for x in np.arange(x0, x1, 1.8):
            t.rect(x, y - .5, x + .9, y + .5, (196, 196, 196))
    t.plate(0, 40.4, 64, 42.2, (182, 182, 182), .3)
    return t.out()


MACHINES = [(9, 27, 15.5, 34, 122), (16, 29.6, 22, 36, 104), (23, 33.6, 32, 36, 92), (33, 27, 43, 36.6, 118), (45, 32.6, 53.5, 35.4, 176), (52.5, 26.6, 62.5, 32, 160), (56, 33.4, 63, 37.4, 134), (35, 37.4, 47, 40, 112)]


@cached
def armour(v=1):
    t = sheet((103, 109, 113), 708)
    t.rect(0, 0, 64, 64, (9, 9, 10))
    for y in (-12, 20, 52):
        for x in (0, 32, 64):
            c = np.array((103, 109, 113), float)
            t.rect(x - 16.4, y, x + 16.4, y + 25, c)
            t.plate(x - 14, y + 1.2, x - 3.4, y + 23.8, tuple(c * 1.05), .25, 1.12, .8)
            t.plate(x + 3.4, y + 1.2, x + 14, y + 23.8, tuple(c * .97), .25, 1.12, .8)
            t.mul(x - 14, y + 13, x + 14, y + 13.3, .78)
    t.rivets(3, 3, 61, 3, 5, .8)
    return t.out()


@cached
def tank_wall(v=1):
    t = sheet((94, 94, 95), 709, 32, 32, k=16)
    for x0, x1, g in ((0, 4, 88), (4, 10, 98), (10, 17, 94), (17, 19, 76), (19, 25, 95), (25, 26.4, 72), (26.4, 32, 92)):
        t.plate(x0, 4, x1, 29, (g, g, g + 1), .15, 1.1, .8)
    for y in (13, 17, 23):
        t.mul(0, y, 32, y + .18, .75)
    t.plate(20, 5, 23, 9, (84, 84, 85), .2, .85, 1.1); t.plate(20, 17, 24, 20, (106, 106, 107), .2)
    t.rect(0, 0, 32, 4, (72, 72, 73)); t.plate(0, 0, 32, 1.8, (78, 78, 79), .15); t.plate(0, 2, 32, 3, (142, 143, 144), .15); t.rect(0, 3, 32, 4, (50, 50, 51))
    t.plate(0, 29, 32, 30, (146, 147, 148), .15); t.rect(0, 30, 32, 32, (50, 50, 51))
    return t.out()


@cached
def tank_roof(v=1):
    n = 768
    y, x = (np.mgrid[:n, :n] + .5) / n * 2 - 1
    e = np.max([x * math.cos(k * PI / 4) + y * math.sin(k * PI / 4) for k in range(8)], 0) * 1.03
    g = np.interp(e, [0, .03, .04, .06, .07, .22, .24, .40, .42, .56, .58, .92, .94, 1.0], [140, 140, 60, 60, 112, 114, 100, 104, 126, 126, 88, 72, 56, 132])
    t = sheet((100, 100, 101), 710, 64, 64, k=n / 64)
    a = (np.arctan2(y, x) / (PI / 4) + .5) % 1
    d = np.abs(a - .5) * np.hypot(x, y) * PI / 4
    g = np.where((np.abs(a) < .006 / np.maximum(e, .05)) & (e < .93) | (a > 1 - .006 / np.maximum(e, .05)) & (e < .93), g * .82, g)
    g = np.where((d < .013) & (e > .07) & (e < .94), 150, g)
    for q in (.22, .41, .57, .75):
        g = np.where(np.abs(e - q) < .003, g * .7, g)
    t.a = np.repeat((g * .9 / 255)[..., None], 3, 2) * (1, 1, 1.01)
    return t.out()


@cached
def corrugated(v=1):
    t = sheet((132, 132, 136), 711)
    t.plate(0, 0, 64, 8, (136, 136, 140), .3)
    t.rect(0, 8, 64, 9.4, (24, 24, 25))
    for i in range(32):
        t.pipe(i * 2, i * 2 + 2, 9.4, 37, np.array((126, 126, 130)) * t.r.uniform(.92, 1.08))
    t.rect(59.6, 9.4, 60.6, 40, (60, 60, 62)); t.rect(60.8, 10.6, 62.4, 32, (206, 208, 214)); t.rect(62.6, 9.4, 64, 40, (70, 70, 72))
    t.rect(0, 37, 64, 41, (128, 128, 132)); t.poly([(3.5, 41), (6, 37), (53.5, 37), (56, 41)], (14, 14, 15)); t.rect(0, 40.6, 64, 42, (16, 16, 17))
    t.plate(0, 42, 64, 44.4, (152, 152, 156), .3)
    t.rect(0, 44.4, 64, 64, (106, 106, 110))
    for a, b in GRILLES:
        grille(t, a, 46, b, 62)
    return t.out()


GRILLES = [(3, 18), (23, 38), (43.5, 58.5)]


def grille(t, x0, y0, x1, y1, n=4, dark=(22, 22, 23), bar=(74, 74, 77)):
    t.plate(x0 - .8, y0 - .8, x1 + .8, y1 + .8, (126, 126, 130), .3)
    t.rect(x0, y0, x1, y1, dark)
    h = (y1 - y0) / n
    for i in range(1, n):
        t.plate(x0, y0 + h * i - h * .22, x1, y0 + h * i + h * .22, bar, .25)


@cached
def plain(c, seed, step=16, v=1):
    t = sheet(c, seed)
    for i in range(int(64 / step)):
        for j in range(int(64 / step)):
            t.plate(i * step, j * step, i * step + step, j * step + step, tuple(np.array(c) * t.r.uniform(.92, 1.08)), .25, 1.1, .8)
    return t.out()


@cached
def box_skin(v=1):
    t = sheet((106, 106, 107), 713, 32, 32, k=16)
    for x0, y0, x1, y1, g in ((4, 0, 13, 11, 106), (13, 0, 28, 8, 112), (13, 8, 28, 15, 106), (4, 11, 13, 24, 109), (13, 15, 28, 24, 111), (4, 24, 15, 32, 106), (15, 24, 20, 32, 117), (20, 24, 28, 32, 107)):
        t.rect(x0, y0, x1, y1, (g, g, g + 1))
    for x0, x1, g in ((0, 2, 76), (2, 3, 58), (3, 4, 84), (28, 29, 66), (29, 32, 80)):
        t.rect(x0, 0, x1, 32, (g, g, g + 1))
    return t.out()


@cached
def hatch_skin(v=1):
    t = sheet((104, 104, 105), 726, 64, 64)
    for q, g in (([(0, 0), (64, 0), (53, 11), (11, 11)], 122), ([(64, 0), (64, 64), (53, 53), (53, 11)], 106), ([(0, 64), (64, 64), (53, 53), (11, 53)], 84), ([(0, 0), (11, 11), (11, 53), (0, 64)], 106)):
        t.poly(q, (g, g, g + 1))
    for q in ([(0, 0), (2.4, 0), (12, 9.6), (9.6, 12), (0, 2.4)], [(64, 0), (64, 2.4), (54.4, 12), (52, 9.6), (61.6, 0)], [(0, 64), (0, 61.6), (9.6, 52), (12, 54.4), (2.4, 64)], [(64, 64), (61.6, 64), (52, 54.4), (54.4, 52), (64, 61.6)]):
        t.poly(q, (168, 168, 170))
    t.rect(9.6, 9.6, 54.4, 54.4, (172, 172, 174))
    t.rect(12, 12, 52, 52, (58, 58, 59))
    t.plate(15, 15, 49, 49, (112, 112, 113), .4)
    t.plate(20, 18, 44, 26, (170, 170, 172), .3)
    t.rect(22, 20.4, 42, 23.8, (14, 14, 15))
    t.plate(20, 30, 44, 45, (126, 126, 127), .4)
    return t.out()


@cached
def bars(v=1, n=14, dark=(12, 12, 13), bar=(84, 84, 86), frame=(112, 112, 114)):
    t = sheet(frame, 727)
    t.plate(0, 0, 64, 64, frame, .6)
    t.rect(3, 6, 61, 58, dark)
    w = 58 / n
    for i in range(n):
        x = 3 + w * (i + .5)
        t.pipe(x - w * .24, x + w * .24, 6, 58, bar)
    return t.out()


@cached
def louvres(v=1, n=5, dark=(26, 26, 27), bar=(104, 104, 107), frame=(100, 100, 102)):
    t = sheet(frame, 728)
    t.plate(0, 0, 64, 64, frame, .8)
    t.rect(4, 4, 60, 60, dark)
    h = 56 / n
    for i in range(n):
        y = 4 + h * (i + .5)
        t.plate(4, y - h * .3, 60, y + h * .3, bar, .7)
    return t.out()


@cached
def machine(v=1):
    t = sheet((112, 112, 114), 729)
    t.plate(0, 0, 64, 64, (112, 112, 114), .6)
    t.rect(3, 5, 61, 59, (12, 12, 13))
    for a, b, x, y, g in ((.06, .12, .1, .9, 92), (.16, .20, .1, .9, 60), (.24, .33, .1, .9, 66), (.37, .41, .1, .9, 92), (.46, .56, .3, .74, 124), (.60, .64, .1, .9, 60), (.68, .72, .1, .9, 60), (.76, .92, .1, .34, 62), (.86, .94, .4, .72, 44)):
        t.plate(a * 64, x * 64, b * 64, y * 64, (g, g, g + 1), .6)
    return t.out()


@cached
def silo(v=1):
    t = sheet((112, 112, 112), 714, 16, 64, k=20)
    t.plate(0, 0, 16, 3, (128, 128, 128), .2); t.rect(0, 3, 16, 4.6, (72, 72, 72))
    for x0, y0, x1, y1, g in ((0, 5, 5.4, 18, 116), (0, 18, 5.4, 34.6, 110), (10.6, 5, 16, 14, 108), (10.6, 14, 16, 34.6, 118), (5.4, 32, 10.6, 34.6, 116), (5.4, 4.6, 10.6, 32, 96)):
        t.plate(x0, y0, x1, y1, (g, g, g), .14, 1.1, .8)
    t.rect(6.5, 5, 9.5, 31, (8, 8, 8))
    t.rect(0, 34.6, 16, 36.6, (70, 70, 70)); t.plate(0, 36.8, 16, 41.2, (126, 126, 126), .2); t.plate(6.6, 37.6, 9.4, 40.4, (92, 92, 92), .2)
    t.rect(0, 41.4, 16, 64, (10, 10, 10))
    for a, b in ((0, 1.05), (2.95, 5.05), (6.95, 9.05), (10.95, 13.05), (14.95, 16)):
        t.pipe(a, b, 43, 62.6, (142, 142, 142))
    t.plate(0, 62.4, 16, 64, (60, 60, 60), .15)
    t.a *= .94
    return t.out()


def mats(s):
    m = {}
    for k, a in dict(conc=concrete(), win=windows(), wall=walls(), swall=soft_walls(), sconc=soft_concrete(), rib=ribbed(), pad=pad(), com=command(), cor=corridor(), arm=armour(), tank=tank_wall(), troof=tank_roof(), corr=corrugated(),
                     skin=box_skin(), silo=silo(), hatch=hatch_skin(), bars=bars(), ebars=bars(1, 13, (20, 20, 21), (74, 74, 76), (80, 80, 82)), louv=louvres(1, 5), slot=louvres(1, 9, (24, 24, 25), (88, 88, 90), (70, 70, 72)), slats=louvres(1, 4), mach=machine(), bun=plain((92, 92, 93), 721), end=plain((74, 74, 75), 724), stop=plain((122, 122, 122), 725), hull=plain((104, 104, 108), 722, 8), gun=plain((64, 64, 66), 723)).items():
        m[k] = s.mat(k, (1, 1, 1), 0, .85, 0, 0, s.texture(a))
    for k, c in dict(black=(9, 9, 10), dark=(44, 45, 47), iron=(76, 78, 81), steel=(118, 122, 127), pale=(150, 154, 160), white=(236, 240, 238), red=(220, 90, 92), grey=(112, 112, 115), light=(140, 140, 143),
                     blind=(60, 60, 62), iron2=(34, 34, 36), mid=(92, 92, 95), mid2=(118, 118, 122), low=(74, 74, 76), edge=(128, 128, 131), frame=(182, 184, 188)).items():
        m[k] = s.mat(k, tuple((np.array(c) / 255) ** 2.2), 0, .75)
    m["lamp"] = s.mat("lamp", (1, .84, .58), 0, .6, LAMP)
    return m


def quad(x0, x1, z0, z1):
    return np.array([(x0, z1), (x1, z1), (x1, z0), (x0, z0)], float)


def ears(q):
    q = np.asarray(q, float)
    cross = lambda a, b, c: (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
    n = list(range(len(q)))
    turn = np.sign(sum(q[i - 1][0] * q[i][1] - q[i][0] * q[i - 1][1] for i in n))
    out = []
    while len(n) > 3:
        for i in range(len(n)):
            a, b, c = n[i - 1], n[i], n[(i + 1) % len(n)]
            if cross(q[a], q[b], q[c]) * turn <= 1e-9:
                continue
            if any(min(cross(q[a], q[b], q[k]) * turn, cross(q[b], q[c], q[k]) * turn, cross(q[c], q[a], q[k]) * turn) >= 0 for k in n if k not in (a, b, c)):
                continue
            break
        out.append((a, b, c))
        n.pop(i)
    return out + [tuple(n)]


WHOLE = ((0, 1, 0, 1),)


def repeated(n, rim, ratio):
    if ratio < 1.05:
        return None
    pitch = (1 - 2 * rim) / n
    left, cuts = max(n, round((ratio - 2 * rim) / pitch)), []
    while left:
        take = min(left, n)
        cuts.append([rim, rim + take * pitch])
        left -= take
    if len(cuts) == 1 or cuts[-1][1] < 1 - rim - 1e-6:
        cuts[-1] = [1 - rim - (cuts[-1][1] - rim), 1 - rim]
    cuts[0][0], cuts[-1][1] = 0, 1
    return laid(cuts)


def laid(cuts, sizes=None):
    sizes = sizes or [b - a for a, b in cuts]
    ends = np.r_[0, np.cumsum(sizes)] / sum(sizes)
    return [(a, b, *cut) for a, b, cut in zip(ends, ends[1:], cuts)]


def rimmed(rim, ratio):
    if ratio < 1.3:
        return None
    return laid([(0, rim), (rim, 1 - rim), (1 - rim, 1)], [rim, ratio - 2 * rim, rim])


def machined(ratio):
    extra = max(0, round((ratio - 1) / .285))
    if not extra:
        return None
    left, right = (extra + 1) // 2, extra // 2
    return laid([(0, .43)] + [(.145, .43)] * left + [(.43, .58)] + [(.58, .74)] * (2 * right) + [(.58, 1)])


class Face:
    def __init__(f, p, corners, mat, bottom=(0, 1), top=None, v=(1, 0)):
        f.p, f.corners, f.mat, f.a, f.b, f.v = p, corners, mat, bottom, top or bottom, v
        x = [np.array(c, float) for c in corners(0)]
        f.ahead = ((x[1] - x[0]) if np.linalg.norm(x[1] - x[0]) > 1e-6 else x[2] - x[3]) * np.sign(bottom[1] - bottom[0])

    def at(f, u, v, d=0., edge=0.):
        a, b, c, e = f.corners(d)
        t = (v - f.v[0]) / (f.v[1] - f.v[0])
        l, r = f.a[0] + (f.b[0] - f.a[0]) * t, f.a[1] + (f.b[1] - f.a[1]) * t
        k = min(max((u - l) / (r - l), edge), 1 - edge) if abs(r - l) > 1e-9 else 0
        left, right = a + (e - a) * t, b + (c - b) * t
        return left + (right - left) * k, (l + (r - l) * k, v)

    def put(f, pts, mat=None, ang=20, area=None, edge=0.):
        P, U = zip(*(f.at(*q, edge) for q in pts))
        P, U = np.array(P), np.array(U)
        turned = (f.a[1] < f.a[0]) != (f.v[1] > f.v[0])
        if turned:
            P, U = P[::-1], U[::-1]
        T = area or [(0, i, i + 1) for i in range(1, len(P) - 1)]
        if area and turned:
            n = len(P) - 1
            T = [tuple(n - i for i in t[::-1]) for t in area]
        f.p.tri(np.array([P[list(t)] for t in T]), np.array([U[list(t)] for t in T]), mat or f.mat, ang)

    def ends(f):
        return min(f.a + f.b), max(f.a + f.b)

    def limits(f, v):
        k = (v - f.v[0]) / (f.v[1] - f.v[0])
        return sorted(a + (b - a) * k for a, b in zip(f.a, f.b))

    def shown(f, u0, u1, v):
        a, b = f.limits(v)
        return (min(u1, b) - max(u0, a)) / (u1 - u0)

    def posts(f, w, v0, v1, d0, d1, mat=None):
        (a, b), (c, d) = f.limits(v0), f.limits(v1)
        f.plate([(c - .01, v1), (c + w, v1), (a + w, v0), (a - .01, v0)], d0, d1, mat)
        f.plate([(d - w, v1), (d + .01, v1), (b + .01, v0), (b - w, v0)], d0, d1, mat)

    def picture(f, u0, u1, v0, v1, d, mat, part=(0, 1, 0, 1)):
        P = np.array([f.at(u, v, d)[0] for u, v in ((u0, v1), (u1, v1), (u1, v0), (u0, v0))])
        U = np.array([(part[0], part[3]), (part[1], part[3]), (part[1], part[2]), (part[0], part[2])], float)
        if (f.a[1] < f.a[0]) != (f.v[1] > f.v[0]):
            P, U = P[::-1], U[::-1]
        T = [(0, 1, 2), (0, 2, 3)]
        f.p.tri(np.array([P[list(t)] for t in T]), np.array([U[list(t)] for t in T]), mat, 20)

    def panel(f, u0, u1, v0, v1, d0, d1, mat, side, across=None, down=None):
        q = [(u0, v1), (u1, v1), (u1, v0), (u0, v0)]
        for (a, b), (c, e) in zip(q, q[1:] + q[:1]):
            f.put([(c, e, d1), (a, b, d1), (a, b, d0), (c, e, d0)], side)
        if across or down:
            for a, b, s0, s1 in across or WHOLE:
                for c, e, r0, r1 in down or WHOLE:
                    f.picture(u0 + (u1 - u0) * a, u0 + (u1 - u0) * b, v0 + (v1 - v0) * c, v0 + (v1 - v0) * e, d1, mat, (s0, s1, r0, r1))
        else:
            f.picture(u0, u1, v0, v1, d1, mat)

    def bands(f, rows, mat=None):
        lo, hi = f.ends()
        last = None
        for v0, v1, d, *m in rows:
            if last is not None and abs(last - d) > 1e-6:
                f.put([(lo, v0, d), (hi, v0, d), (hi, v0, last), (lo, v0, last)], mat)
            f.put([(lo, v1, d), (hi, v1, d), (hi, v0, d), (lo, v0, d)], m[0] if m else mat)
            last = d

    def plate(f, pts, d0, d1, mat=None, side=None, skip=()):
        pts = [tuple(q) for q in pts]
        lo, hi = f.ends()
        if max(q[0] for q in pts) <= lo + 1e-6 or min(q[0] for q in pts) >= hi - 1e-6:
            return
        turn = sum(pts[i - 1][0] * pts[i][1] - pts[i][0] * pts[i - 1][1] for i in range(len(pts)))
        pts = pts if turn < 0 else pts[::-1]
        edge = .012 if d0 >= 0 else 0
        f.put([(*q, d1) for q in pts], mat, area=ears(pts) if len(pts) > 4 else None, edge=edge)
        for i in range(len(pts)):
            j = (i + 1) % len(pts)
            if i not in skip:
                f.put([(*pts[j], d1), (*pts[i], d1), (*pts[i], d0), (*pts[j], d0)], side or mat, edge=edge)

    def box(f, u0, u1, v0, v1, d0, d1, mat=None, side=None):
        if d0 >= 0 and f.shown(u0, u1, (v0 + v1) / 2) < .4:
            return
        f.plate([(u0, v1), (u1, v1), (u1, v0), (u0, v0)], d0, d1, mat, side)

    def tiles(f):
        lo, hi = f.ends()
        a, b = sorted(f.v)
        return [(i, j) for i in range(math.floor(lo + 1e-6), math.ceil(hi - 1e-6)) for j in range(math.floor(a + 1e-6), math.ceil(b - 1e-6))]

    def clip(f, v0, v1):
        a, b = sorted(f.v)
        return max(v0, a), min(v1, b)


def side(p, low, y0, high, y1, j, mat, *k, **w):
    n = len(low)

    def corners(d):
        a, b = at(low, y0, d), at(high, y1, d)
        return a[j], a[(j + 1) % n], b[(j + 1) % n], b[j]
    return Face(p, corners, mat, *k, **w)


def flat(p, a, b, c, d, mat, *k, **w):
    q = [np.array(x, float) for x in (a, b, c, d)]
    out = np.cross(q[2] - q[0], q[3] - q[1])
    out /= np.linalg.norm(out)
    return Face(p, lambda h: [x + out * h for x in q], mat, *k, **w)


def lid(p, ring, y, mat, u=(0, 1), v=(1, 0)):
    (x0, z1), (x1, _), (_, z0), _ = ring
    return flat(p, (x0, y, z1), (x1, y, z1), (x1, y, z0), (x0, y, z0), mat, u, v=v)


def t(x):
    return x / 64


WAY = (-1, -1, 1, -1)


def turn(way, *pairs):
    return [q if way > 0 else q[::-1] for q in pairs]


def panelled(f, d=.08, depth=.16, details=False):
    f.bands([(0, t(54), 0), (t(54), t(55.2), d), (t(55.2), 1, -depth)])
    for i, _ in f.tiles() if details else ():
        for x, y in VENTS:
            f.box(i + t(x - 1.6), i + t(x + 1.6), t(y - 1.4), t(y + 1.5), 0, d * 2.2)
        for y0, y1 in ((56.2, 58.8), (59.3, 61.2), (61.6, 63.6)):
            f.box(i, i + 1, t(y0), t(y1), -depth, -.03)
        for x in (7, 21, 33, 46, 58):
            f.box(i + t(x), i + t(x + 1.6), t(55.2), t(63.9), -depth, d)


def sheeted(f):
    lo, hi = f.ends()
    a, b = sorted(f.v)
    f.put([(lo, b, 0), (hi, b, 0), (hi, a, 0), (lo, a, 0)])


def slabbed(f, d=.1, every=True):
    lo, hi = f.ends()
    a, b = sorted(f.v)
    f.put([(lo, b, 0), (hi, b, 0), (hi, a, 0), (lo, a, 0)])
    for i, j in f.tiles():
        for x0, y0, x1, y1 in ((0, 23, 18, 50), (39, 0, 64, 18), (44, 44, 64, 64), (22, 3, 39, 30)) if every else ():
            v0, v1 = f.clip(j + t(y0), j + t(y1))
            if v1 > v0:
                f.box(i + t(x0 + .5), i + t(x1 - .5), v0, v1, 0, d)
        v0, v1 = f.clip(j + t(33.5), j + t(44))
        if v1 - v0 > .1:
            f.box(i + t(24.5), i + t(38.5), v0, v1, 0, d * 2.4)


def windowed(f, d=.035, lip=.03):
    lo, hi = f.ends()
    for v, a, b in ((0, lip, 0), (1, 0, lip)):
        f.put([(lo, v, a), (hi, v, a), (hi, v, b), (lo, v, b)])
    f.bands([(0, 2 / 32, lip), (2 / 32, 10 / 32, 0), (10 / 32, 14 / 32, -d), (14 / 32, 17 / 32, 0), (17 / 32, 22 / 32, -d), (22 / 32, 30 / 32, 0), (30 / 32, 1, lip)])


def gs1(s, M):
    p = Kit(s)
    A, B, C, D = quad(-12.36, 12.36, -10.24, 10.24), quad(-10.94, 10.94, -9.07, 9.07), quad(-14.77, 14.77, -11.96, 11.96), quad(-5.61, 5.61, -4.55, 4.55)
    for j in range(4):
        panelled(side(p, A, 0, B, 5.26, j, M["wall"], *turn((-1, 1, 1, 1)[j], (0, 2), (.12, 1.88))))
        sheeted(side(p, B, 5.26, C, 8.53, j, M["conc"], *turn((-1, 1, 1, 1)[j], (.26, 1.74), (0, 2)), v=(1, -1)))
        windowed(side(p, C, 8.53, C, 9.98, j, M["win"], *turn(WAY[j], (0, 2))))
        sheeted(side(p, C, 9.98, D, 13.07, j, M["conc"], *turn(WAY[j], (0, 2), (.62, 1.38)), v=(1, -1)))
    sheeted(lid(p, D, 13.07, M["conc"], (2, 0), (1, -1)))


def gs2(s, M):
    p = Kit(s)
    A, B = quad(-15.38, 15.2, -15.93, 15.68), quad(-12.01, 11.85, -12.45, 12.45)
    F, w, y = quad(-11.32, 11.17, -11.55, 11.55), .3, 3.28
    I = quad(-12.01 + w, 11.85 - w, -12.45 + w, 12.45 - w)
    for j in range(4):
        panelled(side(p, A, -.03, B, 4.49, j, M["wall"], *turn((-1, 1, 1, 1)[j], (0, 2), (.23, 1.8))), .1, .2)
        a, b = at(B, 4.49), at(I, 4.49)
        k = (j + 1) % 4
        flat(p, a[j], a[k], b[k], b[j], M["rib"], (0, 2), v=(t(8), 0)).bands([(0, t(8), 0)])
        f = side_in(p, F, y, I, 4.49, j, M["rib"])
        f.bands([(0, t(14.8), 0), (t(14.8), t(19.2), -.06), (t(19.2), t(21), .05), (t(21), 1, 0)])
    g = lid(p, F, y, M["pad"], (0, 2), (2, 0))
    g.put([(0, 2, 0), (2, 2, 0), (2, 0, 0), (0, 0, 0)])
    n = 24
    c = [(math.cos(2 * PI * k / n) * 25.8 / 64, math.sin(2 * PI * k / n) * 25.8 / 64) for k in range(n)]
    for a in (.5, 1.5):
        for b in (.5, 1.5):
            g.put([(a + x, b - z, .12) for x, z in c])
            for k in range(n):
                (x0, z0), (x1, z1) = c[k], c[(k + 1) % n]
                g.put([(a + x1, b - z1, .12), (a + x0, b - z0, .12), (a + x0 * 1.03, b - z0 * 1.03, 0), (a + x1 * 1.03, b - z1 * 1.03, 0)], ang=40)


def side_in(p, low, y0, high, y1, j, mat):
    k = (j + 1) % 4

    def corners(d):
        a, b = at(low, y0, -d), at(high, y1, -d)
        return a[k], a[j], b[j], b[k]
    return Face(p, corners, mat, (.07, 1.93), (0, 2))


def gs4(s, M):
    p = Kit(s)
    A, B = quad(-4.99, 5.01, -4.94, 5.06), quad(-2.87, 2.88, -2.82, 2.93)
    for j in range(4):
        f = side(p, A, .04, B, 10.04, j, M["com"], (1, 0), (.79, .21))
        f.bands([(0, t(14), 0), (t(14), t(22.6), -.2), (t(22.6), t(25.4), .02), (t(25.4), t(27.6), .16), (t(27.6), t(28.6), -.04), (t(28.6), 1, 0)])
        for k in (0, 32, 64):
            f.box(t(k - 4), t(k + 4), 0, t(14), 0, .1)
            f.box(t(k - 1.7), t(k + 1.7), 0, t(14), .1, .2)
            f.plate([(t(k - 10), t(22.6)), (t(k + 10), t(22.6)), (t(k + 3.4), t(17.5)), (t(k + 3.4), t(14)), (t(k - 3.4), t(14)), (t(k - 3.4), t(17.5))], -.2, 0, M["pale"], M["steel"])
        for x0, y0, x1, y1 in ((0, 28.6, 16, 46), (50, 28.6, 62, 41), (16, 48, 37, 55), (0, 46.4, 16, 64), (37, 28.6, 44, 46)):
            f.box(t(x0 + .3), t(x1 - .3), t(y0 + .3), t(y1 - .3), 0, .07)
        for x0, y0, x1, y1 in ((45, 37, 49.6, 43.4), (43.4, 56.4, 48.6, 63.1), (49, 56.4, 55.6, 60.6)):
            f.box(t(x0), t(x1), t(y0), t(y1), 0, .16)
    f = flat(p, (-2.87, 10.04, -2.82), (-2.87, 10.04, 2.93), (2.88, 10.04, 2.93), (2.88, 10.04, -2.82), M["wall"], (.01, .65), v=(.85, .18))
    f.put([(.01, .85, 0), (.65, .85, 0), (.65, .18, 0), (.01, .18, 0)])
    for x0, y0, x1, y1 in PLATES[1:4]:
        f.box(t(x0 + .7), t(x1), t(y0), t(y1), 0, .08)


def ribs(f, d=.2):
    lo, hi = f.ends()
    a, b = sorted(f.v)
    for j in range(math.floor(a), math.ceil(b)):
        f.bands([(j, j + t(14.6), -d * .5), (j + t(14.6), j + t(19.3), -d), (j + t(19.3), j + t(21), .08), (j + t(21), j + t(61), -d), (j + t(61), j + 1, .04)])
        for i in range(math.floor(lo), math.ceil(hi)):
            for x0, x1 in ((3, 19), (25, 39.2), (45.4, 60)):
                f.box(i + t(x0), i + t(x1), j, j + t(14.6), -d * .5, .06)
            for x0, x1 in ((-3, 4), (19, 25), (40.5, 45.5)):
                f.box(i + t(x0), i + t(x1), j + t(21), j + t(61), -d, .04)
            f.box(i + t(27), i + t(38), j + t(36.4), j + t(40.6), -d, -d * .4)
        f.box(math.ceil(hi) + t(-3), math.ceil(hi) + t(4), j + t(21), j + t(61), -d, .04)
        f.posts(t(2.4), j + t(21), j + t(61), -d, .04)


def gs5(s, M):
    p = Kit(s)
    A, B, C = quad(-6.68, 6.62, -6.65, 6.65), quad(-3.95, 3.9, -3.92, 3.92), quad(-1.66, 1.61, -1.36, 1.36)
    for j in range(4):
        ribs(side(p, A, .04, B, 13.34, j, M["rib"], (.08, 1.9), (.5, 1.58), v=(1, -1)))
        windowed(side(p, B, 13.34, C, 15.46, j, M["win"], *turn(WAY[j], (0, 1), (.31, .69))))
    slabbed(lid(p, C, 15.46, M["conc"], (1, 0), (0, 1)), .05)


def gs6(s, M):
    p = Kit(s)
    A, B = quad(-12.27, 13.01, -2.37, 2.4), quad(-12.27, 13.01, -1.45, 1.41)
    for j in (0, 2):
        f = side(p, A, .05, B, 2.05, j, M["cor"], (4, 0) if j == 0 else (0, 4))
        f.bands([(0, t(23), 0), (t(23), t(40.4), -.18), (t(40.4), t(42.2), .06), (t(42.2), 1, 0)])
        for i in range(4):
            for x0, y0, x1, y1, _ in MACHINES:
                f.box(i + t(x0), i + t(x1), t(y0), t(y1), -.18, -.02)
            for x0, y0, x1, y1 in ((0, 0, 14, 12.6), (42.5, 0, 64, 7.4), (31.4, .4, 36.6, 23), (0, 46, 18.6, 64), (41.4, 42.6, 63.6, 55.6)):
                f.box(i + t(x0), i + t(x1), t(y0), t(y1), 0, .05)
            for x0, y0, x1, y1 in ((37.2, 5, 41.4, 23), (37, 42.4, 41, 53)):
                f.box(i + t(x0), i + t(x1), t(y0), t(y1), 0, .1)
    for j in (1, 3):
        slabbed(side(p, A, .05, B, 2.05, j, M["conc"], *turn(1 if j == 1 else -1, (0, 2), (.44, 1.6)), v=(1, -1)), .05)
    a = at(B, 2.05)
    f = flat(p, a[1], a[2], a[3], a[0], M["conc"], (.77, 2), v=(0, 4))
    f.put([(.77, 4, 0), (2, 4, 0), (2, 0, 0), (.77, 0, 0)])
    for i in range(4):
        f.box(1 + t(24.5), 1 + t(38.5), i + t(33.5), i + t(44), 0, .16)
        f.box(1 + t(.5), 1 + t(17.5), i + t(23.5), i + t(49.5), 0, .06)
        f.box(1 + t(44.5), 1 + t(62), i + t(44.5), i + t(63.5), 0, .06)


def gs8(s, M):
    p = Kit(s)
    A, B = quad(-2.95, 3.05, -2.87, 3.13), quad(-1.66, 1.76, -2.39, 2.65)
    for j in range(4):
        panelled(side(p, A, .02, B, 2.42, j, M["swall"], *turn(1 if j == 1 else -1, (0, 1), (.22, .78) if j % 2 == 0 else (.08, .92))), .045, .09, True)
    slabbed(lid(p, B, 2.42, M["sconc"], (1, 0), (0, 1)), .05, False)


def gs9(s, M):
    p = Kit(s)
    A, B = quad(-3.32, 3.29, -4.25, 4.39), quad(-1.41, 1.38, -2.01, 2.14)
    half = [(17.6, 20), (32, 20), (32, 26), (28.8, 26), (32, 42.5), (32, 45), (20, 45)]
    d = .26
    for j in range(4):
        f = side(p, A, .03, B, 27.48, j, M["arm"], (0, 1), (.26, .74), v=(1, -1))
        f.bands([(-1, 1, -d, M["black"])])
        for row in range(-3, 2):
            y = row * 32
            for x in (-32, 0, 32):
                for m in (-1, 1):
                    q = []
                    for a, b in half:
                        a = x + 32 + m * (a - 32)
                        q.append((t(a), min(max(t(b + y), -1), 1)))
                    if len({v for _, v in q}) > 1:
                        q = [k for i, k in enumerate(q) if k != q[i - 1]]
                        f.plate(q, -d, 0, None, M["dark"])
            for x in (16.5, 48.5):
                v0, v1 = f.clip(t(y + 12), t(y + 46))
                if v1 > v0:
                    f.box(t(x - .65), t(x + .65), v0, v1, -d, .05, M["steel"], M["iron"])
        f.bands([(-1, -1 + t(1.6), .08)])
    slabbed(lid(p, B, 27.48, M["conc"], (1, 0)), .07)


def octagon(r):
    k = r * 2.45 / 5.91
    return np.array([(-k, r), (k, r), (r, k), (r, -k), (k, -r), (-k, -r), (-r, -k), (-r, k)], float)


def ful(s, M):
    p = Kit(s)
    A, B, w = octagon(6.1), octagon(5.91), 1 / 32
    for j in range(8):
        f = side(p, A, 0, B, 4.2, j, M["tank"])
        f.bands([(0, 2 * w, .02), (2 * w, 3 * w, .14), (3 * w, 4 * w, -.05), (4 * w, 29 * w, 0), (29 * w, 30 * w, .14), (30 * w, 1, .02)])
        for x0, x1, h in ((0, 3.8, .09), (17, 19, .09), (25, 26.4, .09), (4.3, 9.7, .05)):
            f.box(x0 * w, x1 * w, 4 * w, 29 * w, 0, h)
    rim, low, top = octagon(5.93), octagon(5.7), octagon(.32)
    R = [(at(rim, 4.2), None), (at(rim, 4.34), None), (at(low, 4.34), None), (at(low, 4.28), None), (at(top, 5.4), None)]
    U = lambda q: (q[0] / 11.86 + .5, q[2] / 11.86 + .5)
    for (a, _), (b, _) in zip(R[:-1], R[1:]):
        for j in range(8):
            k = (j + 1) % 8
            P = [a[j], a[k], b[k], b[j]]
            p.face(P, M["troof"], [U(q) for q in P])
    for j in range(8):
        a, b = at(octagon(5.6), 4.2)[j], at(octagon(.3), 5.38)[j]
        rail(p, (a + at(octagon(5.6), 4.2)[(j + 1) % 8]) / 2, (b + at(octagon(.3), 5.38)[(j + 1) % 8]) / 2, .16, .12, M["light"])
    c = at(octagon(.42), 5.5)
    e = at(octagon(.42), 5.3)
    for j in range(8):
        p.face([e[j], e[(j + 1) % 8], c[(j + 1) % 8], c[j]], M["light"])
    p.face(c, M["light"], [(0, 0)] * 8)
    block(p, -2.4, .4, 0, .16, -8.4, -6, M["dark"])
    for x in (-1.98, -1.32, -.66, 0):
        round_bar(p, (x - .02, .34, -8.2), (x - .02, .34, -5.9), .27, M["light"])
    for z in (-8.28, -6.5):
        block(p, -2.36, .36, .1, .42, z - .07, z + .07, M["iron"])


def rail(p, a, b, w, h, mat):
    a, b = np.array(a, float), np.array(b, float)
    along = (b - a) / np.linalg.norm(b - a)
    across = np.cross(along, (0, 1, 0))
    across /= np.linalg.norm(across)
    up = np.cross(across, along)
    if up[1] < 0:
        up = -up
    A = [a - across * w / 2, a - across * w / 2 + up * h, a + across * w / 2 + up * h, a + across * w / 2]
    B = [q + b - a for q in A]
    for i in range(3):
        p.face([A[i], A[i + 1], B[i + 1], B[i]][::-1], mat)
    p.face(A, mat)


def round_bar(p, a, b, r, mat, n=12):
    a, b = np.array(a, float), np.array(b, float)
    c = 2 * PI * np.arange(n) / n
    ring = lambda q: np.c_[q[0] + r * np.cos(c), q[1] + r * np.sin(c), np.full(n, q[2])]
    A, B = ring(a), ring(b)
    k = np.roll(np.arange(n), -1)
    P = np.concatenate([np.stack([A, B[k], B], 1), np.stack([A, A[k], B[k]], 1)])
    p.tri(P, np.zeros((len(P), 3, 2)), mat, 60)
    p.face(A[::-1], mat, [(0, 0)] * n)
    p.face(B, mat, [(0, 0)] * n)


def block(p, x0, x1, y0, y1, z0, z1, mat, bottom=False):
    a, b = at(quad(x0, x1, z0, z1), y0), at(quad(x0, x1, z0, z1), y1)
    for j in range(4):
        k = (j + 1) % 4
        p.face([a[j], a[k], b[k], b[j]], mat)
    p.face(b, mat)
    if bottom:
        p.face(a[::-1], mat)


def arch(x0, x1, y0, y1, r, n=5):
    q = [(x1, y0)]
    q += [(x1 - r + r * math.cos(a), y1 - r + r * math.sin(a)) for a in np.linspace(0, PI / 2, n)]
    q += [(x0 + r + r * math.cos(a), y1 - r + r * math.sin(a)) for a in np.linspace(PI / 2, PI, n)]
    return q + [(x0, y0)]


def ibar(s, M):
    p = Kit(s)
    z0, z1 = -8.9, 9.1
    f = flat(p, (3, 0, z1), (3, 0, z0), (3, 6, z0), (3, 6, z1), M["corr"], (8, 0))
    f.bands([(0, t(8), .1), (t(8), t(9.4), -.05), (t(9.4), t(37), .04), (t(37), t(42), -.08), (t(42), t(44.4), .16), (t(44.4), 1, -.04)])
    g = flat(p, (-3, 0, z0), (-3, 0, z1), (-1.05, 6, z1), (-1.05, 6, z0), M["corr"], (0, 8), v=(1.58, 0))
    g.bands([(0, t(8), .1), (t(8), t(9.4), -.05), (t(9.4), t(37), .04), (t(37), t(42), -.08), (t(42), t(44.4), .16), (t(44.4), 1, -.04), (1, 1 + t(8), .1), (1 + t(8), 1 + t(9.4), -.05), (1 + t(9.4), 1.58, .04)])
    r = flat(p, (3, 6, z1), (3, 6, z0), (-1.05, 6, z0), (-1.05, 6, z1), M["corr"], (8, 0), v=(0, .53))
    r.bands([(0, t(8), .06), (t(8), t(9.4), -.03), (t(9.4), .53, .02)])
    for z in (7.6, 2.6, -2.4, -7.4):
        buttress(p, z, M)
    for way, z, end in ((1, z1, 10.), (-1, z0, -9.8)):
        gable(p, way, z, end, M)


def buttress(p, z, M):
    a, b = z - .5, z + .5
    f = flat(p, (4.6, 0, b), (4.6, 0, a), (3, 6, a), (3, 6, b), M["gun"], (0, 1))
    f.bands([(0, 1, 0, M["light"])])
    for v0, v1 in ((.04, .30), (.36, .62), (.68, .94)):
        f.picture(.14, .86, v0, v1, .02, M["slats"])
    for q in ([(3, 0, b), (4.6, 0, b), (3, 6, b)], [(4.6, 0, a), (3, 0, a), (3, 6, a)]):
        p.face(q, M["gun"], [(0, 1), (.3, 1), (.15, 0)])
    for w, m in ((b, 1), (a, -1)):
        for off in (.22, .5):
            q = [(4.6 - off, 0, w), (4.6 - off - .1, 0, w), (3, 6 * (1 - (off + .1) / 1.6), w), (3, 6 * (1 - off / 1.6), w)]
            strip = [np.array(k) + (0, 0, m * .02) for k in q]
            p.face(strip if m < 0 else strip[::-1], M["mid"])


def gable(p, way, z, end, M):
    left = lambda y: -3 + 1.95 * y / 6

    def put(q, mat, d=0., tris=None):
        P = [np.array((x, y, z + way * d)) for x, y in q]
        for one in tris or ears(q):
            a, b, c = (P[i] for i in one)
            n = np.cross(b - a, c - a)[2]
            p.face([a, b, c] if n * way > 0 else [a, c, b], mat, [((q[i][0] + 3) / 6, 1 - q[i][1] / 6) for i in (one if n * way > 0 else (one[0], one[2], one[1]))])

    def wall(q, d0, d1, mat, closed=True):
        for i in range(len(q) - (0 if closed else 1)):
            (xa, ya), (xb, yb) = q[i], q[(i + 1) % len(q)]
            e = [(xa, ya, z + way * d0), (xb, yb, z + way * d0), (xb, yb, z + way * d1), (xa, ya, z + way * d1)]
            p.face(e if way > 0 else e[::-1], mat)

    door = arch(-.73, 2.53, 0, 3.62, .6, 6)
    put([(-1.05, 6), (-3, 0), (-.73, 0)] + door[::-1][1:] + [(3, 0), (3, 6)], M["gun"])
    wall(door, 0, -.5, M["blind"], False)
    inner = arch(-.02, 1.82, 0, 2.86, .5, 6)
    put(door[::-1] + inner, M["iron2"], -.5)
    wall(inner, -.5, -1.1, M["dark"], False)
    put(inner, M["black"], -1.1)
    put([(.2, .06), (1.6, .06), (1.6, .42), (.2, .42)], M["dark"], -1.05)
    for i in range(7):
        x = .28 + i * .18
        put([(x, .1), (x + .09, .1), (x + .09, .36), (x, .36)], M["pale"], -1.03)
    for y0, y1 in ((.12, .72), (.98, 2.98)):
        q = [(left(y0) + .12, y0), (-.86, y0), (-.86, y1), (left(y1) + .12, y1)]
        put(q, M["mid2"], .08)
        wall(q, .08, 0, M["blind"])
    q = [(2.66, 0), (3, 0), (3, 3.62), (2.66, 3.62)]
    put(q, M["edge"], .1); wall(q, .1, 0, M["blind"])
    hood = [(3.6, z), (4.6, end), (5.6, end), (6, z)]
    for (ya, za), (yb, zb) in zip(hood[:-1], hood[1:]):
        q = [(-1, ya, za), (3, ya, za), (3, yb, zb), (-1, yb, zb)]
        p.face(q if way > 0 else q[::-1], M["gun"], [(0, 1), (.7, 1), (.7, .8), (0, .8)])
    for x in (-1, 3):
        q = [(x, y, w) for y, w in hood]
        p.face(q if (x > 0) != (way > 0) else q[::-1], M["gun"], [(0, 1), (.2, 1), (.2, .8), (0, .8)])
    for y0, y1, m, d in ((4.62, 5.02, M["mid"], .05), (5.32, 5.42, M["black"], .02), (5.06, 5.28, M["mid2"], .03), (5.46, 5.58, M["mid2"], .03)):
        w = end + way * d
        q = [(-.86, y0, w), (2.86, y0, w), (2.86, y1, w), (-.86, y1, w)]
        p.face(q if way > 0 else q[::-1], m)


def con(s, M):
    p = Kit(s)
    z0, z1 = -2.2, 2.1
    P = [(-1, 0), (1, 0), (3, .6), (3, 1.4), (1, 2), (-1, 2), (-3, 1.4), (-3, .6)]
    w = 1 / 32
    for i in range(8):
        (xa, ya), (xb, yb) = P[i], P[(i + 1) % 8]
        c = (xa, ya, z1), (xa, ya, z0), (xb, yb, z0), (xb, yb, z1)
        if i in (2, 6):
            f = flat(p, *c, M["hull"], (0, 1))
            for a, b, x, y in ((0, 1, 0, .1), (0, 1, .9, 1), (0, .09, .1, .9), (.91, 1, .1, .9)):
                f.put([(a, y, 0), (b, y, 0), (b, x, 0), (a, x, 0)], M["grey"])
            for a, b in zip([(.09, .1), (.91, .1), (.91, .9), (.09, .9)], [(.91, .1), (.91, .9), (.09, .9), (.09, .1)]):
                f.put([(*a, -.3), (*b, -.3), (*b, 0), (*a, 0)], M["blind"])
            f.put([(.09, .9, -.3), (.91, .9, -.3), (.91, .1, -.3), (.09, .1, -.3)], M["black"])
            for a, b, x, y, h in ((.09, .91, .47, .55, -.08), (.12, .30, .18, .40, -.14), (.36, .52, .16, .44, -.2), (.58, .66, .1, .47, -.1), (.70, .88, .2, .42, -.16), (.14, .24, .60, .84, -.18), (.30, .55, .62, .78, -.12), (.62, .72, .58, .9, -.2), (.76, .88, .62, .82, -.14)):
                f.box(a, b, x, y, -.3, h, M["dark"], M["blind"])
            for a, x in ((.4, .3), (.46, .3), (.62, .24), (.8, .7), (.84, .7), (.36, .7)):
                f.box(a, a + .025, x, x + .07, -.25, -.06, M["pale"])
            continue
        f = flat(p, *c, M["skin"], (0, 2), v=(0, 1))
        f = Face(p, lambda d, c=f.corners: [c(d)[k] for k in (3, 0, 1, 2)], M["skin"], (0, 1), v=(1, -1)) if i != 0 else None
        if i == 0:
            q = [np.array(k, float) for k in c]
            p.face(q, M["skin"], [(0, -1), (0, 1), (1, 1), (1, -1)])
            continue
        f.bands([(-1, 1, 0)])
        for a, b in ((4.1 * w, 27.9 * w),):
            f.box(a, b, -1, 1, 0, .06)
    for way, z in ((1, z1), (-1, z0)):
        hatch(p, way, z, M)


def hatch(p, way, z, M):
    for h in (-1, 1):
        q = [(h, 0, z), (h * 3, .6, z), (h * 3, 1.4, z), (h, 2, z)]
        p.face(q if h * way > 0 else q[::-1], M["skin"], [(0, 1), (1, .76), (1, .24), (0, 0)] if h * way > 0 else [(0, 0), (1, .24), (1, .76), (0, 1)])
    f = flat(p, (-way, 0, z), (way, 0, z), (way, 2, z), (-way, 2, z), M["hatch"], (0, 1))
    f.put([(0, 1, 0), (1, 1, 0), (1, 0, 0), (0, 0, 0)])
    f.box(t(15), t(49), t(15), t(49), 0, .06)
    f.box(t(20), t(44), t(18), t(26), .06, .1)


def stor(s, M):
    p = Kit(s)
    for one in ([(1.27, 1.88), (4.07, 1.98), (5.03, -.66), (2.82, -2.38), (.49, -.82)], [(-3.29, 1.94), (-.63, 1.04), (-.66, -1.76), (-3.34, -2.6), (-4.96, -.32)]):
        A = np.array(one, float)
        a, b = 6.5 / 16, 9.5 / 16
        for j in range(5):
            f = side(p, A, -.06, A, 11.92, j, M["silo"], (1, 0))
            f.bands([(0, t(3), .06), (t(3), t(4.6), -.06)])
            f.put([(0, t(4.6), 0), (1, t(4.6), 0), (1, t(4.6), -.06), (0, t(4.6), -.06)])
            for u0, u1, v0, v1 in ((0, a, t(4.6), t(34.6)), (b, 1, t(4.6), t(34.6)), (a, b, t(31), t(34.6))):
                f.put([(u0, v1, 0), (u1, v1, 0), (u1, v0, 0), (u0, v0, 0)])
            f.put([(a, t(31), -.24), (b, t(31), -.24), (b, t(4.6), -.24), (a, t(4.6), -.24)])
            f.put([(a, t(31), 0), (a, t(31), -.24), (a, t(4.6), -.24), (a, t(4.6), 0)])
            f.put([(b, t(31), -.24), (b, t(31), 0), (b, t(4.6), 0), (b, t(4.6), -.24)])
            f.bands([(t(34.6), t(34.6), 0), (t(34.6), t(36.6), -.08), (t(36.6), t(41.4), .1), (t(41.4), t(62.4), -.42), (t(62.4), 1, .06)])
            for k in range(5):
                column(f, k / 4, 1.05 / 16, t(41.4), t(62.4))
        top = at(A, 11.92, .06)
        p.face(top, M["stop"], [(x / 8, y / 8) for x, _, y in top])


def column(f, c, r, v0, v1, n=4):
    e = [(c + r * math.cos(a), -.32 + .3 * math.sin(a)) for a in np.linspace(PI, 0, n)]
    for (a, x), (b, y) in zip(e[:-1], e[1:]):
        f.put([(a, v1, x), (b, v1, y), (b, v0, y), (a, v0, x)], ang=60)


def blast(p, f, M, ratio=1.):
    keep = 1 / max(ratio, 1)
    hold = lambda q, marks: [(m + (u - m) * keep, v) for (u, v), m in zip(q, marks)]
    mirror = lambda q: [(1 - u, v) for u, v in q]
    O = [(.055, 1), (.185, .24), (.225, .15), (.775, .15), (.815, .24), (.945, 1)]
    I = [(.105, 1), (.215, .30), (.25, .22), (.75, .22), (.785, .30), (.895, 1)]
    marks = [.08, .2, .2, .8, .8, .92]
    O, I = hold(O, marks), hold(I, marks)
    s, e = O[2][0], O[3][0]
    for q in ([(0, 1), O[0], O[1], O[2], (s, 0), (0, 0)], [O[2], O[3], (e, 0), (s, 0)], [O[5], (1, 1), (1, 0), (e, 0), O[3], O[4]]):
        T = ears(q)
        for one in T:
            k = [q[i] for i in one]
            turn = (k[1][0] - k[0][0]) * (k[2][1] - k[0][1]) - (k[1][1] - k[0][1]) * (k[2][0] - k[0][0])
            f.put([(*x, 0) for x in (k if turn < 0 else k[::-1])], M["bun"])
    D, R = -.62, .24
    for i in range(5):
        a, b, c, d = O[i], I[i], I[i + 1], O[i + 1]
        f.put([(*a, R), (*b, R), (*c, R), (*d, R)], M["mid"])
        f.put([(*a, 0), (*a, R), (*d, R), (*d, 0)], M["mid"])
        f.put([(*b, R), (*b, D), (*c, D), (*c, R)], M["mid"])
    f.put([(*x, D) for x in (I[0], I[5], I[4], I[3], I[2], I[1])], M["blind"])
    E = D + .26
    L = [[(.118, .93), (.146, .93), (.243, .34), (.222, .30)], [(.222, .30), (.243, .34), (.262, .30), (.254, .225)], [(.262, .30), (.300, .30), (.312, .225), (.254, .225)],
         [(.392, .93), (.425, .93), (.330, .30), (.312, .225), (.300, .30)], [(.330, .30), (.468, .30), (.468, .225), (.312, .225)], [(.468, .93), (.4955, .93), (.4955, .225), (.468, .225)]]
    foot, head, post, core = .11, .21, .41, .5
    marks = [[foot, foot, head, head], [head] * 4, [head, .31, .31, head], [post, post, .31, .31, .31], [.31, core, core, .31], [core] * 4]
    for q in [hold(q, m) for q, m in zip(L, marks)]:
        f.plate(q, D, E, M["mid2"]); f.plate(mirror(q), D, E, M["mid2"])
    q = hold([(.108, .988), (.4955, .988), (.4955, .93), (.118, .93)], [foot, core, core, foot])
    f.plate(q, D, E + .05, M["frame"]); f.plate(mirror(q), D, E + .05, M["frame"])
    f.panel(.27, .73, .025, .125, 0, .12, M["bars"], M["mid2"], repeated(14, 3 / 64, ratio))


def ibun(s, M, wide=3.6, deep=2.4):
    p = Kit(s)
    w, l = wide / 3.6, deep / 2.4
    A, B = quad(-4.5 * w, 4.5 * w, -4.27 * l, 4.27 * l), quad(-4.5 * w, 4.5 * w, -3.6 * l, 3.6 * l)
    for j in (0, 2):
        blast(p, side(p, A, 0, B, 3.6, j, M["bun"]), M, w)
    r = lid(p, B, 3.6, M["bun"], (0, 1))
    r.bands([(0, 1, 0)])
    roof(r, .25, .75, M, w, l)
    for a, b, c, d in ((.04, .20, .58, .90), (.06, .21, .12, .48), (.80, .96, .64, .92), (.79, .94, .1, .55)):
        r.box(a, b, c, d, 0, .1, M["bun"])
    for way in (-1, 1):
        X, Y = sorted((way * 4.5 * w, way * 8.1 * w)), sorted((way * 4.5 * w, way * 7.2 * w))
        C, D = quad(*X, -5.4 * l, 5.4 * l), quad(*Y, -4.5 * l, 4.5 * l)
        for j in range(4):
            f = side(p, C, 0, D, 4.5, j, M["bun" if j % 2 == 0 else "end"])
            f.bands([(0, 1, 0)])
            if j % 2 == 0:
                e = (lambda u: u) if (way > 0) == (j == 0) else (lambda u: 1 - u)
                b = lambda a, b, v0, v1, h, m: f.box(*sorted((e(a), e(b))), v0, v1, 0, h, M[m])
                k = 1 / max(w, 1)
                b(.03, .03 + .24 * k, .05, .95, .1, "mid")
                for v0, v1 in ((.08, .275), (.305, .485), (.515, .695), (.725, .92)):
                    b(.03 + .055 * k, .03 + .145 * k, v0, v1, .13, "lamp")
                f.panel(*sorted((e(.36), e(.66))), .16, .88, 0, .08, M["slot"], M["bun"])
                q = [(e(.76), 1), (e(.98), 1), (e(.86), .1), (e(.74), .1)]
                f.plate(q, 0, .14, M["bun"])
            elif (j == 1) == (way > 0):
                f.panel(.27, .73, .55, .87, 0, .14, M["ebars"], M["low"], repeated(13, 3 / 64, l))
                f.panel(.27, .73, .08, .44, 0, .14, M["louv"], M["low"])
                m = (lambda a, b: (a, b)) if way > 0 else (lambda a, b: (1 - b, 1 - a))
                for (a, b), v0, v1 in ((m(.03, .14), .10, .44), (m(.04, .20), .58, .90), (m(.80, .96), .55, .90), (m(.80, .95), .08, .42)):
                    f.box(a, b, v0, v1, 0, .08, M["end"])
        g = lid(p, D, 4.5, M["bun"])
        g.bands([(0, 1, 0)])
        for v0, v1 in ((.03, .16), (.22, .345), (.68, .80), (.845, .97)):
            g.panel(.1, .9, v0, v1, 0, .16, M["bars"], M["mid2"], repeated(14, 3 / 64, w), rimmed(.1, l))
        g.panel(.1, .9, .37, .505, 0, .16, M["mach"], M["mid2"], machined(w), rimmed(.08, l))
        g.panel(.1, .9, .527, .655, 0, .16, M["slats"], M["mid2"], rimmed(.0625, w), repeated(4, .0625, l))


def roof(f, u0, u1, M, w, l):
    for v0, v1, m in ((.055, .245, "bars"), (.285, .495, "mach"), (.535, .715, "slats"), (.75, .937, "bars")):
        across = machined(w) if m == "mach" else rimmed(.0625, w) if m == "slats" else repeated(14, 3 / 64, w)
        f.panel(u0, u1, v0, v1, 0, .16, M[m], M["mid2"], across, repeated(4, .0625, l) if m == "slats" else rimmed(.1, l))


BUNKERS = {f"i_bun_{wide * 100:.0f}x{deep * 100:.0f}": (wide, deep) for wide, deep in
           ((1.8, 1.68), (2.4, 1.6), (3.27, 2.18), (3.6, 4.115), (4.32, 2.4), (4.32, 2.88), (4.5, 9.0), (4.8, 3.2), (5.4, 3.6), (5.76, 3.84), (6.0, 4.0), (6.0, 6.0))}
BUILDINGS = dict(b_gs1_hi=gs1, b_gs2_hi=gs2, b_gs4_hi=gs4, b_gs5_hi=gs5, b_gs6_hi=gs6, b_gs8_hi=gs8, b_gs9_hi=gs9, b_ful_hi=ful, i_bar_hi=ibar, b_con_hi=con, b_stor_hi=stor, i_bun_hi=ibun)
HEIGHTS = {"b_gs1_hi": 3346, "b_gs2_hi": 1149, "b_gs4_hi": 2569, "b_gs5_hi": 3959, "b_gs6_hi": 526,
           "b_gs8_hi": 619, "b_gs9_hi": 7036, "b_ful_hi": 1382, "i_bar_hi": 1536, "b_con_hi": 512,
           "b_stor_hi": 3052, "i_bun_hi": 1152}
FOOTPRINTS = {"b_gs1_hi": (7560, 6126), "b_gs2_hi": (7826, 8095), "b_gs4_hi": (2560, 2560), "b_gs5_hi": (3405, 3405),
              "b_gs6_hi": (6472, 1221), "b_gs8_hi": (1536, 1536), "b_gs9_hi": (1695, 2212), "b_ful_hi": (3123, 3712),
              "i_bar_hi": (1946, 5069), "b_con_hi": (1536, 1101), "b_stor_hi": (2557, 1172), "i_bun_hi": (4147, 2765)}
PICTURES = {name: (256, 256) for name in ("sconc", "slats", "gun", "stop", "bars", "ebars", "louv", "slot", "mach", "bun", "end")}
BRIGHTNESS = {"b_gs1_hi": ((0.432, 0.443, 0.393), (0.404, 0.411, 0.363)),
              "b_gs2_hi": ((0.556, 0.568, 0.501), (0.503, 0.516, 0.455)),
              "b_gs4_hi": ((0.527, 0.537, 0.478), (0.457, 0.467, 0.418)),
              "b_gs5_hi": ((0.518, 0.529, 0.472), (0.518, 0.529, 0.472)),
              "b_gs6_hi": ((0.62, 0.63, 0.56), (0.62, 0.63, 0.56)),
              "b_gs8_hi": ((0.559, 0.568, 0.501), (0.496, 0.504, 0.447)),
              "b_gs9_hi": ((0.563, 0.566, 0.506), (0.488, 0.491, 0.437)),
              "b_ful_hi": ((0.379, 0.406, 0.374), (0.592, 0.646, 0.591)),
              "i_bar_hi": ((0.543, 0.561, 0.515), (0.607, 0.627, 0.583)),
              "b_con_hi": ((0.432, 0.462, 0.438), (0.575, 0.615, 0.578)),
              "b_stor_hi": ((0.561, 0.573, 0.508), (0.72, 0.732, 0.653)),
              "i_bun_hi": ((0.28, 0.28, 0.27), (0.292, 0.299, 0.286))}
for name, (wide, deep) in BUNKERS.items():
    BUILDINGS[name] = functools.partial(ibun, wide=wide, deep=deep)
    HEIGHTS[name] = 1152
    FOOTPRINTS[name] = (round(wide * 1152), round(deep * 1152))
    BRIGHTNESS[name] = BRIGHTNESS["i_bun_hi"]
