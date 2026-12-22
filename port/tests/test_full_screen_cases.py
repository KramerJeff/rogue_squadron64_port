import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / "tools" / "port"))

from test_compare_png import write_png

CMAKE = sys.argv.pop(1)
W, H = 64, 36

FAKE = """#!/bin/sh
echo run >> "$FAKE_DIR/runs"
n=$(wc -l < "$FAKE_DIR/runs")
while [ $# -gt 0 ]; do
    if [ "$1" = --screenshot ]; then out=$2; fi
    shift
done
cp "$FAKE_DIR/$n.png" "$out"
"""


def picture(x0=0, y0=0, x1=W, y1=H, level=200):
    pixels = []
    for y in range(H):
        for x in range(W):
            v = level if x0 <= x < x1 and y0 <= y < y1 else 0
            pixels += [v, v, v, 255]
    return pixels


CLEAN = picture()
BANDS = picture(y0=5, y1=H - 5)
ONE_SIDE = picture(x1=W - 3)
BLACK = picture(level=0)
DIM = picture(level=10)
SPECK = picture(x0=20, y0=20, x1=24, y1=24)


class FullScreenCases(unittest.TestCase):
    def shoot(self, *shots, sides="sides", fill="rows"):
        with tempfile.TemporaryDirectory() as name:
            work = Path(name)
            (work / "rom.z64").write_bytes(b"")
            fake = work / "rs64"
            fake.write_text(FAKE)
            fake.chmod(0o755)
            for i, pixels in enumerate(shots, 1):
                write_png(work / f"{i}.png", W, H, pixels)
            result = subprocess.run(
                [CMAKE, f"-DRS64={fake}", f"-DDEFAULT_ROM={work / 'rom.z64'}", f"-DWORK={work}", "-DNAME=case",
                 f"-DWIDE={sides}", f"-DFILL={fill}", "-DEXIT=bridge", "-DWAITS=1@@2", f"-DPYTHON={sys.executable}", "-DARGS=",
                 "-P", str(HERE / "full_screen.cmake")],
                env={"PATH": "/usr/bin:/bin", "FAKE_DIR": name}, capture_output=True, text=True)
            runs = len((work / "runs").read_text().split())
            return result.returncode == 0, runs, result.stdout + result.stderr

    def check(self, passed, runs, *shots, **options):
        got_pass, got_runs, out = self.shoot(*shots, **options)
        self.assertEqual((got_pass, got_runs), (passed, runs), out)
        return out

    def test_clean_shots_pass_at_the_first_try(self):
        self.check(True, 2, CLEAN, CLEAN)

    def test_a_band_fails_at_once(self):
        out = self.check(False, 1, BANDS, CLEAN, CLEAN)
        self.assertIn("has black bands", out)

    def test_a_band_on_one_side_fails_at_once(self):
        self.check(False, 1, ONE_SIDE, CLEAN, CLEAN)

    def test_a_band_in_the_second_shape_fails_at_once(self):
        self.check(False, 2, CLEAN, BANDS, CLEAN)

    def test_sides_are_allowed_when_only_rows_count(self):
        self.check(True, 2, ONE_SIDE, ONE_SIDE, sides="rows")

    def test_a_mission_shot_keeps_only_the_border_of_flight(self):
        thin = picture(y0=1, y1=H - 2)
        self.check(True, 2, thin, thin, sides="mission", fill="mission")
        self.check(False, 1, BANDS, thin, sides="mission")
        self.check(False, 1, ONE_SIDE, thin, sides="mission")

    def test_the_wider_shape_can_need_its_sides(self):
        self.check(True, 2, CLEAN, ONE_SIDE)
        self.check(False, 2, CLEAN, ONE_SIDE, fill="sides")

    def test_a_dark_shot_is_taken_again(self):
        for dark in (BLACK, DIM, SPECK):
            self.check(True, 3, dark, CLEAN, CLEAN)

    def test_a_band_after_a_dark_shot_fails(self):
        self.check(False, 2, BLACK, BANDS, CLEAN, CLEAN)

    def test_only_dark_shots_fail(self):
        out = self.check(False, 2, BLACK, BLACK, CLEAN)
        self.assertIn("too dark", out)


if __name__ == "__main__":
    unittest.main()
