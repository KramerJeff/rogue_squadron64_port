import sys
import unittest
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))

import numpy as np

import grain


class Grain(unittest.TestCase):
    def line(self, count=4000):
        return np.stack([np.linspace(-5, 5, count), np.full(count, 0.3), np.full(count, 0.7)], 1)

    def test_noise_is_smooth(self):
        values = grain.noise(self.line(), 1.0, 3, octaves=1)
        self.assertLess(np.abs(np.diff(values)).max(), 0.01)
        self.assertGreater(values.max() - values.min(), 0.3)

    def test_noise_covers_its_range_evenly(self):
        values = grain.noise(np.random.default_rng(1).uniform(-50, 50, (40000, 3)), 1.0, 3)
        self.assertAlmostEqual(values.mean(), 0.5, delta=0.03)

    def test_dice_are_even(self):
        cells = np.stack(np.meshgrid(*[np.arange(-15, 15)] * 3), -1).reshape(-1, 3)
        counts = np.histogram(grain.dice(*cells.T), 10, (0, 1))[0]
        self.assertLess(counts.max() / counts.min(), 1.2)

    def test_cells_have_their_edge_halfway(self):
        near, edge, owner = grain.cells(self.line(), 1.0)
        self.assertGreaterEqual(edge.min(), 0)
        changed = np.flatnonzero(np.diff(owner) != 0)
        self.assertGreater(len(changed), 4)
        self.assertLess(edge[changed].max(), 0.02)

    def test_painting_in_pieces_changes_nothing(self):
        points = np.random.default_rng(2).uniform(-5, 5, (5000, 3))
        new = lambda: grain.Coat(points, points, np.ones(5000), np.array(["a"] * 5000))
        paint = lambda c: c.over(grain.noise(c.p, 1.0, 4), (1, 0.5, 0.2))
        whole = new()
        paint(whole)
        self.assertTrue((new().painted(paint, 700, 3).colour == whole.colour).all())

    def test_over_and_times(self):
        coat = grain.Coat(np.zeros((2, 3)), np.zeros((2, 3)), np.ones(2), np.array(["a", "b"]))
        coat.over(coat.part == "a", (1, 0.5, 0))
        coat.times(np.ones(2), 0.5)
        self.assertEqual(coat.colour.tolist(), [[0.5, 0.25, 0], [0, 0, 0]])


if __name__ == "__main__":
    unittest.main()
