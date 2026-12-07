#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Tests of tools/companion_zip.py, on small repositories the tests make (roadmap 3.0.0)."""
import hashlib
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import time
import unittest
import zipfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import companion_zip  # noqa: E402

TEMPLATE = "# Companion {{VERSION}}\n\nCommit {{COMMIT}} of {{DATE}}: {{FILES}} files, " \
           "{{EXERCISES}} exercises. `unzip {{TOP}}.zip`\n"
GIT_ENV = {"GIT_AUTHOR_NAME": "test", "GIT_AUTHOR_EMAIL": "test@example.invalid",
           "GIT_COMMITTER_NAME": "test", "GIT_COMMITTER_EMAIL": "test@example.invalid",
           "GIT_AUTHOR_DATE": "2026-11-29T12:00:01Z", "GIT_COMMITTER_DATE": "2026-11-29T12:00:01Z",
           "GIT_CONFIG_GLOBAL": os.devnull, "GIT_CONFIG_NOSYSTEM": "1"}


def git(repo, *args):
    env = dict(os.environ, **GIT_ENV)
    return subprocess.run(["git", "-C", str(repo), *args], check=True, capture_output=True,
                          text=True, env=env).stdout


def make_repo(root, include="", template=TEMPLATE, version="3.0.0"):
    """A repository with the shape of the book's: code, exercises, book/ and measurements/."""
    repo = pathlib.Path(root)
    files = {
        "VERSION": version + "\n",
        "CMakeLists.txt": "cmake_minimum_required(VERSION 3.28)\n",
        "CMakePresets.json": "{}\n",
        "minidaq/src/a.cpp": "int a() { return 1; }\n",
        "exercises/ch02/e1_first/README.md": "first\n",
        "exercises/ch02/e1_first/starter/x.cpp": "// TODO\n",
        "exercises/ch02/e2_second/tests/data.bin": "\x00\x01\x02",
        "book/src/ch01.md": "# Chapter 1\n",
        "measurements/ch11/budget.json": "{\"rate\": 1}\n",
        "measurements/ch11/raw.txt": "raw\n",
        "tools/run.sh": "#!/bin/sh\necho run\n",
        "tools/companion/COMPANION.md": template,
        "tools/companion/include.txt": "# kept\n" + include,
        "LICENSE": "MIT\n",
        "HANDOFF.md": "# Handoff\n",
    }
    for name, text in files.items():
        path = repo / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(text.encode("latin-1"))
    (repo / "tools/run.sh").chmod(0o755)
    (repo / "minidaq/LICENSE").symlink_to("../LICENSE")
    git(repo, "init", "-q", "-b", "main")
    git(repo, "add", "-A")
    git(repo, "commit", "-q", "-m", "first")
    return repo


def sha256(path):
    return hashlib.sha256(pathlib.Path(path).read_bytes()).hexdigest()


class CompanionZip(unittest.TestCase):
    def setUp(self):
        self.tmp = pathlib.Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.tmp)
        self.repo = make_repo(self.tmp / "repo", include="measurements/ch11/budget.json\n")

    def build(self, repo=None, out="out", ref="HEAD"):
        return companion_zip.make(repo or self.repo, ref, self.tmp / out)[0]

    def names(self, path):
        with zipfile.ZipFile(path) as archive:
            return [i.filename for i in archive.infolist()]

    def test_same_commit_gives_same_bytes(self):
        # REQ: SRS-BLD-006
        first = self.build(out="a")
        # Another clone, in another directory, another umask, a second later, the same bytes.
        clone = self.tmp / "elsewhere" / "clone"
        subprocess.run(["git", "clone", "-q", str(self.repo), str(clone)], check=True)
        old = os.umask(0o077)
        try:
            time.sleep(1.1)
            second = self.build(repo=clone, out="b")
        finally:
            os.umask(old)
        self.assertEqual(first.name, "detector-to-diagnosis-companion-3.0.0.zip")
        self.assertEqual(sha256(first), sha256(second))

    def test_entries_sorted_with_one_time_and_fixed_modes(self):
        # REQ: SRS-BLD-006
        path = self.build()
        with zipfile.ZipFile(path) as archive:
            items = archive.infolist()
        names = [i.filename for i in items]
        self.assertEqual(names, sorted(names))
        self.assertEqual({i.date_time for i in items}, {(2026, 11, 29, 12, 0, 0)})
        modes = {i.filename.split("/", 1)[1]: i.external_attr >> 16 for i in items}
        self.assertEqual(modes["tools/run.sh"], 0o100755)
        self.assertEqual(modes["minidaq/src/a.cpp"], 0o100644)
        self.assertEqual(modes["minidaq/"], 0o040755)
        self.assertTrue(all(not i.extra for i in items))

    def test_book_and_measurements_left_out_unless_named(self):
        # REQ: SRS-BLD-006
        names = self.names(self.build())
        top = "detector-to-diagnosis-companion-3.0.0/"
        self.assertIn(top + "measurements/ch11/budget.json", names)
        self.assertNotIn(top + "measurements/ch11/raw.txt", names)
        self.assertFalse([n for n in names if n.startswith(top + "book/")])
        self.assertNotIn(top + "HANDOFF.md", names)  # CR-0056
        self.assertFalse([n for n in names if "/.git" in n])
        self.assertIn(top + "exercises/ch02/e2_second/tests/data.bin", names)
        self.assertTrue(all(n.startswith(top) for n in names))

    def test_only_committed_files(self):
        # REQ: SRS-BLD-006
        (self.repo / "minidaq/src/untracked.cpp").write_text("int b();\n")
        (self.repo / "minidaq/src/a.cpp").write_text("int a() { return 2; }\n")
        path = self.build()
        with zipfile.ZipFile(path) as archive:
            top = "detector-to-diagnosis-companion-3.0.0/"
            self.assertNotIn(top + "minidaq/src/untracked.cpp", archive.namelist())
            self.assertEqual(archive.read(top + "minidaq/src/a.cpp"), b"int a() { return 1; }\n")

    def test_symbolic_link_stored_as_its_file(self):
        # REQ: SRS-BLD-006
        path = self.build()
        with zipfile.ZipFile(path) as archive:
            item = archive.getinfo("detector-to-diagnosis-companion-3.0.0/minidaq/LICENSE")
            self.assertEqual(item.external_attr >> 16, 0o100644)
            self.assertEqual(archive.read(item), b"MIT\n")

    def test_readme_filled_in(self):
        # REQ: SRS-BLD-006
        path = self.build()
        commit = git(self.repo, "rev-parse", "HEAD").strip()
        with zipfile.ZipFile(path) as archive:
            text = archive.read("detector-to-diagnosis-companion-3.0.0/COMPANION.md").decode()
        self.assertIn("# Companion 3.0.0", text)
        self.assertIn(f"Commit {commit} of 2026-11-29", text)
        self.assertIn("2 exercises", text)
        self.assertIn("unzip detector-to-diagnosis-companion-3.0.0.zip", text)
        self.assertNotIn("{{", text)

    def test_a_tag_and_its_commit_give_the_same_zip(self):
        # REQ: SRS-BLD-006
        git(self.repo, "tag", "-a", "-m", "release", "book-v3.0.0")
        self.assertEqual(sha256(self.build(out="a", ref="book-v3.0.0")),
                         sha256(self.build(out="b", ref="HEAD")))

    def test_refusals(self):
        # REQ: SRS-BLD-006
        repo = make_repo(self.tmp / "unused", include="measurements/none/*\n")
        with self.assertRaisesRegex(companion_zip.Error, "match no excluded file"):
            companion_zip.make(repo, "HEAD", self.tmp / "x")
        repo = make_repo(self.tmp / "placeholder", template="{{VERSION}} {{AUTHOR}}\n")
        with self.assertRaisesRegex(companion_zip.Error, "unknown placeholders"):
            companion_zip.make(repo, "HEAD", self.tmp / "y")
        repo = make_repo(self.tmp / "version", version="three")
        with self.assertRaisesRegex(companion_zip.Error, "not a version"):
            companion_zip.make(repo, "HEAD", self.tmp / "z")
        with self.assertRaises(companion_zip.Error):
            companion_zip.make(self.repo, "no-such-ref", self.tmp / "w")
        self.assertFalse((self.tmp / "x").exists() and any((self.tmp / "x").iterdir()))

    def test_verify_accepts_what_make_writes(self):
        # REQ: SRS-BLD-006
        self.assertEqual(companion_zip.verify(self.build()), [])

    def test_verify_finds_each_defect(self):
        # REQ: SRS-BLD-006
        good = self.build()
        top = "detector-to-diagnosis-companion-3.0.0/"
        with zipfile.ZipFile(good) as archive:
            items = [(i, archive.read(i)) for i in archive.infolist()]

        def rewrite(name, change):
            path = self.tmp / "bad" / name / good.name
            path.parent.mkdir(parents=True)
            with zipfile.ZipFile(path, "w") as out:
                for item, data in change(list(items)):
                    out.writestr(item, data)
            return companion_zip.verify(path)

        def with_entry(name, data=b"x", mode=0o100644):
            def change(entries):
                item = companion_zip.info(top + name, mode, entries[0][0].date_time)
                return sorted(entries + [(item, data)], key=lambda e: e[0].filename)
            return change

        def mode_of(name, mode):
            def change(entries):
                for item, _ in entries:
                    if item.filename == top + name:
                        item.external_attr = mode << 16
                return entries
            return change

        cases = {
            "unsorted": (lambda e: list(reversed(e)), "not sorted"),
            "book": (with_entry("book/src/ch02.md"), "excluded"),
            "handoff": (with_entry("HANDOFF.md"), "excluded"),
            "git": (with_entry(".git/config"), "a git directory"),
            "mode": (mode_of("minidaq/src/a.cpp", 0o100666), "not 0644 or 0755"),
            "no-readme": (lambda e: [x for x in e if not x[0].filename.endswith("COMPANION.md")],
                          "no COMPANION.md"),
            "time": (lambda e: e[:-1] + [(zipfile.ZipInfo(e[-1][0].filename,
                                                          (2020, 1, 1, 0, 0, 0)), e[-1][1])],
                     "different times"),
        }
        for name, (change, expected) in cases.items():
            with self.subTest(name):
                problems = rewrite(name, change)
                self.assertTrue(any(expected in p for p in problems), problems)
        self.assertTrue(companion_zip.verify(self.tmp / "other.zip")[0].endswith(
            "not named detector-to-diagnosis-companion-VERSION.zip"))

    def test_command_line(self):
        # REQ: SRS-BLD-006
        tool = pathlib.Path(companion_zip.__file__)
        out = subprocess.run([sys.executable, "-B", str(tool), "make", str(self.repo), "HEAD",
                              str(self.tmp / "cli")], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stderr)
        path = self.tmp / "cli" / "detector-to-diagnosis-companion-3.0.0.zip"
        self.assertIn(f"{sha256(path)}  {path.name}", out.stdout)
        check = subprocess.run([sys.executable, "-B", str(tool), "verify", str(path)],
                               capture_output=True, text=True)
        self.assertEqual(check.returncode, 0, check.stdout)
        listing = subprocess.run([sys.executable, "-B", str(tool), "contents", str(self.repo),
                                  "HEAD"], capture_output=True, text=True, check=True).stdout
        self.assertIn("measurements/ch11/budget.json", listing.splitlines())
        self.assertNotIn("book/src/ch01.md", listing.splitlines())
        bad = subprocess.run([sys.executable, "-B", str(tool), "make", str(self.tmp / "none"),
                              "HEAD", str(self.tmp / "cli2")], capture_output=True, text=True)
        self.assertEqual(bad.returncode, 2)


class ThisRepository(unittest.TestCase):
    """The repository's own include list and template, when the tests run in a clone."""

    root = pathlib.Path(__file__).resolve().parent.parent

    def test_include_list_and_template(self):
        if not (self.root / ".git").exists():
            self.skipTest("not a git clone (the companion zip itself): nothing to list")
        try:
            git(self.root, "rev-parse", "HEAD")
        except subprocess.CalledProcessError:
            self.skipTest("no commit to read")
        entries = companion_zip.tree(self.root, "HEAD")
        if companion_zip.INCLUDE not in entries:
            self.skipTest("the include list is not committed yet")
        paths, unused = companion_zip.selected(
            entries, companion_zip.include_patterns(self.root, entries))
        self.assertEqual(unused, [])
        self.assertIn("exercises/CMakeLists.txt", paths)
        self.assertFalse([p for p in paths if p.startswith("book/")])
        text = (self.root / companion_zip.TEMPLATE).read_text()
        for word in ("{{VERSION}}", "{{COMMIT}}", "{{TOP}}", "-LE repository", "MINIDAQ_BUILD_STARTERS"):
            self.assertIn(word, text)


if __name__ == "__main__":
    unittest.main()
