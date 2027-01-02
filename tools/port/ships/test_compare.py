import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import numpy as np

import compare_page


class PackVertices(unittest.TestCase):
    def test_keeps_place_direction_picture_place_and_colour(self):
        row = compare_page.vertices([[1, 2, 3]], [[0, -1, 1]], [[0.25, 4]], [[1, 0.5, 0, 1]])
        self.assertEqual(row.dtype.itemsize, 28)
        self.assertEqual(row["place"][0].tolist(), [1, 2, 3])
        self.assertEqual(row["way"][0].tolist(), [0, -127, 127, 0])
        self.assertEqual(row["sheet"][0].tolist(), [0.25, 4])
        self.assertEqual(row["shade"][0].tolist(), [255, 128, 0, 255])

    def test_groups_triangles_by_material(self):
        order, groups = compare_page.grouped([2, 0, 2, 1])
        self.assertEqual(order.tolist(), [1, 3, 0, 2])
        self.assertEqual(groups, [(0, 0, 1), (1, 1, 1), (2, 2, 2)])


class PackVersions(unittest.TestCase):
    def test_packs_the_versions_asked_for(self):
        with tempfile.TemporaryDirectory() as folder:
            folder = Path(folder)
            for side in ("today", "full", "new"):
                (folder / f"sled_{side}_model.json").write_text(json.dumps({"materials": [], "side": side}))
                (folder / f"sled_{side}_model.bin").write_bytes(b"x")
            compare_page.pack("sled", folder, ("today", "full", "new"))
            made = json.loads((folder / "sled.json").read_text())
        self.assertEqual([made[side]["side"] for side in ("today", "full", "new")], ["today", "full", "new"])


class WritePage(unittest.TestCase):
    def test_puts_every_ship_in_one_file_with_no_outside_links(self):
        with tempfile.TemporaryDirectory() as folder:
            folder = Path(folder)
            for ship in compare_page.SHIPS:
                (folder / f"{ship}.json").write_text(json.dumps({"ship": ship}))
            out = compare_page.write_page(folder, folder / "page.html").read_text(encoding="utf-8")
        for ship in compare_page.SHIPS:
            self.assertIn(f'<script type="application/json" id="ship_{ship}">', out)
        self.assertNotIn("<!--SHIPS-->", out)
        self.assertNotIn("http", out)
        self.assertNotIn("/*BRIGHTNESS*/", out)
        self.assertIn(json.dumps(compare_page.BRIGHTNESS), out)

    def test_shows_linked_photos_for_chosen_models(self):
        with tempfile.TemporaryDirectory() as folder:
            folder = Path(folder)
            (folder / "sled.json").write_text("{}")
            photos = {"sled": [("https://a.test/b.jpg", "Film still", "https://a.test/", "a.test")]}
            out = compare_page.write_page(folder, folder / "page.html", ships={"sled": "Sled"}, brightness={"sled": 85}, photos=photos).read_text(encoding="utf-8")
        self.assertIn(json.dumps(photos), out)
        self.assertNotIn("ship_xwing", out)
        self.assertNotIn("/*PHOTOS*/", out)

    def test_every_ship_starts_with_its_own_brightness(self):
        self.assertEqual(list(compare_page.BRIGHTNESS), list(compare_page.SHIPS))
        for value in compare_page.BRIGHTNESS.values():
            self.assertTrue(30 <= value <= 120)

    def test_says_which_ship_is_missing(self):
        with tempfile.TemporaryDirectory() as folder:
            with self.assertRaisesRegex(SystemExit, "xwing"):
                compare_page.write_page(Path(folder), Path(folder) / "page.html")


if __name__ == "__main__":
    unittest.main()
