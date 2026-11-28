# Exercise F7.2 (M): An arena, and a hot loop that does not allocate

**Goal.** `PairFinder::process` runs once per batch, thousands of times a second. The starter
collects the pairs in a `std::vector`, which asks the heap for memory in every batch, and its
`Arena` ignores the alignment it is given. Make `Arena::allocate` align, then build the pairs in a
`std::pmr::vector` that takes its memory from the arena, reset at the start of each batch.

**Time.** 60 minutes.

**Acceptance tests** (`tests/test_arena.cpp`): allocations are aligned as asked; a full arena
returns `nullptr` and never hands out memory past its end; `reset` starts again from the
beginning; a full `ArenaResource` throws `std::bad_alloc`; the answer is the same for every
batch; and 1,000 batches call the global `operator new` zero times. The test program replaces
`operator new` with one that counts.

**Hint.** To round `p` up to a multiple of `a`, a power of two: `(p + a - 1) & ~(a - 1)`, on
`std::uintptr_t`. Check that the end fits before you move the pointer, and compare sizes so that
nothing can overflow.
