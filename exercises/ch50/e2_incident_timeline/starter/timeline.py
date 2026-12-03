# SPDX-License-Identifier: MIT
"""One timeline of an incident from several clocks (Exercise 50.2, starter).

TODO: order the lines by the instants they name. This version sorts the time stamps as text,
so 09:05 at +01:00 comes after 08:10 UTC; it ignores the declared offsets and the skews, takes a
time without a zone as UTC, keeps no order for equal times and reports nothing.
"""
import re
from dataclasses import dataclass
from datetime import datetime, timedelta, timezone

STAMP = re.compile(r"(\S+(?: \d{2}:\S+)?)\s+(.*)")


@dataclass
class Source:
    name: str
    lines: list
    utc_offset: timedelta = None
    skew: timedelta = timedelta(0)


def merge(sources, gap=timedelta(minutes=10)):
    """(entries, problems)."""
    raw = []
    for source in sources:
        for line in source.lines:
            m = STAMP.match(line.strip())
            if m:
                raw.append((m.group(1), source.name, m.group(2)))
    raw.sort()
    entries = []
    for stamp, name, text in raw:
        try:
            t = datetime.fromisoformat(stamp.replace("Z", "+00:00"))
        except ValueError:
            continue
        entries.append((t.replace(tzinfo=timezone.utc), name, text))
    return entries, []


def render(entries):
    return [f"{t.isoformat()} {name}: {text}" for t, name, text in entries]
