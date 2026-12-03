# The recorded change: "Balance events between two writer stores"

This change was written for the book, as a coding assistant would propose it, and is frozen
here. Review it as
you would review a colleague's change, then fix it.

## Specification given to the assistant

> Add `move_events(from, to, n)`, which moves up to `n` waiting events from one store to
> another, so that the two writer threads of a dual-ring scanner stay balanced. Each store has
> its own mutex. Any thread may call it, for any two stores, in either direction. It returns how
> many events it moved.

## Transcript (excerpt)

> **Assistant:** I added `move_events` in `stores.hpp`. It takes the lock of `from`, then the lock
> of `to`, so the two counts change together and no event is lost or counted twice. I ran a
> stress test with two threads that each moved events from ring 1 to ring 2 and back 20,000
> times in a row; the total was always the same, and the test never hung.

## The patch

```diff
+inline std::size_t move_events(Store& from, Store& to, std::size_t n) {
+  const std::lock_guard a{from.mu_};
+  const std::lock_guard b{to.mu_};
+  const std::size_t k = n < from.events_ ? n : from.events_;
+  from.events_ -= k;
+  to.events_ += k;
+  return k;
+}
```

The whole file is `starter/stores.hpp`.
