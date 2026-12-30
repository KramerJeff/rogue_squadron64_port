import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import atat_paint
import atst_paint
import probedroid_paint


def average(sheet):
    return sheet.colour.reshape(-1, 3).mean(0)


class FilmColours(unittest.TestCase):
    def test_walkers_are_neutral_grey(self):
        for made in (atat_paint.side, atat_paint.cheek, atat_paint.skin, atst_paint.flank, atst_paint.face, atst_paint.skin):
            red, green, blue = average(made())
            self.assertLess(abs(red / blue - 1.0), 0.05, made)
            self.assertLess(abs(green / blue - 1.0), 0.05, made)

    def test_scout_walker_is_smooth(self):
        sheet = atst_paint.skin()
        self.assertLess(sheet.colour.std() / sheet.colour.mean(), 0.12)

    def test_probe_droid_is_nearly_black_and_cool(self):
        for made in (probedroid_paint.head, probedroid_paint.ring, probedroid_paint.skin):
            red, green, blue = average(made())
            self.assertLess(green, 0.09, made)
            self.assertGreater(blue / red, 1.02, made)


if __name__ == "__main__":
    unittest.main()
