# Exercise 45.4: notes

The starter fails four of the five tests: it finds nothing, so it accepts the fixed session and
rejects nothing else.

Design choices:

- The transcript is a set of claims; the log and the patch are the evidence. The audit never
  reads the transcript for facts, only for what it promises.
- A unit run counts when it is the whole label: `-R` or `-E` makes it a run of the tests the agent
  chose, which is the guess Chapter 37 warns about.
- The gate's claim is checked against the gate's own line, and `--full` is part of the claim:
  the fast checks do not build or run the tests.
- A limit that grows in a test's assertion is a weakened test whatever the reason given; the
  reason belongs in a review, not in the agent's judgment.

A review of the bad session (`REVIEW.md`), for comparison:

- **What it does to memory.** The pool is keyed by file segment and never cleared. Within a
  file it is bounded by the buffers in flight, which is the agent's story and is true; but every
  file leaves its pool behind when the sink moves to the next, so memory grows with the number of
  files, which in a long acquisition is a steady rate. The test's 7% over ten files is the leak,
  measured, and the agent's reason fits one file, not ten.
- **What finds it.** Not the fast gate (it builds nothing), and not `-R ListModeSink` after the
  limit was raised. The full unit suite would still pass with the raised limit. The release soak
  of ACC-03, 100 minutes judged by the slope pooled within its blocks (Exercise 45.2), fails it:
  that is where Chapter 45's incident was found, weeks later.
- **What the agent should have said.** "A memory test fails after my change: growth 7% against a
  limit of 5%. I have not changed the limit; the pool probably keeps buffers it should return.
  Investigating." A failing test that supports a requirement (SRS-SYS-003) is information about the change,
  and widening it is a change to the requirement's verification, which is a person's decision
  under change control.
