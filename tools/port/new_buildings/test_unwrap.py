import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))


class Unwrap(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        try:
            import numpy
        except ImportError:
            raise unittest.SkipTest("needs numpy")
        import base_kit
        import jabba
        import unwrap
        cls.np, cls.unwrap = numpy, unwrap
        cls.scene = base_kit.Scene()
        jabba.draft(cls.scene, jabba.mats(cls.scene))
        cls.faces, cls.charts = unwrap.charts(cls.scene)
        cls.spots, cls.sheets = unwrap.packed(cls.faces, cls.charts, 2, 2048)

    def test_every_face_is_kept_and_has_a_chart(self):
        self.assertEqual(len(self.faces), sum(map(len, self.scene.t)))
        self.assertEqual(len(self.charts), len(self.faces))

    def test_the_paint_lies_inside_the_sheets(self):
        self.assertEqual(set(self.sheets.tolist()), {0, 1})
        self.assertGreater(self.spots.min(), 0)
        self.assertLess(self.spots.max(), 1)

    def test_no_two_charts_share_a_spot_on_a_sheet(self):
        for sheet in (0, 1):
            taken = self.np.zeros((2048, 2048), int)
            for chart in self.np.unique(self.charts[self.sheets == sheet]):
                uv = self.spots[self.charts == chart].reshape(-1, 2) * 2048
                (left, top), (right, low) = self.np.floor(uv.min(0)).astype(int), self.np.ceil(uv.max(0)).astype(int)
                taken[top:low, left:right] += 1
            self.assertEqual(taken.max(), 1)

    def test_paint_is_as_fine_on_every_large_wall(self):
        edge = lambda corners: self.np.linalg.norm(corners - self.np.roll(corners, 1, 1), axis=2).sum(1)
        sizes = edge(self.faces["p"])
        fine = edge(self.spots) * 2048 / sizes
        large = fine[sizes > 2]
        self.assertGreater(large.min(), 45)
        self.assertLess(large.max() / large.min(), 2)


if __name__ == "__main__":
    unittest.main()
