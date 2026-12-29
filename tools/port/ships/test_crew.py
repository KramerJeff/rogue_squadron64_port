import importlib
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import crew

USERS = {"xwing": 1, "ywing": 1, "awing": 1, "snowspeeder": 2, "vwing": 1, "koelsch": 1, "t16": 2}


def spots(shape, material):
    return [shape.corners[v] for f in shape.faces if f[1] == material for v in f[0]]


class Crew(unittest.TestCase):
    def test_flier_wears_the_whole_suit(self):
        self.assertLessEqual({"pilot_cloth", "pilot_visor", "pilot_skin"}, {f[1] for f in crew.flier().faces})

    def test_cloth_has_a_place_on_the_picture(self):
        for face in crew.flier().faces:
            if face[1] == "pilot_cloth":
                self.assertEqual(len(face[3]), 3)
                for u, v in face[3]:
                    self.assertTrue(-0.01 <= u <= 1.01 and -0.01 <= v <= 1.01, (u, v))

    def test_figure_sits_upright_facing_ahead(self):
        shape = crew.flier()
        visor = spots(shape, "pilot_visor")
        self.assertGreater(min(c.y for c in visor), 0.3)
        self.assertAlmostEqual(max(c.z for c in shape.corners), 2.5, delta=0.1)
        self.assertGreater(min(c.z for c in shape.corners), 0.1)

    def test_nose_stays_behind_the_visor(self):
        shape = crew.flier()
        self.assertLess(max(c.y for c in spots(shape, "pilot_skin")), max(c.y for c in spots(shape, "pilot_visor")) + 0.02)

    def test_no_skin_shows_behind_the_helmet(self):
        self.assertGreater(min(c.y for c in spots(crew.flier(), "pilot_skin")), 0.1)

    def test_naboo_pilot_has_cap_goggles_and_beard(self):
        self.assertLessEqual({"pilot_shell", "pilot_visor", "pilot_hair", "pilot_cloth"}, {f[1] for f in crew.naboo().faces})

    def test_colours_exist_for_every_part(self):
        for look, shape in (("rebel", crew.flier()), ("green", crew.flier()), ("naboo", crew.naboo()), ("racer", crew.flier())):
            self.assertLessEqual({f[1] for f in shape.faces}, set(crew.paints(look)))

    def test_one_pilot_stays_small(self):
        for shape in (crew.flier(), crew.naboo()):
            self.assertLess(shape.triangles(), 6500)

    def test_the_author_is_credited(self):
        self.assertIn("tegnemaskin", (crew.HERE / "license.txt").read_text())

    def test_every_ship_carries_its_crew(self):
        for ship, count in USERS.items():
            shapes = importlib.import_module(ship).shapes()
            visors = sum(1 for s in shapes.values() for f in s.faces if f[1] == "pilot_visor")
            self.assertGreater(visors, 0, ship)


if __name__ == "__main__":
    result = unittest.TextTestRunner().run(unittest.defaultTestLoader.loadTestsFromTestCase(Crew))
    sys.exit(not result.wasSuccessful())
