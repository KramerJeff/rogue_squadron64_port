import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / "tools" / "port"))
from compare_png import read_png

GRADED_SHARE = 0.5
SOLID_RED = 180
HUD_PIXELS = 10
HUD_SHARE = 0.9
RING_EDGE_STEPS = 4
BLACK = 7
CORNER = 24
SMOOTH_SHARE = 0.002
REAL_SHARE = 0.01
BUILDING_SHARE = 0.0005
SMALL_SHARE = 0.03
PLATFORM_SHARE = 0.2
GLOW_SHARE = 0.002


def pixel(image, x, y):
    at = (y * image[0] + x) * 4
    return image[2][at:at + 3]


def apart(a, b):
    return max(abs(p - q) for p, q in zip(a, b))


def changed_share(n64, look, top=0):
    spots = [(x, y) for y in range(top, n64[1], 4) for x in range(0, n64[0], 4)]
    return sum(apart(pixel(n64, *s), pixel(look, *s)) > 2 for s in spots) / len(spots)


def check_differ(n64, look):
    share = changed_share(n64, look)
    print(f"{share:.2f} of the picture changed")
    if share < GRADED_SHARE:
        raise SystemExit("the scene is not graded")


def is_white(p):
    return min(p) >= 240


def is_red(p):
    return p[0] >= SOLID_RED and p[1] < 20 and p[2] < 20


def is_black(p):
    return max(p) <= BLACK


def check_kept(name, n64, look, columns, rows, wanted, steps=0):
    spots = [(x, y) for y in rows for x in columns if wanted(pixel(n64, x, y))]
    if len(spots) < HUD_PIXELS:
        raise SystemExit(f"no {name} on screen")
    kept = sum(apart(pixel(n64, *s), pixel(look, *s)) <= steps for s in spots) / len(spots)
    print(f"{kept:.2f} of the {len(spots)} {name} pixels kept their colour")
    if kept < HUD_SHARE:
        raise SystemExit(f"the {name} is graded")


def check_edge(look):
    width, height = look[:2]
    edge = [pixel(look, width - 1, y) for y in range(height)]
    burnt = sum(p[0] == p[1] == 255 and p[2] == 0 or p[1] == p[2] == 255 for p in edge)
    if burnt:
        raise SystemExit(f"{burnt} pixels at the right edge are graded over and over")


def check_hud(n64, look):
    check_edge(look)
    width, height = n64[:2]
    check_kept("lives digit", n64, look, range(width // 11, width // 8), range(height // 9, height // 6), is_white)
    check_kept("radar ring", n64, look, range(width * 2 // 3, width), range(height // 3), is_red, RING_EDGE_STEPS)


def check_flight(n64, look):
    check_differ(n64, look)
    check_hud(n64, look)


def check_night(n64, look):
    width, height = n64[:2]
    share = changed_share(n64, look, height // 2)
    print(f"{share:.2f} of the ground changed")
    if share < GRADED_SHARE:
        raise SystemExit("the ground is not graded")
    check_kept("night sky", n64, look, range(0, width, 4), range(height // 12, height // 3, 4), is_black)
    check_hud(n64, look)


def check_corners(n64, look, later):
    width, height = n64[:2]
    spots = [(x, y) for x in (*range(16, 16 + CORNER), *range(width - 16 - CORNER, width - 16))
             for y in range(height - 40 - CORNER, height - 40)]
    drift = max(apart(pixel(look, *s), pixel(later, *s)) for s in spots)
    graded = sum(apart(pixel(n64, *s), pixel(look, *s)) > 2 for s in spots) / len(spots)
    print(f"paused corners: {graded:.2f} graded, {drift} steps of drift")
    if graded < GRADED_SHARE:
        raise SystemExit("the paused scene is not graded")
    if drift != 0:
        raise SystemExit("the grading builds up while paused")


def check_water(n64, smooth, real):
    print(f"water: smooth changed {changed_share(n64, smooth):.3f}, real {changed_share(smooth, real):.3f}")
    if changed_share(n64, smooth) < SMOOTH_SHARE or changed_share(smooth, real) < REAL_SHARE:
        raise SystemExit("two looks of the water are the same")


def brighter(a, b):
    spots = [(x, y) for y in range(0, a[1], 4) for x in range(0, a[0], 4)]
    return sum(sum(pixel(b, *s)) - sum(pixel(a, *s)) for s in spots) / len(spots)


def darker_spots(a, b):
    return {(x, y) for y in range(0, a[1], 2) for x in range(0, a[0], 2) if sum(pixel(a, x, y)) - sum(pixel(b, x, y)) > 60}


def check_sun(off, craft, everything):
    width, height = off[:2]
    new = darker_spots(off, craft)
    gone = {(x, y) for x, y in darker_spots(craft, off) if y > height * 2 // 3}
    print(f"sun: craft darkened {len(new)} spots and cleared {len(gone)}, all changed {changed_share(craft, everything):.4f}")
    if len(new) < 200 or changed_share(off, craft) > GRADED_SHARE:
        raise SystemExit("the craft's sun shadow is missing or covers the picture")
    if len(gone) < 200:
        raise SystemExit("the craft's flat shadow is still there")
    if not 0 < changed_share(craft, everything) < GRADED_SHARE:
        raise SystemExit("ALL adds nothing or covers the picture")
    check_edge(everything)
    check_kept("radar ring", off, everything, range(width * 2 // 3, width), range(height // 3), is_red)


def check_land(plain, detail):
    width, height = plain[:2]
    ground = changed_share(plain, detail, height * 2 // 3)
    sky = [(x, y) for y in range(height // 20, height // 4, 4) for x in range(width // 5, width * 3 // 4, 4)]
    kept = sum(pixel(plain, *s) == pixel(detail, *s) for s in sky) / len(sky)
    print(f"terrain: {ground:.2f} of the ground changed, {kept:.2f} of the sky kept its colour")
    if ground < GRADED_SHARE:
        raise SystemExit("the ground has no detail")
    if kept < 1:
        raise SystemExit("the sky changed")
    check_edge(detail)
    check_kept("radar ring", plain, detail, range(width * 2 // 3, width), range(height // 3), is_red)


def check_glow(off, soft, strong):
    share = changed_share(off, soft)
    print(f"glow: soft changed {share:.3f} and added {brighter(off, soft):.2f}, strong {brighter(off, strong):.2f}")
    if not GLOW_SHARE < share < GRADED_SHARE:
        raise SystemExit("the glow is missing or covers the picture")
    if not 0 < brighter(off, soft) < brighter(off, strong):
        raise SystemExit("STRONG is not brighter than SOFT")
    check_edge(strong)
    width, height = off[:2]
    check_kept("radar ring", off, strong, range(width * 2 // 3, width), range(height // 3), is_red)


def check_new_sky(n64, real):
    height = n64[1]
    share = changed_share(n64, real)
    top = changed_share((n64[0], height // 3, n64[2]), real)
    print(f"sky: {share:.2f} of the picture and {top:.2f} of its top changed")
    if top < GRADED_SHARE or share > 0.9:
        raise SystemExit("the sky is not new, or more than the sky changed")
    check_kept("radar ring", n64, real, range(n64[0] * 2 // 3, n64[0]), range(height // 3), is_red, RING_EDGE_STEPS)


def check_old_sky(n64, real):
    share = changed_share(n64, real)
    print(f"sky: {share:.3f} of a level without a new sky changed")
    if share > 0:
        raise SystemExit("a level without a new sky changed")


def check_buildings(off, on, most=SMALL_SHARE):
    share = changed_share(off, on)
    print(f"buildings: changed {share:.5f}")
    if not BUILDING_SHARE < share < most:
        raise SystemExit("the new buildings are missing or change more than the buildings")
    check_edge(on)


def check_trench(off, on):
    width, height = off[:2]
    share = changed_share(off, on)
    spots = [(x, y) for y in range(0, height, 4) for x in range(0, width, 4)]
    spread = []
    for image in (off, on):
        light = sorted(sum(pixel(image, x, y)) / 3 for x, y in spots)
        spread.append((light[len(light) // 20], light[len(light) * 49 // 50]))
    print(f"trench: changed {share:.3f}, darkest and brightest {spread[0]} before and {spread[1]} after")
    if share < GRADED_SHARE:
        raise SystemExit("the film trench is missing")
    if spread[1][0] > 15:
        raise SystemExit("its shadows are not black")
    check_kept("radar ring", off, on, range(width * 2 // 3, width), range(height // 3), is_red, RING_EDGE_STEPS)
    check_edge(on)


def check_hills(off, on):
    width, height = off[:2]
    spots = [(x, y) for y in range(0, height, 4) for x in range(0, width, 4)]
    moved = [(y, sum(pixel(on, x, y)) - sum(pixel(off, x, y))) for x, y in spots]
    darker = sum(by < -12 for _, by in moved) / len(spots)
    brighter = sum(by > 12 for _, by in moved)
    above = sum(abs(by) > 6 for y, by in moved if y < height * 0.4)
    print(f"hills: darkened {darker:.4f}, brightened {brighter} spots, changed {above} in the sky and the radar")
    if not 0.02 < darker < 0.4:
        raise SystemExit("the hills cast no shadow, or it covers the picture")
    if brighter or above:
        raise SystemExit("the shadows change more than the ground")
    check_edge(on)


def main(kind, *paths):
    images = [read_png(p) for p in paths]
    if kind == "flight":
        check_flight(*images)
    elif kind == "night":
        check_night(*images)
    elif kind == "water":
        check_water(*images)
    elif kind == "hills":
        check_hills(*images)
    elif kind == "trench":
        check_trench(*images)
    elif kind == "sun":
        check_sun(*images)
    elif kind == "land":
        check_land(*images)
    elif kind == "buildings":
        check_buildings(*images)
    elif kind == "platforms":
        check_buildings(*images, PLATFORM_SHARE)
    elif kind == "glow":
        check_glow(*images)
    elif kind in ("sky_0", "sky_1", "sky_2", "sky_8", "sky_9"):
        check_new_sky(*images)
    elif kind == "sky_3":
        check_old_sky(*images)
    elif kind == "differ":
        check_differ(*images)
    else:
        check_corners(*images)


main(*sys.argv[1:])
