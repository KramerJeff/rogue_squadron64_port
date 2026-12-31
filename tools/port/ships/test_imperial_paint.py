import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import atat_paint
import atpt_paint
import atst_paint
import probedroid_paint
import shuttle_paint
import turret_paint


def average(sheet):
    return sheet.colour.reshape(-1, 3).mean(0)


class FilmColours(unittest.TestCase):
    def test_walkers_are_neutral_grey(self):
        for made in (atat_paint.side, atat_paint.cheek, atat_paint.skin, atst_paint.flank, atst_paint.face, atst_paint.skin, atpt_paint.SHEETS["side"], atpt_paint.SHEETS["skin"],
                     shuttle_paint.SHEETS["flank"], shuttle_paint.SHEETS["wing_out"], shuttle_paint.SHEETS["deck"], turret_paint.skin, turret_paint.head, turret_paint.gun, lambda: turret_paint.wall(11), lambda: turret_paint.wall(13)):
            red, green, blue = average(made())
            self.assertLess(abs(red / blue - 1.0), 0.05, made)
            self.assertLess(abs(green / blue - 1.0), 0.05, made)

    def test_upper_legs_of_the_personal_walker_are_darker_than_its_feet(self):
        share = average(atpt_paint.limb()).mean() / average(atpt_paint.skin()).mean()
        self.assertTrue(0.42 < share < 0.65, share)

    def test_no_black_squares_above_the_neck(self):
        sheet = atat_paint.SHEETS["bow"]()
        step = 15
        light = sheet.colour.mean(2)
        blocks = [light[y:y + step, x:x + step].mean() for y in range(0, light.shape[0] - step + 1, 5) for x in range(0, light.shape[1] - step + 1, 5)]
        self.assertGreater(min(blocks), 0.2)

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
