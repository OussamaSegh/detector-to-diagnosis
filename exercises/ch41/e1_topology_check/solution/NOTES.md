# Exercise 41.1: notes

The starter fails all five tests (it also crashes on input it does not expect). It accepts `"East"`'s prefix-free cousins
(`"east node"`, `"east\n"`) because `re.match` anchors only the start; it never sees a block that
two nodes read, because its set of seen blocks is per node; and nothing asks whether every block
is read, which is the rule that matters most: a block no node reads is a sector of the detector
that no run will ever contain.

Design choices:

- The blocks are expanded first and checked as a list, so that one rule covers numbers and
  ranges alike, and a block read twice is reported where it is read the second time.
- `True` is not a block: in Python it is an integer, in JSON it is not.
- The unread blocks are one problem, not 72: the first one is named, with the count.
- Every rule of the README is one statement of the code. That is the point of the exercise: a
  specification whose every sentence is a test leaves an implementer, a person or an agent,
  nothing to fill in.
