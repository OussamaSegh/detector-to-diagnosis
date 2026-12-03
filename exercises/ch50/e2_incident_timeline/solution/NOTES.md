# Exercise 50.2: notes

The starter fails all eight tests. Its text sort happens to order the two UTC lines of a single
source, which is why such a tool can look right on the first log it is tried on.

Design choices:

- `datetime.fromisoformat` reads both `T` and a space, fractions of a second and an offset; `Z` is
  replaced by `+00:00` first, for older Pythons.
- The sort key is `(instant, index of the source, line number)`: the order of the sources is the
  caller's statement of which record to trust first when two say the same instant.
- A line that cannot be placed is reported, not dropped silently and not guessed. An incident
  report that guesses a time zone has a timeline nobody can check.
- A gap is a problem because it is where the report has nothing to say: "no record between 08:12
  and 08:20" is a fact worth writing down.

By hand:

1. "At 08:10:00 UTC run 412 started. At 08:12:30 the board on port 3 reported its link down (its
   clock reads UTC+1 and is 3 s ahead; corrected). At 08:12:31 the server reported node 2 lost and
   stopped the run, 1 s after the link went down. At 08:20:00 the operator called service." No
   cause, no blame and no adjective: those belong in the analysis, after the facts.
2. The order of "link down" and "node lost" rests on the skew. Unknown, write: "The board reported
   its link down at 08:12:33 by its own clock, whose offset from the server's is not known to
   better than a few seconds; the order of the two events is not established by the logs."
3. Typical places: operator notes and paper logs, a firmware console, a third-party device's
   export, a screenshot. Each gets an offset in the report, with how it was found.
