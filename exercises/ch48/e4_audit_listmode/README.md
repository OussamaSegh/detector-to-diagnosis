# Exercise 48.4 (A): Review an agent's list-mode backprojection

**Goal.** Review a GPU kernel that a coding agent wrote for the list-mode backprojection with
time of flight, find what is wrong with it and with its test, and correct it.

**Time.** 2 hours.

**Starter.** `starter/`: the change as the agent left it, with its task and summary in
`AGENT_CHANGE.md`. The events and the CPU's backprojection are in `tests/listmode.hpp`.

**Acceptance** (`tests/test_backproject.cpp`):
- The agent's own test still passes: the total activity of a central source to 0.1%.
- For sources at the center and near the image's edges, every pixel is the CPU's to 10^-5 of
  the largest, with clean checks.
- Ten runs give the same bits as the first.

**Then** write the review in `NOTES.md`, and say which requirement of the reconstruction tool
the agent's kernel would break.
