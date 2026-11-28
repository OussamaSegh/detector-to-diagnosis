#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Starts a change request or a problem report with the next free number (roadmap 3.0.0,
Theme P; Chapter 44).

Two of the steps an agent is most often asked to take on the record are mechanical: take the
next number, copy the template, fill the date. Done by hand, or by an agent's judgment, they go
wrong in the ways the records show: a number taken twice by two branches, a field left out,
a report without the evaluation the check requires. This tool does the mechanical part and
nothing else; what the record says is written by a person, or by an agent and reviewed. The
slash commands `/change-request` and `/problem-report` (`.claude/commands/`) are thin wrappers
around it.

  new_record.py ROOT cr TITLE [--source TEXT] [--by ROLE] [--date YYYY-MM-DD]
      writes docs/regulatory/changes/CR-NNNN-<slug>.md from template.md, status proposed
  new_record.py ROOT pr TITLE --item ITEM --found TEXT [--date YYYY-MM-DD]
      appends an open report MDQ-PR-NNN to docs/regulatory/problem-reports.json

The new problem report is deliberately incomplete: its description, evaluation and decision
say TODO and its safety relevance is null, so `tools/anomalies.py ROOT --check` fails until a
person has evaluated it. The tool never closes, approves or numbers anything that exists, and
refuses a title already used. It prints the path or the ID it wrote.

Exit status 0 on success, 1 if it refuses, 2 on a usage error.
"""
import argparse
import datetime
import json
import pathlib
import re
import sys

CHANGES = pathlib.Path("docs/regulatory/changes")
REPORTS = pathlib.Path("docs/regulatory/problem-reports.json")
CR_FILE = re.compile(r"CR-(\d{4})-[\w-]+\.md")
PR_ID = re.compile(r"MDQ-PR-(\d{3})")
DATE = re.compile(r"\d{4}-\d{2}-\d{2}")
TODO = "TODO(record): "


class Refused(Exception):
    pass


def slug(title):
    words = re.findall(r"[a-z0-9]+", title.lower())
    return "-".join(words)[:60].strip("-") or "change"


# [snippet:next_cr]
def next_cr(root):
    """The next free change request number: one more than the highest file's, so that a
    withdrawn request's number is never reused."""
    numbers = [int(m.group(1)) for p in (root / CHANGES).glob("CR-*.md")
               if (m := CR_FILE.fullmatch(p.name))]
    return max(numbers, default=0) + 1
# [/snippet:next_cr]


def new_cr(root, title, source, by, date):
    if not title.strip() or "\n" in title:
        raise Refused("a change request needs a one-line title")
    for p in (root / CHANGES).glob("CR-*.md"):
        first = p.read_text(encoding="utf-8").split("\n", 1)[0]
        if first.split(": ", 1)[-1].strip().lower() == title.strip().lower():
            raise Refused(f"{p.name} already has the title {title!r}")
    template = (root / CHANGES / "template.md").read_text(encoding="utf-8")
    n = next_cr(root)
    text = template.replace("# CR-NNNN: Title in a few words", f"# CR-{n:04d}: {title.strip()}", 1)
    text = text.replace("| Requested | YYYY-MM-DD, by role |", f"| Requested | {date}, by {by} |", 1)
    text = text.replace("| Source | problem report, CAPA, requirement change or improvement |",
                        f"| Source | {source} |", 1)
    path = root / CHANGES / f"CR-{n:04d}-{slug(title)}.md"
    with open(path, "x", encoding="utf-8") as f:  # "x": never overwrite
        f.write(text)
    return path.relative_to(root).as_posix()


def found_text(found, date):
    """How it was found, dated: a text that already starts with a date keeps its own."""
    found = found.strip()
    return found if DATE.match(found) else f"{date}, {found}"


def new_pr(root, title, item, found, date):
    if not title.strip() or not item.strip() or not found.strip():
        raise Refused("a problem report needs a title, an item and how it was found")
    path = root / REPORTS
    data = json.loads(path.read_text(encoding="utf-8"))
    reports = data["reports"]
    if any(r.get("title", "").strip().lower() == title.strip().lower() for r in reports):
        raise Refused(f"a problem report already has the title {title!r}")
    numbers = [int(m.group(1)) for r in reports if (m := PR_ID.fullmatch(r.get("id", "")))]
    rid = f"MDQ-PR-{max(numbers, default=0) + 1:03d}"
    reports.append({
        "id": rid,
        "title": title.strip(),
        "found": found_text(found, date),
        "item": item.strip(),
        "status": "open",
        "affects": [],
        "capa": "",
        "description": TODO + "what happens, where, and the evidence",
        "evaluation": {"safety_relevant": None,
                       "rationale": TODO + "a person evaluates whether it is relevant to safety"},
        "decision": TODO + "what is decided about it, by whom",
    })
    # Appended as text, so that the rest of the file keeps its layout and the diff is the new
    # report only.
    text = path.read_text(encoding="utf-8")
    end = re.search(r"\n(\s*)\}\s*\n\s*\]\s*\}\s*$", text)
    if not end:
        raise Refused(f"{REPORTS.as_posix()} does not end with its list of reports")
    pad = end.group(1)
    entry = "\n".join(pad + line for line in
                      json.dumps(reports[-1], indent=2, ensure_ascii=False).splitlines())
    new = text[:end.start()] + "\n" + pad + "},\n" + entry + "\n" + pad[:-2] + "]\n}\n"
    if json.loads(new) != data:
        raise Refused("the appended report would not read back as written")
    path.write_text(new, encoding="utf-8")
    return rid


def main(argv):
    ap = argparse.ArgumentParser(description="Starts a change request or a problem report.")
    ap.add_argument("root")
    ap.add_argument("kind", choices=["cr", "pr"])
    ap.add_argument("title")
    ap.add_argument("--source", default="improvement")
    ap.add_argument("--by", default="software lead")
    ap.add_argument("--item", default="")
    ap.add_argument("--found", default="")
    ap.add_argument("--date", default=datetime.date.today().isoformat())
    try:
        a = ap.parse_args(argv[1:])
    except SystemExit:
        return 2
    if not DATE.fullmatch(a.date):
        print(f"--date must be YYYY-MM-DD, not {a.date!r}", file=sys.stderr)
        return 2
    root = pathlib.Path(a.root).resolve()
    try:
        if a.kind == "cr":
            print(new_cr(root, a.title, a.source, a.by, a.date))
        else:
            print(new_pr(root, a.title, a.item, a.found, a.date))
    except (Refused, FileExistsError) as e:
        print(f"refused: {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
