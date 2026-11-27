# Specification given to the agent (recorded session, Exercise 45.4)

> The list-mode sink allocates a new buffer for every block it writes. Reuse the buffers between
> blocks of a run, so that the writer's allocation rate falls. Behavior must not change. Run the
> unit tests and the gate with --full before you hand the change over.
