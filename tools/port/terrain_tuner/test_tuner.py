import base64
import json
import tempfile
import unittest
import zlib
from pathlib import Path

try:
    import numpy as np
except ImportError:
    raise SystemExit(77)

import coding
import gather


def level(number, **more):
    return {"level": number, "name": f"Level {number}", "start": {"RELIEF": 0.88, "GRAIN": 0.5}, **more}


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

    def test_a_kept_look_is_where_its_level_starts(self):
        self.put("01_barkhesh.json", {"level": 1, "GRAIN": 0.2, "OTHER": 3})
        one, two = gather.with_kept([level(1), level(2)], self.root)
        self.assertEqual(one["start"], {"RELIEF": 0.88, "GRAIN": 0.2})
        self.assertEqual(one["game"]["GRAIN"], 0.5)
        self.assertTrue(one["kept"])
        self.assertEqual(two["start"]["GRAIN"], 0.5)
        self.assertFalse(two["kept"])

    def test_the_page_holds_every_level_and_no_blanks(self):
        page = gather.page([level(1), level(2)], "vec3 land_paint(vec3 c)")
        for text in ('"Level 1"', '"Level 2"', "vec3 land_paint(", "GRAIN_SIZE"):
            self.assertIn(text, page)
        for blank in ("/*DATA*/", "/*PAINT*/", "/*PARAMS*/"):
            self.assertNotIn(blank, page)


class Coding(unittest.TestCase):
    def test_packed_bytes_come_back(self):
        data = np.arange(256, dtype=np.uint8)
        self.assertEqual(zlib.decompress(base64.b64decode(coding.pack([data, data])), 31), data.tobytes() * 2)

    def test_a_picture_adds_up_again(self):
        picture = np.random.default_rng(1).integers(0, 256, (5, 7, 3), np.uint8)
        back = np.stack([np.cumsum(p, 1, np.uint8) for p in coding.bytes_of(picture)], 2)
        self.assertTrue((back == picture).all())

    def test_depth_adds_up_twice(self):
        depth = np.random.default_rng(2).integers(0, 1 << 24, (4, 9))
        low, middle, high = (p.astype(np.int64) for p in coding.depth_planes(depth))
        back = np.cumsum(np.cumsum(low | middle << 8 | high << 16, 1), 1) & 0xFFFFFF
        self.assertTrue((back == depth).all())

    def test_heights_keep_their_sign(self):
        shape = np.random.default_rng(3).uniform(-20, 20, (4, 6, 3))
        planes = coding.map_planes(shape)
        for k in range(3):
            whole = np.cumsum(planes[k * 2].astype(np.uint16) | planes[k * 2 + 1].astype(np.uint16) << 8, 1, np.uint16)
            self.assertLess(np.abs(whole.astype(np.int16) / 1024 - shape[:, :, k]).max(), 0.001)


if __name__ == "__main__":
    unittest.main()
