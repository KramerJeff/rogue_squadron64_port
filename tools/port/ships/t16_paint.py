import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

from paint import Sheet, box, circle, draw, stain

FIN = ((-9.4, 20.9), (-2.7, 44.2))
ROOF = ((-5.6, 5.0), (-0.2, 13.2))
WING = ((-5.6, 5.0), (-0.3, 35.7))
WING_LOW = ((-5.6, 5.0), (-0.8, 35.7))
FACE = ((-0.1, 12.2), (-0.4, 11.4))
WALL = ((0.0, 4.6), (0.0, 4.1))
SHELF = ((0.0, 3.6), (6.3, 11.8))
KIT = ((-10.0, 34.0), (-18.0, 12.0))
FRONT = ((-4.0, 4.0), (-4.2, -2.0))
BELLY = ((-6.0, 6.0), (-4.0, 15.0))
TUBE = ((0.0, 6.6), (-9.4, 14.3))

HULL = (0.285, 0.29, 0.295)
UNDER = (0.33, 0.33, 0.325)
CREAM = (0.71, 0.71, 0.69)
RED = (0.50, 0.030, 0.024)
YELLOW = (0.70, 0.56, 0.02)
BLACK = (0.012, 0.012, 0.016)
SMOKE = (0.05, 0.047, 0.045)
PALE = (0.62, 0.63, 0.64)
DIAL = (0.80, 0.82, 0.86)
PANEL = (0.21, 0.225, 0.215)

GRIFFIN = [(470, 112), (455, 165), (455, 215), (480, 262), (482, 320), (478, 345), (497, 330), (503, 270), (520, 235), (530, 190), (550, 215), (552, 235), (572, 232), (578, 290), (615, 320), (628, 345),
           (615, 362), (570, 365), (568, 378), (610, 382), (645, 388), (640, 402), (608, 405), (600, 425), (575, 430), (580, 452), (608, 485), (624, 535), (615, 575), (597, 580), (585, 625), (560, 670),
           (560, 702), (580, 705), (610, 692), (635, 710), (640, 738), (620, 740), (600, 722), (575, 742), (520, 745), (512, 700), (525, 650), (525, 610), (505, 600), (480, 632), (462, 630), (462, 660),
           (450, 700), (480, 705), (497, 725), (492, 748), (300, 752), (292, 735), (308, 712), (290, 680), (250, 660), (228, 625), (224, 590), (238, 540), (235, 505), (215, 490), (208, 505), (218, 540),
           (195, 560), (196, 602), (165, 570), (145, 530), (150, 490), (190, 468), (230, 470), (258, 495), (265, 540), (262, 590), (280, 622), (315, 590), (350, 560), (340, 545), (290, 525), (285, 500),
           (245, 470), (237, 440), (215, 405), (205, 350), (208, 315), (225, 345), (237, 375), (222, 290), (228, 250), (240, 243), (250, 285), (272, 320), (268, 270), (265, 225), (285, 188), (290, 240),
           (312, 290), (308, 240), (315, 195), (345, 150), (352, 160), (345, 200), (360, 215), (362, 170), (398, 130), (398, 165), (392, 200), (405, 210), (410, 180), (430, 130)]
FEATHER = [(445, 270), (430, 312), (400, 300), (395, 342), (372, 350), (392, 382), (390, 410), (418, 440), (435, 485)]


def lead(z):
    return 13.6 - (z - 11.25) * 0.5137


def line_mask(s, points, wide):
    return s.mask(lambda pen, at: pen.line([at(p) for p in points], fill=255, width=max(2, round(wide * s.density * 2)), joint="curve"), 0.5)


def lettering(s, words, middle, tall, way):
    font = ImageFont.load_default(round(tall * s.density * 4))
    left, top, right, low = font.getbbox(words)
    page = Image.new("L", (right - left, low - top))
    ImageDraw.Draw(page).text((-left, -top), words, fill=255, font=font)
    page = page.resize((max(1, page.width // 4), max(1, page.height // 4)), Image.BOX)
    if way > 0:
        page = page.transpose(Image.FLIP_LEFT_RIGHT)
    whole = Image.new("L", (s.wide, s.high))
    x, y = s.spot(middle)
    whole.paste(page, (round(x - page.width / 2), round(y - page.height / 2)))
    s.blend(np.asarray(whole, float) / 255 * 0.9, BLACK)


def finish(s, flow, grime=0.13, streaks=0.16):
    s.weather(flow=flow, grime=grime, streaks=streaks)
    return s


def rubbed(s, amount):
    s.colour *= 1 + (np.clip(s.noise(1.2, (0.5, 1.8), 4) - 0.45, 0, 1) * amount)[..., None]


def fin(way):
    s = Sheet(*FIN, 55, HULL, seed=3 + way)
    rubbed(s, 0.30 if way < 0 else 0.20)
    seams = [[(y, 34.4), (y, low)] for y, low in ((-3.74, 12.3), (-2.9, 12.3), (-0.4, 27.4))]
    seams += [[(-6.4, 34.4), (-6.4, 26.5)], [(-7.0, 26.5), (-7.0, 19.7)], [(-6.3, 19.7), (-6.3, 12.3)], [(0.85, 25.6), (0.85, 12.3)], [(2.72, 31.6), (2.72, 12.3)]]
    seams += [[(-8.79, 26.5), (-2.8, 26.5)], [(2.4, 26.5), (4.4, 26.5)], [(-8.79, 19.7), (-3.74, 19.7)], [(-2.9, 22.5), (0.85, 22.5)]]
    s.groove(*seams, width=0.045, dark=0.36)
    s.marking([(-8.75, 40.2), (lead(40.2) - 0.33, 40.2), (lead(34.4) - 0.62, 34.4), (-8.75, 34.4)], RED, 0.05)
    for y in (-8.2, lead(43.2) - 0.72):
        s.hole(circle(y, 43.2, 0.13), BLACK, 0.8)
    stain(s, box(-8.6, 12.0, 12.4, 13.0), SMOKE, 0.95, 0.35)
    stain(s, box(-3.0, 12.2, 3.0, 13.4), SMOKE, 0.45, 0.45)
    for y in (-1.75, 1.35):
        stain(s, circle(y, 26.5, 1.05), SMOKE, 0.75, 0.14)
    s.blend(s.area([(lead(30.3) - 0.22, 30.35), (lead(30.3), 30.45), (lead(30.0), 29.95), (lead(30.0) - 0.12, 30.0)]), BLACK)
    return finish(s, (0.3, 4), 0.10, 0.09)


def roof(way):
    s = Sheet(*ROOF, 110, HULL, seed=13 + way)
    rubbed(s, 0.22)
    at = lambda p: (-3.31 + (p[0] - 140) / 168, 2.35 + (p[1] - 110) / 161)
    seams = [[(-2.35, 5.9), (-2.35, 12.8)], [(1.62, 0.8), (1.68, 12.8)], [(-5.41, 4.0), (-3.0, 4.0)], [(1.62, 3.5), (4.71, 3.5)], [(-0.4, 5.65), (1.65, 5.65)], [(-2.35, 10.05), (3.5, 10.05)]]
    s.groove(*seams, width=0.03, dark=0.38)
    shape = [at(p) for p in GRIFFIN]
    mask = s.area(shape, 0.4)
    halo = np.clip(np.asarray(Image.fromarray((mask * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(0.05 * s.density)), float) / 255 * 3, 0, 1)
    s.lines *= 1 - halo
    s.blend(halo * 0.55, (0.42, 0.41, 0.34))
    s.blend(mask, RED)
    s.blend(line_mask(s, [at(p) for p in FEATHER], 0.075), PALE)
    for hole in ([(455, 395), (470, 372), (487, 435)], [(405, 608), (445, 612), (452, 658)], [(515, 288), (530, 292), (537, 326), (524, 322)], [(545, 340), (562, 316), (572, 322), (554, 350)]):
        s.blend(s.area([at(p) for p in hole]), PALE)
    s.blend(s.area(box(3.60, 8.80, 4.34, 11.85), 0.3), BLACK)
    s.blend(s.area(box(3.68, 8.88, 4.26, 11.77), 0.3), YELLOW)
    stain(s, box(-5.4, 0.9, 4.7, 1.25), SMOKE, 0.6, 0.12)
    stain(s, box(-5.3, 12.72, 4.7, 13.0), SMOKE, 0.95, 0.10)
    return finish(s, (0.6, 3), 0.12, 0.10)


def wing(way):
    s = Sheet(*WING, 55, HULL, seed=23 + way)
    rubbed(s, 0.22)
    s.groove([(-1.9, 3.5), (-1.9, 21.0)], width=0.045, dark=0.42)
    s.groove([(-5.41, 3.9), (1.4, 3.9)], [(-5.41, 12.8), (-0.6, 12.8)], width=0.04, dark=0.32)
    stain(s, box(-5.3, -0.1, 4.6, 0.22), SMOKE, 0.95, 0.12)
    stain(s, circle(-3.4, 34.0, 0.42), SMOKE, 0.95, 0.28)
    return finish(s, (0.6, 5), 0.13, 0.12)


def wing_low():
    s = Sheet(*WING_LOW, 45, UNDER, seed=31)
    s.groove([(-4.45, 1.0), (-4.45, 26.0)], width=0.09, dark=0.85)
    return finish(s, (0.6, 5), 0.14, 0.12)


def face(way):
    s = Sheet(*FACE, 95, (0.31, 0.315, 0.32), seed=41 + way)
    end = lambda z: 11.94 * (1 - z / 11.25) - 0.12
    low, high = 2.80, 3.70
    s.blend(s.area([(0.95, low - 0.08), (end(low) + 0.1, low - 0.08), (end(high) + 0.1, high + 0.08), (0.95, high + 0.08)], 0.4), (0.44, 0.45, 0.455))
    cuts = [0.0, 0.20, 0.50, 0.79, 1.0]
    for a, b in zip(cuts, cuts[1:]):
        def point(t, z, gap):
            left = 1.0 + (high - z) * 0.45
            return left + (end(z) - left) * t + gap, z
        g0, g1 = (0.0 if a == 0 else 0.06), (0.0 if b == 1 else -0.06)
        pane = [point(a, low, g0), point(b, low, g1), point(b, high, g1), point(a, high, g0)]
        mask = s.area(pane, 0.4)
        s.blend(mask, BLACK)
        s.height -= mask * 0.5
        s.rough = s.rough * (1 - mask) + 0.16 * mask
    s.blend(s.area([(end(0) - 0.55, 0.0), (end(0) + 0.2, 0.0), (end(0.6) + 0.05, 0.62)], 0.8), BLACK)
    s.blend(s.area(box(8.15, 1.35, 9.25, 2.05), 1.5) * 0.55, (0.30, 0.28, 0.20))
    lettering(s, "EXIT", (8.72, 1.84), 0.30, way)
    lettering(s, "RELEASE", (8.72, 1.54), 0.30, way)
    if way < 0:
        smear = s.area([(end(2.7) - 0.35, 2.7), (end(2.7) + 0.1, 2.7), (end(0.5) + 0.1, 0.5), (end(0.5) - 0.7, 0.5), (end(1.3) - 1.35, 1.3), (end(1.8) - 0.6, 1.8)], 10)
        bristle = np.clip((s.noise(0.16, (6, 0.7), 3) - 0.40) * 5, 0, 1)
        s.blend(smear * bristle * 0.85, (0.06, 0.055, 0.04))
    return finish(s, (0.5, 3), 0.10, 0.08)


def dots(s, points, r, colour, rim=None):
    for p in points:
        if rim:
            s.blend(s.round_area(p, r * 1.35, 0.5), rim)
        s.blend(s.round_area(p, r, 0.5), colour)


def wall(way):
    s = Sheet(*WALL, 200, HULL, seed=51 + way)
    if way > 0:
        at = lambda x, y: ((x - 45) / 103, (482 - y) / 103)
        rect = lambda x0, y0, x1, y1, c: s.blend(s.area(box(*at(x0, y1), *at(x1, y0)), 0.5), c)
        s.blend(s.area([at(45, 482), at(500, 482), at(500, 380), at(440, 225), at(290, 225), at(285, 78), at(45, 78)], 1), PANEL)
        dots(s, [at(92, 104), at(200, 102)], 0.23, BLACK)
        dots(s, [at(145, 104), at(290, 366), at(310, 338), at(346, 338), at(384, 337), at(422, 338)], 0.10, DIAL)
        for y in (138, 163):
            for x in (135, 179, 222, 264):
                rect(x - 9, y - 8, x + 9, y + 8, BLACK)
        for x0, x1 in ((90, 146), (156, 206), (220, 272)):
            rect(x0, 186, x1, 226, BLACK)
        rect(166, 194, 198, 218, PANEL)
        rect(98, 244, 206, 266, RED)
        rect(222, 244, 248, 262, RED)
        rect(90, 284, 168, 340, BLACK)
        rect(188, 282, 266, 336, (0.03, 0.035, 0.06))
        dots(s, [at(328, 279), at(400, 278)], 0.20, DIAL, BLACK)
        for x in (308, 346, 384, 420):
            rect(x - 8, 236, x + 8, 250, BLACK)
        rect(172, 352, 186, 412, DIAL)
        rect(158, 406, 202, 420, DIAL)
        for x, y in ((110, 380), (110, 416), (222, 376), (222, 412), (328, 366), (326, 407), (430, 406), (482, 407), (174, 455), (274, 452)):
            rect(x - 13, y - 10, x + 13, y + 10, BLACK)
        rect(356, 345, 396, 368, RED)
        rect(352, 393, 396, 416, RED)
        rect(120, 482, 214, 498, RED)
        rect(120, 480, 312, 497, RED)
        rect(298, 448, 312, 496, RED)
        dots(s, [at(371, 456), at(474, 457)], 0.24, (0.05, 0.055, 0.055))
    else:
        at = lambda x, y: ((780 - x) / 91, (590 - y - 0.3 * (x - 450)) / 91)
        s.blend(s.area([(0.25, 0.0), (3.55, 0.0), (3.62, 3.75), (0.25, 3.75)], 0.8), PANEL)
        s.outline([(0.25, 0.0), (3.55, 0.0), (3.62, 3.75), (0.25, 3.75)], width=0.02, dark=0.4)
        dots(s, [at(x, y) for x, y in ((578, 217), (653, 229), (581, 307), (656, 317), (583, 397), (659, 405), (588, 484))], 0.19, DIAL, BLACK)
        dots(s, [at(711, 384)], 0.17, (0.3, 0.31, 0.3), BLACK)
        dots(s, [at(510, 354)], 0.22, BLACK)
        dots(s, [at(488, 426), at(500, 542), at(540, 520), at(530, 406)], 0.12, BLACK)
        for x, y in ((702, 166), (747, 146), (704, 250), (753, 226), (706, 333), (663, 456), (715, 434), (764, 412)):
            a, b = at(x, y)
            s.blend(s.area(box(a - 0.2, b - 0.2, a + 0.2, b + 0.2), 0.5), BLACK)
        dots(s, [at(x, y) for x, y in ((476, 312), (504, 299), (530, 286), (557, 272), (584, 259), (611, 246), (484, 401), (510, 388), (536, 376), (562, 362), (588, 350), (614, 338), (487, 491), (513, 478), (540, 465), (567, 453), (593, 440), (619, 427), (743, 268), (743, 298), (743, 326), (743, 354), (744, 380))], 0.062, DIAL)
        dots(s, [at(x, y) for x, y in ((476, 262), (502, 268), (503, 232), (528, 215), (476, 285), (502, 250), (528, 240), (528, 262), (480, 334), (505, 322), (532, 310), (486, 468), (512, 455), (538, 442), (490, 517), (515, 503), (541, 491), (613, 210), (640, 188), (665, 175), (616, 298), (618, 380), (650, 355), (765, 290), (765, 316), (765, 342))], 0.05, BLACK)
    s.weather(flow=(1, 1), grime=0.05, streaks=0.04)
    return s


def shelf(way):
    s = Sheet(*SHELF, 200, PANEL, seed=61 + way)
    if way > 0:
        for y in (7.0, 7.8, 8.6):
            dots(s, [(2.45 - (y - 7) * 0.5, y)], 0.19, DIAL, BLACK)
        dots(s, [(1.55, 7.7), (1.55, 8.65)], 0.19, DIAL, BLACK)
        dots(s, [(x, y) for y in (7.4, 8.2) for x in (2.6, 2.35, 2.1)], 0.07, DIAL)
        dots(s, [(1.1 + i * 0.25, 6.75) for i in range(6)], 0.06, BLACK)
        s.blend(s.area(box(0.95, 8.0, 1.2, 9.1), 0.5), RED)
        s.blend(s.area(box(0.45, 8.0, 0.80, 9.2), 0.5), BLACK)
        s.blend(s.area(box(0.50, 7.0, 0.68, 7.8), 0.5), BLACK)
        dots(s, [(0.6, 9.75)], 0.2, BLACK)
        dots(s, [(0.9, 7.1 + i * 0.2) for i in range(4)], 0.06, DIAL)
    else:
        for i in range(4):
            y = 6.7 + i * 0.42
            s.blend(s.area(box(0.5, y, 1.95 - i * 0.1, y + 0.18), 0.5), BLACK)
            dots(s, [(0.65 + k * 0.24, y + 0.30) for k in range(5)], 0.055, DIAL)
        dots(s, [(0.65, 8.65), (1.2, 8.65)], 0.24, BLACK)
        s.blend(s.area(box(0.45, 9.0, 1.7, 9.12), 0.5), RED)
        s.blend(s.area(box(0.95, 9.1, 1.08, 10.6), 0.5), RED)
        dots(s, [(0.45, 9.4 + i * 0.35) for i in range(4)], 0.10, BLACK)
        dots(s, [(1.25 + k * 0.15, 9.35 + i * 0.16) for i in range(4) for k in range(3)], 0.05, DIAL)
    s.weather(flow=(1, 1), grime=0.05, streaks=0.04)
    return s


def white():
    s = Sheet(*KIT, 45, CREAM, seed=71)
    stain(s, box(-10, -13, 34, 12), (0.38, 0.34, 0.28), 0.10, 0.5)
    s.weather(flow=(1.2, 1.2), grime=0.20, streaks=0.14)
    return s


def front():
    s = Sheet(*FRONT, 150, (0.52, 0.51, 0.49), seed=81)
    for x, y in ((-1.9, -2.62), (-1.55, -2.85), (-1.2, -2.60), (-1.5, -3.10), (-0.95, -2.95), (-1.1, -3.2), (0.7, -2.62), (0.95, -3.0), (1.25, -2.75), (1.55, -3.1), (1.85, -2.70), (1.35, -3.22)):
        s.hole(circle(x, y, 0.065), (0.10, 0.10, 0.10), 0.8)
    s.weather(flow=(1, 1), grime=0.16, streaks=0.10)
    return s


def belly():
    s = Sheet(*BELLY, 70, CREAM, seed=91)
    s.groove(*[[(x, y0), (x, y1)] for x, y0, y1 in ((-3.3, 1.5, 9.5), (3.3, 1.5, 9.5), (-3.6, 1.5, 9.5), (3.6, 1.5, 9.5), (-3.9, 1.5, 7.0), (3.9, 1.5, 7.0))], width=0.05, dark=0.55)
    s.groove([(-4.6, 1.2), (4.6, 1.2)], [(-3.0, 9.6), (3.0, 9.6)], width=0.045, dark=0.5)
    s.weather(flow=(0.5, 3), grime=0.20, streaks=0.18)
    return s


def tube():
    s = Sheet(*TUBE, 90, (0.265, 0.27, 0.275), seed=95, repeat=True)
    rubbed(s, 0.3)
    at = lambda angle: (angle % 360) / 360 * 6.6
    s.groove([(0, 7.95), (6.6, 7.95)], [(0, 8.3), (6.6, 8.3)], [(0, 12.05), (6.6, 12.05)], [(0, -7.8), (6.6, -7.8)], width=0.035, dark=0.6)
    s.groove([(at(90), 8.3), (at(90), 12.9)], [(at(270), 8.3), (at(270), 12.9)], width=0.03, dark=0.5)
    s.hole(box(at(118), 8.75, at(131), 10.3), BLACK, 1.5)
    s.blend(s.area(box(at(243), 8.6, at(258), 9.9), 0.5), (0.56, 0.56, 0.54))
    for angle in (118, 242):
        spot = [(at(angle) + np.cos(t) * 0.44, 4.72 + np.sin(t) * 0.62) for t in np.linspace(0, 2 * np.pi, 28)]
        s.hole(spot, (0.17, 0.175, 0.18), 1.6)
        s.outline(spot, width=0.03, dark=0.6)
    for a, b in ((14, 44), (316, 346)):
        for y0, y1 in ((-7.4, -4.0), (-3.0, 1.5), (3.0, 7.6)):
            stain(s, box(at(a), y0, at(b), y1), SMOKE, 0.85, 0.22)
    s.weather(flow=(0.4, 4), grime=0.20, streaks=0.26)
    return s


SHEETS = {f"{name}_{side}": (lambda job=job, way=way: job(way)) for name, job in (("fin", fin), ("roof", roof), ("wing", wing), ("face", face), ("wall", wall), ("shelf", shelf)) for side, way in (("right", 1), ("left", -1))}
SHEETS.update(wing_low=wing_low, white=white, front=front, belly=belly, tube=tube)


if __name__ == "__main__":
    draw(SHEETS)
