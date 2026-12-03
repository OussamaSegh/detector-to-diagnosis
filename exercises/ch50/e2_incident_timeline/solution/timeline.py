# SPDX-License-Identifier: MIT
"""One timeline of an incident from several clocks (Exercise 50.2, solution).

Each source is a list of lines that start with an ISO 8601 time. A time with a zone ("Z" or
"+01:00") is an instant; a time without one takes the source's declared offset from UTC, and in a
source without a declared offset it is reported, never guessed. A clock known to run ahead by
`skew` is corrected. The merge orders instants, keeps the order of the sources and then of the
lines for equal instants, and reports gaps longer than `gap`.
"""
import re
from dataclasses import dataclass
from datetime import datetime, timedelta, timezone

STAMP = re.compile(r"(\d{4}-\d{2}-\d{2}[T ]\d{2}:\d{2}(?::\d{2}(?:\.\d{1,6})?)?(?:Z|[+-]\d{2}:\d{2})?)\s+(.*)")


@dataclass
class Source:
    name: str
    lines: list
    utc_offset: timedelta = None
    skew: timedelta = timedelta(0)


# [snippet:instant]
def instant(stamp, source):
    """The UTC instant of a time stamp of `source`, or None if it has no zone and the source
    declares none."""
    t = datetime.fromisoformat(stamp.replace("Z", "+00:00"))
    if t.tzinfo is None:
        if source.utc_offset is None:
            return None
        t = t.replace(tzinfo=timezone(source.utc_offset))
    return t.astimezone(timezone.utc) - source.skew
# [/snippet:instant]


def merge(sources, gap=timedelta(minutes=10)):
    """(entries, problems): entries are (utc instant, source name, text) in order; problems are
    (source, line number, message) and ("gap", start, end)."""
    keyed, problems = [], []
    for s_index, source in enumerate(sources):
        for n, line in enumerate(source.lines, 1):
            if not line.strip():
                continue
            m = STAMP.match(line.strip())
            if not m:
                problems.append((source.name, n, "no time stamp"))
                continue
            t = instant(m.group(1), source)
            if t is None:
                problems.append((source.name, n, "no time zone"))
                continue
            keyed.append(((t, s_index, n), (t, source.name, m.group(2))))
    keyed.sort(key=lambda k: k[0])
    entries = [e for _, e in keyed]
    for before, after in zip(entries, entries[1:]):
        if after[0] - before[0] > gap:
            problems.append(("gap", before[0], after[0]))
    return entries, problems


def render(entries):
    """One line per entry: the UTC instant to the millisecond, the source, the text."""
    return [f"{t.strftime('%Y-%m-%dT%H:%M:%S')}.{t.microsecond // 1000:03d}Z {name}: {text}"
            for t, name, text in entries]
