import os
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "compare_png.py")


def chunk(kind, data):
    body = kind + data
    return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)


def write_png(path, width, height, pixels, filter_type=0):
    rows = b""
    stride = width * 4
    for y in range(height):
        row = bytes(pixels[y * stride:(y + 1) * stride])
        if filter_type == 1:
            out = bytearray(row)
            for x in range(stride - 1, 3, -1):
                out[x] = (row[x] - row[x - 4]) & 0xFF
            row = bytes(out)
        rows += bytes([filter_type]) + row
    data = b"\x89PNG\r\n\x1a\n"
    data += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
    data += chunk(b"IDAT", zlib.compress(rows))
    data += chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(data)


def solid(width, height, rgba):
    return list(rgba) * (width * height)


class ComparePng(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp()

    def path(self, name):
        return os.path.join(self.dir, name)

    def run_tool(self, *args):
        return subprocess.run([sys.executable, "-I", TOOL, *args], capture_output=True, text=True).returncode

    def test_identical_images_pass(self):
        px = solid(10, 10, (10, 20, 30, 255))
        write_png(self.path("a.png"), 10, 10, px)
        write_png(self.path("b.png"), 10, 10, px, filter_type=1)
        self.assertEqual(self.run_tool(self.path("a.png"), self.path("b.png")), 0)

    def test_one_bad_pixel_fails_tight_bad_fraction(self):
        px = solid(10, 10, (10, 20, 30, 255))
        other = list(px)
        other[0] = 210
        write_png(self.path("a.png"), 10, 10, px)
        write_png(self.path("b.png"), 10, 10, other)
        self.assertNotEqual(self.run_tool(self.path("a.png"), self.path("b.png"), "--max-bad", "0.005"), 0)
        self.assertEqual(self.run_tool(self.path("a.png"), self.path("b.png"), "--max-mean", "10"), 0)

    def test_mean_of_three_fails(self):
        write_png(self.path("a.png"), 10, 10, solid(10, 10, (100, 100, 100, 255)))
        write_png(self.path("b.png"), 10, 10, solid(10, 10, (104, 104, 104, 252)))
        self.assertNotEqual(self.run_tool(self.path("a.png"), self.path("b.png")), 0)

    def test_size_mismatch_fails(self):
        write_png(self.path("a.png"), 10, 10, solid(10, 10, (0, 0, 0, 255)))
        write_png(self.path("b.png"), 10, 9, solid(10, 9, (0, 0, 0, 255)))
        self.assertNotEqual(self.run_tool(self.path("a.png"), self.path("b.png")), 0)

    def test_file_that_is_not_a_png_fails(self):
        write_png(self.path("a.png"), 2, 2, solid(2, 2, (0, 0, 0, 255)))
        with open(self.path("b.png"), "wb") as f:
            f.write(b"adb: error")
        self.assertNotEqual(self.run_tool(self.path("a.png"), self.path("b.png")), 0)

    def test_a_picture_cut_short_fails(self):
        px = solid(4, 3, (1, 2, 3, 255))
        write_png(self.path("a.png"), 4, 3, px)
        write_png(self.path("b.png"), 4, 3, px[:-4])
        self.assertEqual(self.run_tool(self.path("b.png"), self.path("a.png")), 2)
        self.assertEqual(self.run_tool(self.path("b.png"), self.path("b.png")), 2)

    def test_describe_counts_colours(self):
        px = solid(4, 2, (1, 2, 3, 255))
        px[0] = 9
        write_png(self.path("a.png"), 4, 2, px)
        out = subprocess.run([sys.executable, "-I", TOOL, "--describe", self.path("a.png")], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0)
        self.assertEqual(out.stdout.strip(), "4x2 colours 2")

if __name__ == "__main__":
    unittest.main()
