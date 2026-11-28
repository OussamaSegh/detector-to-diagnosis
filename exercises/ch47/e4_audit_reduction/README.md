# Exercise 47.4 (A): Review an agent's block reduction

**Goal.** Review a kernel that a coding agent wrote and tested on a GPU, find what is wrong with it
and with its test, and correct it.

**Time.** 90 minutes.

**Starter.** `starter/`: the change as the agent left it, with its task and session in
`AGENT_CHANGE.md`.

**Acceptance** (`tests/test_reduce.cpp`):
- The agent's own test still passes: the total of 16,384 counts in blocks of 256.
- For 3,000 counts in blocks of 32, 64, 96, 256 and 1,000 threads, racecheck and memcheck find
  nothing and every block's sum is exact.

**Then** write the review in `NOTES.md`: each finding with its severity, its evidence and its fix,
and what the agent's test could not see.
