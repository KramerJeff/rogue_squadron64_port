import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import kit


class PaintedPartTube(unittest.TestCase):
    def test_closed_ends_keep_the_paint_on_its_corners(self):
        profile = [(0.0, 1.0), (0.0, 2.0), (4.0, 2.0), (4.0, 1.0)]
        shape = kit.lathe(profile, 3, "hull", (0.0, 4.0), span=90.0, ends=True)
        self.assertEqual(len(shape.faces), 11)
        for face, _, _, uv in shape.faces:
            self.assertEqual(len(face), len(uv))
            for corner, (_, along) in zip(face, uv):
                self.assertAlmostEqual(shape.corners[corner].y / 4, along)


if __name__ == "__main__":
    unittest.main(argv=["test_kit"], exit=False)
