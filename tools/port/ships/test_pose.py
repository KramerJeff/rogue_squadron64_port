import math
import sys
import unittest
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))

import pose


class Pose(unittest.TestCase):
    def test_a_turn_keeps_its_pivot(self):
        half = math.sqrt(0.5)
        place = pose.placed((1, 2, 3), (1, 1, 1), (half, 0, 0, half), (0, 0, 0))
        self.assertTrue(np.allclose(place @ (1, 2, 3, 1), (1, 2, 3, 1)))
        self.assertTrue(np.allclose(place @ (2, 2, 3, 1), (1, 3, 3, 1)))

    def test_a_shift_moves_every_corner(self):
        place = pose.placed((1, 2, 3), (2, 2, 2), (1, 0, 0, 0), (5, 0, 0))
        self.assertTrue(np.allclose(place @ (1, 2, 3, 1), (6, 2, 3, 1)))
        self.assertTrue(np.allclose(place @ (2, 2, 3, 1), (8, 2, 3, 1)))


if __name__ == "__main__":
    result = unittest.TextTestRunner().run(unittest.defaultTestLoader.loadTestsFromTestCase(Pose))
    sys.exit(not result.wasSuccessful())
