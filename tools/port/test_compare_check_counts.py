import os
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "compare_check_counts.py")


def junit(cases):
    body = ""
    for name, out in cases:
        body += '<testcase name="%s" classname="%s" status="run"><system-out>%s</system-out></testcase>\n' % (
            name, name, out)
    return '<?xml version="1.0" encoding="UTF-8"?>\n<testsuite name="x" tests="%d">\n%s</testsuite>\n' % (
        len(cases), body)


class CompareCheckCounts(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()

    def tearDown(self):
        self.dir.cleanup()

    def write(self, name, text):
        path = os.path.join(self.dir.name, name)
        with open(path, "w") as f:
            f.write(text)
        return path

    def run_tool(self, *args):
        return subprocess.run([sys.executable, "-B", TOOL] + list(args), capture_output=True, text=True)

    def test_collect_sums_every_test_line_per_ctest_test(self):
        xml = self.write("a.xml", junit([
            ("test_a", "one: ok (3 checks)\nFAIL something\ntwo: FAILED (4 checks, 1 failed)\n"),
            ("test_b", "main: ok (1 checks)\nonly: ok (0 checks)\n"),
            ("test_c", "no counted lines here\n"),
        ]))
        r = self.run_tool("collect", xml)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(r.stdout, "test_a 7\ntest_b 1\n")

    def test_collect_refuses_truncated_output(self):
        xml = self.write("t.xml", junit([
            ("test_a", "one: ok (3 checks)\n...\nThe rest of the test output was removed since it exceeds the "
                       "threshold of 1024 bytes.\n"),
        ]))
        r = self.run_tool("collect", xml)
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("test_a", r.stderr)

    def test_compare_passes_when_nothing_falls(self):
        before = self.write("before.txt", "test_a 7\ntest_b 1\n")
        after = self.write("after.txt", "test_a 7\ntest_b 5\ntest_new 2\n")
        r = self.run_tool("compare", before, after)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("test_b 1 -> 5", r.stdout)
        self.assertIn("2 tests compared, 8 checks before, 12 after, 1 rose, 0 fell, 0 missing", r.stdout)

    def test_compare_fails_when_a_count_falls(self):
        before = self.write("before.txt", "test_a 7\ntest_b 1\n")
        after = self.write("after.txt", "test_a 6\ntest_b 1\n")
        r = self.run_tool("compare", before, after)
        self.assertEqual(r.returncode, 1)
        self.assertIn("FELL test_a 7 -> 6", r.stdout)

    def test_compare_fails_when_a_test_disappears(self):
        before = self.write("before.txt", "test_a 7\ntest_b 1\n")
        after = self.write("after.txt", "test_a 7\n")
        r = self.run_tool("compare", before, after)
        self.assertEqual(r.returncode, 1)
        self.assertIn("MISSING test_b", r.stdout)

    def test_compare_ignores_a_test_that_counted_nothing_before(self):
        before = self.write("before.txt", "test_a 7\ntest_skipped 0\n")
        after = self.write("after.txt", "test_a 7\n")
        r = self.run_tool("compare", before, after)
        self.assertEqual(r.returncode, 0, r.stdout)


if __name__ == "__main__":
    unittest.main()
