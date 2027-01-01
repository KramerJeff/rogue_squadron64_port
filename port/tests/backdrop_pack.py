import pathlib
import struct
import sys
import zipfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "port"))

from compare_png import read_png

RED, GREEN, BLUE, YELLOW = (255, 0, 0), (0, 255, 0), (0, 0, 255), (255, 255, 0)
RGBA8 = 37
HEIGHT = 448
ORIGINAL = 512
SCALE_DOWN = 8
TITLE_ZOOM = 1.087
SIDE_SHARE = 0.9
BACKS = [f"back{i}" for i in range(1, 8)]
WIPE_WIDTH = 800
BLEND_SHARE = 0.003
FAULT_SHARE = 0.02
BAND_FAULT_SHARE = 0.5
LINE_STEP = 24


def ktx2(width, height, pixels):
    header = struct.pack("<12s13I2Q", b"\xabKTX 20\xbb\r\n\x1a\n", RGBA8, 1, width, height, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0)
    return header + struct.pack("<3Q", len(header) + 24, len(pixels), len(pixels)) + pixels


def picture(width):
    side = (width - ORIGINAL) // 2
    row = bytearray()
    for i in range(width // SCALE_DOWN):
        x = i * SCALE_DOWN - side
        colour = YELLOW if x < 0 or x >= ORIGINAL else RED if x < 64 else BLUE if x >= ORIGINAL - 64 else GREEN
        row += bytes((*colour, 255))
    return ktx2(width // SCALE_DOWN, HEIGHT // SCALE_DOWN, bytes(row) * (HEIGHT // SCALE_DOWN))


def ramp(red, width):
    w, h = WIPE_WIDTH // SCALE_DOWN, HEIGHT // SCALE_DOWN
    cut = (WIPE_WIDTH - width) // 2 // SCALE_DOWN
    return ktx2(w - 2 * cut, h, bytes(v for y in range(h) for x in range(cut, w - cut)
                                      for v in (red, round(255 * (x + 0.5) / w), round(255 * (y + 0.5) / h), 255)))


def write(path, width, pictures):
    entries, keys = b"", b""
    pathlib.Path(path).parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(path, "w", zipfile.ZIP_STORED) as pack:
        for name, data in pictures.items():
            member, key = f"{name}.ktx2", f"data/backdrop/{name}".encode()
            pack.writestr(member, data)
            entries += struct.pack("<QIIIIHHHH", pack.getinfo(member).header_offset + 30 + len(member), len(data),
                                   len(keys), len(key), RGBA8, width // SCALE_DOWN, HEIGHT // SCALE_DOWN, width, HEIGHT)
            keys += key + b"\0"
        pack.writestr("index.bin", struct.pack("<8sII", b"RS64HDI1", len(pictures), len(keys)) + entries + keys)


def nearest(rgb):
    colours = {"red": RED, "green": GREEN, "blue": BLUE, "yellow": YELLOW, "black": (0, 0, 0)}
    return min(colours, key=lambda name: sum((a - b) ** 2 for a, b in zip(rgb, colours[name])))


def main_colour(image, x):
    width, height, pixels = image
    names = [nearest(pixels[(y * width + x) * 4:(y * width + x) * 4 + 3]) for y in range(height // 8, height * 7 // 8)]
    top = max(set(names), key=names.count)
    return top if names.count(top) >= SIDE_SHARE * len(names) else "mixed"


def check(path, picture_width, wide):
    image = read_png(path)
    width, height, _ = image
    zoom = TITLE_ZOOM if wide else 1.0
    per_pixel = height * 4 / 3 / ORIGINAL * zoom
    left = (width - ORIGINAL * per_pixel) / 2
    reach = min((picture_width - ORIGINAL) / 2 * per_pixel, left) if wide else 0
    want = {"red": left + 32 * per_pixel, "blue": width - left - 32 * per_pixel}
    spots = [("red", want["red"]), ("blue", want["blue"])]
    if reach > 0:
        spots += [("yellow", left - reach + 2), ("yellow", left - 14), ("yellow", width - left + 13),
                  ("yellow", width - left + reach - 3)]
    if wide and left - reach > 8:
        spots += [("black", 2), ("black", left - reach - 4), ("black", width - 3)]
    bad = 0
    for name, x in spots:
        got = main_colour(image, min(max(int(x), 0), width - 1))
        print(f"{path}: x {int(x)} is {got}, should be {name}")
        bad += got != name
    return 1 if bad else 0


def picture_place(x, y, width, height, wide):
    zoom = TITLE_ZOOM if wide else 1.0
    column = (x + 0.5 - width / 2) * ORIGINAL / (height * 4 / 3 * zoom) + WIPE_WIDTH / 2
    return column, (y - height / 2) * 480 / (height * zoom) + HEIGHT / 2


def shown_part(wide, black_sides):
    if wide and not black_sides:
        return 1, WIPE_WIDTH - 1
    side = (WIPE_WIDTH - ORIGINAL) / 2
    return side, side + ORIGINAL


def line_columns(image, wide, black_sides):
    width, height, pixels = image
    first, last = shown_part(wide, black_sides)
    last -= 0 if wide else 2
    rows = range(height // 8, height * 7 // 8, max(height // 40, 1))
    step = LINE_STEP + 255 * 6 / height
    middle = []
    for x in range(width):
        if first < picture_place(x, 0, width, height, wide)[0] < last:
            reds = sorted(pixels[(y * width + x) * 4] for y in rows)
            middle.append((x, reds[len(reds) // 2]))
    return [x for (_, before), (x, red) in zip(middle, middle[1:]) if abs(red - before) > step]


def lit_sides(image, wide):
    width, height, pixels = image
    side = (WIPE_WIDTH - ORIGINAL) / 2
    outside = [x for x in range(width)
               if not side - 2 < picture_place(x, 0, width, height, wide)[0] < side + ORIGINAL + 2]
    lit = [x for x in outside if any(max(pixels[(y * width + x) * 4:(y * width + x) * 4 + 3]) > 0 for y in range(height))]
    print(f"{len(outside)} columns beside the picture, {len(lit)} not black")
    return bool(lit) or not outside


def wipe_faults(image, wide, black_sides=False):
    width, height, pixels = image
    first, last = shown_part(wide, black_sides)
    bad = blended = total = 0
    for y in range(height // 8, height * 7 // 8, max(height // 120, 1)):
        for x in range(0, width, max(width // 160, 1)):
            column, row = picture_place(x, y, width, height, wide)
            if not first <= column < last:
                continue
            red, green, blue = pixels[(y * width + x) * 4:(y * width + x) * 4 + 3]
            total += 1
            blended += 8 <= red <= 247
            bad += abs(green - 255 * column / WIPE_WIDTH) > 14 or abs(blue - 255 * row / HEIGHT) > 14
    print(f"{total} spots, {blended} in the moving band, {bad} show another part of the picture")
    faults = []
    if bad > min(total * FAULT_SHARE, blended * BAND_FAULT_SHARE):
        faults.append("part")
    if blended < total * BLEND_SHARE:
        faults.append("band")
    lines = line_columns(image, wide, black_sides)
    if lines:
        print(f"lines of the other picture at x {lines}")
        faults.append("line")
    if black_sides and lit_sides(image, wide):
        faults.append("side")
    return faults


if __name__ == "__main__":
    if sys.argv[1] == "write":
        write(sys.argv[2], int(sys.argv[3]), {"title": picture(int(sys.argv[3]))})
    elif sys.argv[1] == "write_wipe":
        wide = int(sys.argv[3])
        write(sys.argv[2], wide, {"title": ramp(0, wide), **{name: ramp(255, wide) for name in BACKS}})
    elif sys.argv[1] == "check_wipe":
        sys.exit(1 if wipe_faults(read_png(sys.argv[2]), sys.argv[3] != "off", sys.argv[4] == "black") else 0)
    else:
        sys.exit(check(sys.argv[2], int(sys.argv[3]), sys.argv[4] != "off"))
