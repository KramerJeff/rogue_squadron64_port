import math
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import detail
import game_export
import generator
import lean
import studio

ORIGINAL = (-0.72, -2.68, 0.0, 0.72, 2.68, 0.90)


class ShieldGenerator(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.shape = lean.shapes(generator)["generator"]

    def used(self, *materials):
        return [self.shape.corners[v] for face, material, _, _ in self.shape.faces if not materials or material in materials for v in face]

    def test_keeps_the_size_of_the_original(self):
        corners = self.used()
        found = [f(c[i] for c in corners) / generator.GROWN for f in (min, max) for i in range(3)]
        for i, (made, wanted) in enumerate(zip(found, ORIGINAL)):
            self.assertAlmostEqual(made, wanted, delta=0.30 if i == 2 else 0.03, msg=i)

    def test_nothing_floats_over_or_hides_far_under_the_ground(self):
        self.assertLessEqual(min(c.z for c in self.used("shell")), 0.001)
        self.assertGreater(min(c.z for c in self.used()), -1.3)

    def test_has_four_round_drums_where_the_original_has_them(self):
        for middle in (-1.89, -0.63, 0.63, 1.89):
            top = {(round(c.x, 3), round(c.z, 3)) for c in self.used("shell") if abs(c.y / generator.GROWN - middle) < 0.37}
            self.assertGreaterEqual(sum(abs(math.hypot(x, z - generator.LEG) - generator.WIDE) < 0.01 and z > generator.LEG for x, z in top), 15)
        for gap in (-1.26, 0.0, 1.26):
            self.assertFalse([c for c in self.used("shell") if abs(c.y / generator.GROWN - gap) < 0.2])

    def test_every_face_points_away_from_its_drum(self):
        for middle in generator.PLACES:
            for face, material, _, _ in self.shape.faces:
                corners = [self.shape.corners[v] for v in face]
                centre = sum(corners, corners[0] * 0) / len(corners)
                if material != "shell" or abs(centre.y - middle) > 1.35 or centre.z < generator.LEG:
                    continue
                way = (corners[1] - corners[0]).cross(corners[2] - corners[0])
                self.assertGreater(way.x * centre.x + way.z * (centre.z - generator.LEG), 0)

    def test_both_ends_are_the_same(self):
        ends = sorted(round(abs(c.y), 3) for c in self.used("pipe"))
        self.assertEqual(ends[-1], round(max(-c.y for c in self.used("pipe")), 3))
        self.assertEqual(ends[-1], round(max(c.y for c in self.used("pipe")), 3))

    def test_every_painted_face_has_a_place_on_its_sheet(self):
        for face, material, _, uv in self.shape.faces:
            if material in generator.PAINTED:
                self.assertEqual(len(uv), len(face))
                self.assertTrue(all(-0.001 <= v <= 1.001 for spot in uv for v in spot), material)
            else:
                self.assertIn(material, ("dark", "gear", "steel", "slat"))

    def test_faces_only_seen_from_under_the_ground_are_gone(self):
        full = lean.whole(generator)["generator"]
        self.assertLess(self.shape.triangles(), full.triangles() * 0.9)

    def test_stays_light(self):
        self.assertTrue(3000 < self.shape.triangles() < 7000, self.shape.triangles())

    def test_the_low_model_keeps_all_four_drums(self):
        studio.clear()
        thing = detail.simple("generator")[0]["generator"]
        count = sum(len(p.vertices) - 2 for p in thing.data.polygons)
        self.assertTrue(0.12 < count / self.shape.triangles() < 0.45, count)
        shell = [thing.data.vertices[v].co for p in thing.data.polygons if thing.data.materials[p.material_index].name == "shell" for v in p.vertices]
        for middle in generator.PLACES:
            self.assertGreater(max(c.z for c in shell if abs(c.y - middle) < 1.4), 3.5)
        ends = [v.co.y / generator.GROWN for v in thing.data.vertices]
        self.assertAlmostEqual(max(ends), ORIGINAL[4], delta=0.03)
        self.assertAlmostEqual(min(ends), ORIGINAL[1], delta=0.03)

    def test_the_game_gets_it_in_its_own_size(self):
        rows = game_export.compare_page.np.zeros(3, game_export.compare_page.ROW)
        rows["place"] = 4.0
        self.assertEqual(float(game_export.sized(generator, {"generator": rows, "generator_open": rows["place"]})["generator"]["place"].max()), 4.0 / generator.GROWN)


if __name__ == "__main__":
    ok = unittest.main(argv=sys.argv[:1], exit=False).result.wasSuccessful()
    sys.exit(not ok)
