# Exercise 46.4 (A): Review an agent's parallel backprojection

**Goal.** Review a change that a coding agent proposed: it parallelizes a backprojection, its
own test passes, and it reports a speed-up. Find what is wrong with the change and with the test
that let it through, then correct the code.

**Time.** 2 hours.

**The change.** `starter/AGENT_CHANGE.md` holds the task, an excerpt of the session and the
patch; `starter/backproject.cpp` is the patch applied. The threads and the image come from
`tests/harness.hpp`: `ex::parallel_chunks`, and `ex::AuditedImage`, which records which thread
wrote each pixel, the way ThreadSanitizer records the accesses of a whole program.

**What to write.**
- `NOTES.md`: your review, as you would write it on a pull request. Each finding with what is
  wrong, the evidence, and the fix. Say which of the agent's claims hold.
- `backproject.cpp`: the corrected backprojection, with the same interface.

**Acceptance** (`tests/test_backproject.cpp`):
- The agent's test (`AgreesWithTheSerialOneToOnePercent`), unchanged, still passes.
- No pixel is written by two threads, with 2, 3, 4 and 8 threads.
- The image is the serial backprojection to 1e-12 relative, for 1 to 8 threads, in 20 runs each.
- 20 runs on 4 threads give the same bits.

The starter passes the first test and fails the other three.

**Then.** The harness's atomics keep the race from being undefined behavior, so ThreadSanitizer
does not see it here. Copy the starter's loop into a small program that adds into a plain
`std::vector<double>`, build it with `-fsanitize=thread`, and run it. Read the first report:
which two accesses race, on which line, and in which memory?
