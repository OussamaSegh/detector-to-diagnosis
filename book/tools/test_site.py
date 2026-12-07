#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Tests of the download page (site.py) and of the front cover cut from a wrap (front_cover.py)."""
import hashlib
import importlib.util
import pathlib
import sys
import tempfile
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import front_cover  # noqa: E402

# book/tools/site.py, loaded by its path: the name `site` is the standard module's.
_spec = importlib.util.spec_from_file_location(
    "download_site", pathlib.Path(__file__).resolve().parent / "site.py")
download = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(download)


class DownloadPage(unittest.TestCase):
    def test_a_volume_file_is_labeled_with_its_volume(self):
        self.assertEqual(download.volume_of("detector-to-diagnosis-vol2-v3.0.0-cover.pdf"), 2)
        self.assertEqual(download.volume_of("detector-to-diagnosis-v3.0.0.pdf"), 0)
        self.assertEqual(download.volume_of("detector-to-diagnosis-solutions-v3.0.0-cover.jpg"), 0)
        label, _ = download.kind_of("detector-to-diagnosis-vol1-v3.0.0-interior.pdf")
        self.assertEqual(label, "Volume 1: Print interior (PDF)")
        label, _ = download.kind_of("detector-to-diagnosis-vol2-v3.0.0-cover.jpg")
        self.assertEqual(label, "Volume 2: Front cover (JPEG)")
        self.assertEqual(download.kind_of("detector-to-diagnosis-v3.0.0.pdf")[0], "PDF")

    def test_the_volumes_have_their_own_heading_in_volume_order(self):
        names = ["detector-to-diagnosis-v3.0.0.epub", "detector-to-diagnosis-vol2-v3.0.0-cover.jpg",
                 "detector-to-diagnosis-vol1-v3.0.0-cover.pdf",
                 "detector-to-diagnosis-vol1-v3.0.0-cover.jpg",
                 "detector-to-diagnosis-solutions-v3.0.0.pdf"]
        with tempfile.TemporaryDirectory() as tmp:
            src = pathlib.Path(tmp) / "src"
            src.mkdir()
            files = []
            for n in names:
                (src / n).write_bytes(n.encode())
                files.append(str(src / n))
            out = pathlib.Path(tmp) / "site"
            download.main(["site.py", str(out), "3.0.0", *files])
            page = (out / "index.html").read_text()
        heads = [h for h in ("The book</h2>", "The book in print, by volume</h2>",
                             "The solutions manual</h2>")]
        self.assertEqual(sorted(heads, key=page.index), heads)
        order = [page.index(f'href="{n}"') for n in (names[3], names[2], names[1])]
        self.assertEqual(order, sorted(order), "volume 1's front, its wrap, then volume 2")

    def test_the_hardcover_has_its_own_heading_and_words(self):
        names = ["detector-to-diagnosis-vol1-v3.0.0-cover.pdf",
                 "detector-to-diagnosis-hardcover-vol3-v3.0.0-cover.pdf",
                 "detector-to-diagnosis-hardcover-vol1-v3.0.0-interior.pdf",
                 "detector-to-diagnosis-solutions-hardcover-v3.0.0-cover.pdf",
                 "detector-to-diagnosis-solutions-v3.0.0.pdf"]
        label, what = download.kind_of(names[1])
        self.assertEqual(label, "Volume 3: Hardcover case wrap (PDF)")
        self.assertIn("0.591", what)
        self.assertEqual(download.kind_of(names[3])[0], "Solutions manual: Hardcover case wrap (PDF)")
        with tempfile.TemporaryDirectory() as tmp:
            src = pathlib.Path(tmp) / "src"
            src.mkdir()
            files = []
            for n in names:
                (src / n).write_bytes(n.encode())
                files.append(str(src / n))
            out = pathlib.Path(tmp) / "site"
            download.main(["site.py", str(out), "3.0.0", *files])
            page = (out / "index.html").read_text()
        heads = ["The book in print, by volume</h2>", "The hardcover, 8.25 x 11 inches, by volume</h2>",
                 "The solutions manual</h2>"]
        self.assertEqual(sorted(heads, key=page.index), heads)
        order = [page.index(f'href="{n}"') for n in (names[2], names[1], names[3])]
        self.assertEqual(order, sorted(order), "volume 1, volume 3, then the solutions hardcover")
        self.assertLess(page.index(heads[1]), order[0])
        self.assertLess(order[2], page.index(heads[2]))

    def test_the_code_zip_has_its_own_heading_after_the_book(self):
        # The companion zip (tools/companion_zip.py) is listed under the code's heading, between
        # the book and the print volumes, with its size and SHA-256 like every other file.
        names = ["detector-to-diagnosis-v3.0.0.epub", "detector-to-diagnosis-companion-3.0.0.zip",
                 "detector-to-diagnosis-vol1-v3.0.0-cover.pdf",
                 "detector-to-diagnosis-solutions-v3.0.0.pdf"]
        self.assertEqual(download.kind_of(names[1])[0], "MiniDAQ and the exercises (ZIP)")
        with tempfile.TemporaryDirectory() as tmp:
            src = pathlib.Path(tmp) / "src"
            src.mkdir()
            files = []
            for n in names:
                (src / n).write_bytes(n.encode())
                files.append(str(src / n))
            out = pathlib.Path(tmp) / "site"
            download.main(["site.py", str(out), "3.0.0", *files])
            page = (out / "index.html").read_text()
            self.assertTrue((out / names[1]).is_file())
        heads = ["The book</h2>", "The code: MiniDAQ and the exercises</h2>",
                 "The book in print, by volume</h2>", "The solutions manual</h2>"]
        self.assertEqual(sorted(heads, key=page.index), heads)
        code = page.index(heads[1])
        self.assertTrue(code < page.index(f'href="{names[1]}"') < page.index(heads[2]))
        self.assertIn(hashlib.sha256(names[1].encode()).hexdigest(), page)

    def test_the_readme_links_every_file_of_the_page_in_the_page_order(self):
        names = ["detector-to-diagnosis-solutions-v3.0.0.epub",
                 "detector-to-diagnosis-companion-3.0.0.zip",
                 "detector-to-diagnosis-vol1-v3.0.0-cover.jpg",
                 "detector-to-diagnosis-v3.0.0.pdf", "detector-to-diagnosis-v3.0.0.epub"]
        with tempfile.TemporaryDirectory() as tmp:
            readme = pathlib.Path(tmp) / "README.md"
            readme.write_text(f"# Title\n\n{download.README_START}\nold\n{download.README_END}\n\nrest\n")
            self.assertEqual(download.main(["site.py", "readme", str(readme), "--check", *names]), 1)
            self.assertEqual(download.main(["site.py", "readme", str(readme), *names]), 0)
            self.assertEqual(download.main(["site.py", "readme", str(readme), "--check", *names]), 0)
            text = readme.read_text()
            self.assertEqual(download.main(["site.py", "readme", str(readme), "--check",
                                            *names[:-1]]), 1, "a file left out is found")
        self.assertTrue(text.startswith("# Title\n\n") and text.endswith("\n\nrest\n"))
        self.assertNotIn("old", text)
        links = [download.PAGES + n for n in
                 (names[4], names[3], names[1], names[2], names[0])]
        order = [text.index(f"]({link})") for link in links]
        self.assertEqual(order, sorted(order), "book, code, volumes, solutions, as on the page")
        self.assertIn("- [MiniDAQ and the exercises (ZIP)](", text)


class FrontCover(unittest.TestCase):
    def test_the_front_is_the_trim_at_the_right_inside_the_bleed(self):
        # A wrap of two 8.5 inch panels, a 0.7 inch spine and the bleed, at 300 dpi.
        width = round((0.125 + 8.5 + 0.7 + 8.5 + 0.125) * 300)
        self.assertEqual(front_cover.front_box(width, 3375),
                         (width - 38 - 2550, 38, width - 38, 38 + 3300))

    def test_the_hardcover_front_is_the_board_inside_the_wrap(self):
        # A case wrap of two 8.447 inch boards, a 1.2 inch spine and 0.591 inch of wrap.
        width = round((0.591 + 8.447 + 1.2 + 8.447 + 0.591) * 300)
        height = round((11.236 + 2 * 0.591) * 300)
        self.assertEqual(front_cover.front_box(width, height),
                         (width - 177 - 2534, 177, width - 177, 177 + 3371))
        with self.assertRaises(ValueError):
            front_cover.front_box(2700, height)

    def test_a_page_that_is_not_a_wrap_is_refused(self):
        with self.assertRaises(ValueError):
            front_cover.front_box(2625, 3375)  # one panel with its bleed: a front cover alone
        with self.assertRaises(ValueError):
            front_cover.front_box(5400, 3300)  # no bleed


if __name__ == "__main__":
    unittest.main()
