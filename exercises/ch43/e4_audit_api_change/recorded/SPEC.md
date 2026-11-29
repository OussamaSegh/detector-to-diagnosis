# The task given to the agent

This task was written for the book.

**Change.** Add to each readout node of `status.nodes` and to the `node` event the bytes the
node has delivered in the run, `bytes`, an unsigned integer.

**The rules it must keep** (docs/formats/control-api.md and ADR 0047):

1. A change that only adds a field is compatible: the minor version goes up (4.0 to 4.1). A
   change that removes or renames a field, or changes a field's type, breaks every client that
   reads it: the major version goes up, and the change needs a change request first.
2. The lock order is the service's mutex, then the state machine's, then the bus's, then a
   subscription's. A thread that holds a lock takes only locks after it in that order.
3. The event bus calls nothing under its lock.

**Done when** the `bytes` field is in the status and in the event, the tests pass, and the
interface document says which version it is.
