#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Tests of the chapters' lookup cards (book/docs/PLAN-interior-design.md, section 10): the data
in book/chapter-cards.json, and book/filters/cards.lua.

Every chapter of the book (book.txt) has a card; every chapter a card names exists; the filter
puts the card after the "Why it matters" box, lists the chapter's sections and names the chapters
to read with it. The filter tests run Pandoc and are skipped where it is missing (the CI build
jobs do not install it; the pages and kdp workflows build the book with it).
"""
import json
import pathlib
import re
import shutil
import subprocess
import tempfile
import unittest

BOOK = pathlib.Path(__file__).resolve().parent.parent
CARDS = json.loads((BOOK / "chapter-cards.json").read_text())


def book_chapters():
    """The identifiers of the book's chapters, in order, from book.txt."""
    ids = []
    for line in (BOOK / "book.txt").read_text().splitlines():
        if not line or line.startswith("#"):
            continue
        m = re.search(r"^# [^\n{]*\{#(ch\d+|chf\d)[\s}]", (BOOK / line).read_text(), re.M)
        if m:
            ids.append(m.group(1))
    return ids


class Data(unittest.TestCase):
    def test_every_chapter_has_a_card_and_nothing_else_does(self):
        chapters = book_chapters()
        self.assertEqual(len(chapters), 58)
        cards = sorted(k for k in CARDS if not k.startswith("_"))
        self.assertEqual(sorted(chapters), cards)

    def test_a_card_names_chapters_that_exist_and_not_its_own(self):
        chapters = set(book_chapters())
        for cid, card in CARDS.items():
            if cid.startswith("_"):
                continue
            with self.subTest(chapter=cid):
                self.assertTrue(card["when"].strip())
                self.assertFalse(card["when"].endswith(".."))
                self.assertTrue(card["with"])
                for w in card["with"]:
                    self.assertIn(w, chapters)
                    self.assertNotEqual(w, cid)


DOC = """# Two {#ch02}

::: box-why
Why.
:::

Opening text.

## Learning objectives {.unnumbered}

Some.

## First section

A.

## Second section

B.

## The sign of τ

T.

## Exercises {.unnumbered}

C.

# Five {#ch05}

::: box-why
Why.
:::
"""


def render(fmt):
    with tempfile.TemporaryDirectory() as d:
        src = pathlib.Path(d) / "doc.md"
        src.write_text(DOC)
        return subprocess.run(["pandoc", str(src), "-t", fmt, "--lua-filter",
                               str(BOOK / "filters" / "cards.lua")],
                              check=True, capture_output=True, text=True).stdout


@unittest.skipIf(shutil.which("pandoc") is None, "Pandoc is not installed")
class Filter(unittest.TestCase):
    def test_latex_card_follows_the_why_box_with_the_numbered_sections(self):
        tex = render("latex")
        self.assertEqual(tex.count("\\dcards{"), 2)
        card = tex[tex.index("\\dcards{"):]
        self.assertLess(tex.index("Why."), tex.index("\\dcards{"))
        self.assertLess(tex.index("\\dcards{"), tex.index("Opening text."))
        first = card.split("\n")[0]
        self.assertIn(CARDS["ch02"]["when"].split(",")[0], first)
        self.assertIn("\\dcsec{first-section}{First section}", first)
        self.assertIn("\\dcsec{second-section}{Second section}", first)
        # A section title outside ASCII: the card refers to the label pandoc writes for it.
        label = re.search(r"\\label\{(the-sign-of-[^}]*)\}", tex).group(1)
        self.assertEqual(label, "the-sign-of-ux3c4")
        self.assertIn("\\dcsec{%s}{The sign of τ}" % label, first)
        self.assertNotIn("Exercises", first)
        self.assertNotIn("Learning objectives", first)
        # Chapter 5 is in this document: linked. Chapter F7 is not: named only, with the title
        # it has in the book.
        self.assertIn("\\hyperref[ch05]{Chapter 5, Profiling and performance engineering}", first)
        self.assertIn("; Chapter F7, Data structures and algorithms for a DAQ, up to lock-free}", first)

    def test_epub_card_is_a_box_with_links(self):
        html = render("html")
        self.assertIn('class="box-cards"', html)
        self.assertIn('href="#first-section"', html)
        self.assertIn('href="#ch05"', html)


if __name__ == "__main__":
    unittest.main()
