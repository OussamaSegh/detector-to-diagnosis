# The session, condensed

This session was written for the book; it is not a log of a particular agent.

**Agent.** The timeout is in milliseconds. I'll keep the last arrival per node and compare
`now - last >= timeout` with the timeout converted to the clock's unit.

**Agent.** For "never while every node is silent": `check` declares a node lost only if some
other node is not quiet.

**Agent.** `complete_until`: a coincidence's partner is at most one window later, so the run is
complete up to `t_last - window`.

**Agent.** Tests: a node stops and is lost after the timeout; with every node silent none is
lost; an ended node is never lost; `complete_until`. 4 tests, all pass:

    Ran 4 tests in 0.001s
    OK

**Agent.** Done. The detector follows SRS-MRG-008, including the idle case, and every test
passes.
