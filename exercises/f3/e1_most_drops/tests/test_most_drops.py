"""Acceptance tests of Exercise F3.1: the run with the most dropped blocks."""
import os
import pathlib
import subprocess
import tempfile
import unittest

VARIANT = pathlib.Path(os.environ.get("PYTHONPATH", str(pathlib.Path(__file__).parent.parent / "solution")).split(os.pathsep)[0])
SCRIPT = VARIANT / "most_drops.sh"


def run(*args):
    return subprocess.run(["bash", str(SCRIPT), *map(str, args)], capture_output=True, text=True, timeout=30)


class MostDrops(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = pathlib.Path(self.tmp.name)

    def tearDown(self):
        self.tmp.cleanup()

    def write(self, rel, text):
        p = self.dir / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text)

    def test_finds_the_largest_in_subdirectories(self):
        self.write("2026-11-01/run-0001.summary", "run: 1\ndropped: 3\nblocks: 100\n")
        self.write("2026-11-02/run-0002.summary", "run: 2\ndropped: 12\nblocks: 90\n")
        self.write("2026-11-02/run-0003.summary", "run: 3\ndropped: 7\n")
        r = run(self.dir)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(r.stdout, "run-0002.summary 12\n")

    def test_compares_numbers_not_text(self):
        self.write("a.summary", "dropped: 9\n")
        self.write("b.summary", "dropped: 10\n")
        self.assertEqual(run(self.dir).stdout, "b.summary 10\n")

    def test_name_with_a_space(self):
        self.write("phantom run.summary", "dropped: 40\n")
        self.write("qc.summary", "dropped: 2\n")
        r = run(self.dir)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(r.stdout, "phantom run.summary 40\n")

    def test_skips_a_summary_without_the_line(self):
        self.write("broken.summary", "run: 9\n")
        self.write("ok.summary", "dropped: 0\n")
        self.assertEqual(run(self.dir).stdout, "ok.summary 0\n")

    def test_ignores_other_files(self):
        self.write("notes.txt", "dropped: 999\n")
        self.write("run.summary", "dropped: 1\n")
        self.assertEqual(run(self.dir).stdout, "run.summary 1\n")

    def test_directory_with_a_space(self):
        sub = self.dir / "night shift"
        self.write("night shift/r.summary", "dropped: 5\n")
        r = run(sub)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(r.stdout, "r.summary 5\n")

    def test_empty_directory_is_an_error(self):
        r = run(self.dir)
        self.assertEqual(r.returncode, 1)
        self.assertEqual(r.stdout, "")
        self.assertIn("no run summary", r.stderr)

    def test_usage_errors(self):
        self.assertEqual(run().returncode, 2)
        self.assertEqual(run(self.dir / "missing").returncode, 2)


if __name__ == "__main__":
    unittest.main()
