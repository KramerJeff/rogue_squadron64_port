import math

import numpy as np

from paint import Sheet, box, circle, draw, stain

HULL = (0.450, 0.468, 0.482)
RUST = (0.17, 0.15, 0.13)
SOOT = (0.054, 0.055, 0.057)
BARE = (0.30, 0.30, 0.30)
PIT = (0.02, 0.02, 0.021)


def worn(s, flow=(0.7, 7.0), grime=0.20, streaks=0.17):
    s.colour *= (0.94 + 0.12 * s.noise(3.0))[..., None]
    s.weather(flow=flow, grime=grime, streaks=streaks)
    return s


def drips(s, spots, wide=0.35, long=6.0, amount=0.5):
    for x, y in spots:
        stain(s, box(x - wide / 2, y - long, x + wide / 2, y), SOOT, amount, wide * 0.7)
        stain(s, box(x - wide / 4, y - long * 0.55, x + wide / 4, y), RUST, amount * 0.5, wide * 0.4)


def side():
    s = Sheet((-28, 27), (46, 74), 36, HULL, seed=301)
    centre = [11.05, 10.2, 4.5, -1.0, -2.85, -5.2]
    s.tone(box(-2.3, 60.6, 3.2, 72.6), -0.17)
    for x in (9.0, 6.6, 3.2, 0.6, -2.3):
        s.groove([(x, 60.6), (x, 73.5)], width=0.08, dark=0.6)
    s.groove([(-6.0, 60.6), (12.2, 60.6)], width=0.07, dark=0.5)
    s.outline([(-3.2, 53.2), (-3.2, 59.6), (-2.6, 60.2), (10.6, 60.2), (11.1, 59.7), (11.1, 53.0), (10.6, 52.4), (-2.6, 52.6)], width=0.09, dark=0.75)
    s.groove([(13.35, 50), (13.35, 74)], [(12.3, 50), (12.3, 74)], [(-6.2, 50), (-6.2, 74)], [(-7.25, 50), (-7.25, 74)], width=0.10, dark=0.8)
    s.outline(box(17.0, 59.1, 20.5, 64.1), width=0.08, dark=0.6)
    s.outline(box(-15.7, 61.2, -11.7, 65.2), width=0.08, dark=0.6)
    for x in (24.4, 22.4, 21.5, 15.9):
        s.groove([(x, 51.5), (x, 70)], width=0.05, dark=0.35)
    for x in (-9.8, -17.9, -18.7, -22.8):
        s.groove([(x, 51.5), (x, 72)], width=0.05, dark=0.35)
    s.groove([(-7.3, 57.4), (-11.0, 57.4)], [(-17.2, 60.2), (-27.4, 60.2)], [(-19.0, 57.0), (-17.4, 52.6)], [(-19.0, 57.0), (-27.4, 57.0)], width=0.06, dark=0.55)
    s.outline(box(-27.0, 61.6, -24.4, 64.2), width=0.06, dark=0.5)
    s.groove([(20.9, 51.4), (20.9, 57.0), (26.0, 57.0)], width=0.06, dark=0.5)
    s.rivets(*[(x, 51.9) for x in np.arange(-26, 26, 1.4)], radius=0.07)
    s.rivets(*[(x, z) for x in (12.8, -6.7) for z in np.arange(52, 73, 1.3)], radius=0.07)
    drips(s, [(x, 70.4) for x in centre], long=9.0, amount=0.55)
    drips(s, [(x, 65.1) for x in (10.5, 7.1, 6.1, 0.7)], long=10.0, amount=0.6)
    drips(s, [(x, 64.0) for x in (24.4, 22.4, 21.5, 15.9)], long=9.0, amount=0.55)
    drips(s, [(x, 64.6) for x in (-9.8, -17.9, -18.7, -22.8)], long=8.5, amount=0.55)
    drips(s, [(x, 53.0) for x in (23.8, 22.9, 19.0, -10.6, -14.6, -15.3, -16.0)], long=2.4, amount=0.5)
    drips(s, [(-4.95, 52.3), (12.8, 60), (-6.7, 62)], wide=0.9, long=8, amount=0.4)
    s.soot(box(-29, 45, 28, 51.4), 0.45, 0.6)
    return worn(s)


def roof():
    s = Sheet((-9.6, 9.6), (-28, 27), 28, np.array(HULL) * 1.02, seed=307)
    s.groove([(-10, 13.2), (10, 13.2)], [(-10, -7.1), (10, -7.1)], width=0.12, dark=0.8)
    s.outline(box(-8.0, -5.6, 8.0, 12.0), box(-5.2, 14.4, 5.2, 24.8), box(-5.2, -26, 5.2, -8.6), width=0.09, dark=0.55)
    s.groove([(0, -5.6), (0, 12)], [(-8, 3.0), (8, 3.0)], width=0.07, dark=0.45)
    s.patches(26, ((-7, -26), (7, 26)), amount=0.14, smallest=0.8, largest=3.6, step=0.4)
    for y in (18.5, 21.5, -11.0, -16.5, -21.0):
        s.grille((-1.0, y), (2.0, 0.9), 4)
    s.rivets(*[(x, y) for x in (-7.6, 7.6) for y in np.arange(-5, 12, 1.2)], radius=0.07)
    return worn(s, (3, 3), 0.34, 0.2)


def end(low, seed, holes=True):
    def made():
        s = Sheet((-8, 8), low, 30, np.array(HULL) * 0.92, seed=seed)
        s.outline(box(-5.8, 52.6, 5.8, 65.8), width=0.1, dark=0.7)
        s.groove([(-5.8, 60.8), (5.8, 60.8)], [(-3.9, 52.6), (-3.9, 65.8)], [(3.9, 52.6), (3.9, 65.8)], width=0.08, dark=0.6)
        for x, y in ((-3.4, 63.8), (1.6, 63.8), (-3.4, 61.4), (1.8, 61.3)) if holes else ():
            s.grille((x, y), (1.8, 1.0), 4)
        for x in (-4.9, 4.9) if holes else ():
            s.hole(box(x - 0.5, 61.4, x + 0.5, 62.6), PIT, 1.0)
        s.patches(14, ((-5.6, 52.8), (5.6, 65.4)), amount=0.18, smallest=0.6, largest=2.0, step=0.3)
        ring = lambda r: [(math.cos(math.tau * i / 40) * r, 49 + math.sin(math.tau * i / 40) * r) for i in range(41)]
        s.groove(ring(3.2), width=0.08, dark=0.6)
        drips(s, [(-3.0, 61.2), (2.8, 61.2), (-5.0, 61.2), (5.0, 61.2)], long=7, amount=0.6)
        return worn(s, (0.6, 5))
    return made


def cheek():
    s = Sheet((-0.5, 20), (47.5, 61.5), 58, HULL, seed=317)
    s.groove([(7.9, 61), (8.6, 57.0), (4.6, 56.0), (4.2, 52.2)], [(4.2, 52.2), (-0.5, 52.2)], width=0.07, dark=0.85)
    s.groove([(13.2, 61), (13.2, 56.9), (15.2, 53.6), (15.2, 49.5)], width=0.06, dark=0.75)
    s.groove([(4.2, 52.2), (15.2, 51.7), (19.6, 52.4)], width=0.06, dark=0.7)
    s.outline(box(9.0, 57.4, 12.2, 58.9), width=0.05, dark=0.5)
    s.outline(box(0.6, 58.2, 3.6, 59.6), width=0.05, dark=0.5)
    s.outline(box(5.2, 49.8, 8.2, 51.4), width=0.05, dark=0.5)
    ring = [(11.8 + math.cos(math.tau * i / 48) * 3.15, 54.1 + math.sin(math.tau * i / 48) * 3.15) for i in range(49)]
    s.groove(ring, width=0.12, dark=0.9)
    petals = [math.radians(100 + 27 * i) for i in range(4)]
    for a in petals[:-1]:
        s.plate([(11.8 + math.cos(b) * reach, 54.1 + math.sin(b) * reach) for b, reach in ((a + 0.04, 3.5), (a + 0.04, 5.3), (a + 0.24, 5.5), (a + 0.43, 5.3), (a + 0.43, 3.5))], 0.9, -0.12)
    s.soot(circle(11.8, 54.1, 3.6), 0.30, 0.6)
    stain(s, circle(8.4, 55.0, 2.6), SOOT, 0.5, 0.7)
    s.rivets(*[(x, 59.3) for x in np.arange(4.4, 8, 0.6)], *[(17.0, z) for z in np.arange(50.5, 55, 0.6)], radius=0.045)
    drips(s, [(2.3, 55.8), (6.6, 57.7), (10.6, 57.2), (15.6, 55.8)], wide=0.35, long=4.0, amount=0.5)
    s.soot(box(-1, 47, 20, 49.8), 0.45, 0.4)
    return worn(s, (0.5, 4))


def brow():
    s = Sheet((-9, 9), (-0.5, 20), 46, np.array(HULL) * 1.02, seed=331)
    s.outline([(-5.0, 0.7), (5.0, 0.7), (4.6, 8.6), (4.0, 12.4), (-4.0, 12.4), (-4.6, 8.6)], width=0.08, dark=0.85)
    s.groove([(-4.6, 8.6), (4.6, 8.6)], [(0, 8.6), (0, 12.4)], [(-3.8, 14.0), (3.8, 14.0)], width=0.06, dark=0.65)
    s.outline(box(-3.6, 1.5, -0.4, 7.2), box(0.5, 1.5, 3.5, 7.2), box(-3.2, 9.3, -1.0, 11.6), box(1.2, 9.3, 3.2, 11.6), box(-2.6, 14.6, 2.6, 16.2), width=0.05, dark=0.5)
    s.grille((-0.3, 2.0), (0.7, 1.4), 4)
    s.grille((-2.9, 10.2), (1.4, 0.7), 4)
    s.rivets(*[(x, 12.9) for x in np.arange(-3.6, 3.7, 0.6)], *[(x, 18.2) for x in np.arange(-3, 3.1, 0.6)], radius=0.045)
    s.soot(box(-4, 16.6, 4, 18.0), 0.55, 0.35)
    s.soot(box(-6, -1, 6, 0.6), 0.4, 0.4)
    return worn(s, (0.6, 3))


def limb(high, seed, breaks):
    def made():
        s = Sheet((-5.4, 5.4), high, 46, HULL, seed=seed)
        bottom = high[0]
        for x in (-2.35, 2.35):
            s.groove([(x, bottom), (x, 5)], width=0.08, dark=0.7)
        for x in (-1.0, 1.0):
            s.groove([(x, bottom + 4), (x, -5.5)], width=0.06, dark=0.55)
        for z in breaks:
            s.groove([(-4, z), (4, z)], width=0.1, dark=0.85)
            s.rivets(*[(x, z + 0.5) for x in np.arange(-2.8, 2.9, 0.8)], radius=0.07)
            stain(s, box(-3.6, z - 1.6, 3.6, z), SOOT, 0.6, 0.4)
        s.patches(16, ((-3, bottom + 1), (3, -4)), amount=0.14, smallest=0.5, largest=1.8, step=0.25)
        s.soot(circle(0, 0, 5.3), 0.42, 0.7)
        drips(s, [(-2.6, -5.0), (1.8, -5.2), (0.2, -4.8)], wide=0.5, long=7, amount=0.45)
        return worn(s, (0.5, 5), 0.24, 0.18)
    return made


def foot():
    s = Sheet((0, 46), (0, 22), 30, np.array(HULL) * 0.96, seed=353)
    for x in np.arange(2.3, 46, 5.75):
        s.groove([(x, 0), (x, 4.0)], width=0.09, dark=0.6)
    s.groove([(-1, 3.9), (47, 3.9)], [(-1, 7.6), (47, 7.6)], [(-1, 10.6), (47, 10.6)], width=0.12, dark=0.8)
    drips(s, [(x, 10.4) for x in np.arange(1, 46, 3.1)], wide=0.6, long=2.6, amount=0.5)
    drips(s, [(x, 3.8) for x in np.arange(0.6, 46, 2.3)], wide=0.7, long=3.4, amount=0.5)
    s.soot(box(-1, -1, 47, 0.8), 0.6, 0.4)
    stain(s, box(-1, -1, 47, 2.6), RUST, 0.25, 0.8)
    return worn(s, (0.8, 4))


def skin():
    s = Sheet((-14, 14), (-14, 14), 36, np.array(HULL) * 0.94, seed=359)
    s.patches(50, ((-14, -14), (14, 14)), amount=0.12, smallest=0.6, largest=3.0, step=0.4)
    return worn(s, (1.2, 4), 0.24, 0.16)


def neck():
    s = Sheet((-8, 1.2), (51, 60), 60, (0.27, 0.27, 0.262), seed=367)
    x = (np.arange(s.wide) + 0.5) / 60 - 8
    s.colour *= (0.72 + 0.45 * (0.5 + 0.5 * np.cos(math.tau * (x + 6.14) / 0.26)))[None, :, None]
    stain(s, box(-8, 51, 1.2, 55), RUST, 0.35, 0.8)
    return worn(s, (3, 1), 0.3, 0.15)


SHEETS = {
    "side": side, "roof": roof, "bow": end((50, 67.5), 311, False), "stern": end((44, 67.5), 313), "cheek": cheek, "brow": brow,
    "thigh": limb((-25.2, 5.4), 337, (-5.4, -12.2, -18.6)), "shin": limb((-16.0, 5.4), 347, (-5.0, -9.4)), "foot": foot, "skin": skin, "neck": neck,
}


if __name__ == "__main__":
    draw(SHEETS)
