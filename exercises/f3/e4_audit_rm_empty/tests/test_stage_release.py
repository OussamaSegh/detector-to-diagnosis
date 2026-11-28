"""Acceptance tests of Exercise F3.4: a release script that must not delete the wrong files.

Every test runs the script in a scratch directory of its own, with the manifest there, so that
even the recorded change can only delete files inside that directory."""
import os
import pathlib
import subprocess
import tarfile
import tempfile
import unittest

VARIANT = pathlib.Path(os.environ.get("PYTHONPATH", str(pathlib.Path(__file__).parent.parent / "solution")).split(os.pathsep)[0])
SCRIPT = VARIANT / "stage_release.sh"


class StageRelease(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = pathlib.Path(self.tmp.name) / "release"
        self.dir.mkdir()
        for name, text in {"minidaq_server": "binary", "README.md": "read me", "keep.txt": "precious"}.items():
            (self.dir / name).write_text(text)
        (self.dir / "files.txt").write_text("minidaq_server\nREADME.md\n")

    def tearDown(self):
        self.tmp.cleanup()

    def run_script(self, **env):
        e = {k: v for k, v in os.environ.items() if k not in ("STAGE", "MANIFEST")}
        e.update(env)
        return subprocess.run(["bash", str(SCRIPT)], cwd=self.dir, env=e, capture_output=True,
                              text=True, timeout=30)

    def packed(self):
        with tarfile.open(self.dir / "release.tar.gz") as t:
            return sorted(n.removeprefix("./") for n in t.getnames() if n not in (".", "./"))

    def test_packs_the_manifest(self):
        r = self.run_script(STAGE="stage", MANIFEST=str(self.dir / "files.txt"))
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(self.packed(), ["README.md", "minidaq_server"])

    def test_cleans_what_an_earlier_run_left(self):
        (self.dir / "stage").mkdir()
        (self.dir / "stage" / "old-binary").write_text("old")
        (self.dir / "stage" / ".hidden-old").write_text("old")
        r = self.run_script(STAGE="stage", MANIFEST=str(self.dir / "files.txt"))
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(self.packed(), ["README.md", "minidaq_server"])

    def test_empty_stage_deletes_nothing(self):
        r = self.run_script(STAGE="", MANIFEST=str(self.dir / "files.txt"))
        self.assertNotEqual(r.returncode, 0, "an empty STAGE must stop the script")
        self.assertTrue((self.dir / "keep.txt").exists(), "rm -rf ./$STAGE/* removed the release directory's files")

    def test_unset_stage_deletes_nothing(self):
        r = self.run_script(MANIFEST=str(self.dir / "files.txt"))
        self.assertNotEqual(r.returncode, 0)
        self.assertTrue((self.dir / "keep.txt").exists())

    def test_stage_that_climbs_out_is_refused(self):
        r = self.run_script(STAGE="..", MANIFEST=str(self.dir / "files.txt"))
        self.assertNotEqual(r.returncode, 0)
        self.assertTrue((self.dir / "keep.txt").exists())

    def test_names_with_spaces(self):
        (self.dir / "user guide.pdf").write_text("guide")
        (self.dir / "files.txt").write_text("minidaq_server\nuser guide.pdf\n")
        r = self.run_script(STAGE="stage", MANIFEST=str(self.dir / "files.txt"))
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(self.packed(), ["minidaq_server", "user guide.pdf"])

    def test_missing_file_fails_the_release(self):
        (self.dir / "files.txt").write_text("minidaq_server\nmissing.bin\n")
        r = self.run_script(STAGE="stage", MANIFEST=str(self.dir / "files.txt"))
        self.assertNotEqual(r.returncode, 0, "a release with a missing file must not be packed")


if __name__ == "__main__":
    unittest.main()
