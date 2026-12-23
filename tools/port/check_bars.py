import argparse
import re
import sys
import zlib

from compare_png import read_png

DARK = 8
TINT_DARK = 24
TINT_LIMIT = 0.02
IS_DARK = bytes(1 if v <= DARK else 0 for v in range(256))


def equal_table(value):
    return bytes(1 if v == value else 0 for v in range(256))


def mask(planes, tables):
    size = len(planes[0])
    bits = ~0
    for plane, table in zip(planes, tables):
        bits &= int.from_bytes(plane.translate(table), "little")
    return bits.to_bytes(size, "little")


def run(is_bar, count, backwards):
    order = range(count - 1, -1, -1) if backwards else range(count)
    n = 0
    for i in order:
        if not is_bar(i):
            break
        n += 1
    return n


def measure(width, height, pixels, colour=None):
    planes = [pixels[k::4] for k in range(3)]
    dark = mask(planes, [IS_DARK] * 3)
    bar = dark if colour is None else mask(planes, [equal_table(v) for v in colour])

    def column(x):
        return 0 not in bar[x::width]

    def row(y):
        return 0 not in bar[y * width:(y + 1) * width]

    unlit = int.from_bytes(dark, "little") | int.from_bytes(bar, "little")
    lit = 1 - unlit.to_bytes(len(dark), "little").count(1) / (width * height)
    return {
        "left": run(column, width, False),
        "right": run(column, width, True),
        "top": run(row, height, False),
        "bottom": run(row, height, True),
    }, lit


def painted(pixels, colour):
    planes = [pixels[k::4] for k in range(3)]
    return mask(planes, [equal_table(v) for v in colour]).count(1)


def is_tint(red, green, blue):
    low, high = min(red, blue), max(red, blue)
    return low > TINT_DARK and high - low <= max(4, high // 8) and green * 10 <= low * 6


def tinted(width, height, pixels):
    side = (width * 3 - height * 4) // 6
    if side <= 0:
        return 0.0
    found = 0
    for y in range(height):
        for x in (y * width, (y + 1) * width - side):
            strip = pixels[x * 4:(x + side) * 4]
            found += sum(map(is_tint, strip[0::4], strip[1::4], strip[2::4]))
    return found / (2 * side * height)


def colour_value(text):
    if not re.fullmatch(r"[0-9A-Fa-f]{6}", text):
        raise argparse.ArgumentTypeError(f"{text!r} is not RRGGBB")
    return bytes.fromhex(text)


def main():
    parser = argparse.ArgumentParser(description="Measure the bars at the edges of a screenshot.")
    parser.add_argument("png")
    wanted = parser.add_mutually_exclusive_group()
    wanted.add_argument("--max-bar", type=int, help="pass when no bar is wider than this")
    wanted.add_argument("--expect-bars", nargs="?", const="any", choices=("any", "sides", "rows"),
                        help="pass only when there is a bar: anywhere, on both sides, or at the top and the bottom")
    parser.add_argument("--max-columns", type=int, help="pass when no bar at the left or right is wider than this")
    parser.add_argument("--max-rows", type=int, help="pass when no bar at the top or bottom is higher than this")
    parser.add_argument("--bar-colour", type=colour_value, help="RRGGBB: count this exact colour instead of black")
    parser.add_argument("--no-colour", action="store_true",
                        help="fail on any pixel of the bar colour, and on magenta tints outside the 4:3 area")
    parser.add_argument("--min-lit", type=float, default=0.01, help="fail below this lit part of the picture")
    args = parser.parse_args()
    if args.no_colour and args.bar_colour is None:
        parser.error("--no-colour needs --bar-colour")
    try:
        width, height, pixels = read_png(args.png)
    except (OSError, ValueError, zlib.error) as e:
        print(f"error: {e}")
        return 2
    bars, lit = measure(width, height, pixels, args.bar_colour)
    print(" ".join(f"{side} {n}" for side, n in bars.items()) + f" lit {lit:.4f}")
    if lit < args.min_lit:
        print("too dark")
        return 1
    found = {
        "any": max(bars.values()),
        "sides": min(bars["left"], bars["right"]),
        "rows": min(bars["top"], bars["bottom"]),
    }
    if args.expect_bars and found[args.expect_bars] == 0:
        print(f"no bars, but bars were expected ({args.expect_bars})")
        return 1
    if args.max_bar is not None and max(bars.values()) > args.max_bar:
        print(f"a bar is wider than {args.max_bar}")
        return 1
    if args.max_columns is not None and max(bars["left"], bars["right"]) > args.max_columns:
        print(f"a side bar is wider than {args.max_columns}")
        return 1
    if args.max_rows is not None and max(bars["top"], bars["bottom"]) > args.max_rows:
        print(f"a top or bottom bar is higher than {args.max_rows}")
        return 1
    if args.no_colour:
        count, share = painted(pixels, args.bar_colour), tinted(width, height, pixels)
        print(f"painted {count} tinted {share:.4f} of the sides")
        if count > 0 or share > TINT_LIMIT:
            print("bar colour is still on screen")
            return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
