# Exercise F6.4 (A): An observer that calls back under its own lock

**Goal.** Audit the recorded change in `CHANGE.md`: a coding assistant wrote `EventBus`, which
holds its mutex while it calls the subscribers, and said that this makes it thread-safe. Find
what is wrong before you run anything, write your findings in `REVIEW.md` (each finding: what,
where, the input that shows it, the fix), then fix `starter/event_bus.hpp` until the acceptance
tests pass.

**Time.** 45 minutes.

**Acceptance tests** (`tests/test_event_bus.cpp`), with an error-checking mutex that throws
instead of hanging when a thread locks it twice:
- every subscriber receives the event, in order;
- a subscriber may unsubscribe itself, or subscribe another, from its callback;
- a callback may publish a follow-up event;
- a subscriber removed by an earlier callback is not called later in the same event.

**What to look for.** What does the callback in the specification's examples call, and which
mutex does that function take?
