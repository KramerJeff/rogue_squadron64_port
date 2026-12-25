import json
import tempfile
import unittest
from pathlib import Path

import gather


def level(number, **more):
    return {"level": number, "name": f"Level {number}", "start": {"CLOUD_AMOUNT": 0.5}, "scenes": [], **more}


class Gather(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)
        self.root = Path(self.folder.name)

    def put(self, name, data):
        path = self.root / name
        path.parent.mkdir(exist_ok=True)
        path.write_text(json.dumps(data))

    def test_captured_levels_come_in_number_order(self):
        for number in (12, 2, 0):
            self.put(f"cap_{number}/info.json", level(number))
        (self.root / "cap_7").mkdir()
        self.assertEqual([x["level"] for x in gather.captured(self.root)], [0, 2, 12])

    def test_a_kept_sky_is_where_its_level_starts(self):
        self.put("01_barkhesh.json", {"level": 1, "CLOUD_AMOUNT": 0.59, "HAZE": [1, 1, 1], "SHOW_OWN": True})
        one, two = gather.with_kept([level(1), level(2)], self.root)
        self.assertEqual(one["start"]["CLOUD_AMOUNT"], 0.59)
        self.assertNotIn("HAZE", one["start"])
        self.assertTrue(one["kept"])
        self.assertEqual(two["start"]["CLOUD_AMOUNT"], 0.5)
        self.assertFalse(two["kept"])

    def test_a_kept_sky_keeps_its_own_horizon(self):
        self.put("00_mos_eisley.json", {"level": 0, "HORIZON": 0})
        one, two = gather.with_kept([level(0, horizon=0.045), level(2, horizon=0.045)], self.root)
        self.assertEqual(one["horizon"], 0)
        self.assertEqual(two["horizon"], 0.045)

    def test_the_page_holds_every_level_and_no_blanks(self):
        page = gather.page([level(1), level(2)])
        for text in ('"Level 1"', '"Level 2"', "vec3 sky_colour(", "CLOUD_SOFTNESS"):
            self.assertIn(text, page)
        for blank in ("/*DATA*/", "/*SKY*/", "/*PARAMS*/"):
            self.assertNotIn(blank, page)


if __name__ == "__main__":
    unittest.main()
