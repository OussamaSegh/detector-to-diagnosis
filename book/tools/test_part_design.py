#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Tests of the Part design of the chapters (book/filters/design.lua, book/tools/figures.py),
MDQ-PR-126.

design.lua named the Parts only up to X: a "Part XI:" header kept Part X's number, and every
chapter from 38 on was given Part X, so Chapters 41 to 51 printed in Part X's color and their
EPUB kicker read "Part X / Chapter NN"; figures.py gave the figures of Chapters 38 to 49
Part 0's color. These tests run the filter over the first heading of
every source file in book.txt's order, so a chapter that is added to a Part, or a new Part,
must be named in the filter and have a color in the palette. Skipped where Pandoc is missing
(the CI build jobs do not install it; the pages and kdp workflows build the EPUB with it).
"""
import json
import pathlib
import re
import shutil
import subprocess
import tempfile
import unittest

BOOK = pathlib.Path(__file__).resolve().parent.parent
ROMAN = {"I": 1, "V": 5, "X": 10}


def roman(r):
    """The value of a Roman numeral up to XXXIX, or 0 for "0"."""
    if r == "0":
        return 0
    n = sum(ROMAN[c] for c in r)
    return n - 2 * sum(ROMAN[a] for a, b in zip(r, r[1:]) if ROMAN[a] < ROMAN[b])


def headings():
    """The first level-1 heading of each source file of the main book, in book.txt's order."""
    out = []
    for line in (BOOK / "book.txt").read_text().splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        for text in (BOOK / line.strip()).read_text().splitlines():
            if text.startswith("# "):
                out.append(text)
                break
    return out


def render(markdown):
    with tempfile.TemporaryDirectory() as d:
        src = pathlib.Path(d) / "doc.md"
        src.write_text(markdown)
        return subprocess.run(
            ["pandoc", str(src), "-t", "html", "--section-divs",
             "--lua-filter", str(BOOK / "filters/design.lua")],
            check=True, capture_output=True, text=True).stdout


@unittest.skipUnless(shutil.which("pandoc"), "Pandoc is not installed")
class PartDesign(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.heads = headings()
        cls.html = render("\n\n".join(h + "\n\nText." for h in cls.heads) + "\n")
        cls.palette = json.loads((BOOK / "tools/palette.json").read_text())["parts"]

    def expected(self):
        """{chapter id: (Part number, its Roman numeral)} from the Part headers before each."""
        part, out = None, {}
        for h in self.heads:
            m = re.match(r"# Part ([IVX0]+):", h)
            if m:
                part = (roman(m.group(1)), m.group(1))
                continue
            c = re.search(r"\{#(ch\d+)\}", h)
            if c and part:
                out[c.group(1)] = part
        return out

    def test_every_part_has_a_color(self):
        parts = [roman(r) for r in re.findall(r"^# Part ([IVX0]+):", "\n".join(self.heads), re.M)]
        self.assertIn(13, parts)
        for n in parts:
            self.assertIn(str(n), self.palette, f"Part {n} has no color in palette.json")

    def test_each_part_header_carries_its_own_number(self):
        found = dict(re.findall(r'<h1 class="part part-(\d+)"[^>]*>Part ([IVX0]+):', self.html))
        found = {r: int(n) for n, r in found.items()}
        self.assertEqual(found, {r: roman(r) for r in found})
        self.assertEqual(found.get("XIII"), 13)

    def test_each_chapter_has_the_color_and_kicker_of_its_part(self):
        sections = re.findall(r'<section id="(ch\d+)" class="level1 part-(\d+)"', self.html)
        kickers = dict(re.findall(r'<section id="(ch\d+)"[^>]*\sdata-kicker="([^"]*)"', self.html))
        expected = self.expected()
        self.assertGreaterEqual(len(expected), 51)
        self.assertEqual({c: int(n) for c, n in sections}, {c: n for c, (n, _) in expected.items()})
        for c, (_, r) in expected.items():
            self.assertEqual(kickers.get(c), f"Part {r} / Chapter {int(c[2:]):02d}", c)


class FigureParts(unittest.TestCase):
    def test_a_chapter_figure_takes_the_color_of_the_chapter_part(self):
        import sys
        sys.path.insert(0, str(BOOK / "tools"))
        import figures
        part = None
        for line in (BOOK / "book.txt").read_text().splitlines():
            if not line.startswith("src/"):
                continue
            md = BOOK / line.strip()
            head = next((x for x in md.read_text().splitlines() if x.startswith("# ")), "")
            m = re.match(r"# Part ([IVX0]+):", head)
            if m:
                part = str(roman(m.group(1)))
            elif re.search(r"\{#ch(\d+|f\d)\}", head) and part is not None:
                self.assertEqual(figures.chapter_part(md), part, md.name)


class PrintDesign(unittest.TestCase):
    """The PDF's side (templates/book-header.tex): its kicker printed "PART  / CHAPTER 41" for
    Parts XI to XIII, since \\dpartroman stopped at X, and their thumb tabs ran off the page."""

    def setUp(self):
        self.tex = (BOOK / "templates/book-header.tex").read_text()
        self.parts = [roman(r) for r in re.findall(r"^# Part ([IVX0]+):", "\n".join(headings()), re.M)]

    def test_every_part_has_its_numeral_in_the_kicker(self):
        m = re.search(r"\\newcommand\{\\dpartroman\}\[1\]\{\\ifcase#1 (.*?)\\fi\}", self.tex)
        self.assertIsNotNone(m)
        numerals = [x.strip() for x in m.group(1).split("\\or")]
        for n in self.parts:
            self.assertEqual(numerals[n] if n < len(numerals) else None, "0" if n == 0 else
                             next(r for r in ["XIII", "XII", "XI", "X", "IX", "VIII", "VII", "VI", "V",
                                              "IV", "III", "II", "I"] if roman(r) == n), f"Part {n}")

    def test_every_part_and_the_appendix_has_a_thumb_tab_on_the_page(self):
        steps = int(re.search(r"\\pgfmathsetmacro\{\\dtabstep\}\{\(\\paperheight/72\.27-1\.8\)/(\d+)\}",
                              self.tex).group(1))
        appendix = int(re.search(r"\\ifstrequal\{#1\}\{A\}\{\\renewcommand\{\\dtabpos\}\{(\d+)\}\}",
                                 self.tex).group(1))
        # Part n has tab n + 1; the appendix comes after the last Part, on the last step.
        self.assertGreater(appendix, max(self.parts) + 1)
        self.assertLessEqual(appendix, steps)

    def test_the_index_pages_have_their_own_running_heads(self):
        # MDQ-PR-137: the index kept the running heads of the page before it ("Photo credits",
        # a chapter's section); its own page style names it.
        self.assertRegex(self.tex, r"\\apptocmd\{\\theindex\}\{\\pagestyle\{dindex\}\}")
        style = re.search(r"\\fancypagestyle\{dindex\}\{(.*?)\n\\apptocmd", self.tex, re.S)
        self.assertIsNotNone(style)
        self.assertIn(r"\fancyhead[LE,RO]{\sffamily\footnotesize\textcolor{d2dmuted}{\indexname}}",
                      style.group(1))


if __name__ == "__main__":
    unittest.main()
