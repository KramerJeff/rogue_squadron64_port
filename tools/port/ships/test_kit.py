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

    def test_a_simple_build_drops_bevels_and_half_the_sides(self):
        self.addCleanup(setattr, kit, "SIMPLE", False)
        made = {}
        for kit.SIMPLE in (False, True):
            made[kit.SIMPLE] = [len(shape.faces) for shape in (kit.block((0, 0, 0), (1, 1, 1), "hull", 0.1), kit.lathe([(0, 1), (1, 1)], 20, "hull"), kit.disc(0, 1, 20, "hull"), kit.lathe([(0, 1), (1, 1)], 6, "hull"))]
            low = min(c.x for c in kit.block((0, 0, 0), (1, 1, 1), "hull", 0.1).corners)
            self.assertEqual(low, 0)
        self.assertEqual(made, {False: [9, 20, 20, 6], True: [6, 10, 10, 6]})


if __name__ == "__main__":
    unittest.main(argv=["test_kit"], exit=False)
