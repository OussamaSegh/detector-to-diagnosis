#!/usr/bin/env python3
"""Measures how easy the book's running text is to read, and checks the limits of book/docs/STYLE.md.

Usage:
    prose.py report [FILE...]   one line per chapter: words, sentences, mean length, long sentences,
                                record identifiers per 1,000 words, colons and semicolons
    prose.py check  [FILE...]   exit status 1 if a chapter is over a limit of STYLE.md
    prose.py long FILE [N]      the sentences of FILE over N words (default 40), longest first

Without FILE, check also tests rule 14: each "On the job" box has 3 to 9 numbered steps and is
linked from Find it fast. Without FILE, every chapter and appendix listed in book/book.txt and every solutions chapter in
book/solutions.txt. Running text is what a reader reads as sentences: code, tables, figure blocks,
headings, block quotes, box fences and "Regulated" boxes (which cite records on purpose) are left
out.
"""
import re
import statistics
import sys
from pathlib import Path

BOOK = Path(__file__).resolve().parent.parent

# The limits of book/docs/STYLE.md, rule by rule. A chapter over one fails the check.
LIMITS = {
    "mean": 20.0,        # rule 1: the average sentence, in words
    "longest": 40,       # rule 1: no sentence longer than this
    "long_share": 0.05,  # rule 1: at most this share of sentences over 35 words
    "ids": 8.0,          # rule 5: record identifiers per 1,000 words of running text
}
# Rules 11 and 12: these never appear in the text.
BANNED = [
    (re.compile(r"^### The intuition\s*$", re.M), 'a "The intuition" heading'),
    (re.compile(r"assumption:\s+confirm", re.I), 'the old marker "assumption: confirm"; write "ask your team"'),
]

RECORD = re.compile(
    r"\b(?:MDQ-PR-\d+|CR-\d{4}|SRS-[A-Z]+-\d+|HZ?-\d+|RC-\d+|E-\d{3}|ADR \d{4}|ADR \d+|CAPA-\d+|TL-\d+|"
    r"ACC-\d+|SOUP-\d+|TH-\d+|SR-\d+)\b")
ABBREVIATIONS = re.compile(r"\b(?:e\.g|i\.e|etc|vs|cf|Fig|No|Dr|approx)\.$")


def sources(listing):
    return [BOOK / line.strip() for line in (BOOK / listing).read_text().splitlines()
            if line.strip() and not line.startswith("#")]


def default_files():
    files = [p for p in sources("book.txt")
             if "/front/" not in str(p) and not p.name.startswith("part") and p.name != "photo-credits.md"]
    return files + sources("solutions.txt")


def running_text(text):
    """The paragraphs of running text, each as one line of plain words."""
    lines, out, para = text.splitlines(), [], []
    fence, skip_box, depth = False, False, 0

    def flush():
        if para:
            out.append(" ".join(para))
            para.clear()

    for line in lines:
        s = line.strip()
        if s.startswith("```"):
            fence = not fence
            flush()
            continue
        if fence:
            continue
        m = re.match(r"^(:{3,})\s*(\S*)", s)
        if m:
            flush()
            if m.group(2) and not m.group(2).startswith(":"):
                depth += 1
                if m.group(2) in ("box-regulated", "{.box-regulated}"):
                    skip_box = depth
            else:
                if skip_box == depth:
                    skip_box = False
                depth = max(0, depth - 1)
            continue
        if skip_box:
            continue
        # A block quote quotes another document (a requirement's exact text): not the book's prose.
        if not s or s.startswith(("#", "|", "<", ">", "\\", "!", "{=")) or s in ("---",):
            flush()
            continue
        if re.match(r"^([-*+]|\d+\.)\s", s):
            flush()
            s = re.sub(r"^([-*+]|\d+\.)\s+", "", s)
        para.append(s)
    flush()
    cleaned = []
    for p in out:
        p = re.sub(r"`[^`]*`", "CODE", p)
        p = re.sub(r"\$[^$]*\$", "MATH", p)
        p = re.sub(r"\]\([^)]*\)", "]", p)
        p = re.sub(r"\{[^}]*\}", "", p)
        p = re.sub(r"[*_\[\]]", "", p)
        cleaned.append(p)
    return cleaned


def sentences(paragraph):
    parts, current = [], []
    for token in paragraph.split():
        current.append(token)
        if re.search(r"[.!?][\"')\u201d]*$", token) and not ABBREVIATIONS.search(token):
            parts.append(" ".join(current))
            current = []
    if current:
        parts.append(" ".join(current))
    # A label such as "Ties." or a bullet's bold lead-in is not a sentence of its own.
    return [p for p in parts if len(p.split()) > 2]


def bare_listings(text):
    """Rule 13: a code listing that follows another with nothing but blank lines between them."""
    found, after_code, fence = [], False, False
    for number, line in enumerate(text.splitlines(), 1):
        if line.startswith("```"):
            if not fence and after_code and not line.startswith("```{.figure"):
                found.append(f"line {number}: a listing right after another, without a lead-in sentence")
            fence = not fence
            after_code = not fence and not line.startswith("```{.figure")
            continue
        if not fence and line.strip():
            after_code = False
    return found


def measure(path):
    text = path.read_text()
    paras = running_text(text)
    sents = [s for p in paras for s in sentences(p)]
    lengths = [len(s.split()) for s in sents] or [0]
    words = sum(len(p.split()) for p in paras) or 1
    joined = " ".join(paras)
    return {
        "words": words,
        "sentences": len(sents),
        "mean": statistics.mean(lengths),
        "longest": max(lengths),
        "long_share": sum(n > 35 for n in lengths) / max(1, len(sents)),
        "ids": 1000 * len(RECORD.findall(joined)) / words,
        "colons": 1000 * len(re.findall(r":\s", joined)) / words,
        "semicolons": 1000 * joined.count(";") / words,
        "banned": [why for rx, why in BANNED if rx.search(text)] + bare_listings(text),
        "sents": sents,
    }


def steps_boxes():
    """Rule 14: every On the job box has 3 to 9 steps and is linked from Find it fast."""
    found = open((BOOK / "src/front/find-it-fast.md"), encoding="utf-8").read()
    problems, count = [], 0
    for path in sorted((BOOK / "src").rglob("*.md")):
        text = path.read_text(encoding="utf-8")
        for m in re.finditer(r'^::: \{\.box-steps #(steps-[\w-]+) title="On the job: [^"]+"\}\n(.*?)^:::$',
                             text, re.M | re.S):
            count += 1
            steps = len(re.findall(r"^\d+\. ", m.group(2), re.M))
            if not 3 <= steps <= 9:
                problems.append(f"{name(path)}: box {m.group(1)} has {steps} steps, not 3 to 9")
            if f"(#{m.group(1)})" not in found:
                problems.append(f"{name(path)}: box {m.group(1)} is not linked from Find it fast")
        if text.count("{.box-steps") != len(re.findall(r'^::: \{\.box-steps #steps-[\w-]+ title="On the job: ', text, re.M)):
            problems.append(f"{name(path)}: a box-steps without an id or an \"On the job: \" title")
    return count, problems


def name(path):
    try:
        return str(path.relative_to(BOOK))
    except ValueError:
        return str(path)


def main(argv):
    if len(argv) < 2 or argv[1] not in ("report", "check", "long"):
        print(__doc__)
        return 2
    mode = argv[1]
    if mode == "long":
        path, limit = Path(argv[2]), int(argv[3]) if len(argv) > 3 else 40
        for s in sorted(measure(path)["sents"], key=lambda s: -len(s.split())):
            if len(s.split()) > limit:
                print(f"{len(s.split()):3}  {s}")
        return 0
    files = [Path(a).resolve() for a in argv[2:]] or default_files()
    failures = 0
    for path in files:
        m = measure(path)
        over = [f"{k} {m[k]:.2f} > {v}" if isinstance(v, float) else f"{k} {m[k]} > {v}"
                for k, v in LIMITS.items() if m[k] > v] + m["banned"]
        if mode == "report":
            print(f"{name(path)[:48]:48} words {m['words']:5}  mean {m['mean']:4.1f}  longest {m['longest']:3}  "
                  f">35 {m['long_share']:.2f}  ids {m['ids']:4.1f}  colons {m['colons']:4.1f}  "
                  f"semicolons {m['semicolons']:4.1f}{'  OVER' if over else ''}")
        elif over:
            print(f"{name(path)}: " + "; ".join(over))
        failures += bool(over)
    if mode == "check" and len(argv) == 2:
        count, problems = steps_boxes()
        for p in problems:
            print(p)
        print(f"prose: {count} On the job boxes, {len(problems)} problem(s)")
        failures += len(problems)
    if mode == "check":
        print(f"prose: {len(files) - failures} of {len(files)} files within the limits of book/docs/STYLE.md")
    return 1 if mode == "check" and failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
