# 0047. Pushed events, their order, and the lock order of the fault path

Date: 2026-11-29
Status: Accepted

## Context

Up to API 3.x a client learns what the acquisition does by asking: `minidaq_ctl wait` reads the
status every 100 ms, and a script that waits for the end of a run does the same. The service
learns of a port's fault the same way: its monitor polls the ports every 20 ms, so a run goes on
for up to 20 ms after a fault (MDQ-PR-006, open since 0.1.0). With several readout nodes
(CR-0047) a client must also learn at once that a node was lost. CR-0044 makes the control API
push events and the ports signal their faults; this record decides, before the code, what an
event stream guarantees and which thread may take which lock, because both are what a client
and a reviewer build on (Chapter 43).

## Options

1. **Callbacks from the ports into the service.** A port that detects a fault calls the service,
   which stops the run. The port's thread then takes the service's mutex: the lock order would
   run from the pipeline's threads up through the layers, and the sink's I/O thread, which the
   service waits for at the end of a run, could deadlock against it.
2. **The server polls the service** for changes and turns them into events. No new lock, but the
   delay stays, and the server would compare whole statuses to find what changed.
3. **An event bus with bounded queues, and a bell for the ports.** The service publishes each
   change on a bus whose lock is a leaf; each subscription has a bounded queue; a port only
   rings a bell that wakes the monitor, which already owns the fault path.
4. **Blocking subscribers.** As option 3, but a full queue makes the publisher wait. A client
   that stops reading would then stop the acquisition.

## Decision

Option 3.

- **One sequence per server.** Every published event takes the next number, whatever its kind.
  A subscriber of some kinds sees gaps only for the kinds it did not ask for; within its kinds,
  never one twice and never one out of order.
- **Snapshot, then deltas.** `subscribe` registers on the bus and takes the snapshot (state,
  run, fault, integrity) under the service's mutex; every state, fault and verdict is published
  under that mutex, so nothing can fall between the snapshot and the first event. The response
  carries the sequence number of the last event before the subscription.
- **A response after its events.** The server, single-threaded, writes to every subscriber the
  events a command caused before it writes the command's response. A client that sent `start`
  and reads `ok` has already read the `running` event.
- **Bounded queues: 256 events.** A full queue is emptied and counted; the subscriber's next
  read starts with one `events_lost` event (how many, and the last number lost), after which it
  reads the status to resynchronize. The server also stops moving events into a client's output
  once 64 KiB of it is unsent, so a client that does not read costs at most that and its queue.
  Publishing never waits (ADR 0003: the acquisition belongs to no client).
- **The lock order:** the service's mutex, then the state machine's, then the bus's, then a
  subscription's. The bus calls nothing under its lock; a subscription's wake (the server's
  eventfd) runs after the lock is released and calls nothing in the service. The server holds
  no lock of its own when it calls the service.
- **The bell.** A port gets a listener (`set_fault_listener`) and calls it under the bell's own
  mutex when it detects a fault on its own thread; the listener sets a flag under the monitor's
  wait mutex and notifies its condition variable, which the monitor already waits on with its
  period. A port may ring while it holds its own lock: the monitor never holds the wait mutex
  while it calls a port. Clearing the listener waits for a ring in progress, so the service
  clears it before it is destroyed. A port that cannot ring returns false and is polled.
- **Kinds:** `state`, `fault`, `integrity`, `node` (CR-0047) and `audit`. Subscribing needs the
  observer role, as `status` does.

## Consequences

### Positive

- A fault stops the run within milliseconds instead of 20 ms; MDQ-PR-006 closes.
- `minidaq_ctl wait` and every script that waits no longer poll the server.
- The guarantees are testable one by one: `EventBus.*`, `ControlServer.AResponseFollowsTheEventsItsCommandCaused`,
  `ControlServer.ASubscriberThatNeverReadsLosesEventsAndSlowsNobody`, and the fault tests under
  ThreadSanitizer.

### Negative

- A new major version of the API (4.0): every 3.x client is refused with the migration note.
- Two more locks in class B code, whose order is a rule a reviewer must check in every change to
  the service, the bus or a port.
- A slow subscriber loses events and must resynchronize; the stream is not a log. The audit
  trail remains the record.
