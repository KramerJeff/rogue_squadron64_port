import sys
import unittest
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))

import mos_eisley_worn

MODELS = mos_eisley_worn.MODELS
COPIES = dict(b_me1_hi=8, b_me3_hi=8, b_me4_hi=9, b_me5_hi=3, b_me6_hi=9, b_me7_hi=9, b_me8_hi=3, b_mec_hi=1, b_med_hi=3, b_vap_hi=12)


ORIGINALS = dict(b_me1_hi=(4.31, 2.8, 4.17), b_me3_hi=(5.6, 4.4, 3.38), b_me4_hi=(6, 4.6, 6.79), b_me5_hi=(3.78, 13.49, 3.78),
                 b_me6_hi=(2.55, 4.25, 2.78), b_me7_hi=(9, 3.8, 8.3), b_me8_hi=(8.8, 2.2, 14.4), b_mec_hi=(10.12, 3.43, 15.05),
                 b_med_hi=(13.77, 4.6, 15.61), b_vap_hi=(1.09, 3.91, 0.71))
MOST_TRIANGLES = 55000
BRIGHTNESS = dict(b_me1_hi=170.6, b_me3_hi=182.8, b_me4_hi=177.6, b_me5_hi=182.1, b_me6_hi=186.1, b_me7_hi=184.1, b_me8_hi=173.1,
                  b_mec_hi=183.5, b_med_hi=163.9, b_vap_hi=164.7)


class BlenderModels(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.models = {name: np.load(MODELS / f"{name}.npz") for name in COPIES}
        cls.pictures = {name: np.asarray(Image.open(MODELS / f"{name}.jpg").convert("RGB")).astype(float) for name in COPIES}

    def test_every_building_is_offered_to_the_game(self):
        self.assertEqual(set(mos_eisley_worn.BUILDINGS), set(COPIES))
        self.assertEqual(set(mos_eisley_worn.HEIGHTS), set(COPIES))

    def test_each_building_stands_on_the_footprint_of_the_original(self):
        for name, model in self.models.items():
            with self.subTest(name):
                here = model["p"].reshape(-1, 3)
                more = here.max(0) - here.min(0) - ORIGINALS[name]
                self.assertGreater(more.min(), -0.05)
                self.assertLess(more.max(), 1.95)

    def test_the_level_stays_below_its_triangle_limit(self):
        self.assertLess(sum(count * len(self.models[name]["p"]) for name, count in COPIES.items()), MOST_TRIANGLES)

    def test_the_paint_has_the_brightness_measured_in_the_game(self):
        for name, wanted in BRIGHTNESS.items():
            with self.subTest(name):
                picture = np.asarray(mos_eisley_worn.painted(name)).astype(float)
                self.assertAlmostEqual(picture[picture.max(2) > 40].mean(), wanted, delta=4)

    def test_corner_directions_agree_with_the_faces(self):
        for name, model in self.models.items():
            with self.subTest(name):
                p = model["p"]
                out = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
                self.assertGreater(((out * model["n"].sum(1)).sum(1) > 0).mean(), 0.99)

    def test_the_paint_covers_every_face(self):
        for name, model in self.models.items():
            with self.subTest(name):
                picture = self.pictures[name]
                h, w = picture.shape[:2]
                middle = model["uv"].mean(1)
                self.assertTrue(((model["uv"] >= -1e-4) & (model["uv"] <= 1.0001)).all())
                seen = picture[(middle[:, 1] * h).astype(int).clip(0, h - 1), (middle[:, 0] * w).astype(int).clip(0, w - 1)]
                self.assertGreater((seen.max(1) > 4).mean(), 0.98)

    def test_the_plaster_varies_when_seen_from_far_away(self):
        for name in set(COPIES) - {"b_vap_hi", "b_me5_hi"}:
            with self.subTest(name):
                picture = self.pictures[name].mean(2)
                size = picture.shape[0] // 64
                small = picture[:size * 64, :size * 64].reshape(64, size, 64, size)
                full = (small > 90).all((1, 3))
                values = small.mean((1, 3))[full]
                self.assertGreater(values.std() / values.mean(), 0.07)


if __name__ == "__main__":
    unittest.main()
