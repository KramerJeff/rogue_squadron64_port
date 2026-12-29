import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import ywing


def reach(shape, axis, material=None):
    if material:
        values = [shape.corners[v][axis] for f in shape.faces if f[1] == material for v in f[0]]
    else:
        values = [c[axis] for c in shape.corners]
    return min(values), max(values)


class YWing(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.shapes = ywing.shapes()

    def test_keeps_the_turret_as_its_own_part(self):
        self.assertEqual(set(self.shapes), {"body", "part1"})

    def test_keeps_the_original_size(self):
        body = self.shapes["body"]
        for axis, low, high, give in ((0, -11.44, 11.44, 0.23), (1, -23.02, 22.80, 0.1)):
            self.assertAlmostEqual(reach(body, axis)[0], low, delta=give)
            self.assertAlmostEqual(reach(body, axis)[1], high, delta=give)
        self.assertAlmostEqual(reach(body, 2)[0], -2.75, delta=0.1)
        self.assertAlmostEqual(reach(body, 2)[1], 2.30, delta=0.25)

    def test_turret_fills_the_original_box(self):
        turret = self.shapes["part1"]
        self.assertAlmostEqual(reach(turret, 1)[0], 9.71, delta=0.1)
        self.assertAlmostEqual(reach(turret, 2)[1], 3.02, delta=0.1)
        self.assertLess(reach(turret, 2)[0], 2.1)

    def test_ion_cannon_tips_sit_on_the_games_points(self):
        for side in (1, -1):
            tip = [c for c in self.shapes["part1"].corners if c.x * side > 0 and c.y > 13.45]
            self.assertAlmostEqual(sum(c.x for c in tip) / len(tip), 0.24 * side, delta=0.03)
            self.assertAlmostEqual(sum(c.z for c in tip) / len(tip), 2.91, delta=0.03)
            self.assertAlmostEqual(max(c.y for c in tip), 13.49, delta=0.03)

    def test_laser_barrels_run_through_the_games_points(self):
        for side in (1, -1):
            tip = [c for c in self.shapes["body"].corners if c.x * side > 0 and c.y > 22.5]
            self.assertAlmostEqual(sum(c.x for c in tip) / len(tip), 0.96 * side, delta=0.03)
            self.assertAlmostEqual(sum(c.z for c in tip) / len(tip), -0.67, delta=0.03)

    def test_nozzles_end_at_the_glow_points(self):
        low, _ = reach(ywing.engine(), 1, "nozzle")
        self.assertAlmostEqual(low, -12.28, delta=0.1)
        self.assertLess(abs(ywing.ENGINE[0] - 9.79), 0.35)
        self.assertAlmostEqual(ywing.ENGINE[1], -0.23, delta=0.05)

    def test_engines_have_four_struts_and_a_ring(self):
        engine = ywing.engine()
        self.assertLess(reach(engine, 1, "vectral")[0], -22.9)
        middle = [c for c in engine.corners if -20 < c.y < -13]
        self.assertFalse(middle)
        spots = {(c.x > 0, c.z > 0) for f in engine.faces if f[1] == "strut" for c in (engine.corners[v] for v in f[0])}
        self.assertEqual(len(spots), 4)

    def test_film_proportions(self):
        width = reach(ywing.head(), 0)[1] * 2
        dome = ywing.ROUND * 2
        self.assertAlmostEqual(dome / width, 0.46, delta=0.02)
        self.assertAlmostEqual(reach(ywing.droid(), 0)[1] + reach(ywing.droid(), 0)[0], 0, delta=0.05)
        middle = sum(reach(ywing.droid(), 1)) / 2
        self.assertAlmostEqual(middle, 5.35, delta=0.2)

    def test_measured_places_from_the_gold_leader_photos(self):
        self.assertAlmostEqual(reach(ywing.nacelle(), 1)[1], 4.24, delta=0.1)
        self.assertAlmostEqual(reach(ywing.nacelle(), 1, "nacelle")[0], -9.7, delta=0.15)
        self.assertAlmostEqual(reach(ywing.head(), 1, "top")[1], 21.43, delta=0.1)
        self.assertAlmostEqual(reach(ywing.head(), 0)[1], 4.40, delta=0.05)
        self.assertAlmostEqual(reach(ywing.tail(), 1)[0], -9.5, delta=0.25)

    def test_every_painted_face_has_a_place_on_its_sheet(self):
        for name, shape in self.shapes.items():
            ywing.kit.sheet_uv(shape, ywing.SHEETS)
            for face, material, _, uv in shape.faces:
                if material in ywing.PAINTED:
                    self.assertEqual(len(uv or ()), len(face), (name, material))

    def test_worn_fittings_stay_on_their_own_band_of_paint(self):
        found = set()
        for shape in self.shapes.values():
            for _, material, _, uv in shape.faces:
                self.assertNotIn(material, ywing.BANDS)
                if material == "fittings":
                    self.assertTrue(all(0 <= u <= 1 for u, _ in uv))
                    self.assertEqual(len({int(v * len(ywing.BANDS)) for _, v in uv}), 1)
                    found.add(ywing.BANDS[int(uv[0][1] * len(ywing.BANDS))])
        self.assertLessEqual({"turret", "copper", "pipe", "olive", "strut", "machine"}, found)

    def test_cockpit_roof_is_closed_from_below(self):
        roof = ywing.canopy()
        under = [f for f in roof.faces if f[1] == "cabin" and len(f[0]) == 4 and all(roof.corners[v].z > 1.4 for v in f[0])]
        normals = [(roof.corners[f[0][1]] - roof.corners[f[0][0]]).cross(roof.corners[f[0][2]] - roof.corners[f[0][0]]).z for f in under]
        self.assertGreaterEqual(sum(1 for z in normals if z < 0), 2)

    def test_triangle_count(self):
        count = sum(s.triangles() for s in self.shapes.values())
        self.assertGreater(count, 10000)
        self.assertLess(count, 24000)


if __name__ == "__main__":
    result = unittest.TextTestRunner().run(unittest.defaultTestLoader.loadTestsFromTestCase(YWing))
    sys.exit(not result.wasSuccessful())
