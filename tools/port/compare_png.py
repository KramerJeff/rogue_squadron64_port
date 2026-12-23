import argparse
import struct
import sys
import zlib


def paeth(a, b, c):
    p = a + b - c
    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    return b if pb <= pc else c


def read_png(path):
    with open(path, "rb") as f:
        data = f.read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError(f"{path}: not a PNG file")
    at = 8
    width = height = None
    idat = b""
    while at < len(data):
        n, kind = struct.unpack(">I4s", data[at:at + 8])
        body = data[at + 8:at + 8 + n]
        if kind == b"IHDR":
            width, height, depth, colour, _, _, interlace = struct.unpack(">IIBBBBB", body)
            if depth != 8 or colour != 6 or interlace != 0:
                raise ValueError(f"{path}: only 8-bit RGBA PNG files without interlacing are read")
        elif kind == b"IDAT":
            idat += body
        elif kind == b"IEND":
            break
        at += 12 + n
    if width is None:
        raise ValueError(f"{path}: no IHDR chunk")
    raw = zlib.decompress(idat)
    stride = width * 4
    if len(raw) < (stride + 1) * height:
        raise ValueError(f"{path}: the picture is cut short")
    out = bytearray(stride * height)
    prev = bytearray(stride)
    for y in range(height):
        start = y * (stride + 1)
        kind = raw[start]
        if kind == 0:
            prev = raw[start + 1:start + 1 + stride]
            out[y * stride:(y + 1) * stride] = prev
            continue
        line = bytearray(raw[start + 1:start + 1 + stride])
        for x in range(stride):
            a = line[x - 4] if x >= 4 else 0
            b = prev[x]
            c = prev[x - 4] if x >= 4 else 0
            if kind == 1:
                line[x] = (line[x] + a) & 0xFF
            elif kind == 2:
                line[x] = (line[x] + b) & 0xFF
            elif kind == 3:
                line[x] = (line[x] + ((a + b) >> 1)) & 0xFF
            elif kind == 4:
                line[x] = (line[x] + paeth(a, b, c)) & 0xFF
            elif kind != 0:
                raise ValueError(f"{path}: unknown filter {kind}")
        out[y * stride:(y + 1) * stride] = line
        prev = line
    return width, height, bytes(out)


def compare(a, b):
    wa, ha, pa = a
    wb, hb, pb = b
    if (wa, ha) != (wb, hb):
        return None
    total = 0
    bad = 0
    for i in range(0, len(pa), 4):
        diffs = [abs(pa[i + k] - pb[i + k]) for k in range(4)]
        total += sum(diffs)
        if max(diffs) > 16:
            bad += 1
    pixels = wa * ha
    return total / (pixels * 4), bad / pixels


def main():
    parser = argparse.ArgumentParser(description="Compare two RGBA PNG files.")
    parser.add_argument("a")
    parser.add_argument("b", nargs="?")
    parser.add_argument("--describe", action="store_true", help="print size and colour count of one image")
    parser.add_argument("--max-mean", type=float, default=2.0)
    parser.add_argument("--max-bad", type=float, default=0.01)
    args = parser.parse_args()
    if args.describe:
        try:
            width, height, pixels = read_png(args.a)
        except (OSError, ValueError, zlib.error) as e:
            print(f"error: {e}")
            return 2
        colours = len({pixels[i:i + 4] for i in range(0, len(pixels), 4)})
        print(f"{width}x{height} colours {colours}")
        return 0
    if args.b is None:
        parser.error("two images are needed unless --describe is given")
    try:
        result = compare(read_png(args.a), read_png(args.b))
    except (OSError, ValueError, zlib.error) as e:
        print(f"error: {e}")
        return 2
    if result is None:
        print("images differ in size")
        return 1
    mean, bad = result
    print(f"mean {mean:.3f} bad {bad:.4f}")
    return 0 if mean <= args.max_mean and bad <= args.max_bad else 1


if __name__ == "__main__":
    sys.exit(main())
