# Exercise F7.3 (M): A Treiber stack, with ABA shown and then fixed

**Goal.** `IndexStack` is the free list of a node pool: a lock-free stack of node indices. Its
`pop` reads the head and the head's successor, then swaps the head for the successor with a
compare-and-swap. If, in between, other threads pop the head, pop its successor and push the head
back, the head has the same value again and the compare-and-swap succeeds: that is the ABA
problem. The starter has it. Put a tag next to the index in one 64-bit atomic word, and change it
on every successful swap.

**Time.** 60 minutes.

**Acceptance tests** (`tests/test_index_stack.cpp`): nodes come back in reverse order; the ABA
schedule, played deterministically through the `before_cas` hook, leaves the stack holding only
the nodes that are really free; and four threads taking and returning 64 nodes never hold the
same node at once. Run the last one under ThreadSanitizer too (`cmake --preset tsan`).

**Hint.** `std::atomic<std::uint64_t>` is lock-free on every 64-bit target; put the index in the
low 32 bits and the tag in the high 32 bits. A 32-bit tag wraps after four billion changes: say
why that is acceptable here, or not.
