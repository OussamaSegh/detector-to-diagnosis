# Interfaces an agent builds on {#ch43}

::: box-why
A function's body can be rewritten tomorrow. A message's shape, the order clients may rely on, and
the order threads take locks cannot: every client and later change builds on them. An agent coding
against an undecided interface decides it in passing, to suit its task, and the next agent builds on
that. This chapter adds pushed events to MiniDAQ's control API to teach what a person decides in an
ADR first, how a new major version keeps old clients safe, and how compatibility is checked.
:::

**A day in the life.** A dozen scripts poll the server's status every 100 ms all day. An engineer
asks an agent to add pushed events. Its first change is good code. It publishes under whatever lock
is held; a slow client makes the publisher wait; the response to `start` arrives sometimes before
the `running` event, sometimes after; the snapshot is taken before the subscription is registered.
None of it shows in the diff. The engineer stops, writes an ADR, and asks again. The second change
is shorter.

**Before you start.** Chapter 6 (architecture, ADRs and the control API), Chapter 3 (concurrency),
Chapter 21 (review), F5 (concurrency and locks) and F6 (the observer pattern), and Chapters 41 and
42. Reading: about 3 hours. Exercises: 6 hours. Milestone: 4 hours. If time is short, do Exercises
43.2 and 43.4.

## What is expensive to undo

Architecture, as this book has used the word since Chapter 6, is the decisions that are expensive
to change later. This chapter has three of them, and each is built on by code its author does not
see:

- **A message's schema.** Every client reading `status.nodes[1].t_last_ps` breaks when it is
  renamed: scripts in other repositories, a hospital's integration, an operator's dashboard.
- **An ordering guarantee.** A client that reads the response to `start` and then waits for the
  `running` event hangs if the event came first and it did not read it. A client that assumes the
  event comes first acts on a state it was not told about if it comes second. Whatever the server
  does on the day a client is written becomes that client's contract.
- **A lock order.** Every later change that takes two locks must take them in the same order, or two
  threads can each hold one and wait for the other. Such a deadlock needs a timing that may come
  once a month under load, long after the review.

No single change shows these. If nobody decides them, the first implementation does, by accident. An
agent with a narrower task makes that accident likely and invisible: its task is not "design the
interface every later client relies on".

So: **the person decides the interface and writes it down before any agent codes against it.** The
record is an ADR (Chapter 6) and an interface document, both reviewed and under change control. The
agent then implements a decided interface, and its change is checked against the record instead of
being the record.

## Control API 4.0: pushed events

Up to API 3.x a client learned what the acquisition did by asking. `minidaq_ctl wait` read the
status every 100 ms. The service learned of a port's fault the same way: its monitor polled the
ports every 20 ms, so a run went on for up to 20 ms after a fault. That was MDQ-PR-006, open since
release 0.1.0. With several readout nodes (Chapter 42), a client must also learn at once that a node
was lost. CR-0044 makes the control API push events and the ports signal their faults.

ADR 0047 records four options. The two rejected ones are instructive:

- **Callbacks from the ports into the service.** A port that detects a fault calls the service,
  which stops the run. The port's thread then takes the service's mutex, so the lock order would run
  from the pipeline's threads up through the layers. The sink's I/O thread, which the service waits
  for at a run's end, could deadlock against it. Easy to write; wrong in a way no single test shows.
- **Blocking subscribers.** A full queue makes the publisher wait, so a client that stops reading
  would stop the acquisition. That breaks ADR 0003: the acquisition belongs to no client.

The decision was an **event bus with bounded queues, and a bell for the ports**. The service
publishes each change on a bus whose lock is a leaf, and each subscription has a bounded queue. A
port that detects a fault only rings a bell that wakes the service's monitor, which already owns the
fault path. The publication shows the rules in code:

```{.cpp include="minidaq/src/control/events.cpp" snippet="publish"}
```

Under its lock, the bus calls nothing but the subscription's own queue lock, next in the order. A
full queue is emptied and counted, not waited on. The subscriptions' wakes, which signal the
server's event loop, run after the bus's lock is released.

A client subscribes with a list of kinds and receives a snapshot and a sequence number, then one
line per change:

```text
-> {"api": "4.0", "id": 3, "cmd": "subscribe", "events": ["state", "fault"]}
<- {"api": "4.0", "id": 3, "ok": true, "state": "configured", "seq": 41, ...,
    "snapshot": {"state": "configured", "run_id": 6, "run": null, "fault": null, ...}}
<- {"api": "4.0", "event": "state", "seq": 42, "time_utc": "...", "state": "running",
    "from": "configured", "cause": "start", "run_id": 7}
```

The kinds are `state`, `fault`, `integrity`, `node` and `audit`; `docs/formats/control-api.md` gives
each kind's members. Each member was decided for a reason:

- An event has `seq` and no `id`, so a client tells events from responses by a member's presence.
- `time_utc` is the server's, so a person reading a log can order one server's events.
- The `node` event carries `t_last_ps` and `complete_until_ps` under the same names as
  `status.nodes`, so one client function reads both.

## The guarantees, decided first

What a client may rely on is the part of an interface hardest to see and easiest to break. ADR 0047
states six guarantees, and the interface document numbers them so a test and a reviewer can cite
each:

1. **One sequence per server.** Each published event has the number one more than the last,
   whatever its kind. A subscriber sees gaps only for kinds it did not ask for, or after an
   `events_lost` that says how many were lost.
2. **Snapshot, then deltas, with nothing between.** `subscribe` registers on the bus and takes the
   snapshot under the service's mutex, and every change of state, fault and verdict is published
   under that mutex, so no change can fall between the snapshot and the first event. The response
   carries the sequence number of the last event the snapshot already contains.
3. **A response after its events.** The server writes to every subscriber the events a command
   caused before it writes the command's response. A client that sent `start` and reads `ok` has
   already read the `running` event.
4. **Bounded queues.** A subscription holds at most 256 events, and the server stops moving events
   into a client's output while 64 KiB of it is unsent. A full queue is emptied and becomes one
   `events_lost`; the client then reads `status`. The acquisition and the other clients never wait.
5. **The verdict before the state.** At the end of a run the `integrity` event comes before the
   `state` event of the state after the run, so a client that waits for `configured` has the
   verdict when it wakes. After a fault, `state` of the fault state comes first, then `fault`,
   then `integrity`.
6. **One subscription per connection.** A second `subscribe` replaces the first; a disconnect ends
   it.

Guarantee 2 shows why the decision comes before the code. The day in the life's first change took
the snapshot, then registered: two lines in the wrong order, each correct alone. An event between
them was lost, and the client waited for a change that had already happened. The fix is a guarantee
that orders the two steps and names their lock. The subscription code takes both under the service's
lock:

```{.cpp include="minidaq/src/control/control_protocol.cpp" snippet="subscribe"}
```

Guarantee 3 lives in the server's event loop, which writes a client's pending events into its output
before every response, whether or not the client keeps up:

```{.cpp include="minidaq/src/control/control_server.cpp" snippet="write-events"}
```

Each guarantee has a test that states it. The response-after-events test subscribes two clients and
has one send `configure`. It checks that the event reached both before the response, and that a run
ending by itself delivers `integrity` before `configured`:

```{.cpp include="minidaq/tests/unit/test_control_protocol.cpp" snippet="response-after-events-test"}
```

Exercise 43.1 turns the guarantees into a checker of a client's received lines, usable by a server
test or a client in the field. It reports each broken guarantee at its line.

## The lock order of the fault path

The event bus is one of four locks the fault path can take. ADR 0047 fixes their order:

**the service's mutex, then the state machine's, then the bus's, then a subscription's.**

A thread holding one of them takes only locks after it. Three rules keep the order easy to check,
each by reading one function:

- **The bus calls nothing under its lock** except a subscription's queue, which is after it.
- **A subscription's wake runs after the lock is released** and calls nothing in the service.
- **The server holds no lock of its own when it calls the service.**

The ports are outside the order on purpose. A port detects a fault on its own thread, often holding
its own lock, and must not take the service's mutex from there (the rejected option 1). It rings a
**fault bell**:

```{.cpp include="minidaq/include/minidaq/control/ports.hpp" snippet="fault-bell"}
```

The bell's listener sets a flag under the monitor's wait mutex and notifies the condition variable
the monitor waits on. The monitor never holds that mutex while calling a port, so a port may ring
under its own lock. The fault path runs on the monitor's thread, in the declared order, without the
poll's delay.

The test of MDQ-PR-006's closure sets the monitor's period to 10 seconds, so only the bell can stop
the run in time. It rings a thousand times and requires the 99th percentile of the reaction under
5 ms (SRS-CTL-011); a repeat that waited for the poll would take 10 s. The test records the
percentile and the maximum as properties of its result, so a run leaves the numbers, not only a
pass.

MiniDAQ checks a lock order three ways:

- ThreadSanitizer, in the `tsan` preset, reports a lock-order inversion it observes in a test run,
  even when no deadlock happened.
- A review checks each function that takes two locks against the order.
- A program checks a recorded trace of lock operations against the order (Exercise 43.3). It finds
  pairs taken out of order, and cycles across threads that can deadlock even where no single thread
  breaks the order.

## A new major version, and the refusal

An incompatible change gets a new major version, and its most important behaviour is how it treats
an old client. Answering a 3.x client in the 4.0 form gives it responses it may misread. A clear
refusal with the way out costs its maintainer five minutes.

Every request names its API (since API 3.0, Chapter 6), so the server knows. The rule (SRS-CTL-022):
a request with no API version, or a major version other than 4, is refused with the code
`unsupported_api` and a message naming `docs/migration-3.0.md`. Newer minor versions and unknown
fields are accepted, so a 4.1 client works with a 4.0 server for everything 4.0 has. The version is
validated whole, with `re.fullmatch` or `std::regex_match` (coding standard rule 3.6): `"4.0 "`,
`"40.0"`, `"4"`, `"4.01"` and the number `4.0` are not versions of API 4. Exercise 43.2 writes the
check and its tests; a later change that accepts a 3.x client again fails them.

The **migration note** is the refusal's other half. `docs/migration-3.0.md` is written for a
client's maintainer, not MiniDAQ's developers: what changed, what to change and why, without reading
the code. Its API 4.0 section is short, by design. Every command, parameter, error code and status
field of 3.1 keeps its name and meaning, so a 3.x client changes its version string and nothing
else. What is new (events, their order, `status.nodes`) is additive for a client that does not use
it. The notes for Chapter 41's configuration schema and list-mode format are in the same document,
so one release has one place to read.

Writing the note before the code tests the design. A long note means the change asks a lot of every
client, which is worth knowing before it is built.

## Compatibility, checked rather than claimed

A minor version promises compatibility: fields are added, nothing is removed or renamed, no type
changes. MiniDAQ stated that rule early (ADR 0003) and learned to check it after breaking it:
MDQ-PR-012 records four groups of status fields added while every response still said API 1.0. The
check is mechanical, better done by a program than by a reviewer:

- list every field of every message before and after the change, as paths
  (`status.nodes.t_last_ps`, `event.node.complete_until_ps`);
- classify each difference as added, removed or changed in type;
- apply the version rule: anything but an addition needs a higher major version and an approved
  change request; an addition needs a higher minor version.

A rename is a removal and an addition. An agent is likely to make it in passing, because a better
name looks like an improvement. A reviewer is unlikely to see it, because the diff reads as a
tidy-up.

Exercise 43.4 audits exactly that. An agent was asked to add one field to `status.nodes` and the
`node` event. Its change adds the field. It also renames `t_last_ps` to `last_ps` in the event
because the name "reads oddly", and calls the change a minor version. And it publishes the event by
taking the bus's lock and then reading the status, which takes the service's mutex, first in the
order. Its four tests pass, with locks that do nothing. The audit runs three checks:

- comparing the interface before and after finds the removed field;
- the version rule rejects a minor version for a removal;
- running the changed code under locks that record each acquire and release finds the pair (bus,
  service) taken out of order.

None needs a judgment about the agent's intent. "Backward compatible" and "keeps the lock order" are
each checked by a program against a record a person wrote.

## The interface record as the agent's context

Once an agent works in the repository, an ADR and an interface document do a second job: they are
the context it reads before changing the interface. Chapter 44 builds the context file that points
to them, and Chapter 37 the review that checks a change against them. Three things make them useful
as context, not only as history:

- **They state rules, not only decisions.** "The bus calls nothing under its lock" is a rule an
  agent can follow and a reviewer can check. "We chose an event bus" is not.
- **They name the tests that hold each rule,** so an agent changing the code runs them and a
  reviewer sees which one would catch a breach.
- **They say what needs a change request:** a removal, a rename, a new major version. An agent that
  reads it knows which ideas are not its to make.

The record does not make an agent's change correct; it makes it checkable.

::: box-mistakes
- **Letting the first implementation decide the interface.** Decide the schema, the order and the
  lock order first, in an ADR.
- **A snapshot taken before the subscription is registered,** or outside the lock under which
  changes are published.
- **A publisher that waits for a subscriber.** A client that stops reading must not stop the
  acquisition.
- **A callback from a port into the service,** which reverses the lock order.
- **Calling out under a lock,** including a subscriber's sink under the bus's lock.
- **Answering an old client in the new form.** Refuse it, with the code and the migration note.
- **A version matched by its prefix,** which accepts `"40.0"`.
- **A rename called a tidy-up.** It is a removal and needs a major version.
- **Tests with locks that do nothing,** which cannot see a lock order.
:::

## What this leaves out

Schema languages for control messages (JSON Schema, Protocol Buffers), message brokers with
delivery guarantees, event sourcing, versioning across many services, and model-checking a lock
order are left out. Kleppmann's book below covers the first four.

::: box-regulated
- **Interfaces.** Control API 4.0 is an interface change with an approved change request before the
  code (CR-0044) and an ADR (0047); its document `docs/formats/control-api.md` is under document
  control with a history.
- **Requirements.** SRS-CTL-011, SRS-CTL-022 and SRS-CTL-042 changed; SRS-CTL-014 and SRS-CTL-024
  to SRS-CTL-026 added (SRS version 42); each guarantee has a test that names its requirement.
- **Problem reports.** MDQ-PR-006, a fault noticed up to 20 ms late, is closed by the bell and its
  test of the 99th percentile.
- **Risk.** A deadlock of the fault path would leave a run going after a fault; the lock order and
  its three rules are the design measure, ThreadSanitizer and the trace check the verification.
- **Records of this chapter.** `docs/regulatory/changes/CR-0044-control-api-4-pushed-events.md`,
  `docs/adr/0047-pushed-events-their-order-and-the-lock-order.md`, `docs/formats/control-api.md`,
  `docs/migration-3.0.md`.
:::

::: box-askteam
1. Which of our interfaces were decided by their first implementation, and is any of them written
   down?
2. What does a client of ours rely on about the order of messages, and where is it stated?
3. What is the lock order of our most complex path, and which test would see it broken?
4. How does our server treat a client of an older major version?
5. Is there a migration note for our last incompatible change, and could a client's maintainer
   follow it without reading our code?
6. How do we check that a minor version is compatible: by reading, or by a program?
7. When an agent changes one of our interfaces, what does it read first?
:::

## Exercises {.unnumbered}

**Exercise 43.1 (E): The guarantees as a checker.** *Goal:* check the lines one client received
against the guarantees of ADR 0047: sequence numbers, responses after their events, the verdict
before the state, lost events announced. *Time:* 1 hour. The starter, the acceptance tests and the
hints are in `exercises/ch43/e1_event_order/`.

**Exercise 43.2 (E): A refusal that keeps old clients safe.** *Goal:* write the version check of
control API 4.0 and its refusal, with the code, the request's id and the migration note. *Time:* 1
hour. The starter, the acceptance tests and the hints are in `exercises/ch43/e2_version_refusal/`.

**Exercise 43.3 (M): A lock order checked from a trace.** *Goal:* check a recorded trace of lock
operations against the declared order and find the cycles across threads that can deadlock. *Time:*
2 hours. The starter, the acceptance tests and the hints are in `exercises/ch43/e3_lock_order/`.

**Exercise 43.4 (A): A compatible change that is not.** *Goal:* audit a recorded agent change to API
4.0 that claims to be compatible and to keep the lock order: compare the interface before and after,
apply the version rule, and run the changed code under recording locks. *Time:* 2 hours. The
starter, the acceptance tests and the hints are in `exercises/ch43/e4_audit_api_change/`.

## MiniDAQ milestone: pushed events on a decided interface {.unnumbered}

::: box-milestone
**Goal.** Clients learn of every change by an event, in an order they can rely on, the ports signal
their faults without a poll, and an old client is refused with the way to migrate; every guarantee
and the lock order were decided in an ADR before the code.
**Start:** tag `ch42`. **End:** tag `ch43`.
:::

1. Write ADR 0047 with the event schema, the six guarantees and the lock order, and CR-0044 with
   every impact section; have both approved before the code.
2. Add the event bus with bounded queues, `subscribe` and `unsubscribe`, the event lines and the
   responses after their events; the bell for the ports; `minidaq_ctl wait` and `events`.
3. Refuse every request whose major version is not 4 with `unsupported_api` and the migration note;
   write `docs/migration-3.0.md`'s section for control clients.
4. Add a test for each guarantee, the test of the bell's reaction time, and run the `tsan` preset.
5. Close MDQ-PR-006, and add Exercises 43.1 to 43.4.

**Definition of done.** `EventBus.*`, the server's event tests, the service's signalled-fault test
and the protocol's version tests pass, also under ThreadSanitizer; a 3.x request is refused with the
migration note; MDQ-PR-006 is closed with its evidence; every starter of the chapter fails; the gate
passes. Tag `ch43`.

## Summary {.unnumbered}

- A schema, an ordering guarantee and a lock order are built on by code their author never sees;
  undecided, the first implementation decides them by accident.
- The person writes them in an ADR and an interface document before any agent codes against them.
- API 4.0 pushes events from a bus with bounded queues; a slow client loses events, is told, and
  never slows the acquisition.
- Six numbered, tested guarantees: one sequence, snapshot then deltas, responses after their
  events, bounded queues, the verdict before the state, one subscription per connection.
- Lock order: service, state machine, bus, subscription. Ports ring a bell instead of calling in.
- A new major version refuses old clients with a code and the migration note; versions are matched
  whole.
- A program checks compatibility: fields before and after, the version rule, and the lock order
  under recording locks.

## Further reading {.unnumbered}

- M. Nygard, "Documenting Architecture Decisions", 2011, the origin of the ADR form.
- M. Kleppmann, *Designing Data-Intensive Applications*, O'Reilly, 2017, chapters 4 (encoding and
  evolution) and 11 (stream processing).
- Semantic Versioning 2.0.0, <https://semver.org>.
- The ThreadSanitizer documentation of the Clang project, on lock-order inversion reports.
