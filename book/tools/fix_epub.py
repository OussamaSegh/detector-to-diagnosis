#!/usr/bin/env python3
"""Post-process a Pandoc EPUB: rename media/*.svgz to *.svg, add accessibility metadata, and
nest the table of contents by Part.

Pandoc names SVG images *.svgz (its MIME table lists that extension first) even
though they are plain SVG. The manifest media-type is right, but some readers
look at the extension. Rewrites the archive with 'mimetype' stored first.

The package document gets the accessibility metadata of EPUB Accessibility 1.1
(schema.org access modes, features, hazards and a summary; roadmap 2.0.0, Theme A),
which Pandoc does not write. The summary states what the book provides, not a
conformance claim: no conformance audit has been made.

The table of contents (nav.xhtml, and toc.ncx for older readers) is nested by Part: Pandoc
lists the Part openers and the chapters side by side, which on an e-reader is a flat list of
more than 600 lines. Each chapter goes under its Part, so the top level is the front matter,
the Parts, the appendices and the back matter, and a reader opens one Part to find a chapter.
The two opening entries of every chapter, "Learning objectives" and "Prerequisites and
estimated time", are left out of it; the chapter's first page shows them. The landmarks gain
the start of the body ("bodymatter") and the index, when the book has one.
"""
import html
import re
import sys
import zipfile

A11Y = """<meta property="schema:accessMode">textual</meta>
<meta property="schema:accessMode">visual</meta>
<meta property="schema:accessModeSufficient">textual,visual</meta>
<meta property="schema:accessModeSufficient">textual</meta>
<meta property="schema:accessibilityFeature">alternativeText</meta>
<meta property="schema:accessibilityFeature">MathML</meta>
<meta property="schema:accessibilityFeature">structuralNavigation</meta>
<meta property="schema:accessibilityFeature">tableOfContents</meta>
<meta property="schema:accessibilityFeature">readingOrder</meta>
<meta property="schema:accessibilityFeature">displayTransformability</meta>
<meta property="schema:accessibilityHazard">none</meta>
<meta property="schema:accessibilitySummary">Every figure has a text alternative, and the text refers to each figure by number. Equations are MathML. Headings give the structure, and the table of contents links every chapter and section. Code listings are text. No conformance audit against WCAG has been made.</meta>
"""


def add_a11y(opf: bytes) -> bytes:
    """The package document with the accessibility metadata, once."""
    text = opf.decode("utf-8")
    if "schema:accessMode" in text:
        return opf
    return re.sub(r"</metadata>", A11Y + "</metadata>", text, count=1).encode("utf-8")

def fill_glyph_paths(svg: bytes) -> bytes:
    """Gives every <path> without path data an empty one (d="").

    Matplotlib writes the glyph of a space as <path id="..." transform="..."/>, which SVG 1.1
    does not allow (EPUBCheck: RSC-005, "missing required attribute d"); d="" draws the same
    nothing.
    """
    return re.sub(rb"<path\b(?![^>]*\sd=)", b'<path d=""', svg)


# --- the table of contents --------------------------------------------------------------------

# Entries of every chapter that the contents leave out (the chapter's opening page shows them).
DROPPED = {"Learning objectives", "Prerequisites and estimated time"}
PART = re.compile(r"^Part [0IVX]+:")
CHAPTER_NUMBER = re.compile(r'^<span class="section-header-number">F?\d+</span>')


class Entry:
    def __init__(self, href, label):
        self.href, self.label, self.children = href, label, []

    def text(self):
        return html.unescape(re.sub(r"<[^>]+>", "", self.label)).strip()


def parse_toc(body: str):
    """The entries of a nav's <ol class="toc"> list (its inner HTML), as a tree."""
    root = Entry("", "")
    stack, last = [root], None
    for m in re.finditer(r'<ol\b[^>]*>|</ol>|<a href="([^"]+)"[^>]*>(.*?)</a>', body, re.S):
        tok = m.group(0)
        if tok.startswith("<ol"):
            if last is not None:
                stack.append(last)
        elif tok == "</ol>":
            if len(stack) > 1:
                stack.pop()
            last = None
        else:
            # design.lua numbers Part 0 and the appendices itself (F1.1, C.2), and Pandoc adds
            # the heading's number again: keep one.
            label = re.sub(r'(<span class="section-header-number">([^<]*)</span>\s*)'
                           r'<span class="header-section-number">\2</span>\s*', r"\1", m.group(2))
            last = Entry(m.group(1), label)
            stack[-1].children.append(last)
    # The outermost <ol> pushes nothing (no entry before it), so the tree starts at root.
    return root.children


def nest(entries):
    """Chapters under their Part; the two opening entries of each chapter dropped."""
    out, part = [], None
    for e in entries:
        e.children = [c for c in e.children if c.text() not in DROPPED]
        if PART.match(e.text()):
            part = e
            out.append(e)
        elif part is not None and CHAPTER_NUMBER.match(e.label.strip()):
            part.children.append(e)
        else:
            part = None
            out.append(e)
    return out


def toc_html(entries, indent=""):
    lines = [indent + '<ol class="toc">']
    for e in entries:
        inner = f'<a href="{e.href}">{e.label}</a>'
        if e.children:
            lines.append(f"{indent}<li>{inner}\n{toc_html(e.children, indent + '  ')}\n{indent}</li>")
        else:
            lines.append(f"{indent}<li>{inner}</li>")
    lines.append(indent + "</ol>")
    return "\n".join(lines)


def ncx_points(entries, counter, indent):
    lines = []
    for e in entries:
        n = counter[0]
        counter[0] += 1
        lines.append(f'{indent}<navPoint id="navPoint-{n}">')
        lines.append(f"{indent}  <navLabel><text>{html.escape(e.text(), quote=False)}</text></navLabel>")
        lines.append(f'{indent}  <content src="{e.href}" />')
        lines.extend(ncx_points(e.children, counter, indent + "  "))
        lines.append(f"{indent}</navPoint>")
    return lines


def depth(entries):
    return 1 + max((depth(e.children) for e in entries), default=0) if entries else 0


def fix_nav(nav: str):
    """(new nav.xhtml, the nested entries), or (nav, None) when it has no toc to nest."""
    m = re.search(r'(<nav\b[^>]*epub:type="toc"[^>]*>(?:(?!</nav>).)*?)(<ol class="toc">(?:(?!</nav>).)*</ol>)(\s*</nav>)',
                  nav, re.S)
    if not m or "toc-nested" in nav:
        return nav, None
    entries = nest(parse_toc(m.group(2)))
    head = m.group(1).replace('epub:type="toc"', 'epub:type="toc" class="toc-nested"', 1)
    nav = nav[:m.start()] + head + toc_html(entries) + m.group(3) + nav[m.end():]
    # Landmarks: where the body starts (the first Part, else the first chapter) and the index.
    marks = []
    first = next((e for e in entries if PART.match(e.text())), None) or \
        next((e for e in entries if CHAPTER_NUMBER.match(e.label.strip())), None)
    if first:
        marks.append(f'<li><a href="{first.href}" epub:type="bodymatter">Start of the book</a></li>')
    index = next((e for e in entries if e.text() == "Index"), None)
    if index:
        marks.append(f'<li><a href="{index.href}" epub:type="index">Index</a></li>')
    if marks:
        nav = re.sub(r'(<nav\b[^>]*epub:type="landmarks"[^>]*>.*?)(\s*</ol>\s*</nav>)',
                     lambda x: x.group(1) + "\n" + "\n".join(marks) + x.group(2), nav, count=1, flags=re.S)
    return nav, entries


def fix_ncx(ncx: str, entries) -> str:
    """The NCX's navMap from the nested entries, after its first point (the title page)."""
    m = re.search(r"(<navMap>\s*)(.*)(\s*</navMap>)", ncx, re.S)
    if not m:
        return ncx
    first = re.match(r'\s*<navPoint id="navPoint-0">.*?</navPoint>', m.group(2), re.S)
    title = ""
    if first and "title_page" in first.group(0):
        title = first.group(0).strip() + "\n"
    counter = [1]
    points = "\n".join(ncx_points(entries, counter, "    "))
    ncx = ncx[:m.start()] + m.group(1) + title + points + m.group(3) + ncx[m.end():]
    return re.sub(r'(<meta name="dtb:depth" content=")\d+(")', lambda x: f"{x.group(1)}{depth(entries)}{x.group(2)}", ncx)


def main(path: str) -> None:
    with zipfile.ZipFile(path) as zin:
        items = [(i, zin.read(i.filename)) for i in zin.infolist()]
    out = []
    for info, data in items:
        name = info.filename
        if name.endswith(".svgz"):
            name = name[:-1]
        if name.endswith((".xhtml", ".opf", ".ncx", ".html")):
            data = data.replace(b".svgz", b".svg").replace(b"_svgz", b"_svg")
        if name.endswith(".opf"):
            data = add_a11y(data)
        if name.endswith(".svg"):
            data = fill_glyph_paths(data)
        out.append((name, data))
    nav_i = next((i for i, (n, _) in enumerate(out) if n.endswith("nav.xhtml")), None)
    if nav_i is not None:
        nav, entries = fix_nav(out[nav_i][1].decode("utf-8"))
        out[nav_i] = (out[nav_i][0], nav.encode("utf-8"))
        ncx_i = next((i for i, (n, _) in enumerate(out) if n.endswith(".ncx")), None)
        if entries is not None and ncx_i is not None:
            out[ncx_i] = (out[ncx_i][0], fix_ncx(out[ncx_i][1].decode("utf-8"), entries).encode("utf-8"))
    out.sort(key=lambda t: t[0] != "mimetype")
    with zipfile.ZipFile(path, "w") as zout:
        for name, data in out:
            if name == "mimetype":
                zout.writestr(zipfile.ZipInfo("mimetype"), data, compress_type=zipfile.ZIP_STORED)
            else:
                zout.writestr(name, data, compress_type=zipfile.ZIP_DEFLATED)

if __name__ == "__main__":
    for p in sys.argv[1:]:
        main(p)
