import importlib.util
import pathlib
import struct
import tempfile
import unittest

TOOLS = pathlib.Path(__file__).resolve().parent


def load():
    spec = importlib.util.spec_from_file_location("ground_layout", TOOLS / "hd" / "ground_layout.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def level(folder, cells, width, height, tiles, textures):
    tile_offset = 0x28 + 2 * len(cells)
    hmp = struct.pack(">6f2H2I2H", 0, 0, 0, 0.5, 1, 0.5, len(tiles), len(textures), tile_offset, 0, width, height)
    hmp += struct.pack(f">{len(cells)}H", *cells)
    for t in tiles:
        hmp += struct.pack(">H", t) + bytes(28)
    (folder / "lv_t").mkdir()
    (folder / "lv_t" / "hmp").write_bytes(hmp)
    (folder / "lv_t_TEX").write_bytes(b"".join(struct.pack(">2H", t, 0) for t in textures))


class GroundLayoutTest(unittest.TestCase):
    def make(self, *args):
        with tempfile.TemporaryDirectory() as d:
            level(pathlib.Path(d), *args)
            return load().ground_sheet(d, "t")

    def test_rows_run_from_the_top_of_the_picture(self):
        sheet = self.make([0, 1, 1, 0, 0, 0], 2, 3, [1, 0], [7, 905])
        a, b = "data/level/tex/0905.png", "data/level/tex/0007.png"
        self.assertEqual(sheet, {"overlap": 1, "wrap_x": False, "grid": [[a, a], [b, a], [a, b]]})

    def test_flag_bits_of_a_cell_are_ignored(self):
        self.assertEqual(self.make([0x8001], 1, 1, [0, 1], [3, 4])["grid"], [["data/level/tex/0004.png"]])

    def test_a_tile_without_a_texture_is_a_gap(self):
        self.assertEqual(self.make([0, 1], 2, 1, [0, 1], [3, 0xFFFF])["grid"], [["data/level/tex/0003.png", None]])


if __name__ == "__main__":
    unittest.main()
