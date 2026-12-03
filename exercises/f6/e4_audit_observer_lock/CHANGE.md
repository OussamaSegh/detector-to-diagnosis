# The recorded change: "Push the acquisition's events to subscribed clients"

This change was written for the book, as a coding assistant would propose it, and is frozen
here. Review it as
you would review a colleague's change, then fix it.

## Specification given to the assistant

> Add `EventBus`, which pushes the acquisition's events (state changes and faults) to clients
> that subscribed. Clients subscribe and unsubscribe at any time, from any thread, and also from
> inside their own callback (a client that wants one event, a client that closes another's
> session). A callback may react to an event by publishing another one. Subscribers are called in
> the order they subscribed.

## Transcript (excerpt)

> **Assistant:** I added `EventBus` in `event_bus.hpp`. Every member function takes the bus's
> mutex, including `publish`, which holds it while it calls the subscribers, so the list cannot
> change while it is being walked and the bus is thread-safe. I tested two subscribers and three
> events: both received all three, in order.

## The patch

```diff
+  void publish(const std::string& event) {
+    const std::lock_guard lock{mu_};  // so that nobody subscribes or unsubscribes meanwhile
+    for (const auto& [id, cb] : subscribers_) cb(event);
+  }
```

The whole file is `starter/event_bus.hpp`. The tests give the bus an error-checking mutex
(`checked_mutex.hpp`): locking it again on the thread that holds it throws instead of hanging.
