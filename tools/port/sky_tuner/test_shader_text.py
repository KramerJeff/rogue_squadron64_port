import json
import re
import unittest
from pathlib import Path

import shader_text

HERE = Path(__file__).resolve().parent


class ShaderText(unittest.TestCase):
    def test_the_page_gets_every_part_of_the_games_sky(self):
        text = shader_text.page_shader()
        for name in ("sk_density", "sky_clouds", "sky_wisps", "sky_plane", "sky_paint", "sky_colour"):
            self.assertRegex(text, r"\n?(float|vec2|vec3|vec4) %s\(" % name)
        self.assertNotIn('"', text)
        self.assertNotIn("\\n", text)

    def test_every_setting_the_sky_uses_has_a_slider_or_a_measured_value(self):
        used = set(re.findall(r"\bP_([A-Z_]+)\b", shader_text.page_shader()))
        sliders = {p["id"] for p in json.loads((HERE / "params.json").read_text()) if "id" in p}
        self.assertEqual(used - sliders, {"HAZE", "HORIZON"})
        self.assertEqual(sliders - used, set())

    def test_a_missing_part_is_named(self):
        with self.assertRaisesRegex(SystemExit, "nothing_here"):
            shader_text.strings("nothing_here")


if __name__ == "__main__":
    unittest.main()
