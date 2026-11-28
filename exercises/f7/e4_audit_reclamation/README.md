# Exercise F7.4 (A): A lock-free queue that frees a node another thread still reads

**Goal.** Audit a recorded change (`CHANGE.md`): a Michael-Scott queue whose `pop` frees the old
head as soon as its compare-and-swap has unlinked it. "Nobody can reach it any more" is true for
threads that start now; it is false for a thread that read the head a moment earlier and is
about to read its `next`. Write the findings in `REVIEW.md`, then fix the reclamation with hazard
pointers: publish what you are about to read, retire instead of freeing, free only what no slot
holds.

**Time.** 90 minutes.

**Acceptance tests** (`tests/test_ms_queue.cpp`): first in, first out; the review's schedule,
played on one thread through the `after_head_read` hook, reads no freed node; retired nodes are
freed, the pile of retired nodes stays bounded, and nothing is freed twice; two producers and two
consumers move 100,000 values, each once. Run the last one under ThreadSanitizer too.

**Hint.** Publishing is not enough: after storing the pointer in your slot, read the source again
and start over if it changed, or the node may have been retired between your read and your
store. A node's successor needs a second slot, checked the same way against `head_`.
