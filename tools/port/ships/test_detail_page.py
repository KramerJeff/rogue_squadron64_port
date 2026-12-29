import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import numpy as np

import compare_page
import detail_page


def part(kind):
    rows = compare_page.vertices([[1, 2, 0]] * 3, [[1, 0, 0]] * 3, [[0, 0]] * 3, [[1, 1, 1, 1]] * 3)
    return dict(materials=[dict(name=kind, pictures={"colour": "a.png"})], groups=[[0, 0, 1]]), rows


class Joined(unittest.TestCase):
    def test_parts_become_one_model_with_shared_pictures(self):
        parts, arrays = zip(*(part(kind) for kind in ("body", "wing")))
        pictures = {}
        made = detail_page.joined(dict(zip("ab", parts)), dict(zip("ab", arrays)), pictures, {})
        self.assertEqual(made["triangles"], 2)
        self.assertEqual(made["groups"], [(0, 0, 1), (1, 1, 1)])
        self.assertEqual(pictures, {("a.png", "colour"): 0})

    def test_a_wing_turns_about_the_length_of_the_ship(self):
        _, rows = part("wing")
        turned = detail_page.rolled(rows, 90)
        np.testing.assert_allclose(turned["place"][0], (0, 2, -1), atol=1e-5)


if __name__ == "__main__":
    unittest.main()
