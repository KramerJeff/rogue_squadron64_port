import pathlib
import subprocess
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True

HERE = pathlib.Path(__file__).resolve().parent
TOOL = HERE / "performance_table.py"

HEAD = "rs64-performance-log 1\nstart 2026-12-25 14:00:00\ncolumns time_ms frame_us game_us core_game gpu_us draws\n"
BASE = "s resolution=full anti_aliasing=4x supersampling=off frame_rate=60 performance_log=on\n"
SUPER = "s resolution=full anti_aliasing=4x supersampling=on frame_rate=60 performance_log=on\n"
FLYING = "v level=3 activity=flying\n"


def frames(start, count, frame_us=16000, game=2000, core=7, gpu=5000, draws=400):
    step = frame_us / 1000
    return "".join(f"f {int(start + i * step)} {frame_us} {game} {core} {gpu} {draws}\n" for i in range(count))


class PerformanceTable(unittest.TestCase):
    def setUp(self):
        self.dir = pathlib.Path(tempfile.mkdtemp(prefix="performance_table_"))

    def run_tool(self, text, *args):
        log = self.dir / "performance.log"
        log.write_text(text)
        return subprocess.run([sys.executable, "-B", str(TOOL), *args, str(log)], capture_output=True, text=True)

    def rows(self, run):
        self.assertEqual(run.returncode, 0, run.stderr)
        out = {}
        for line in run.stdout.splitlines():
            if line.startswith("| "):
                cells = [c.strip() for c in line.strip("|").split("|")]
                out[cells[0]] = cells[1:]
        return out

    def test_one_column_for_each_settings_change(self):
        run = self.run_tool(HEAD + BASE + FLYING + "b -900 4000 0\n" + frames(0, 1000)
                            + SUPER + "b -1500 4000 0\n" + frames(16000, 500, 20000, gpu=11000))
        rows = self.rows(run)
        self.assertEqual(rows["Part"], ["level 3, supersampling off", "level 3, supersampling on"])
        self.assertEqual(rows["Frames per second"], ["62.5", "50.0"])
        self.assertEqual(rows["Seconds under 59 fps"], ["0 of 15", "10 of 10"])
        self.assertEqual(rows["Graphics chip ms, middle"], ["5.0", "11.0"])
        self.assertEqual(rows["Power W"], ["3.6", "6.0"])
        self.assertEqual(rows["Draws"], ["400", "400"])

    def test_only_flying_counts_unless_asked(self):
        text = HEAD + BASE + "v level=3 activity=cutscene\n" + frames(0, 600, 33000) + FLYING + frames(20000, 600)
        rows = self.rows(self.run_tool(text))
        self.assertEqual(rows["Part"], ["level 3"])
        self.assertEqual(rows["Seconds"], ["9.6"])
        rows = self.rows(self.run_tool(text, "--activity", "cutscene"))
        self.assertEqual(rows["Frames per second"], ["30.3"])

    def test_the_same_part_adds_up_across_a_pause(self):
        text = (HEAD + BASE + FLYING + frames(0, 600) + "v level=3 activity=paused\n" + frames(9600, 100)
                + FLYING + frames(11200, 600))
        self.assertEqual(self.rows(self.run_tool(text))["Seconds"], ["19.2"])

    def test_plugged_in_power_is_left_out(self):
        text = HEAD + BASE + FLYING + "b 2000 4000 1\n" + frames(0, 600)
        self.assertEqual(self.rows(self.run_tool(text))["Power W"], ["-"])

    def test_device_numbers_have_rows_of_their_own(self):
        head = HEAD + "device_columns gpu_load gpu_mhz gpu_max_mhz cpu_mhz cpu_max_mhz temp_tenths app_mb used_mb total_mb battery_percent gpu_mb\n"
        text = (head + BASE + FLYING + "d 20 401 680 1700 2803 734 800 5120 15360 80 296\n"
                + "d 40 680 680 1700 2803 941 810 5120 15360 80 301\n" + "d - - - - - - - - - - -\n" + frames(0, 600))
        rows = self.rows(self.run_tool(text))
        self.assertEqual(rows["Graphics chip load %"], ["30"])
        self.assertEqual(rows["Hottest processor C"], ["94.1"])
        self.assertEqual(rows["Most memory MB"], ["810"])
        self.assertEqual(rows["Most graphics memory MB"], ["301"])

    def test_an_older_log_has_no_device_rows(self):
        rows = self.rows(self.run_tool(HEAD + BASE + FLYING + frames(0, 600)))
        self.assertNotIn("Hottest processor C", rows)

    def test_missing_values_are_dashes(self):
        text = HEAD + BASE + FLYING + frames(0, 600, gpu="-", core="-")
        rows = self.rows(self.run_tool(text))
        self.assertEqual(rows["Graphics chip ms, middle"], ["-"])
        self.assertEqual(rows["Game ms"], ["2.0"])

    def test_gaps_while_the_app_was_away_do_not_count(self):
        text = HEAD + BASE + FLYING + frames(0, 600) + "f 99999 90000000 1 7 5000 400\n"
        rows = self.rows(self.run_tool(text))
        self.assertEqual(rows["Worst frame ms"], ["16.0"])

    def test_cores_show_the_time_on_slow_ones(self):
        text = HEAD + BASE + FLYING + frames(0, 300, core=1) + frames(4800, 300, core=7)
        self.assertEqual(self.rows(self.run_tool(text))["Game on slow cores"], ["50%"])

    def test_a_line_cut_short_is_skipped(self):
        text = HEAD + BASE + FLYING + frames(0, 600) + "f 9600 160"
        self.assertEqual(self.rows(self.run_tool(text))["Seconds"], ["9.6"])

    def test_short_parts_are_named_not_shown(self):
        text = HEAD + BASE + FLYING + frames(0, 600) + "v level=5 activity=flying\n" + frames(9600, 20)
        run = self.run_tool(text)
        self.assertEqual(self.rows(run)["Part"], ["level 3"])
        self.assertIn("left out: level 5", run.stdout)

    def test_another_file_is_refused(self):
        run = self.run_tool("rs64: noise\n")
        self.assertNotEqual(run.returncode, 0)
        self.assertIn("not a performance log", run.stderr)

    def test_a_log_with_no_flying_says_so(self):
        run = self.run_tool(HEAD + BASE)
        self.assertNotEqual(run.returncode, 0)
        self.assertIn("nothing", run.stderr)


if __name__ == "__main__":
    unittest.main()
