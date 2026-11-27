"""Acceptance tests of Exercise F3.2: a shared library built, linked, loaded and inspected."""
import shutil
import subprocess
import unittest

from exproject import PROJECT, build, configure, scratch


class SharedLibrary(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = scratch("calib")
        cls.conf = configure(PROJECT, cls.dir)
        cls.built = build(cls.dir) if cls.conf.returncode == 0 else cls.conf

    def test_builds(self):
        self.assertEqual(self.conf.returncode, 0, self.conf.output)
        self.assertEqual(self.built.returncode, 0, self.built.output)

    def test_runs_and_finds_the_library(self):
        self.assertEqual(self.built.returncode, 0, self.built.output)
        r = subprocess.run([str(self.dir / "calibrate")], capture_output=True, text=True, timeout=30)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(r.stdout, "511.0 keV\n")

    def test_is_a_shared_library_the_program_depends_on(self):
        self.assertEqual(self.built.returncode, 0, self.built.output)
        self.assertTrue((self.dir / "libcalib.so").exists())
        r = subprocess.run(["ldd", str(self.dir / "calibrate")], capture_output=True, text=True)
        self.assertRegex(r.stdout, r"libcalib\.so => \S*libcalib\.so")

    @unittest.skipUnless(shutil.which("nm"), "nm (binutils) is not installed")
    def test_exports_only_the_interface(self):
        self.assertEqual(self.built.returncode, 0, self.built.output)
        r = subprocess.run(["nm", "-DC", "--defined-only", str(self.dir / "libcalib.so")],
                           capture_output=True, text=True)
        self.assertIn("calib_energy(int)", r.stdout)
        self.assertNotIn("gain_for(int)", r.stdout, "an internal function is exported")


if __name__ == "__main__":
    unittest.main()
