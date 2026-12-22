import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "port"))

from compare_png import read_png

LIT = 16
LIT_SHARE = 0.02
MIN_LIT = 0.05
BAND = 1
TOO_DARK = 3
FLIGHT_BORDER = 0.03


def bands(width, height, rgba):
    def lit(first, step, count):
        n = sum(max(rgba[i:i + 3]) > LIT for i in range(first, first + step * count, step))
        return n >= count * LIT_SHARE

    def dark(lines):
        n = 0
        for first, step, count in lines:
            if lit(first, step, count):
                break
            n += 1
        return n

    stride = width * 4
    rows = [(y * stride, 4, width) for y in range(height)]
    columns = [(x * 4, stride, height) for x in range(width)]
    return dark(rows), dark(reversed(rows)), dark(columns), dark(reversed(columns))


def lit_share(rgba):
    lit = sum(max(rgba[i:i + 3]) > LIT for i in range(0, len(rgba), 4))
    return lit * 4 / len(rgba)


def main():
    path, sides = sys.argv[1:]
    width, height, rgba = read_png(path)
    share = lit_share(rgba)
    if share < MIN_LIT:
        print(f"{path}: too dark to judge, {share:.1%} lit")
        return TOO_DARK
    top, bottom, left, right = bands(width, height, rgba)
    print(f"{path}: {width}x{height}, black top {top} bottom {bottom} left {left} right {right}")
    allowed = height * FLIGHT_BORDER + 1 if sides == "mission" else 0
    if max(top, bottom) > allowed or (sides != "rows" and (left or right)):
        print("FAIL: a black band")
        return BAND
    return 0


if __name__ == "__main__":
    sys.exit(main())
