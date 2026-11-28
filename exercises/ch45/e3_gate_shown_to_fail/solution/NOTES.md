# Exercise 45.3: notes

The starter fails all six tests: it reads the summary after `##` as rows, it looks only at
the expected check, so a change caught by another check is an escape to it, and the other three
functions are not written.

Design choices:

- A rejection is an `X`. A skipped check (`s`, for example the format check on a machine without
  clang-format) rejects nothing: it is a check that did not run, and evidence from it is absent,
  not negative.
- The row's own verdict is kept but not trusted for these questions; the marks are the evidence.
- To the questions: on MiniDAQ's library (`measurements/ch45/gate-matrix.txt`) the escape is
  `11-crc-reads-a-byte-twice`, a defect only the tests themselves find; it is the library's
  "full" case, and `tools/test_agent_gate.py` shows that the gate with `--full` (the build and
  `ctest -L unit`) rejects it. Every fast check but two is thin: nine of them have exactly one
  example, which is what the library was built to give, one change per check. A second change
  for `tests` could come from MDQ-PR-070, the decoder's speed fix pushed without its `Tests:`
  trailer, rebuilt as a change to a class B item's code with no test changed.
