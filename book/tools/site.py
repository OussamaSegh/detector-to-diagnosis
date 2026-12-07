#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Writes the download page of the book for GitHub Pages.

Usage: book/tools/site.py OUT_DIR VERSION FILES...

The files (EPUB, PDF and covers, built by book/build.sh, and the companion zip of the code,
built by tools/companion_zip.py) are copied into OUT_DIR, and OUT_DIR/index.html
lists them with their size and SHA-256, so a reader can check a download. OUT_DIR/errata.html
lists the errata of book/errata.json (book/tools/errata.py).

       book/tools/site.py readme README [--check] FILES...

writes, between the two markers of README (README.md at the repository's root), the same
downloads as the page, each a link to its file on the page, so that every download is also one
click from the repository. With --check it writes nothing and exits 1 when README's section is
not the one these files give; the page's workflow runs it on the files it lists."""
import hashlib
import html
import os
import pathlib
import re
import shutil
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import errata  # noqa: E402  (the errata page, from book/errata.json)

KINDS = [  # (suffix of the file name, label, what it is for)
    (".epub", "EPUB", "Reflowable, for e-readers, phones and reading apps (Apple Books, Google Play "
                      "Books, Kobo; Send to Kindle converts it). The contents are nested by Part; "
                      "every chapter, exercise and index entry is a link."),
    (".pdf", "PDF", "The book's own 8.5 x 11 inch pages, for a tablet, a computer or paper."),
    ("-boox-10in.pdf", "PDF for 10.3 inch Boox (Note Air6 C, Air 5C)",
     "Pages the size of a 10.3 inch 4:3 color E Ink screen (Boox Note Air6 C, Air 5C and similar), "
     "narrow margins, "
     "so a page fills the screen without zoom; links, bookmarks and color kept."),
    ("-cover.jpg", "Front cover (JPEG)",
     "The front cover at 300 dpi, 2550 x 3300 pixels."),
    ("-cover.pdf", "Print cover (PDF)",
     "The paperback's full wrap for 8.5 x 11 inch pages on white paper: back cover, spine and "
     "front cover with 1/8 inch bleed, the spine sized for the volume's page count, the "
     "barcode area left empty."),
    (".zip", "MiniDAQ and the exercises (ZIP)",
     "The code the book builds: MiniDAQ's source, its tests and build presets, and every "
     "exercise with its starter, solution, tests and data. COMPANION.md at the top of the zip "
     "says how to install the toolchain, build and run the tests. The same commit always gives "
     "the same zip, byte for byte."),
    ("-interior.pdf", "Print interior (PDF)",
     "The paperback's pages as a printer takes them: no cover, black ink, and an inside margin "
     "sized for the volume's page count."),
]

# The hardcover's files (book/build.sh hardcover) carry "-hardcover-": the same kinds, its own
# words, and a heading of their own after the paperback's.
HARDCOVER = {
    "-cover.jpg": ("Front cover (JPEG)", "The hardcover's front board at 300 dpi, as it shows on "
                   "the finished book."),
    "-cover.pdf": ("Hardcover case wrap (PDF)",
                   "KDP's case laminate cover for 8.25 x 11 inch pages on white paper: 0.591 inch "
                   "of wrap around the back board, the spine (sized for the volume's page count) "
                   "and the front board, the barcode area left empty."),
    "-interior.pdf": ("Hardcover interior (PDF)",
                      "The hardcover's 8.25 x 11 inch pages as a printer takes them: no cover, "
                      "black ink, and an inside margin sized for the volume's page count."),
}


def is_hardcover(name):
    return "-hardcover-" in name


# The book is printed in volumes (book/tools/volumes.py): their files carry "-volN-" and are
# listed under their own heading, each label naming its volume.
VOLUME = re.compile(r"-vol(\d+)-v")


def volume_of(name):
    """The volume number in a file name, or 0 for a file of the whole book."""
    m = VOLUME.search(name)
    return int(m.group(1)) if m else 0

PAGE = """<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Detector to Diagnosis</title>
<style>
:root {{ --bg: #fbfaf7; --fg: #1d232b; --muted: #5b6573; --card: #ffffff; --line: #dfe3e8;
        --accent: #1f5fa8; }}
@media (prefers-color-scheme: dark) {{
  :root {{ --bg: #14181d; --fg: #e6e9ed; --muted: #a3acb8; --card: #1c2128; --line: #2d343d;
          --accent: #7fb2ff; }}
}}
* {{ box-sizing: border-box; }}
body {{ margin: 0; background: var(--bg); color: var(--fg);
       font: 16px/1.55 system-ui, -apple-system, "Segoe UI", Roboto, sans-serif; }}
main {{ max-width: 760px; margin: 0 auto; padding: 40px 16px 64px; }}
h1 {{ font-size: 2rem; margin: 0 0 4px; }}
.sub {{ color: var(--muted); margin: 0 0 24px; }}
h2 {{ font-size: 1.15rem; margin: 32px 0 12px; }}
ul {{ list-style: none; padding: 0; margin: 0; display: grid; gap: 12px; }}
li {{ background: var(--card); border: 1px solid var(--line); border-radius: 10px; padding: 14px 16px; }}
a {{ color: var(--accent); }}
.dl {{ font-weight: 600; font-size: 1.05rem; text-decoration: none; }}
.dl:hover {{ text-decoration: underline; }}
.what {{ margin: 4px 0 6px; }}
.meta {{ color: var(--muted); font-size: 0.85rem; overflow-wrap: anywhere; }}
code {{ font-size: 0.85em; }}
footer {{ margin-top: 40px; color: var(--muted); font-size: 0.9rem; }}
</style>
</head>
<body>
<main>
<h1>Detector to Diagnosis</h1>
<p class="sub">The on-the-job guide to medical imaging software in modern C++. First Edition.</p>
<h2>Read online</h2>
<ul>
<li><a class="dl" href="read/">The book in your browser</a><p class="what">One page per chapter, with
a contents sidebar and search; the same text, figures and listings as the EPUB. Light and dark
follow your system.</p></li>
<li><a class="dl" href="read/solutions/">The solutions manual in your browser</a><p class="what">The
worked solutions of every exercise, as a separate site. Read them after you have tried.</p></li>
<li><a class="dl" href="read/find-it-fast.html">Find it fast: by task</a><p class="what">The
sections to open for a task at work, such as a first change, a crash, a latency problem or an
audit. <a href="read/book-index.html">The index</a> lists the terms, each linked to the
chapters that use it.</p></li>
</ul>
{sections}
<h2>Errata</h2>
<p><a href="errata.html">The errata of this edition</a>, and how to report a new one.</p>
<footer>
<p>Built from <a href="{repo}">the companion repository</a> at commit <code>{commit}</code> by
GitHub Actions. Every code listing in the book is included from that repository and is compiled
and tested there. The book is for learning; it is not a substitute for a manufacturer's quality
management system.</p>
</footer>
</main>
</body>
</html>
"""


def kind_index(name):
    """The index in KINDS of the longest suffix the name ends with."""
    matches = [(len(k[0]), i) for i, k in enumerate(KINDS) if name.endswith(k[0])]
    if not matches:
        raise SystemExit(f"{name}: not an EPUB, PDF or cover of the book, nor the code zip")
    return max(matches)[1]


def kind_of(name):
    suffix, label, what = KINDS[kind_index(name)]
    if is_hardcover(name) and suffix in HARDCOVER:
        label, what = HARDCOVER[suffix]
        if "-solutions-" in name:
            label = f"Solutions manual: {label}"
    n = volume_of(name)
    return (f"Volume {n}: {label}" if n else label), what


# The page's address; a file the page lists is at PAGES + its name.
PAGES = "https://oussamasegh.github.io/detector-to-diagnosis/"
GROUPS = (("book", "The book"), ("code", "The code: MiniDAQ and the exercises"),
          ("volumes", "The book in print, by volume"),
          ("hardcover", "The hardcover, 8.25 x 11 inches, by volume"),
          ("solutions", "The solutions manual"))
README_START = "<!-- downloads: written by book/tools/site.py readme, do not edit by hand -->"
README_END = "<!-- downloads: end -->"


def group_of(name):
    return ("code" if name.endswith(".zip")
            else "hardcover" if is_hardcover(name)
            else "solutions" if "-solutions-" in name
            else "volumes" if volume_of(name) else "book")


def grouped(names):
    """The names of each group, in the page's order, the groups in GROUPS's order."""
    groups = {g: [] for g, _ in GROUPS}
    for n in names:
        groups[group_of(n)].append(n)
    return [(title, sorted(groups[g], key=lambda n: ("-solutions-" in n, volume_of(n), kind_index(n))))
            for g, title in GROUPS if groups[g]]


def readme_section(names):
    """The README's downloads, in Markdown: the page's headings and labels, each a link."""
    lines = [README_START,
             f"The [download page]({PAGES}) lists the same files with their size and SHA-256, and "
             f"the book is also [online]({PAGES}read/), with its "
             f"[solutions manual]({PAGES}read/solutions/).", ""]
    for title, files in grouped(names):
        lines.append(f"**{title}**")
        lines.append("")
        lines += [f"- [{kind_of(n)[0]}]({PAGES}{n})" for n in files]
        lines.append("")
    lines.append(README_END)
    return "\n".join(lines)


def write_readme(readme, names, check):
    """Puts the section between README's markers; with check, says whether it is there."""
    text = readme.read_text()
    if text.count(README_START) != 1 or text.count(README_END) != 1:
        raise SystemExit(f"{readme}: needs one {README_START!r} and one {README_END!r}")
    head, rest = text.split(README_START)
    _, tail = rest.split(README_END)
    new = head + readme_section(names) + tail
    if check:
        if new != text:
            print(f"{readme}: the downloads are not those of the page; run "
                  f"book/tools/site.py readme {readme} with the page's files")
            return 1
        print(f"{readme}: the downloads are those of the page")
        return 0
    readme.write_text(new)
    print(f"wrote the downloads of {readme}: {len(names)} files")
    return 0


def size(n):
    return f"{n / 1e6:.1f} MB"


def main(argv):
    if len(argv) >= 3 and argv[1] == "readme":
        check = "--check" in argv[3:]
        names = [pathlib.Path(a).name for a in argv[3:] if a != "--check"]
        for n in names:
            kind_index(n)
        return write_readme(pathlib.Path(argv[2]), names, check)
    if len(argv) < 4:
        raise SystemExit(__doc__)
    out, version, files = pathlib.Path(argv[1]), argv[2], [pathlib.Path(f) for f in argv[3:]]
    repo = "https://github.com/" + os.environ.get("GITHUB_REPOSITORY", "OussamaSegh/detector-to-diagnosis")
    commit = os.environ.get("GITHUB_SHA", "local")[:7]
    out.mkdir(parents=True, exist_ok=True)
    by_name = {}
    for f in files:
        shutil.copy2(f, out / f.name)
        by_name[f.name] = f
    sections = []
    for title, names in grouped(by_name):
        items = []
        for f in (by_name[n] for n in names):
            label, what = kind_of(f.name)
            data = f.read_bytes()
            items.append(
                f'<li><a class="dl" href="{html.escape(f.name)}" download>{html.escape(label)}</a>'
                f'<p class="what">{html.escape(what)}</p>'
                f'<p class="meta">{html.escape(f.name)}, {size(len(data))}, SHA-256 '
                f'<code>{hashlib.sha256(data).hexdigest()}</code></p></li>')
        sections.append(f"<h2>{title}</h2>\n<ul>\n" + "\n".join(items) + "\n</ul>")
    (out / "index.html").write_text(PAGE.format(version=html.escape(version), sections="\n".join(sections),
                                                repo=repo, commit=html.escape(commit)))
    root = pathlib.Path(__file__).resolve().parents[2]
    (out / "errata.html").write_text(errata.page(errata.load(root), version, repo))
    print(f"wrote {out / 'index.html'} with {len(files)} files, and errata.html")


if __name__ == "__main__":
    sys.exit(main(sys.argv))
