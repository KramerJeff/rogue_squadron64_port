import sys
import unittest
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))

import numpy as np

import dewback


class Beast(unittest.TestCase):
    def test_every_foot_reaches_the_ground(self):
        for hip, knee, ankle, _ in dewback.LEGS:
            spots = np.array([[ankle[0], ankle[1] + 0.08, z] for z in (0.03, -0.03)], np.float32)
            above, below = dewback.smooth_hide(spots)
            self.assertLess(above, 0)
            self.assertGreater(below, 0)

    def test_head_hangs_below_the_shoulders_as_in_the_film(self):
        self.assertLess(dewback.HEAD[2][2], dewback.HEAD[0][2] - 0.3)

    def test_mouth_runs_down_to_the_snout(self):
        edge = -dewback.mouth(np.array([[0, f, 0] for f in (1.5, 1.8, 2.1)]))
        self.assertTrue((np.diff(edge) < 0).all())

    def skin_at(self, along, up):
        lean = np.array(dewback.EYE_LEAN)
        f = dewback.EYE[1] + along * lean[0] - up * lean[1]
        z = dewback.EYE[2] + along * lean[1] + up * lean[0]
        x = np.arange(0.15, 0.45, 0.001)
        inside = dewback.smooth_hide(np.stack([x, np.full_like(x, f), np.full_like(x, z)], -1)) < 0
        return x[inside].max()

    def test_brow_hangs_over_the_eye(self):
        self.assertGreater(self.skin_at(0, 0.055), self.skin_at(0, 0) + 0.005)

    def test_eye_is_well_above_the_mouth(self):
        self.assertGreater(float(dewback.mouth(np.array(dewback.EYE))), 0.12)


@unittest.skipUnless((dewback.PEOPLE / "body.npz").exists(), "needs build/people")
class Rider(unittest.TestCase):
    def setUp(self):
        self.body = dewback.figure.Body(dewback.PEOPLE / "body.npz")
        self.pose, self.lance = dewback.seated(self.body)

    def spot(self, name):
        return self.pose[self.body.at(name)][:3, 3]

    def test_legs_hang_either_side(self):
        left, right = self.spot("foot.L"), self.spot("foot.R")
        self.assertAlmostEqual(left[0], -right[0], delta=0.02)
        self.assertGreater(left[0], 0.30)
        self.assertLess(left[2], self.spot("thigh.L")[2] - 0.45)

    def test_both_hands_are_on_the_lance(self):
        at, way = self.lance[:3, 3], -self.lance[:3, 1]
        for name in ("hand.L", "hand.R"):
            away = self.spot(name) - at
            self.assertLess(np.linalg.norm(away - way * (away @ way)), 0.13)


if __name__ == "__main__":
    done = unittest.main(argv=["test"], exit=False).result
    sys.exit(not done.wasSuccessful())
