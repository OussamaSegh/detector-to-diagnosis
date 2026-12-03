# Exercise 51.3: notes

The starter fails five of the nine tests: it parses `src/a.cpp:x` as line 0 and accepts any
label, finds no problem in any comment, and blocks on a minor or a question.

Design choices:

- `fullmatch` on the stripped line for the whole comment (coding standard, rule 3.6), with the
  path `\S+` so that a Windows drive letter or a URL does not parse as a path and a line.
- The reasons are a list of forms, not a judgment: the check asks that the reason be written, and
  the reviewer of the review judges whether it is a good one.
- `(?<![\w-])` around the words, so that "justified" and "adjust" are not "just", and
  "non-obvious" is not "obvious".
- The verdict counts only blockers and majors, as the checklist's section 7 says: a minor or a
  question is the author's to decide.

By hand:

1. "a.cpp:88: blocker: the window is compared with < but SRS-SRT-001 says less than or equal, so
   a pair exactly at the window's edge is lost." "a.cpp:40: major: `count_` is written by the
   decoder thread and read by the status thread with no ordering (checklist section 3); a
   `std::atomic` with relaxed order is enough, since it is only a counter." "a.cpp:1: major: no
   test fails without this change (checklist item 4.1); a test with a packet exactly at the
   window would."
2. "Thank you. Which load do you have in mind: more readout nodes, a higher rate per node, or
   longer runs? The change is measured at the rates of the performance budget. If a larger case is
   in scope, can we write it down as a requirement, and I will add a benchmark for it; if it is
   not, can we make this a question and record the limit in the architecture?" It asks for the
   reason, offers a measurement, and turns a feeling into a requirement or a recorded decision.
3. Whether it is right, whether it is the most important thing to say, and whether its tone fits
   the people involved. The check removes the commonest obstacles; the rest is the reviewer.
