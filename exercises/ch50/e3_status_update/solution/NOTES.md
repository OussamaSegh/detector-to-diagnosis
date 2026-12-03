# Exercise 50.3: notes

The starter fails eight of the twelve tests; it passes the four in which a correct update has no
problem, which is why "it found nothing" is not evidence that a checker works.

Design choices:

- The rules are checked in the order a reader meets them, and the problems come out in the order
  of the lines within each rule. The headline rules first: an update with a bad headline fails
  its reader before anything else matters.
- The relative words are one regular expression with `(?<![\w-])` and `(?![\w-])` around it, so
  "soonest" and "Monday-morning" (a hyphenated compound) are not matched, and "next  week" over
  two spaces is.
- Code spans are removed before both word checks: `QC` in backquotes is a name in the code, not
  prose.
- The definition `(QC)` counts when it is on the line of first use or earlier; the set of known
  acronyms grows as the lines are read, which is how a reader meets them.
- The ask must be on its own line starting with `Ask:` because a reader who skims finds it there.

By hand:

1. "At risk: the release candidate may be one week late, because the dead-time model fails its
   daily quality control (QC). / The coincidence sorter's change is merged and verified. The QC
   failure is in the dead-time model at count rates above 400 kcps; the cause is not known yet.
   / Ask: the physics lead, 30 minutes to review the model's input on 2026-11-25, by
   2026-11-25." Every acronym defined or gone (DT, RC), the risk first, the date absolute, the
   ask with a person and a date.
2. Whether the state is true; whether the ask is the right one or goes to the right person;
   whether the update leaves out the one thing the reader most needs (a risk to patients or to a
   delivery date). The checker reads form, not truth.
3. Usually it loses hedges and the history of the work, and gains a first line someone can repeat
   in a meeting.
