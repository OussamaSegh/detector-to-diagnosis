# Exercise F6.3 (M): A visitor over control requests

**Goal.** Control requests are a `std::variant` of four types. The starter's `handle` asks the
variant for each type in turn with `std::holds_alternative`, and when `SetThreshold` was added
nobody added it there: the request is answered "unknown request". Rewrite `handle` with
`std::visit` and an overload set, so that the compiler refuses a request type nobody handles, and
write `describe`, a second visitor over the same requests, for the audit trail.

**Time.** 45 minutes.

**Acceptance tests** (`tests/test_requests.cpp`): starts, stops and status; a threshold is set
only between runs and only on a channel that exists; every request is described.

**Then try it.** Add a fifth type to the variant and build. Read the error the compiler gives for
your `handle`, then the absence of one for the starter's.
