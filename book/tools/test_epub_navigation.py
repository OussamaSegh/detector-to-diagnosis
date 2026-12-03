#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Tests of the EPUB's navigation for a reader who looks things up (roadmap 3.0.0, the book as a
companion on the job): book/filters/links.lua, the EPUB index of book/filters/index-terms.lua,
and the nested contents of book/tools/fix_epub.py.

The filter tests run Pandoc to HTML, which takes the EPUB's path through the filters, and are
skipped where Pandoc is missing (the CI build jobs do not install it; the pages and kdp workflows
build the EPUB with it). The contents tests need only Python.
"""
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

BOOK = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(BOOK / "tools"))
import fix_epub  # noqa: E402


def render(markdown, *filters, meta=()):
    with tempfile.TemporaryDirectory() as d:
        src = pathlib.Path(d) / "doc.md"
        src.write_text(markdown)
        args = ["pandoc", str(src), "--from", "markdown+smart+bracketed_spans", "-t", "html"]
        for f in filters:
            args += ["--lua-filter", str(BOOK / "filters" / f)]
        for m in meta:
            args += ["--metadata", m]
        return subprocess.run(args, check=True, capture_output=True, text=True).stdout


DOC = """# Part I: First {.part}

# One {#ch01}

**Exercise 1.1 (E): A start.** Do it.

# Lettered {#chf2}

# Two {#ch02}

See Chapter 1, (Chapter
2) and Chapters 1, 2 and F2. Chapter 9 does not exist. Exercise 1.1, Exercise 7.7 and
Section 1.1 stay as they are where nothing matches. Part I and Appendix A. `Chapter 1`.

# Architecture {#app-architecture}
"""


@unittest.skipUnless(shutil.which("pandoc"), "Pandoc is not installed")
class Links(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.html = re.sub(r"\s+", " ", render(DOC, "boxes.lua", "links.lua"))

    def test_chapter_references_link_to_the_chapter(self):
        self.assertIn('See <a href="#ch01">Chapter 1</a>,', self.html)
        self.assertIn('(<a href="#ch02">Chapter 2</a>)', self.html)  # across a line break

    def test_a_list_links_each_number_and_the_first_takes_the_word(self):
        self.assertIn('<a href="#ch01">Chapters 1</a>, <a href="#ch02">2</a> and <a href="#chf2">F2</a>',
                      self.html)

    def test_only_existing_targets_are_linked(self):
        self.assertIn("Chapter 9 does not exist", self.html)
        self.assertIn("Exercise 7.7", self.html)
        self.assertNotIn('href="#ex-7-7"', self.html)

    def test_exercises_get_an_anchor_and_references_to_them_link(self):
        self.assertIn('id="ex-1-1"', self.html)
        self.assertIn('<a href="#ex-1-1">Exercise 1.1</a>', self.html)
        # The exercise's own title is not a link to itself.
        self.assertIn("<strong>Exercise 1.1 (E): A start.</strong>", self.html)

    def test_sections_are_not_linked(self):
        self.assertIn("Section 1.1 stay", self.html)

    def test_parts_and_appendices(self):
        self.assertRegex(self.html, r'<a href="#part-i-first">Part I</a>')
        self.assertIn('<a href="#app-architecture">Appendix A</a>', self.html)

    def test_code_and_headings_are_left_alone(self):
        self.assertIn("<code>Chapter 1</code>", self.html)
        self.assertNotIn("<h1 id=\"ch01\"><a", self.html)


@unittest.skipUnless(shutil.which("pandoc"), "Pandoc is not installed")
class LinksInLatex(unittest.TestCase):
    def latex(self, profile):
        with tempfile.TemporaryDirectory() as d:
            src = pathlib.Path(d) / "doc.md"
            src.write_text(DOC)
            env = dict(os.environ, BOOK_PROFILE=profile)
            return subprocess.run(["pandoc", str(src), "-t", "latex", "--lua-filter",
                                   str(BOOK / "filters/links.lua")],
                                  check=True, capture_output=True, text=True, env=env).stdout

    def test_only_the_boox_pdf_links_its_references(self):
        boox = self.latex("boox")
        self.assertIn("\\hyperlink{ch01}{Chapter 1}", boox)
        self.assertIn("\\hyperlink{ex-1-1}{Exercise 1.1}", boox)
        self.assertNotIn("\\hyperlink{part-i-first}", boox)  # Part openers have no label in LaTeX
        for profile in ("screen", "bw"):
            self.assertNotIn("\\hyperlink{ch01}", self.latex(profile))


@unittest.skipUnless(shutil.which("pandoc"), "Pandoc is not installed")
class Index(unittest.TestCase):
    TERMS = "move semantics | move semantics\nsigned overflow | undefined behavior!signed overflow\n" \
            "`std::span` | span@\\texttt{std::span}\n"
    TEXT = """# Front {.unnumbered}

Move semantics are not indexed in the front matter.

# One {#ch01}

Move semantics, and move semantics again. A [ring buffer]{.idx} and `std::span`.

# Two {#ch02}

Signed overflow is undefined. Move semantics.
"""

    @classmethod
    def setUpClass(cls):
        with tempfile.TemporaryDirectory() as d:
            terms = pathlib.Path(d) / "terms.txt"
            terms.write_text(cls.TERMS)
            cls.html = re.sub(r"\s+", " ", render(cls.TEXT, "boxes.lua", "index-terms.lua",
                                                   meta=[f"index-terms={terms}"]))

    def test_an_index_chapter_is_appended(self):
        self.assertIn('<h1 class="unnumbered" id="book-index">Index</h1>', self.html)

    def test_an_entry_links_each_chapter_once(self):
        m = re.search(r'move semantics: (.*?)</div>', self.html)
        self.assertIsNotNone(m)
        self.assertEqual(re.findall(r">(\d+)</a>", m.group(1)), ["1", "2"])
        for anchor in re.findall(r'href="#(idx-\d+)"', m.group(1)):
            self.assertIn(f'id="{anchor}"', self.html)

    def test_subentries_code_and_spans(self):
        self.assertRegex(self.html, r'undefined behavior </div>|undefined behavior</div>')
        self.assertRegex(self.html, r'index-sub"> signed overflow: <a href="#idx-\d+">2</a>')
        self.assertRegex(self.html, r'<code>std::span</code>: <a href="#idx-\d+">1</a>')
        self.assertRegex(self.html, r'ring buffer: <a href="#idx-\d+">1</a>')
        self.assertIn("A ring buffer and", re.sub(r"<span id=\"idx-\d+\"></span>", "", self.html))

    def test_a_document_without_terms_keeps_the_span_text(self):
        html = render("# One {#ch01}\n\nA [ring buffer]{.idx key=\"x\"} here.\n", "boxes.lua", "index-terms.lua")
        self.assertIn("A ring buffer here.", html)
        self.assertNotIn("book-index", html)


NAV = """<nav epub:type="toc" id="toc"><h1 id="toc-title">T</h1><ol class="toc">\
<li id="toc-li-1"><a href="text/ch001.xhtml">How to use this book</a></li>\
<li id="toc-li-2"><a href="text/ch002.xhtml">Part I: First</a></li>\
<li id="toc-li-3"><a href="text/ch003.xhtml"><span class="section-header-number">F1</span> \
<span class="header-section-number">F1</span> Lettered</a><ol class="toc">\
<li id="toc-li-4"><a href="text/ch003.xhtml#learning-objectives">Learning objectives</a></li>\
<li id="toc-li-5"><a href="text/ch003.xhtml#a"><span class="section-header-number">F1.1</span> \
<span class="header-section-number">F1.1</span> A</a></li></ol></li>\
<li id="toc-li-6"><a href="text/ch004.xhtml"><span class="section-header-number">1</span> One</a></li>\
<li id="toc-li-7"><a href="text/ch005.xhtml"><span class="section-header-number">A</span> \
<span class="header-section-number">A</span> Architecture</a></li>\
<li id="toc-li-8"><a href="text/ch006.xhtml">Index</a></li></ol></nav>
<nav epub:type="landmarks" id="landmarks" hidden="hidden">
  <ol>
    <li><a href="text/title_page.xhtml" epub:type="titlepage">Title Page</a></li>
  </ol>
</nav>"""

NCX = """<navMap>
    <navPoint id="navPoint-0">
      <navLabel><text>T</text></navLabel>
      <content src="text/title_page.xhtml" />
    </navPoint>
    <navPoint id="navPoint-1"><navLabel><text>old</text></navLabel><content src="x" /></navPoint>
  </navMap>
<meta name="dtb:depth" content="1" />"""


class Contents(unittest.TestCase):
    def setUp(self):
        self.nav, self.entries = fix_epub.fix_nav(NAV)

    def test_chapters_go_under_their_part(self):
        top = [e.text() for e in self.entries]
        self.assertEqual(top, ["How to use this book", "Part I: First", "A Architecture", "Index"])
        self.assertEqual([c.text() for c in self.entries[1].children], ["F1 Lettered", "1 One"])

    def test_opening_entries_dropped_and_numbers_not_doubled(self):
        lettered = self.entries[1].children[0]
        self.assertEqual([c.text() for c in lettered.children], ["F1.1 A"])
        self.assertNotIn("Learning objectives", self.nav)

    def test_landmarks_gain_the_body_and_the_index(self):
        landmarks = self.nav[self.nav.index('epub:type="landmarks"'):]
        self.assertIn('<a href="text/ch002.xhtml" epub:type="bodymatter">', landmarks)
        self.assertIn('<a href="text/ch006.xhtml" epub:type="index">', landmarks)
        self.assertNotIn("bodymatter", self.nav[:self.nav.index('epub:type="landmarks"')])

    def test_fixing_twice_changes_nothing(self):
        again, entries = fix_epub.fix_nav(self.nav)
        self.assertEqual(again, self.nav)
        self.assertIsNone(entries)

    def test_ncx_is_nested_after_the_title_page(self):
        ncx = fix_epub.fix_ncx(NCX, self.entries)
        self.assertIn('<content src="text/title_page.xhtml" />', ncx)
        self.assertNotIn(">old<", ncx)
        self.assertIn('content="3"', ncx)
        ids = re.findall(r'navPoint id="navPoint-(\d+)"', ncx)
        self.assertEqual(ids, [str(i) for i in range(len(ids))])

    def test_glyph_paths_get_empty_path_data(self):
        svg = b'<path id="g" transform="scale(1)"/><path d="M 0 0"/>'
        self.assertEqual(fix_epub.fill_glyph_paths(svg), b'<path d="" id="g" transform="scale(1)"/><path d="M 0 0"/>')


if __name__ == "__main__":
    unittest.main()
