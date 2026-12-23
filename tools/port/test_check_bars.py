import os
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from test_compare_png import write_png

TOOL = os.path.join(HERE, "check_bars.py")
WIDTH, HEIGHT = 40, 20
GREY = (90, 90, 90, 255)
BLACK = (0, 0, 0, 255)
MAGENTA = (255, 0, 255, 255)


def picture(left=0, right=0, top=0, bottom=0, bar=BLACK, inside=GREY):
    pixels = []
    for y in range(HEIGHT):
        for x in range(WIDTH):
            edge = x < left or x >= WIDTH - right or y < top or y >= HEIGHT - bottom
            pixels += bar if edge else inside
    return pixels


class CheckBars(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)

    def check(self, pixels, *args):
        path = os.path.join(self.dir.name, "a.png")
        write_png(path, WIDTH, HEIGHT, pixels)
        return subprocess.run([sys.executable, "-B", TOOL, path, *args], capture_output=True, text=True)

    def test_counts_each_edge(self):
        out = self.check(picture(3, 4, 2, 1))
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
        self.assertIn("left 3 right 4 top 2 bottom 1", out.stdout)

    def test_max_bar(self):
        self.assertEqual(self.check(picture(), "--max-bar", "0").returncode, 0)
        for side in ("left", "right", "top", "bottom"):
            self.assertEqual(self.check(picture(**{side: 3}), "--max-bar", "3").returncode, 0, side)
            self.assertEqual(self.check(picture(**{side: 3}), "--max-bar", "2").returncode, 1, side)

    def test_expect_bars(self):
        self.assertEqual(self.check(picture(left=2), "--expect-bars").returncode, 0)
        self.assertEqual(self.check(picture(bottom=1), "--expect-bars").returncode, 0)
        self.assertEqual(self.check(picture(), "--expect-bars").returncode, 1)

    def test_expect_bars_on_named_edges(self):
        sides, rows, box = picture(left=2, right=3), picture(top=2, bottom=3), picture(1, 1, 1, 1)
        for pixels, edges, code in ((sides, "sides", 0), (rows, "sides", 1), (box, "sides", 0),
                                    (sides, "rows", 1), (rows, "rows", 0), (box, "rows", 0),
                                    (picture(left=2), "sides", 1), (picture(bottom=2), "rows", 1)):
            self.assertEqual(self.check(pixels, "--expect-bars", edges).returncode, code, edges)

    def test_a_nearly_black_edge_is_a_bar_and_a_dim_one_is_not(self):
        self.assertIn("left 3 ", self.check(picture(left=3, bar=(8, 0, 8, 255))).stdout)
        self.assertIn("left 0 ", self.check(picture(left=3, bar=(0, 9, 0, 255))).stdout)

    def test_one_lit_pixel_breaks_a_bar(self):
        pixels = picture(left=5)
        pixels[(7 * WIDTH + 2) * 4] = 200
        self.assertIn("left 2 ", self.check(pixels).stdout)

    def test_a_dark_picture_fails_whatever_is_asked(self):
        for args in ((), ("--expect-bars",), ("--max-bar", "100")):
            out = self.check(picture(inside=BLACK), *args)
            self.assertEqual(out.returncode, 1, args)
            self.assertIn("too dark", out.stdout)

    def test_the_least_lit_part_can_be_set(self):
        pixels = picture(inside=BLACK)
        pixels[(10 * WIDTH + 20) * 4] = 255
        self.assertEqual(self.check(pixels).returncode, 1)
        self.assertEqual(self.check(pixels, "--min-lit", "0.001").returncode, 0)

    def test_a_bar_colour_tells_bars_from_black_art(self):
        colour = ("--bar-colour", "FF00FF")
        out = self.check(picture(3, 4, 2, 1, bar=MAGENTA), *colour, "--expect-bars")
        self.assertEqual(out.returncode, 0)
        self.assertIn("left 3 right 4 top 2 bottom 1", out.stdout)
        self.assertEqual(self.check(picture(left=3), *colour, "--max-bar", "0").returncode, 0)
        self.assertEqual(self.check(picture(left=3), *colour, "--expect-bars").returncode, 1)
        self.assertEqual(self.check(picture(left=3, bar=(254, 0, 255, 255)), *colour, "--expect-bars").returncode, 1)

    def test_painted_bars_do_not_count_as_lit(self):
        out = self.check(picture(3, 3, bar=MAGENTA, inside=BLACK), "--bar-colour", "FF00FF", "--expect-bars")
        self.assertEqual(out.returncode, 1)
        self.assertIn("too dark", out.stdout)

    def test_any_painted_pixel_fails_when_none_is_wanted(self):
        colour = ("--bar-colour", "FF00FF", "--no-colour")
        self.assertEqual(self.check(picture(), *colour).returncode, 0)
        self.assertEqual(self.check(picture(left=6, right=6, bar=MAGENTA), *colour).returncode, 1)
        pixels = picture(left=6, right=6, bar=MAGENTA)
        for x in range(WIDTH):
            pixels[(9 * WIDTH + x) * 4:(9 * WIDTH + x) * 4 + 4] = GREY
        out = self.check(pixels, *colour)
        self.assertEqual(out.returncode, 1)
        self.assertIn("left 0 right 0", out.stdout)
        self.assertIn("painted 228", out.stdout)
        pixels = picture()
        pixels[(10 * WIDTH + 20) * 4:(10 * WIDTH + 20) * 4 + 4] = MAGENTA
        self.assertEqual(self.check(pixels, *colour).returncode, 1)

    def test_a_tinted_bar_fails_outside_the_4_3_area_only(self):
        colour = ("--bar-colour", "FF00FF", "--no-colour")
        for tint in ((200, 0, 200, 255), (30, 0, 30, 255), (255, 128, 255, 255), (150, 20, 140, 255)):
            out = self.check(picture(left=6, right=6, bar=tint), *colour)
            self.assertEqual(out.returncode, 1, tint)
            self.assertIn("tinted", out.stdout)
        self.assertEqual(self.check(picture(inside=(200, 0, 200, 255), left=6, right=6, bar=GREY), *colour).returncode, 0)
        for art in ((200, 0, 90, 255), (60, 0, 200, 255), (200, 170, 200, 255), (20, 0, 20, 255)):
            self.assertEqual(self.check(picture(left=6, right=6, bar=art), *colour).returncode, 0, art)

    def test_a_few_purple_pixels_at_the_sides_are_art(self):
        colour = ("--bar-colour", "FF00FF", "--no-colour")
        pixels = picture()
        for y in range(4):
            pixels[(y * WIDTH + 1) * 4:(y * WIDTH + 1) * 4 + 4] = (200, 0, 200, 255)
        self.assertEqual(self.check(pixels, *colour).returncode, 0)
        for y in range(8):
            pixels[(y * WIDTH + 1) * 4:(y * WIDTH + 1) * 4 + 4] = (200, 0, 200, 255)
        self.assertEqual(self.check(pixels, *colour).returncode, 1)

    def test_columns_and_rows_have_their_own_limits(self):
        sides = picture(left=5, right=1)
        rows = picture(top=1, bottom=4)
        self.assertEqual(self.check(sides, "--max-columns", "5").returncode, 0)
        self.assertEqual(self.check(sides, "--max-columns", "4").returncode, 1)
        self.assertEqual(self.check(sides, "--max-rows", "0").returncode, 0)
        self.assertEqual(self.check(rows, "--max-rows", "4").returncode, 0)
        self.assertEqual(self.check(rows, "--max-rows", "3").returncode, 1)
        self.assertEqual(self.check(rows, "--max-columns", "0").returncode, 0)

    def test_bad_arguments(self):
        self.assertEqual(self.check(picture(), "--bar-colour", "red").returncode, 2)
        self.assertEqual(self.check(picture(), "--expect-bars", "--max-bar", "1").returncode, 2)
        self.assertEqual(self.check(picture(), "--no-colour").returncode, 2)

    def test_a_missing_file_is_an_error(self):
        out = subprocess.run([sys.executable, "-B", TOOL, os.path.join(self.dir.name, "none.png")], capture_output=True, text=True)
        self.assertEqual(out.returncode, 2)


if __name__ == "__main__":
    unittest.main()
