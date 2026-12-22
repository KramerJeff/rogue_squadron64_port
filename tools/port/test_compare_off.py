import os
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "compare_off.py")

FAKE = """#!{python} -B
import os, sys
sys.path.insert(0, {here!r})
from test_compare_png import solid, write_png
args = sys.argv[1:]
value = lambda name: args[args.index(name) + 1]
assert value("--render-size") == "640x480" and "DISPLAY" not in os.environ
assert open(os.path.join(value("--save-dir"), "settings.ini")).read() == "widescreen=off\\n"
kind = {kind!r}
take = int(value("--screenshot").rsplit("_", 1)[1].split(".")[0])
if kind == "no-screen" and "--screen" in args:
    print("usage: rs64 --rom <file>", file=sys.stderr)
    sys.exit(1)
shade = 100
if "credits" in args:
    shade = {{"changed": 101, "varies": 100 + take % 2, "once": 100 + (take == 2), "odd": 150 + take % 2,
             "partly": 100 + 7 * (take == 3)}}.get(kind, 100)
if kind != "silent":
    print("gfx: widescreen words", 3 if kind == "words" else 0, file=sys.stderr)
write_png(value("--screenshot"), 4, 4, solid(4, 4, (shade, 0, 0, 255)))
"""


class CompareOff(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)

    def fake(self, kind, name):
        path = os.path.join(self.dir.name, name)
        with open(path, "w") as f:
            f.write(FAKE.format(python=sys.executable, here=HERE, kind=kind))
        os.chmod(path, 0o755)
        return path

    def compare(self, old, new, *args):
        return subprocess.run([sys.executable, "-B", TOOL, self.fake(old, "old"), self.fake(new, "new"), "rom", "--work",
                               os.path.join(self.dir.name, "work"), "--screens", "credits,title", *args],
                              capture_output=True, text=True, env={**os.environ, "DISPLAY": ":0"})

    def verdict(self, old, new, code, text):
        out = self.compare(old, new)
        self.assertEqual(out.returncode, code, out.stdout + out.stderr)
        self.assertIn(text, out.stdout)
        return out.stdout

    def test_equal_binaries_pass(self):
        self.assertIn("title: same", self.verdict("same", "same", 0, "credits: same"))

    def test_a_small_change_fails_and_names_the_screen(self):
        self.assertIn("title: same", self.verdict("same", "changed", 1, "credits: DIFFERS"))

    def test_a_screen_that_varies_the_same_way_in_both_passes(self):
        self.verdict("varies", "varies", 0, "credits: varies, but all 4 new pictures are among the 2 of the old build in 8 runs")

    def test_a_changed_screen_fails_though_the_old_build_varies(self):
        self.verdict("varies", "odd", 1, "credits: DIFFERS")

    def test_a_changed_screen_fails_though_the_old_build_varied_once(self):
        self.verdict("once", "odd", 1, "credits: DIFFERS")

    def test_a_new_build_that_sometimes_shows_something_else_fails(self):
        self.verdict("varies", "partly", 1, "credits: DIFFERS: 1 of 4 new pictures")

    def test_a_failed_capture_fails_and_says_why(self):
        self.verdict("no-screen", "same", 1, "credits: NO PICTURE from old: exit 1: usage: rs64 --rom <file>")

    def test_widescreen_words_at_off_fail(self):
        self.verdict("same", "words", 1, "3 widescreen words")

    def test_a_new_build_without_a_word_count_fails(self):
        self.verdict("same", "silent", 1, "credits: NO WORD COUNT")

    def test_an_old_build_without_a_word_count_is_fine(self):
        self.verdict("silent", "same", 0, "credits: same")

    def test_an_unknown_screen_is_refused(self):
        self.assertEqual(self.compare("same", "same", "--screens", "nowhere").returncode, 2)


if __name__ == "__main__":
    unittest.main()
