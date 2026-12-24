import pathlib
import subprocess
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True

HERE = pathlib.Path(__file__).resolve().parent
TOOL = HERE / "perf_report.py"

STAGES = "game interpret texture gl_submit audio bottom present_wait swap".split()
COUNTERS = "draws vertices tex_decodes tex_uploads tmem_hashes gl_calls program_changes thread_switches tile_discards shader_links bottom_rebuilds".split()


def line(tag, frames, stages, gpu, counters):
    parts = [f"{tag}: frames={frames}"]
    parts += [f"{name}={stages.get(name, 0.0):.3f}" for name in STAGES]
    parts.append(f"gpu={gpu}")
    parts += [f"{name}={counters.get(name, 0.0):.1f}" for name in COUNTERS]
    return " ".join(parts) + "\n"


class PerfReport(unittest.TestCase):
    def setUp(self):
        self.dir = pathlib.Path(tempfile.mkdtemp(prefix="perf_report_"))

    def log(self, name, text):
        path = self.dir / name
        path.write_text(text)
        return path

    def run_tool(self, *args):
        return subprocess.run([sys.executable, "-B", str(TOOL), *map(str, args)], capture_output=True, text=True)

    def test_table_uses_last_window_and_summary(self):
        title = self.log("title.log", "rs64: noise\n"
                         + line("perf", 60, {"game": 9.0}, "-", {"draws": 1.0})
                         + "milestone: title_screen\n"
                         + line("perf", 60, {"game": 2.5, "gl_submit": 1.25, "texture": 0.5}, "0.400",
                                {"draws": 88.0, "gl_calls": 2420.1})
                         + line("perf-summary", 1500, {"game": 1.766}, "0.556", {"draws": 137.3}))
        demo = self.log("demo.log", line("perf", 60, {"interpret": 3.0}, "-", {"tex_decodes": 12.0}))
        run = self.run_tool(f"title={title}", f"demo={demo}")
        self.assertEqual(run.returncode, 0, run.stderr)
        out = run.stdout
        self.assertIn("| Stage (ms per frame) | title | demo |", out)
        self.assertIn("| game | 2.500 | 0.000 |", out)
        self.assertIn("| gl_submit | 1.250 | 0.000 |", out)
        self.assertIn("| interpret | 0.000 | 3.000 |", out)
        self.assertIn("| gpu | 0.400 | - |", out)
        self.assertIn("| Counter (per frame) | title | demo |", out)
        self.assertIn("| gl_calls | 2420.1 | 0.0 |", out)
        self.assertIn("| tex_decodes | 0.0 | 12.0 |", out)
        self.assertIn("| Whole run (ms per frame) | title | demo |", out)
        self.assertIn("| frames | 1500 | - |", out)
        self.assertIn("| game | 1.766 | - |", out)
        self.assertIn("title: gl_submit 1.250, texture 0.500, interpret 0.000", out)

    def test_ranking_leaves_out_game(self):
        log = self.log("a.log", line("perf", 60, {"game": 9.0, "audio": 2.0, "bottom": 3.0}, "-", {}))
        run = self.run_tool(f"a={log}")
        self.assertEqual(run.returncode, 0, run.stderr)
        self.assertIn("a: bottom 3.000, audio 2.000, interpret 0.000", run.stdout)

    def test_log_without_perf_lines_fails(self):
        log = self.log("empty.log", "rs64: nothing here\n")
        run = self.run_tool(f"x={log}")
        self.assertNotEqual(run.returncode, 0)
        self.assertIn("no perf lines", run.stderr)

    def test_argument_needs_a_label(self):
        log = self.log("a.log", line("perf", 60, {}, "-", {}))
        run = self.run_tool(log)
        self.assertNotEqual(run.returncode, 0)
        self.assertIn("label=log", run.stderr)


if __name__ == "__main__":
    unittest.main()
