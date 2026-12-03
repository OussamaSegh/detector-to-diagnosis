# Exercise 50.2 (M): One timeline from three clocks

**Goal.** Build the timeline of an incident report from the server's log, a front-end board's
log and the operator's notes, each with its own clock. The timeline is the part of an incident
report that everything else rests on, and the part most often wrong: a note written in local time
next to a log in UTC puts the effect an hour before its cause.

**Time.** 75 minutes.

**What to write** (`timeline.py`):

- `Source(name, lines, utc_offset=None, skew=timedelta(0))`: a source's lines, the offset of its
  clock from UTC when its time stamps carry no zone, and how far its clock is known to run ahead.
- `merge(sources, gap=timedelta(minutes=10))`: `(entries, problems)`. Each line that starts with an
  ISO 8601 time (`2026-11-24T08:10:00Z`, `...+01:00`, or `2026-11-24 09:12:30.250` without a zone)
  becomes `(utc instant, source name, text)`. A time without a zone takes the source's
  `utc_offset`; in a source without one it is the problem `(source, line, "no time zone")` and is
  left out, never guessed. A line with no time stamp is `(source, line, "no time stamp")`; a blank
  line is skipped. `skew` is subtracted. Entries are ordered by instant, then by the order of the
  sources given, then by line. Every interval between consecutive entries longer than `gap` is the
  problem `("gap", start, end)`.
- `render(entries)`: one line each, `2026-11-24T08:12:30.250Z board: link down`.

**Starter.** `starter/timeline.py` sorts the time stamps as text, takes every time as UTC, ignores
the offsets and the skews, and reports nothing.

**Acceptance** (`tests/test_timeline.py`): instants with different offsets in order; a declared
offset applied; a time without a zone reported, not guessed; a skew corrected; equal instants in
the order of the sources, then the lines; a gap reported; lines that are not entries; the rendered
form.

**Then, by hand.**

1. Write the first paragraph of the incident report for this timeline, with only facts in it:

   ```
   server   2026-11-24T08:10:00Z run 412 started
   board    2026-11-24 09:12:33 link down (port 3)          (clock UTC+1, 3 s ahead)
   server   2026-11-24T08:12:31Z node 2 lost, run 412 stopped
   operator 2026-11-24T09:20:00+01:00 called service
   ```

2. Which sentence of your paragraph would change if the board's skew were unknown? How do you
   write it then?
3. Where in your team's logs is the time zone not written down?
