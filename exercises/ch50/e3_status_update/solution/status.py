# SPDX-License-Identifier: MIT
"""Checks a status update a reader can act on (Exercise 50.3, solution).

The rules, in the order a reader needs them:

1. The first line starts with the state: Done:, On track:, At risk: or Blocked:, and has at most
   25 words, so the reader who stops there knows the outcome.
2. An At risk or Blocked update has a line "Ask: who, what, by YYYY-MM-DD", with a date that is
   not in the past: the reader knows what is needed from whom, and by when.
3. No relative time ("tomorrow", "next week", "ASAP"): an update is read later than it is written.
4. An acronym is defined at its first use, as "quality control (QC)", unless it is in the
   glossary; identifiers such as CR-0042 and code spans are not acronyms.
"""
import re
from datetime import date

STATES = ("Done:", "On track:", "At risk:", "Blocked:")
MAX_WORDS = 25
RELATIVE = ("today", "tonight", "tomorrow", "yesterday", "soon", "asap", "eod", "this week",
            "next week", "last week", "next month", "monday", "tuesday", "wednesday",
            "thursday", "friday", "saturday", "sunday")
RELATIVE_RE = re.compile(r"(?<![\w-])(" + "|".join(r"\s+".join(map(re.escape, w.split()))
                                                    for w in RELATIVE) + r")(?![\w-])", re.I)
ACRONYM = re.compile(r"(?<![\w-])([A-Z]{2,})s?(?![\w-])")
DEFINED = re.compile(r"\(([A-Z]{2,})\)")
CODE = re.compile(r"`[^`]*`")
BY_DATE = re.compile(r"\bby (\d{4}-\d{2}-\d{2})\b")


# [snippet:check]
def check(text, today, glossary=()):
    """[(line, message)] for every rule the update breaks, in the order of the lines."""
    lines = text.splitlines()
    numbered = [(n, line) for n, line in enumerate(lines, 1) if line.strip()]
    if not numbered:
        return [(1, "the update is empty")]
    problems = []
    first_n, first = numbered[0]
    state = next((s for s in STATES if first.startswith(s)), None)
    if state is None:
        problems.append((first_n, "the first line does not start with Done:, On track:, At risk: or Blocked:"))
    words = len(first.split())
    if words > MAX_WORDS:
        problems.append((first_n, f"the first line has {words} words; keep it to {MAX_WORDS}"))
    if state in ("At risk:", "Blocked:"):
        problems.extend(_ask(numbered, today))
    known = set(glossary)
    for n, line in numbered:
        plain = CODE.sub("", line)
        for m in RELATIVE_RE.finditer(plain):
            problems.append((n, f"relative time '{m.group(1)}': give the date"))
        known.update(DEFINED.findall(plain))
        relative = {m.group(1).upper() for m in RELATIVE_RE.finditer(plain)}
        for m in ACRONYM.finditer(plain):
            word = m.group(1)
            if word not in known and word not in relative:
                problems.append((n, f"'{word}' is used before it is defined"))
                known.add(word)
    return problems
# [/snippet:check]


def _ask(numbered, today):
    asks = [(n, line) for n, line in numbered if line.startswith("Ask:")]
    if not asks:
        return [(numbered[0][0], "a Blocked or At risk update has no line 'Ask: who, what, by YYYY-MM-DD'")]
    n, line = asks[0]
    m = BY_DATE.search(line)
    if not m:
        return [(n, "the ask has no date 'by YYYY-MM-DD'")]
    if date.fromisoformat(m.group(1)) < today:
        return [(n, f"the ask's date {m.group(1)} is before today")]
    return []
