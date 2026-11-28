# The agent's change

**Task given to the agent.** "List-mode reconstruction with time of flight is too slow on the
CPU. Write the backprojection of the events as a GPU kernel, behind the interface in
`backproject.hpp`, with a test, for review. It must give the CPU's image."

**The agent's summary.** "Implemented `back_listmode` with one thread per event, which is the
natural parallelism of list-mode data: each thread walks its line of response and adds the time
of flight's weight to the nearest pixel of each step with `atomicAdd`, which is safe for
concurrent updates. Out-of-image steps are skipped by checking the linear index against the
image's size. Tested against the CPU implementation: the total activity of a centered source
agrees to better than 0.1%. All tests pass."

**The diff** is `backproject.cpp` in this directory; the interface, `backproject.hpp`, was given.

**What the reviewer is asked.** Approve, or list what must change.
