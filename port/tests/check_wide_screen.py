import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / "tools" / "port"))
from compare_png import read_png

N64_WIDTH = 320
BLACK = 8
COVERED = 0.425
ONE_FRAME = 2.0 / 30
SLACK = 0.015
SEAM = 24
DIMMED = 0.7
HUD_FREE = 14


def load(path):
    width, height, pixels = read_png(path)
    top = next((y for y in range(height) if max(pixels[y * width * 4:(y + 1) * width * 4:4]) > BLACK), None)
    if top is None:
        raise SystemExit(f"{path}: the picture is black")
    return width, height, pixels, top


def column_is_black(image, x):
    width, _, pixels, _ = image
    return all(max(pixels[x * 4 + c::width * 4]) <= BLACK for c in range(3))


def check_swipe(path):
    image = load(path)
    width, height = image[:2]
    skip = width // N64_WIDTH if width * 3 == height * 4 else 0
    left = column_is_black(image, skip)
    right = column_is_black(image, width - 1 - skip)
    if left == right:
        raise SystemExit(f"{path}: the swipe should reach one side of the display, left {left} right {right}")
    order = range(width) if left else range(width - 1, -1, -1)
    covered = skip
    while covered < width and column_is_black(image, order[covered]):
        covered += 1
    share = covered / width
    print(f"{path}: black from the {'left' if left else 'right'} side over {share:.3f} of the display")
    if abs(share - COVERED) > ONE_FRAME + SLACK:
        raise SystemExit(f"{path}: the swipe's edge is more than a frame from {COVERED} of the display")


def side_columns(path):
    width, height, pixels, top = load(path)
    edge = width // 6
    rows = range(top + 4, height // 3)
    means = {}
    for x in (*range(edge), *range(width - edge, width)):
        means[x] = sum(sum(pixels[(y * width + x) * 4:(y * width + x) * 4 + 3]) for y in rows) / (3 * len(rows))
    return means


def check_dim(path, plain):
    means = side_columns(path)
    before = side_columns(plain)
    worst = max(abs(means[x + 1] - means[x]) for x in means if x + 1 in means)
    outer = sorted(means)[:len(means) // HUD_FREE]
    outer += sorted(means)[-len(outer):]
    ratio = max(means[x] / max(before[x], 1) for x in outer)
    print(f"{path}: the biggest step between two side columns is {worst:.1f}, the outermost are at most {ratio:.2f} as bright as in flight")
    if worst > SEAM:
        raise SystemExit(f"{path}: the pause dimming stops short of the sides")
    if ratio > DIMMED:
        raise SystemExit(f"{path}: the sides are not dimmed")


def main(argv):
    if argv[0] == "dim":
        for path, plain in zip(argv[1::2], argv[2::2], strict=True):
            check_dim(path, plain)
        return
    for path in argv[1:]:
        check_swipe(path)


main(sys.argv[1:])
