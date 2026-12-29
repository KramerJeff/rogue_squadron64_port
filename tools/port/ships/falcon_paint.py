import numpy as np
from PIL import Image, ImageDraw, ImageFilter

from paint import Sheet, box, draw

DENSITY = 46
FIELD = ((-29.0, 29.0), (-30.0, 45.0))
SIDES = ((-46.0, 46.0), (-9.0, 10.0))
TURN = 22.0
TUBE = ((0.0, TURN), (0.0, 46.0))
RUN = ((0.0, 110.0), (0.0, 9.0))
DOT = 0.02054

HULL = (0.56, 0.542, 0.488)
RED = (0.20, 0.046, 0.034)
FADED = (0.40, 0.265, 0.215)
BLUE = (0.255, 0.268, 0.272)
PALE = (0.43, 0.44, 0.435)
YELLOW = (0.56, 0.47, 0.27)
SOOT = (0.042, 0.038, 0.033)
GRIME = (0.125, 0.105, 0.08)
RUST = (0.33, 0.17, 0.075)
CHIP = (0.13, 0.125, 0.115)

VENTS = ((1145, 2730), (1363, 2775), (1580, 2728), (1046, 3001), (1363, 3062), (1692, 3000))
TOP_RED = (
    [(968, 830), (1151, 830), (1137, 950), (1100, 975), (968, 988)], [(663, 1486), (577, 1556), (640, 1602), (680, 1538)], [(855, 1972), (1055, 2059), (1021, 2086), (817, 2084)],
    [(1886, 1401), (1906, 1397), (2027, 1497), (1986, 1546), (1896, 1466)], [(1798, 1534), (1855, 1520), (1950, 1596), (1919, 1631)], [(1785, 1342), (1827, 1356), (1823, 1369), (1778, 1366)],
    [(709, 2290), (890, 2290), (890, 2332), (709, 2332)], [(1880, 2368), (2025, 2364), (1978, 2526), (1850, 2475)], [(1189, 1950), (1289, 1906), (1333, 1910), (1321, 1958), (1229, 2033)],
    [(1384, 1906), (1424, 1906), (1516, 1946), (1488, 2033), (1420, 1965)], [(1894, 2812), (1971, 2889), (1923, 2942), (1845, 2865)], [(591, 3377), (660, 3304), (766, 3365), (717, 3454)],
    [(1452, 3515), (1602, 3511), (1602, 3596), (1456, 3604)], [(1732, 3465), (1862, 3430), (1897, 3510), (1758, 3550)],
)
TOP_BLUE = (
    [(646, 1163), (796, 1077), (848, 1186), (715, 1261)], [(888, 1250), (964, 1220), (1026, 1364), (963, 1394)], [(871, 1331), (923, 1308), (964, 1410), (869, 1463)], [(877, 1532), (957, 1648), (915, 1690), (836, 1596)],
    [(1573, 1146), (1844, 1233), (1782, 1321), (1579, 1249)], [(1575, 1380), (1713, 1394), (1716, 1456), (1675, 1542), (1575, 1700)], [(300, 2096), (337, 2035), (418, 2043), (394, 2112)],
    [(445, 2411), (705, 2377), (739, 2509), (671, 2526), (637, 2432), (453, 2471)], [(1722, 2356), (1872, 2356), (1820, 2441)], [(1974, 2586), (2153, 2748), (2124, 2808), (2081, 2860), (1959, 2762), (2000, 2706), (1919, 2646)],
    [(1572, 2248), (1659, 2308), (1615, 2430), (1544, 2480), (1496, 2308)], [(1197, 2380), (1297, 2408), (1277, 2527), (1173, 2476)], [(1207, 675), (1262, 675), (1262, 835), (1207, 835)],
)
TOP_PALE = ([(2086, 1452), (2176, 1356), (2262, 1442), (2148, 1508)], [(742, 1940), (843, 1978), (817, 2022), (722, 1995)])
TOP_YELLOW = ([(1657, 1590), (1723, 1618), (1655, 1758), (1595, 1745)],)
GREY_FLAPS = (0, 1, 2, 10)

SEAMS = (
    [(795, 1100), (850, 1200), (905, 1290), (960, 1385), (1040, 1560), (1100, 1680), (1135, 1757)], [(297, 1435), (435, 1538), (555, 1587)], [(646, 1612), (720, 1674), (778, 1633), (894, 1736), (985, 1844), (1134, 1976)],
    [(170, 1645), (328, 1720), (435, 1769)], [(472, 1794), (596, 1848), (662, 1881), (770, 1926), (861, 1972), (1063, 2059)], [(328, 1724), (307, 1807), (274, 1873), (237, 2021)], [(373, 1749), (315, 1873), (274, 2026)],
    [(540, 1590), (470, 1690), (430, 1775)], [(590, 1610), (489, 1740), (472, 1794)], [(778, 1674), (720, 1749), (654, 1873)], [(600, 1856), (563, 1937), (530, 2062)], [(1090, 1595), (1034, 1616), (943, 1674), (877, 1765), (794, 1889), (766, 1930)],
    [(193, 2437), (210, 2543), (244, 2655), (261, 2697)], [(261, 2428), (291, 2586), (316, 2655), (363, 2748), (406, 2834), (526, 3005)], [(445, 2411), (462, 2501), (474, 2543)], [(577, 2770), (658, 2885)], [(790, 2595), (859, 2689)],
    [(696, 2672), (778, 2774)], [(833, 2373), (876, 2492), (944, 2603)], [(235, 2917), (291, 2872), (398, 2817)], [(363, 2748), (517, 2676)], [(150, 2787), (278, 2740)], [(807, 2492), (1004, 2424)],
    [(1872, 1183), (1982, 1231), (2086, 1300), (2148, 1363), (2183, 1404), (2262, 1442)], [(1892, 1114), (1872, 1183), (1840, 1235), (1796, 1321)], [(1713, 1484), (1657, 1587), (1723, 1615)], [(1789, 1532), (1689, 1687), (1655, 1758), (1724, 1848)],
    [(1608, 1959), (1719, 1856)], [(1655, 2040), (1745, 1976)], [(2407, 1762), (2437, 1830), (2488, 2010)], [(2257, 1843), (2291, 1916), (2317, 2018)], [(2010, 1959), (2035, 2044)],
    [(2081, 2441), (2277, 2471)], [(2094, 2381), (2081, 2441), (2055, 2514)], [(2294, 2390), (2277, 2475), (2256, 2552)], [(2474, 2407), (2448, 2561), (2401, 2672), (2354, 2783)], [(2546, 2415), (2525, 2526), (2487, 2655), (2474, 2689)],
    [(2235, 2637), (2388, 2706), (2585, 2778)], [(2235, 2744), (2380, 2817), (2534, 2885)], [(2209, 2706), (2158, 2783), (2094, 2877)], [(2337, 2813), (2235, 2962)], [(1842, 2484), (1765, 2595)], [(1961, 2578), (1919, 2646)], [(2000, 2706), (1961, 2766)],
    [(968, 684), (968, 823), (1075, 823)], [(619, 930), (719, 926)], [(785, 605), (889, 603)], [(1048, 601), (1110, 592)], [(1816, 619), (1927, 619)], [(1796, 657), (1878, 802), (1899, 847)], [(1588, 809), (1733, 802)], [(1996, 930), (2100, 926)], [(1975, 988), (2051, 1134)],
    [(1488, 2105), (1655, 2127)], [(1616, 2125), (1608, 2189), (1572, 2248), (1659, 2308)], [(1572, 2248), (1496, 2308), (1544, 2480)], [(1046, 2129), (1225, 2097)], [(1094, 2125), (1102, 2189), (1145, 2268), (1213, 2312), (1197, 2380), (1173, 2476)], [(1197, 2380), (1297, 2408), (1277, 2527)], [(1408, 2364), (1436, 2523)], [(1448, 2364), (1488, 2500)],
)
FINE = (
    [(909, 650), (816, 830)], [(1733, 691), (1733, 892)], [(713, 3458), (750, 3393)], [(851, 3539), (880, 3454)], [(993, 3584), (1022, 3470)], [(1144, 3625), (1156, 3519)], [(1298, 3633), (1301, 3511)], [(2011, 3458), (1974, 3393)], [(1873, 3539), (1844, 3454)], [(1731, 3584), (1702, 3470)], [(1580, 3625), (1568, 3519)], [(1426, 3633), (1423, 3511)],
    [(758, 3255), (920, 3324)], [(1966, 3255), (1804, 3324)], [(499, 2104), (524, 2055)], [(593, 2104), (605, 2063)], [(699, 2100), (711, 2067)], [(795, 2096), (800, 2080)], [(2014, 2087), (2005, 2057)], [(2112, 2087), (2104, 2048)], [(2210, 2087), (2197, 2035)], [(1817, 2091), (1817, 2065)],
    [(299, 2351), (333, 2415)], [(500, 2351), (517, 2398)], [(598, 2351), (603, 2385)], [(701, 2351), (709, 2373)], [(1893, 2334), (1893, 2360)], [(1995, 2334), (1995, 2362)], [(2089, 2334), (2089, 2368)], [(2192, 2334), (2192, 2375)],
    [(501, 2108), (501, 2161)], [(693, 2108), (693, 2161)], [(886, 2108), (886, 2161)], [(501, 2290), (501, 2340)], [(1826, 2100), (1826, 2145)], [(2014, 2100), (2014, 2145)], [(2219, 2100), (2219, 2145)], [(1826, 2275), (1826, 2310)], [(2022, 2275), (2022, 2310)], [(2219, 2275), (2219, 2310)],
)
SOOTED = (
    ((492, 1762), (646, 1856)), ((312, 1873), (555, 1964)), ((729, 1707), (861, 1790)), ((720, 1807), (794, 1877)), ((960, 1740), (1117, 1873)), ((869, 1823), (1084, 1997)), ((440, 1625), (514, 1670)), ((372, 2518), (449, 2484)), ((517, 2543), (680, 2484)), ((380, 2885), (509, 2808)), ((509, 2919), (594, 2842)),
    ((2106, 2411), (2286, 2441)), ((2294, 2488), (2482, 2518)), ((2277, 2531), (2431, 2578)), ((2115, 2834), (2226, 2919)), ((2226, 2919), (2380, 3039)), ((1808, 2569), (1927, 2637)), ((1982, 1114), (1934, 1259)), ((2024, 1141), (1982, 1252)), ((1864, 2044), (2001, 1989)), ((2052, 2018), (2266, 1942)), ((2300, 1899), (2428, 1839)), ((2445, 1890), (2573, 1839)),
)
SPOTS = ((1745, 1660, 0.16, 0.7), (1829, 2552, 0.14, 0.6), (1867, 2586, 0.2, 0.7), (2216, 2898, 0.25, 0.8), (2250, 2834, 0.18, 0.7))
HOLED = ((340, 1556), (369, 1602), (392, 1660), (355, 1715))
SMALL_HOLES = ((205, 1750), (221, 1745), (235, 1782), (205, 1840), (221, 1838))


def at(px, py):
    return (px - 1362 + (2233 - py) * 0.0042) * DOT, (2233 - py) * DOT


def under(px, py):
    return (py - 1165) * 0.0231, (2020 - px) * 0.0231


def trace(points, change=at):
    return [change(*p) for p in points]


def kept(points, closed=True):
    points = np.array(points, float)
    if np.hypot(*points.mean(0)) > 6.9 or np.hypot(*points.T).max() < 6.2:
        return [tuple(p) for p in points]
    ends = np.roll(points, -1, 0) if closed else points[1:]
    found = [a + (b - a) * k for a, b in zip(points, ends) for k in np.linspace(0, 1, 12)[:-1]]
    if not closed:
        found = [p for p in points if np.hypot(*p) < 6.2]
        if len(found) < 2:
            return [tuple(p * min(1, 6.2 / np.hypot(*p))) for p in points]
    return [tuple(p * min(1, 6.2 / np.hypot(*p))) for p in found]


def polar(radius, angle):
    return np.sin(np.radians(angle)) * radius, np.cos(np.radians(angle)) * radius


def arc(radius, start, stop, step=2.0):
    count = max(1, round(abs(stop - start) / step))
    return [polar(radius, start + (stop - start) * i / count) for i in range(count + 1)]


def grain(s, size, octaves=4):
    if not hasattr(s, "kept"):
        s.kept = {}
    if (size, octaves) not in s.kept:
        s.kept[size, octaves] = s.noise(size, octaves=octaves).astype(np.float32)
    s.turns = getattr(s, "turns", 0) + 1
    return np.roll(s.kept[size, octaves], (s.turns * 191, s.turns * 307), (0, 1))


def blurred(s, points, reach):
    page = Image.new("L", (s.wide // 4, s.high // 4))
    pen = ImageDraw.Draw(page)
    pen.polygon([tuple(v / 4 for v in s.spot(p)) for p in points], fill=255)
    page = page.filter(ImageFilter.GaussianBlur(reach * s.density / 4)).resize((s.wide, s.high), Image.BICUBIC)
    return np.asarray(page, np.float32) / 255


def blend_part(s, mask, colour):
    rows, columns = np.nonzero(mask.max(1) > 0.004)[0], np.nonzero(mask.max(0) > 0.004)[0]
    if len(rows) and len(columns):
        part = np.s_[rows[0]:rows[-1] + 1, columns[0]:columns[-1] + 1]
        amount = mask[part][..., None]
        s.colour[part] = s.colour[part] * (1 - amount) + np.array(colour) * amount


def tones(s, shapes):
    page = Image.new("L", (s.wide, s.high), 200)
    pen = ImageDraw.Draw(page)
    for points, amount in shapes:
        pen.polygon([s.spot(p) for p in points], fill=round((1 + amount) * 200))
    s.colour *= (np.asarray(page, float) / 200)[..., None]


def many(s, shapes, soft=0.4):
    def pen_all(pen, spot):
        for points in shapes:
            pen.polygon([spot(p) for p in points], fill=255)
    return s.mask(pen_all, soft)


def flakes(s, spots, colour=CHIP, strong=0.85):
    shapes = []
    for x, y, wide, high, count in spots:
        for _ in range(count):
            a, b = s.random.normal(x, wide / 2), s.random.normal(y, high / 2)
            r = s.random.uniform(0.03, 0.15)
            turns = np.sort(s.random.uniform(0, 2 * np.pi, 11))
            shapes.append([(a + np.cos(t) * r * s.random.uniform(0.8, 1.7), b + np.sin(t) * r) for t in turns])
    s.blend(many(s, shapes) * strong, colour)


def worn(s, points, colour, wear=0.42):
    mask = s.area(points, 0.6).astype(np.float32)
    edge = np.clip((0.80 - blurred(s, points, 0.13)) * 5, 0, 1)
    chips = edge * np.clip((grain(s, 0.35) - 0.60 + wear * 0.1) * 14, 0, 1)
    specks = np.clip((grain(s, 0.3) - 0.79 + wear * 0.02) * 14, 0, 1)
    blend_part(s, mask * (1 - np.maximum(chips, specks) * 0.9) * 0.93, np.array(colour) * (0.93 + 0.14 * s.random.random()))


def corners(path):
    parts, part = [], [np.array(path[0], float)]
    for a, b, c in zip(path, path[1:], path[2:] + [None]):
        part.append(np.array(b, float))
        if c is not None:
            u, v = np.subtract(b, a), np.subtract(c, b)
            if np.dot(u, v) < 0.62 * np.hypot(*u) * np.hypot(*v):
                parts.append(part)
                part = [np.array(b, float)]
    return parts + [part]


def trued(part):
    a, b = part[0], part[-1]
    way, middle = (b - a) / np.hypot(*(b - a)), (a + b) / 2
    if abs(np.dot(way, middle / np.hypot(*middle))) > 0.5 or np.hypot(*middle) > 28:
        return [a, b]
    turns = [np.arctan2(p[0], p[1]) for p in (a, b)]
    if abs(turns[1] - turns[0]) > np.pi:
        turns[turns.index(min(turns))] += 2 * np.pi
    count = max(2, int(np.hypot(*(b - a)) / 0.5))
    k = np.linspace(0, 1, count + 1)
    turn = turns[0] + (turns[1] - turns[0]) * k
    size = np.hypot(*a) + (np.hypot(*b) - np.hypot(*a)) * k
    return list(np.stack((np.sin(turn) * size, np.cos(turn) * size), 1))


def notched(path):
    found = []
    for part in corners(path):
        part = trued(part)
        steps = np.hypot(*np.diff(np.array(part), axis=0).T)
        far = np.concatenate(([0], np.cumsum(steps)))
        spot = lambda d: np.array([np.interp(d, far, [p[i] for p in part]) for i in (0, 1)])
        way = (part[-1] - part[0]) / np.hypot(*(part[-1] - part[0]))
        side = np.array((-way[1], way[0])) * 0.10
        inside = [(d, False) for d in far]
        k = 0.8
        while k + 0.6 < far[-1]:
            inside += [(k, False), (k + 0.001, True), (k + 0.28, True), (k + 0.281, False)]
            k += 1.5
        for d, out in sorted(inside):
            out = out or any(e + 0.0005 < d < e + 0.2805 for e in np.arange(0.8, far[-1] - 0.6, 1.5))
            found.append(tuple(spot(d) + side * out))
    return found


def plated(s, seams, fine=(), change=at):
    lines = [notched(kept(trace(path, change), False)) for path in seams]
    thin = [trace(path, change) for path in fine]

    def pen_light(pen, spot):
        for path in lines:
            pen.line([spot((x + 0.045, y + 0.045)) for x, y in path], fill=255, width=4)
    s.blend(s.mask(pen_light, 0.5) * 0.5, (0.74, 0.72, 0.66))
    s.groove(*lines, width=0.05, dark=0.8)
    if thin:
        s.groove(*thin, width=0.055, dark=0.7)

    def pen_soot(pen, spot):
        for path in lines + thin:
            pen.line([spot(p) for p in path], fill=255, width=round(0.35 * s.density * 2))
    soot = s.mask(pen_soot, 0.22 * s.density)
    s.blend(np.clip(soot * 1.3, 0, 1) * np.clip((grain(s, 1.6) - 0.36) * 2.6, 0, 1) * 0.42, SOOT)


def sooty(s, lines, change=at):
    for a, b in lines:
        a, b = (np.array(change(*p)) for p in (a, b))
        way = (b - a) / np.hypot(*(b - a))
        side = np.array((-way[1], way[0])) * 0.09
        smear(s, [tuple(a - side * 0.3), tuple(b - side * 1.6), tuple(b + side * 1.6), tuple(a + side * 0.3)], 0.72, 0.13)


PLATELETS = [at(px, py) for px, py in (
    (595, 1000), (870, 1240), (905, 1210), (945, 1205), (985, 1165), (1070, 1170), (1070, 1560), (955, 1690), (880, 1810), (900, 1790), (530, 1600), (610, 1650), (470, 1770), (715, 1940), (1005, 1980), (1055, 1890), (720, 1660),
    (235, 1700), (290, 1840), (240, 1990), (130, 2580), (245, 2490), (415, 2560), (425, 2680), (465, 2735), (560, 2845), (315, 2850), (480, 2625), (650, 2480), (880, 2385), (975, 2395), (330, 2760),
    (1905, 1140), (1960, 1270), (2085, 1230), (2165, 1535), (2480, 1920), (2250, 1890), (2290, 1960), (2200, 1950), (2300, 1880), (2345, 1960), (2550, 1950), (2045, 2435), (2315, 2435), (2400, 2670), (2440, 2720), (2550, 2790), (1830, 2380), (2110, 2745), (1985, 2715), (2360, 2830), (1930, 2830), (2590, 2550))]


def platelets(s, spots):
    shapes = []
    for x, y in spots:
        r = np.hypot(x, y)
        out, side = (x / r, y / r), (y / r, -x / r)
        shapes.append([(x + side[0] * a + out[0] * b, y + side[1] * a + out[1] * b) for a, b in ((-0.27, -0.2), (0.27, -0.2), (0.27, 0.2), (-0.27, 0.2))])
    s.height += many(s, shapes, 0.8) * 2.2
    s.outline(*shapes, width=0.05, dark=0.6)


def soiled(s):
    s.blend(np.clip((s.noise(5.0, octaves=5) - 0.50) * 3, 0, 1) * 0.12, GRIME)
    s.blend(np.clip((s.noise(2.2, octaves=4) - 0.62) * 5, 0, 1) * 0.10, RUST)


def smear(s, points, amount, soft, colour=SOOT):
    blend_part(s, blurred(s, points, soft) * amount * (0.55 + 0.45 * grain(s, 0.9)), colour)


def halo(s, centre, radius, amount, soft):
    smear(s, [(centre[0] + np.cos(t) * radius, centre[1] + np.sin(t) * radius) for t in np.linspace(0, 2 * np.pi, 25)[:-1]], amount, soft)


def shot(s, x, y, size):
    halo(s, (x, y), size * 1.7, 0.6, size * 0.9)
    for _ in range(6):
        turn, long = s.random.uniform(0, 2 * np.pi), s.random.uniform(2.2, 3.6) * size
        a, b = np.cos(turn), np.sin(turn)
        smear(s, [(x - b * size * 0.35, y + a * size * 0.35), (x + b * size * 0.35, y - a * size * 0.35), (x + a * long, y + b * long)], 0.5, size * 0.22)
    turns = np.linspace(0, 2 * np.pi, 17)[:-1]
    s.hole([(x + np.cos(v) * size * k, y + np.sin(v) * size * k) for v, k in zip(turns, s.random.uniform(0.8, 1.12, 16))], (0.02, 0.018, 0.016), 1.2)


def pitted(s):
    for side in (1, -1):
        for x, y, r in ((7.9, 33.4, 1.7), (11.4, 26.6, 1.8)):
            halo(s, (x * side, y), r + 0.2, 0.5, 0.35)


def top():
    s = Sheet(*FIELD, DENSITY, HULL, seed=31)
    soiled(s)
    for group, colour, wear in ((TOP_BLUE, BLUE, 0.6), (TOP_PALE, PALE, 0.2), (TOP_YELLOW, YELLOW, 0.1), (TOP_RED, RED, 0.9)):
        for shape in group:
            worn(s, kept(trace(shape)), colour, wear)
    for i in GREY_FLAPS:
        middle = 180 + (i - 5) * 7.36
        worn(s, arc(28.8, middle - 3.5, middle + 3.5) + arc(27.4, middle + 3.5, middle - 3.5), BLUE, 0.3)
    s.outline(*[kept(trace(p)) for group in (TOP_BLUE, TOP_RED, TOP_PALE) for p in group], width=0.05, dark=0.55)
    s.blend(s.area(trace([(1330, 655), (1380, 655), (1380, 670), (1330, 670)])) * 0.9, (0.55, 0.2, 0.05))
    plated(s, SEAMS, FINE)
    platelets(s, PLATELETS)
    pitted(s)
    for spot in VENTS:
        halo(s, at(*spot), 2.35, 0.5, 0.4)
    for shape in ([(480, 2550), (600, 2532), (760, 2520), (805, 2600), (700, 2690), (580, 2768)], [(1996, 2525), (2273, 2530), (2204, 2704), (2175, 2767), (1961, 2600)], [(1718, 1400), (1800, 1365), (1890, 1400), (1890, 1485), (1830, 1530), (1718, 1490)]):
        smear(s, trace(shape), 0.45, 0.4)
    sooty(s, SOOTED)
    smear(s, trace([(1927, 1224), (1844, 1349), (1856, 1352), (1940, 1228)]), 0.55, 0.12, (0.36, 0.13, 0.06))
    smear(s, trace([(1100, 2130), (1175, 2120), (1180, 2190), (1150, 2230), (1108, 2190)]), 0.5, 0.3, (0.36, 0.16, 0.12))
    smear(s, trace([(1560, 1000), (1620, 980), (1760, 1110), (1770, 1150), (1700, 1165), (1590, 1080)]), 0.7, 0.25)
    flakes(s, [(*at(px, py), 0.9, 0.9, 26) for px, py in ((1600, 1020), (1640, 1070), (1690, 1100), (1735, 1125))], SOOT, 0.85)
    for px, py, size, amount in SPOTS:
        halo(s, at(px, py), size, amount, size * 0.7)
    for px, py in HOLED:
        shot(s, *at(px, py), 0.34)
    for px, py in SMALL_HOLES:
        halo(s, at(px, py), 0.13, 0.9, 0.06)
    flakes(s, [(*at(795, 2783), 0.5, 1.0, 12)], (0.2, 0.19, 0.18), 0.9)
    halo(s, at(767, 1501), 2.15, 0.4, 0.4)
    smear(s, arc(6.9, 0, 360, 6), 0.35, 0.4)
    s.weather(flow=(1.5, 1.5), streaks=0.0, grime=0.10)
    return s


UNDER_RED = (
    [(2208, 923), (2235, 905), (2320, 1013), (2271, 1017)], [(2159, 1017), (2280, 999), (2293, 1084), (2186, 1098)], [(2597, 1017), (2740, 1017), (2740, 1115), (2597, 1093)], [(2937, 526), (2995, 499), (3062, 597), (2991, 637)],
    [(2248, 1619), (2320, 1624), (2333, 1722), (2467, 1726), (2467, 1753), (2293, 1749), (2244, 1655)], [(3107, 1498), (3183, 1521), (3170, 1574), (3098, 1548)], [(3089, 1574), (3161, 1597), (3116, 1700), (3053, 1633)], [(3027, 1713), (3053, 1695), (3112, 1722), (3094, 1776)],
)
UNDER_BLUE = (
    [(2747, 990), (2843, 990), (2843, 1075), (2747, 1079)], [(2745, 1254), (2848, 1254), (2848, 1348), (2748, 1348)], [(2163, 186), (2446, 248), (2437, 293), (2163, 213)], [(2150, 369), (2356, 427), (2333, 508), (2150, 454)], [(2150, 839), (2204, 767), (2266, 866), (2217, 910)], [(2239, 1379), (2298, 1446), (2248, 1487), (2150, 1406)],
)
UNDER_TAN = ([(2687, 253), (2790, 320), (2720, 398), (2640, 360)],)
UNDER_YELLOW = ([(3098, 1480), (3116, 1427), (3192, 1454), (3179, 1521)],)
UNDER_SEAMS = (
    [(2508, 365), (2651, 467)], [(2687, 427), (2535, 593)], [(2499, 150), (2454, 266), (2329, 481), (2204, 740)], [(2329, 512), (2436, 584)], [(1436, 150), (1526, 284), (1615, 445), (1651, 490)], [(1713, 177), (1776, 356)], [(1722, 651), (1861, 597)], [(1593, 772), (1535, 866), (1494, 928)], [(1687, 517), (1839, 857)],
    [(1222, 347), (1347, 517)], [(1150, 776), (1365, 866), (1535, 937)], [(1356, 418), (1481, 324)], [(1333, 1400), (1459, 1606)], [(1508, 1400), (1642, 1579)], [(1374, 1498), (1544, 1445)], [(1320, 1901), (1535, 2071)], [(1669, 1740), (1588, 1981), (1494, 2160)], [(1776, 1498), (1678, 1633)], [(1597, 1972), (1821, 2062)],
    [(2150, 1879), (2302, 1856)], [(2150, 1981), (2275, 1955)], [(2266, 1955), (2338, 2187)], [(2597, 1767), (2758, 1981)], [(2177, 2178), (2445, 2098)],
)
UNDER_FINE = (
    [(2271, 781), (2879, 781)], [(2307, 861), (2848, 861)], [(2651, 776), (2651, 915)], [(2754, 776), (2754, 919)], *[[(px, 781), (px, 861)] for px in (2365, 2425, 2487, 2544)], [(2597, 928), (2861, 928)], [(2597, 928), (2597, 1017)], [(2597, 1232), (2597, 1397)], [(2280, 1469), (2883, 1469)], [(2280, 1567), (2883, 1567)], *[[(px, 1469), (px, 1567)] for px in (2370, 2425, 2487, 2544, 2651, 2760)],
)
UNDER_SHOTS = ((1476, 767, 0.3), (1539, 763, 0.24), (1485, 805, 0.12), (1830, 680, 0.24), (1776, 691, 0.16), (1739, 725, 0.16), (2387, 307, 0.16), (2405, 333, 0.13), (2463, 356, 0.13))


def bottom():
    s = Sheet(*FIELD, DENSITY, HULL, seed=37)
    soiled(s)
    for group, colour, wear in ((UNDER_BLUE, BLUE, 0.5), (UNDER_TAN, (0.42, 0.33, 0.235), 0.2), (UNDER_YELLOW, YELLOW, 0.2), (UNDER_RED, RED, 0.9)):
        for shape in group:
            worn(s, kept(trace(shape, under)), colour, wear)
    red, blue, small = [(7.8, 18.8), (10.7, 17.4), (11.3, 18.5), (8.3, 20.0)], [(4.1, 21.5), (8.7, 20.4), (9.1, 21.8), (4.2, 23.0)], [(-8.9, 17.2), (-9.9, 16.7), (-10.4, 17.6), (-9.4, 18.1)]
    worn(s, red, RED, 0.6)
    worn(s, blue, BLUE, 0.3)
    worn(s, small, RED, 0.4)
    s.outline(red, blue, small, *[kept(trace(p, under)) for group in (UNDER_BLUE, UNDER_RED, UNDER_TAN) for p in group], width=0.05, dark=0.55)
    plated(s, UNDER_SEAMS, UNDER_FINE, under)
    pitted(s)
    x, y = under(2460, 1962)
    smear(s, [(x - 0.9, y - 2.6), (x + 0.2, y - 1.4), (x + 0.9, y + 1.0), (x + 0.2, y + 3.0), (x - 0.7, y + 1.6)], 0.85, 0.4)
    flakes(s, ((x, y, 1.3, 2.6, 40),), SOOT, 0.7)
    for shape in ([(2290, 1801), (2430, 1797), (2430, 1809), (2290, 1808)], [(2300, 1825), (2425, 1826), (2425, 1833), (2300, 1833)], [(2570, 2020), (2730, 2016), (2730, 2026), (2570, 2030)]):
        s.hole(trace(shape, under), SOOT, 0.6)
    for px, py, size in UNDER_SHOTS:
        shot(s, *under(px, py), size)
    sooty(s, (((1588, 195), (1700, 390)), ((1460, 345), (1550, 480)), ((1421, 385), (1500, 495)), ((1645, 713), (1740, 820)), ((2570, 1850), (2620, 1945)), ((2660, 1930), (2740, 2000))), under)
    for a, b in (((1360, 1925), (1440, 1840)), ((1415, 1980), (1515, 1855)), ((1563, 1507), (1740, 1410)), ((1460, 1597), (1560, 1537))):
        (x0, y0), (x1, y1) = under(*a), under(*b)
        smear(s, [(x0 - 0.12, y0), (x0 + 0.12, y0), (x1 + 0.12, y1), (x1 - 0.12, y1)], 0.55, 0.08, (0.40, 0.14, 0.05))
    for side in (1, -1):
        smear(s, [(side * x, y) for x, y in ((12.4, 13.8), (16.0, 13.2), (18.4, 9.4), (15.4, 7.1), (13.0, 9.4))], 0.45, 0.35)
        smear(s, [(side * x, y) for x, y in ((5.4, -5.0), (13.9, -7.0), (13.9, -17.7), (11.8, -20.3), (12.3, -20.4), (14.2, -17.7), (14.2, -6.8), (5.4, -4.6))], 0.4, 0.25)
    smear(s, arc(6.9, 0, 360, 6), 0.35, 0.4)
    s.weather(flow=(1.5, 1.5), streaks=0.0, grime=0.12)
    return s


def wall():
    s = Sheet(*SIDES, DENSITY, HULL, seed=41)
    soiled(s)
    s.blend(np.clip((s.noise(0.6, (1, 8), 3) - 0.62) * 4, 0, 1) * 0.22, GRIME)
    s.blend(s.area(box(-46, -2.1, 46, 1.7), 0.35 * DENSITY) * 0.12, SOOT)
    s.weather(flow=(0.35, 6), streaks=0.05, grime=0.12)
    return s


def tube():
    s = Sheet(*TUBE, DENSITY, HULL, seed=43, repeat=True)
    turn = lambda degrees: degrees / 360 * TURN
    across = lambda y: [(0, y), (TURN, y)]
    s.groove(*[across(y) for y in (3.0, 5.4, 7.8, 10.2, 12.6, 15.0, 28.0, 32.25)], [(turn(75), 28.0), (turn(75), 32.25)], width=0.075, dark=0.85)
    worn(s, box(turn(300), 7.9, turn(330), 10.1), BLUE, 0.2)
    for i in range(3):
        s.blend(s.area(box(turn(62 + i * 7), 13.5, turn(67 + i * 7), 13.9)), (0.45, 0.07, 0.04))
    s.blend(s.area(box(turn(2), 31.35, turn(105), 32.1)) * 0.75, (0.2, 0.2, 0.2))
    s.blend(s.area(box(turn(30), 31.95, turn(62), 32.01)), YELLOW)
    s.hole(box(turn(9), 29.9, turn(100), 30.75), (0.03, 0.03, 0.03), 1.5)
    ribs = [box(turn(a), 29.95, turn(a + 0.8), 30.7) for a in np.arange(9.6, 100, 1.75)]
    mask = many(s, ribs, 0.5)
    s.blend(mask * 0.8, (0.36, 0.355, 0.335))
    s.height += mask * 1.2
    s.outline(box(turn(8.4), 29.8, turn(100.6), 30.85), width=0.05, dark=0.6)
    cream = s.area(box(-1, 32.28, TURN + 1, 36.3))
    s.blend(cream * 0.8, (0.63, 0.605, 0.52))
    chips = np.clip((s.noise(0.3, octaves=4) - 0.68) * 14, 0, 1) * s.area(box(-1, 32.28, TURN + 1, 33.4))
    s.blend(chips * 0.8, (0.33, 0.335, 0.33))
    s.blend(s.area([(turn(142), 32.45), (turn(168), 32.45), (turn(164), 34.6), (turn(146), 34.6)]) * 0.9, (0.24, 0.245, 0.235))
    u = turn(15)
    s.blend(s.area([(u - 0.85, 32.40), (u + 0.85, 32.40), (u + 0.6, 33.35), (u - 0.6, 33.35)]) * 0.8, (0.60, 0.53, 0.36))
    s.blend(s.area([(u - 0.70, 32.46), (u + 0.70, 32.46), (u + 0.06, 33.30), (u - 0.06, 33.30)]), (0.02, 0.02, 0.022))
    s.blend(s.area([(u - 0.28, 32.86), (u + 0.38, 32.86), (u + 0.05, 33.27), (u - 0.04, 33.27)]), (0.50, 0.05, 0.03))
    s.blend(s.area([(u - 0.18, 32.52), (u + 0.02, 32.60), (u + 0.24, 32.88), (u + 0.06, 32.95), (u - 0.14, 32.78)]), (0.72, 0.71, 0.67))
    soiled(s)
    s.blend(np.clip((s.noise(0.7, (1, 5), 3) - 0.64) * 4, 0, 1) * 0.22, GRIME)
    s.blend(s.area(box(turn(130), -1, turn(230), 47), 0.8 * DENSITY) * 0.12, GRIME)
    s.weather(flow=(0.35, 5), streaks=0.05, grime=0.12)
    return s


def fittings():
    s = Sheet(*RUN, 36, HULL, seed=47)
    colours = ((0.54, 0.52, 0.465), (0.13, 0.125, 0.115), (0.46, 0.445, 0.40), RUST, (0.52, 0.42, 0.22), (0.035, 0.034, 0.032), (0.20, 0.20, 0.195), (0.10, 0.092, 0.08), (0.66, 0.635, 0.54))
    for i, colour in enumerate(colours):
        s.blend(s.area(box(-1, i, 111, i + 1), 0), colour)
    for x in np.arange(0, 110, 1.3):
        s.colour[:, int(x * 36):int((x + 1.3) * 36)] *= s.random.uniform(0.92, 1.05)
    s.blend(np.clip((s.noise(1.2, octaves=5) - 0.52) * 3.2, 0, 1) * 0.30, GRIME)
    s.blend(np.clip((s.noise(0.8, octaves=4) - 0.66) * 6, 0, 1) * 0.16, RUST)
    chips = np.clip((s.noise(0.5, octaves=4) - 0.61) * 14, 0, 1) * s.area(box(-1, 8, 111, 9), 0)
    s.blend(chips * 0.85, (0.33, 0.335, 0.33))
    s.weather(flow=(1, 1), streaks=0.05, grime=0.15)
    return s


SHEETS = {"top": top, "under": bottom, "wall": wall, "tube": tube, "fittings": fittings}


if __name__ == "__main__":
    draw(SHEETS)
