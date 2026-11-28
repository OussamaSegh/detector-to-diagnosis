# Exercise 45.3 (M): Is the gate shown to fail?

**Goal.** Read the evidence that the agent gate can reject a change, as a validation argument
needs it: not only "each known-bad change fails", but which checks have ever rejected anything,
which change only one check catches, which change no fast check catches, and whether the good
change passes. A check that rejects nothing in the library is a check with no evidence that it
can fail.

**Time.** 1.5 hours.

**What to write** (`matrix.py`), for the text of a gate matrix as
`measurements/ch45/gate_matrix.py` writes it (a header line `case CHECK... verdict expected`,
then one line per change with `X`, `.` or `s` per check, the gate's verdict and the expected
check, `none` for a good change; `#` lines and the lines after `##` are not rows):
- `parse(text)`: `(checks, rows)`, with `rows` a dict of case id to `(marks, verdict, expected)`,
  `marks` a dict of check to mark.
- `escapes(text)`: the known-bad cases (expected not `none`) that no check rejects, in order.
- `false_alarms(text)`: the good cases that some check rejects.
- `sole_catchers(text)`: a dict of check to the cases that it alone rejects, only checks that
  have one.
- `thin(text)`: the checks that reject fewer than two cases, in the header's order: each has at
  most one example of the failure it exists to find.

**Starter.** `starter/matrix.py` counts a case as caught only by the check it expects, and
treats a skipped check as a rejection.

**Acceptance** (`tests/test_matrix.py`): small matrices for each function, a skipped check that is
not a rejection, and the frozen measurement of MiniDAQ's gate (`tests/gate-matrix.txt`).

**Then, by hand.** Which change of MiniDAQ's library escapes the fast checks, and which part of
the gate is shown to catch it? Propose one known-bad change that would make the `tests` check no
longer thin, from a problem report of the project.
