import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from check_bottom_exit import CENTRE, SIZE, load

ICONS = [(561 + 213 * k, 124, 774 + 213 * k, 244) for k in range(3)]
SAVED = (40, 712, 1200, 838)
RING = (CENTRE[0] - 274, CENTRE[1] - 274, CENTRE[0] - 260, CENTRE[1] - 260)
LEAST_LIT = 0.1


def box(image, area):
    x0, y0, x1, y1 = area
    return [image[(y * SIZE[0] + x) * 4 + c] for y in range(y0, y1) for x in range(x0, x1) for c in range(3)]


def lit(image, area):
    values = box(image, area)
    pixels = [max(values[i:i + 3]) for i in range(0, len(values), 3)]
    return sum(value > 16 for value in pixels) / len(pixels)


def red(image, area):
    values = box(image, area)
    return sum(values[i:i + 3] == [0xFE, 0x47, 0x3D] for i in range(0, len(values), 3))


def crosses(image):
    return [red(image, icon) > 500 for icon in ICONS]


def outside(a, b, areas):
    for y in range(SIZE[1]):
        for x in range(SIZE[0]):
            at = (y * SIZE[0] + x) * 4
            if a[at:at + 3] != b[at:at + 3] and not any(x0 <= x < x1 and y0 <= y < y1 for x0, y0, x1, y1 in areas):
                return x, y
    return None


def check(what, ok):
    if not ok:
        raise SystemExit(f"FAIL {what}")
    print(f"ok {what}")


def main(paths):
    flight, back, opened, lost, failed = (load(path) for path in paths)
    check("two presses give the flight page back, pixel for pixel", back == flight)
    check("the medal page has no radar ring", lit(flight, RING) > 0.9 and lit(opened, RING) == 0)
    check("three medal icons show", all(lit(opened, icon) > LEAST_LIT for icon in ICONS))
    check("none is crossed out at the start", crosses(opened) == [False, False, False])
    check("two lost friendlies cross out gold only", crosses(lost) == [False, False, True])
    check("and change nothing else but the saved row", outside(opened, lost, [ICONS[2], SAVED]) is None)
    check("a failed mission crosses out all three", crosses(failed) == [True, True, True])


if __name__ == "__main__":
    main(sys.argv[1:])
