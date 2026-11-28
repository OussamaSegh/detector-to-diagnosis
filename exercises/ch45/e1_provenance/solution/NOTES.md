# Exercise 45.1: notes

The starter fails four of the six tests: it reads a `Gate:` line in the body as a trailer, takes
a block broken by a blank line as trailers, accepts a failed gate and never compares the base.

Design choices:

- Git's rule, not a regular expression over the message: the trailers are the last paragraph,
  and only if every line of it is a trailer or a continuation. Chapter 36 found 191 commits whose
  review line git never parsed; a check that reads more generously than git approves records an
  auditor's tool cannot see.
- The gate's verdict is judged with its base. A `Gate: PASS ... since abc1234` on a commit that
  started from `def5678` is the verdict of another change; after a rebase, the gate is run again.
- To the questions: MiniDAQ's commit policy (version 3) requires the review trailer, a reference
  to a change request or problem report for a change to a requirement, a risk control or a
  software item, and, for an assisted change of product code, a changed
  test or a `Tests:` trailer; the `Gate:` trailer is optional, because the gate's report goes
  with the change to its reviewer and the CI result is on the commit. A team that makes it
  required gains a record in the history at the price of one more line an agent must not invent:
  the gate prints it (`tools/agent_gate.py --trailer`), and the check compares its base.
