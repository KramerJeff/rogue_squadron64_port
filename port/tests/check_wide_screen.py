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
TV_LINES = 240
FLIGHT_LINES = 229
LIT_SHARE = 0.5
HUD_PIXELS = 3
HUD_COLUMNS = 1.5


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


def is_red(p):
    return p[0] > 150 and p[1] < 60 and p[2] < 60


def is_green(p):
    return p[1] > p[0] + 40 and p[1] > p[2] + 40


def hud_box(image, x0, x1, y0, y1, wanted):
    width, _, pixels, _ = image
    hits = [(x, y) for y in range(y0, y1) for x in range(x0, x1) if wanted(pixels[(y * width + x) * 4:(y * width + x) * 4 + 3])]
    columns = [x for x in range(x0, x1) if sum(h[0] == x for h in hits) >= HUD_PIXELS]
    rows = [y for y in range(y0, y1) if sum(h[1] == y for h in hits) >= HUD_PIXELS]
    if not columns or not rows:
        return None
    return min(columns), min(rows), max(columns), max(rows)


def hud_boxes(path, image):
    width, height = image[:2]
    boxes = {
        "radar": hud_box(image, width * 2 // 3, width, 0, height // 2, is_red),
        "lives": hud_box(image, 0, width // 4, 0, height // 3, is_green),
        "weapon": hud_box(image, 0, width // 4, height * 2 // 3, height, is_green),
    }
    for name, box in boxes.items():
        if box is None:
            raise SystemExit(f"{path}: no {name} on screen")
    return boxes


def side_margins(image, boxes, zoom):
    width, height = image[:2]
    column = height / TV_LINES * zoom
    return {name: (width - 1 - box[2] if name == "radar" else box[0]) / column for name, box in boxes.items()}


def dark_edges(image):
    width, height, pixels, _ = image
    edges = {
        "top": [(x, 0) for x in range(width)],
        "bottom": [(x, height - 1) for x in range(width)],
        "left": [(0, y) for y in range(height)],
        "right": [(width - 1, y) for y in range(height)],
    }
    return [name for name, spots in edges.items()
            if sum(max(pixels[(y * width + x) * 4:(y * width + x) * 4 + 3]) > BLACK for x, y in spots) < LIT_SHARE * len(spots)]


def check_flight(off_path, paths):
    off = load(off_path)
    want = side_margins(off, hud_boxes(off_path, off), 1.0)
    for path in paths:
        image = load(path)
        width, height = image[:2]
        dark = dark_edges(image)
        if dark:
            raise SystemExit(f"{path}: black at the {' and '.join(dark)}")
        boxes = hud_boxes(path, image)
        got = side_margins(image, boxes, TV_LINES / FLIGHT_LINES)
        print(f"{path}: HUD columns from the side", {name: f"{got[name]:.1f}, off {want[name]:.1f}" for name in got})
        for name, box in boxes.items():
            if box[0] < 1 or box[1] < 1 or box[2] > width - 2 or box[3] > height - 2:
                raise SystemExit(f"{path}: the {name} is cut off")
            if abs(got[name] - want[name]) > HUD_COLUMNS:
                raise SystemExit(f"{path}: the {name} is not as near its corner as at off")


def main(argv):
    if argv[0] == "flight":
        check_flight(argv[1], argv[2:])
        return
    if argv[0] == "dim":
        for path, plain in zip(argv[1::2], argv[2::2], strict=True):
            check_dim(path, plain)
        return
    for path in argv[1:]:
        check_swipe(path)


main(sys.argv[1:])
