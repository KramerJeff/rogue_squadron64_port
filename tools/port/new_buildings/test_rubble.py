import sys
import unittest
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))

import rubble

ORIGINALS = dict(bld_a_dst=(11.79, 4.0, 8.0), bld_b_dst=(4.0, 2.809, 4.0), bld_c_dst=(12.0, 2.84, 6.0), fueltnk_dst=(6.914, 1.996, 6.914))
MOST_TRIANGLES = 900


def seen_from_above(p, size, cells=40):
    x, z = ((np.arange(cells) + 0.5) / cells - 0.5)[None] * np.array([[size[0]], [size[2]]]) * 0.8
    spots = np.stack(np.meshgrid(x, z), -1).reshape(-1, 2)
    spots = spots[((spots / (size[0], size[2])) ** 2).sum(1) < 0.16]
    a, b, c = (p[:, i][:, [0, 2]] for i in range(3))
    area = lambda u, v, w: (v[..., 0] - u[..., 0]) * (w[..., 1] - u[..., 1]) - (v[..., 1] - u[..., 1]) * (w[..., 0] - u[..., 0])
    s = spots[:, None]
    sides = np.stack([area(a, b, s), area(b, c, s), area(c, a, s)])
    return ((sides <= 1e-9).all(0) & (area(a, b, c) < -1e-9)).any(1)


class Rubble(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.models = {name: np.load(rubble.MODELS / f"{name}.npz") for name in ORIGINALS}

    def test_all_four_wrecks_are_offered_to_the_game(self):
        self.assertEqual(set(rubble.BUILDINGS), {*ORIGINALS, "rubble_kit"})
        self.assertEqual(rubble.WRECKS, {name: round(size[1] * 256) for name, size in ORIGINALS.items()})

    def test_each_wreck_covers_the_ground_of_the_original(self):
        for name, model in self.models.items():
            with self.subTest(name):
                p = model["p"].reshape(-1, 3)
                size = np.array(ORIGINALS[name])
                self.assertGreater(((p.max(0) - p.min(0)) / size)[[0, 2]].min(), 0.95)
                self.assertLess(((p.max(0) - p.min(0)) / size)[[0, 2]].max(), 1.15)
                self.assertLess(abs(p[:, 1].max() / size[1] - 1), 0.12)

    def test_nobody_looks_through_it_from_above(self):
        for name, model in self.models.items():
            with self.subTest(name):
                self.assertGreater(seen_from_above(model["p"], ORIGINALS[name]).mean(), 0.97)

    def test_few_triangles(self):
        for name, model in self.models.items():
            with self.subTest(name):
                self.assertLess(len(model["p"]), MOST_TRIANGLES)

    def test_corner_directions_agree_with_the_faces(self):
        for name, model in self.models.items():
            with self.subTest(name):
                p = model["p"]
                out = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
                self.assertGreater(((out * model["n"].sum(1)).sum(1) > 0).mean(), 0.99)

    def test_charred_grey_that_suits_every_level(self):
        for name in (*self.models, *rubble.SHEETS):
            with self.subTest(name):
                picture = np.asarray(Image.open(rubble.MODELS / f"{name}.jpg").convert("RGB")).astype(float)
                mean = picture[picture.max(2) > 8].mean(0)
                self.assertLess(mean.max() - mean.min(), 14)


if __name__ == "__main__":
    unittest.main()
