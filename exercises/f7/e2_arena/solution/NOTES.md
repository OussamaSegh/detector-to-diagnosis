# Notes on the solution

**Alignment.** A `double` or a `std::int64_t` at an odd address is undefined behavior in C++ and
a crash on some processors; on x86 it is only slower, which is why the starter's bug passes a
quick test. The arena rounds the next free address up to the alignment asked for.

**Overflow.** The check is `start > size || n > size - start`, never `start + n > size`, which
can wrap around for a huge `n` and pass.

**Why reserve.** A `std::pmr::vector` that grows asks the arena for 1, 2, 4, ... elements, and an
arena never reuses the old blocks until `reset`: growing by doubling wastes about as much as it
keeps. One `reserve` of the largest possible size makes one allocation per batch.

**When an arena helps.** Many small objects that all die at the same moment: the work of one
batch, one request, one frame. It does not help objects with their own lifetimes; a pool of
fixed-size blocks with a free list is the tool for those. `std::pmr::monotonic_buffer_resource`
is the standard library's arena, and `std::pmr::unsynchronized_pool_resource` its pool.

**The counting `operator new`.** Replacing the global allocation functions is allowed in one
translation unit of a program, and it counts everything the program allocates, including the
standard library's. It is how a test turns "this loop does not allocate" into a fact.
