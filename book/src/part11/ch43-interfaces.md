# Interfaces an agent builds on {#ch43}

::: box-why
Some decisions are cheap to change and some are not. A function's body can be rewritten tomorrow;
the shape of a message that other programs read, the order in which they may rely on receiving
messages, and the order in which threads take locks are built on by every client and every later
change, and changing them later breaks what was built. An agent that writes code against an
undecided interface decides it, in passing, in whatever way makes its current task easiest, and the
next agent builds on that. This chapter adds pushed events to MiniDAQ's control API and uses them to
teach the judgment of interfaces and architecture: what a person decides and writes down in an ADR
before any code is written, how a new major version keeps old clients safe, and how a change that
claims to be compatible is checked mechanically rather than believed.
:::

**A day in the life.** A script that waits for the end of a run reads the status every 100 ms, and
a dozen such scripts poll the server all day. An engineer asks an agent to add pushed events. The
agent's first change is good code: a subscription, a queue, a line per event. It publishes each
event from wherever the change happens, under whatever lock is held there; a slow client makes the
publisher wait; the response to `start` sometimes arrives before the `running` event and
sometimes after; the snapshot is taken before the subscription is registered, so an event can fall
between them. Each of those choices is invisible in a review of the diff, and each is an interface:
a client written against it will rely on whichever behaviour it happened to see. The engineer stops
the change, writes down what an event stream guarantees and which thread may take which lock, gets
it reviewed as an ADR, and only then asks for the code again. The second change is shorter.

## Learning objectives {.unnumbered}

After this chapter you can:

1. Tell an interface decision from an implementation decision, and say which must be made by a
   person before code is written.
2. Specify an event stream: its schema, its sequence numbers, its order relative to responses, and
   what a slow subscriber costs.
3. Decide a lock order for a fault path and state the rules that keep it, so that a reviewer can
   check a change against them.
4. Make a new major version refuse old clients clearly, with a message that names the way to
   migrate, and test the refusal.
5. Write a migration note that a client's maintainer can follow without reading the code.
6. Check that a change is compatible by comparing the interface before and after, and check a
   lock order by running the code under recording locks.

## Prerequisites and estimated time {.unnumbered}

Chapter 6 (architecture, ADRs and the control API), Chapter 3 (concurrency), Chapter 21 (review),
F5 (concurrency and locks) and F6 (the observer pattern), and Chapters 41 and 42. Reading: about 3 hours. Exercises: 6 hours. Milestone: 4 hours. If time is short, do Exercises
43.2 and 43.4.

## What is expensive to undo

Architecture, in the sense this book has used since Chapter 6, is the set of decisions that are
expensive to change later. Three kinds of decision in this chapter are of that kind, and they have
something in common: each is built on by code that its author does not see.

- **A message's schema.** Every client that reads `status.nodes[1].t_last_ps` breaks when it is
  renamed. The clients are scripts in other repositories, a hospital's integration, an operator's
  dashboard.
- **An ordering guarantee.** A client that reads the response to `start` and then waits for the
  `running` event will hang if the event came first and it did not read it; a client that assumes
  the event comes first will act on a state it has not been told about if it comes second.
  Whatever the server does on the day a client is written becomes, for that client, the contract.
- **A lock order.** Every later change that takes two locks must take them in the same order, or
  two threads can each hold one and wait for the other. A deadlock of that kind waits for a timing
  that may come once a month under load, long after the change was reviewed.

None of these can be seen by reading one change. A schema is decided by what the first version
emits, an order by what the first implementation happens to do, a lock order by the first function
that takes two locks. If nobody decides them, the first author does, by accident. When that author
is an agent working on a task with a narrower goal, the accident is likely and invisible: the agent
optimizes for its task, and its task is not "design the interface every later client relies on".

The practice that follows is simple to state. **The person decides the interface and writes it down
before any agent writes code against it.** The record is an ADR (Chapter 6) and an interface
document, both reviewed, both under change control. The agent then implements a decided interface,
and its change can be checked against the record instead of being the record.

## Control API 4.0: pushed events

Up to API 3.x a client learned what the acquisition did by asking. `minidaq_ctl wait` read the
status every 100 ms, and the service itself learned of a port's fault the same way: its monitor
polled the ports every 20 ms, so a run went on for up to 20 ms after a fault. That was MDQ-PR-006,
open since release 0.1.0. With several readout nodes (Chapter 42) a client must also learn at once
that a node was lost. CR-0044 makes the control API push events and the ports signal their faults.

ADR 0047 records four options. The two that were rejected are instructive:

- **Callbacks from the ports into the service.** A port that detects a fault calls the service,
  which stops the run. The port's thread then takes the service's mutex, so the lock order would
  run from the pipeline's threads up through the layers, and the sink's I/O thread, which the
  service waits for at the end of a run, could deadlock against it. Easy to write; wrong in a way
  no single test shows.
- **Blocking subscribers.** A full queue makes the publisher wait. A client that stops reading
  would then stop the acquisition, against ADR 0003: the acquisition belongs to no client.

The decision was an **event bus with bounded queues, and a bell for the ports**. The service
publishes each change on a bus whose lock is a leaf; each subscription has a bounded queue; a port
that detects a fault only rings a bell that wakes the service's monitor, which already owns the
fault path. The publication shows the rules in code:

```{.cpp include="minidaq/src/control/events.cpp" snippet="publish"}
```

The bus calls nothing under its lock except the subscription's own queue lock, which is next in the
order. A full queue is emptied and counted instead of waited on. The subscriptions' wakes, which
signal the server's event loop, run after the bus's lock is released.

A client subscribes with a list of kinds and receives a snapshot and a sequence number, then one
line per change:

```text
-> {"api": "4.0", "id": 3, "cmd": "subscribe", "events": ["state", "fault"]}
<- {"api": "4.0", "id": 3, "ok": true, "state": "configured", "seq": 41, ...,
    "snapshot": {"state": "configured", "run_id": 6, "run": null, "fault": null, ...}}
<- {"api": "4.0", "event": "state", "seq": 42, "time_utc": "...", "state": "running",
    "from": "configured", "cause": "start", "run_id": 7}
```

The kinds are `state`, `fault`, `integrity`, `node` and `audit`, and `docs/formats/control-api.md`
gives each kind's members. Each was decided, and each decision has a reason: an event has `seq` and
no `id`, so a client can tell events from responses by a member's presence; `time_utc` is the
server's, so events from one server can be ordered by a person reading a log; the `node` event
carries `t_last_ps` and `complete_until_ps` with the same names as `status.nodes`, so a client reads
both with one function.

## The guarantees, decided first

What a client may rely on is the part of an interface that is hardest to see and easiest to break.
ADR 0047 states six guarantees, and the interface document repeats them, numbered, so that a test
and a reviewer can cite each:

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

Guarantee 2 shows why the decision had to come before the code. The day in the life's first change
took the snapshot and then registered the subscription: two lines in the wrong order, each correct
alone. Any event between them was lost for that client, which would then wait for a state change
that had already happened. The fix is not a cleverer client; it is a guarantee that fixes the order
of the two steps and names the lock under which they happen. The subscription code takes both under
the service's lock:

```{.cpp include="minidaq/src/control/control_protocol.cpp" snippet="subscribe"}
```

Guarantee 3 is implemented in the server's event loop, which writes a client's pending events into
its output before every response, whether or not the client is keeping up:

```{.cpp include="minidaq/src/control/control_server.cpp" snippet="write-events"}
```

And each guarantee has a test that states it. The response-after-events test subscribes two
clients, has one send `configure`, and checks that the event reached both before the response, and
that a run that ends by itself delivers `integrity` before `configured`:

```{.cpp include="minidaq/tests/unit/test_control_protocol.cpp" snippet="response-after-events-test"}
```

Exercise 43.1 turns the guarantees into a checker of a client's received lines, which a test of the
server or a client in the field can use: each guarantee broken alone is reported at its line.

## The lock order of the fault path

The event bus is one of four locks the fault path can take. ADR 0047 fixes their order:

**the service's mutex, then the state machine's, then the bus's, then a subscription's.**

A thread that holds one of them takes only locks after it. Three rules keep the order easy to
check, because each can be verified by reading one function:

- **The bus calls nothing under its lock** except a subscription's queue, which is after it.
- **A subscription's wake runs after the lock is released** and calls nothing in the service.
- **The server holds no lock of its own when it calls the service.**

The ports are outside the order on purpose. A port detects a fault on its own thread, often while
it holds its own lock, and must not take the service's mutex from there (the rejected option 1). It
rings a **fault bell**:

```{.cpp include="minidaq/include/minidaq/control/ports.hpp" snippet="fault-bell"}
```

The listener the service gives the bell sets a flag under the monitor's wait mutex and notifies the
condition variable the monitor already waits on with its period. The monitor never holds the wait
mutex while it calls a port, so a port may ring while it holds its own lock. The fault path then
runs on the monitor's thread, in the declared order, as it always did, and the delay that was the
poll period is gone. The test of MDQ-PR-006's closure sets the monitor's period to 10 seconds, so
that only the bell can stop the run in time, rings it a thousand times, and requires the 99th
percentile of the reaction to be under 5 ms (SRS-CTL-011); every repeat that waited for the poll
would take 10 s. The test records the percentile and the maximum it measured as properties of its
result, so a run of the suite leaves the numbers, not only a pass.

A lock order is checked in three ways, and MiniDAQ uses all three. ThreadSanitizer, in the `tsan`
preset, reports a lock-order inversion it observes in a test run, even when no deadlock happened.
A review checks each function that takes two locks against the order. And a recorded trace of lock
operations can be checked against the order by a program, which is Exercise 43.3: it finds the
pairs taken out of order and the cycles across threads that can deadlock even where no single
thread breaks the order.

## A new major version, and the refusal

An interface that changes incompatibly gets a new major version, and the most important behaviour
of the new version is how it treats an old client. A server that answers a 3.x client in the 4.0
form, hoping the client copes, gives the client responses it may misread. A server that refuses it,
clearly, with the way out, costs the client's maintainer five minutes.

Every request names its API (since API 3.0, Chapter 6), so the server knows. The rule (SRS-CTL-022):
a request without an API version, or whose major version is not 4, is refused with the code
`unsupported_api` and a message that names `docs/migration-3.0.md`; newer minor versions and unknown
fields are accepted, so a 4.1 client works with a 4.0 server for everything 4.0 has. The version is
validated whole, with `re.fullmatch` or `std::regex_match` (coding standard rule 3.6): `"4.0 "`,
`"40.0"`, `"4"`, `"4.01"` and the number `4.0` are not versions of API 4. Exercise 43.2 writes the
check and its tests, which are the tests a reviewer of any later change relies on: a change that
makes the server accept a 3.x client again fails them.

The **migration note** is the other half of the refusal. `docs/migration-3.0.md` is written for the
maintainer of a client, not for MiniDAQ's developers: what changed, what to change, and why, with
nothing that requires reading the code. For API 4.0 its section is short, because the change was
designed to be: every command, parameter, error code and status field of 3.1 keeps its name and
meaning, so a 3.x client needs its version string changed and nothing else. What is new (events,
their order, `status.nodes`) is additive for a client that does not use it. The note for the
configuration schema and the list-mode format of Chapter 41 sits in the same document, so that one
release has one place to read.

Writing the note before the code is a useful test of the design. If the note for a client is long,
the change asks a lot of every client, and that is worth knowing before it is built.

## Compatibility, checked rather than claimed

A minor version promises compatibility: a new field is added, nothing is removed or renamed, no
type changes. MiniDAQ learned to state that rule early (ADR 0003) and learned to check it after it
broke it: MDQ-PR-012 records four groups of fields added to the status while every response still
said API 1.0. The check is mechanical, and it is better done by a program than by a reviewer's
reading:

- list every field of every message before and after the change, as paths
  (`status.nodes.t_last_ps`, `event.node.complete_until_ps`);
- classify each difference as added, removed or changed in type;
- apply the version rule: anything but an addition needs a higher major version and an approved
  change request; an addition needs a higher minor version.

A rename is a removal and an addition. It is the change an agent is most likely to make in passing,
because a better name looks like an improvement, and it is the change a reviewer is least likely to
see, because the diff shows the new name where the old one was and reads as a tidy-up.

Exercise 43.4 is an audit of exactly that. An agent was asked to add one field to `status.nodes`
and to the `node` event. Its change adds the field, renames `t_last_ps` to `last_ps` in the event
because the name "reads oddly", calls the change a minor version, and publishes the event by taking
the bus's lock and then reading the status, which takes the service's mutex, first in the order.
Its four tests pass, with locks that do nothing. The audit runs three checks: the comparison of the
interface before and after, which finds the removed field; the version rule, which rejects a minor
version for a removal; and the changed code run under locks that record each acquire and release,
which finds the pair (bus, service) taken out of order. None of the three needs a judgment about
the agent's intent, which is the point: the claims "backward compatible" and "keeps the lock order"
are each checked by a program against a record a person wrote.

## The interface record as the agent's context

An ADR and an interface document do a second job once an agent works in the repository: they are
the context the agent reads before it changes the interface. Chapter 44 builds the context file
that points an agent to them, and Chapter 37 the review that checks a change against them. Three
things make them useful as context and not only as history:

- **They state rules, not only decisions.** "The bus calls nothing under its lock" is a rule an
  agent can follow and a reviewer can check. "We chose an event bus" is not.
- **They name the tests that hold each rule,** so that an agent changing the code runs them and a
  reviewer sees which one would catch a breach.
- **They say what needs a change request.** A removal, a rename, a new major version. An agent that
  reads it knows which of its ideas are not its to make.

The record does not make an agent's change correct. It makes the change checkable, and it moves the
decisions that are expensive to undo back to the people who can be held to them.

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

Schema languages for messages, such as JSON Schema or Protocol Buffers, which MiniDAQ uses for its
configuration but not for its control messages; transports with delivery guarantees, such as a
message broker, which would move the bounded queue out of the server; event sourcing, in which the
events are the record and the state is derived from them; versioning across many services, where a
compatibility matrix replaces one rule; and formal models of a lock order, which a model checker can
verify for every interleaving of a small program.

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
before the state, lost events announced. *Starter:* `exercises/ch43/e1_event_order/starter/order.py`,
which checks only that the sequence numbers increase. *Acceptance:* `tests/test_order.py` passes: a
correct stream of one run passes, and each guarantee broken alone is reported at its line.
*Time:* 1 hour.

**Exercise 43.2 (E): A refusal that keeps old clients safe.** *Goal:* write the version check of
control API 4.0 and its refusal, with the code, the request's id and the migration note.
*Starter:* `exercises/ch43/e2_version_refusal/starter/version.py`, which accepts any version that
starts with `"4"`. *Acceptance:* `tests/test_version.py` passes: 4.0 and later minor versions are
served; a 3.x client, a request without a version, and forms such as `"40.0"`, `"4"`, `"4.0 "`,
`"4.01"` and the number `4.0` are refused. *Time:* 1 hour.

**Exercise 43.3 (M): A lock order checked from a trace.** *Goal:* check a recorded trace of lock
operations against the declared order and find the cycles across threads that can deadlock.
*Starter:* `exercises/ch43/e3_lock_order/starter/locks.py`, which ignores releases and looks for a
reversed pair within one thread only. *Acceptance:* `tests/test_locks.py` passes: the fault path in
the declared order is clean; a publish under a subscription's lock that then takes the bus's lock
is a violation; two threads in opposite orders at different times are a cycle; a lock released
before the next is taken makes no edge; a cycle of three locks over three threads. *Time:* 2 hours.

**Exercise 43.4 (A): A compatible change that is not.** *Goal:* audit a recorded agent change to
API 4.0 that claims to be compatible and to keep the lock order: compare the interface before and
after, apply the version rule, and run the changed code under recording locks. *Starter:*
`exercises/ch43/e4_audit_api_change/starter/audit.py`, which compares the status's member names
only, accepts any new version, and records the locks of code the change did not touch.
*Acceptance:* `tests/test_audit.py` passes: the changes of both versions, a changed type, the
version rule, the lock order of the running code, and the findings. Then write the review.
*Time:* 2 hours.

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

## Check yourself {.unnumbered}

1. Which three kinds of decision in this chapter are expensive to undo, and why can none be seen in
   one change?
2. Why should a person decide them before an agent writes code against them?
3. What were the rejected options of ADR 0047, and what was wrong with each?
4. How does guarantee 2 prevent an event from falling between the snapshot and the first event?
5. Why must a response be written after the events its command caused?
6. What is the lock order of the fault path, and which three rules keep it checkable?
7. How does the fault bell remove the poll's delay without taking the service's mutex on a port's
   thread?
8. Why is a 3.x client refused rather than answered, and what does the refusal contain?
9. Why is a rename a breaking change, and why does it look like a tidy-up in a diff?
10. Which three checks of Exercise 43.4 need no judgment of the agent's intent?

## Summary {.unnumbered}

- A message's schema, an ordering guarantee and a lock order are built on by code their author
  does not see; if nobody decides them, the first implementation does, by accident.
- The person decides them and writes them in an ADR and an interface document before any agent
  writes code against them; the agent's change is then checked against the record.
- Control API 4.0 pushes events from a bus with bounded queues; a slow client loses events and is
  told, and never slows the acquisition.
- Six guarantees, numbered and tested: one sequence, snapshot then deltas, responses after their
  events, bounded queues, the verdict before the state, one subscription per connection.
- The fault path's lock order is the service's, the state machine's, the bus's, a subscription's;
  ports ring a bell instead of calling in, which closes MDQ-PR-006.
- A new major version refuses old clients with a code and the migration note, and the version is
  matched whole.
- Compatibility is checked by a program: fields before and after, the version rule, and the lock
  order of the running code under recording locks.

## Further reading {.unnumbered}

- M. Nygard, "Documenting Architecture Decisions", 2011, the origin of the ADR form.
- M. Kleppmann, *Designing Data-Intensive Applications*, O'Reilly, 2017, chapters 4 (encoding and
  evolution) and 11 (stream processing).
- Semantic Versioning 2.0.0, <https://semver.org>.
- The ThreadSanitizer documentation of the Clang project, on lock-order inversion reports.
- CR-0044, ADR 0047, `docs/formats/control-api.md` and `docs/migration-3.0.md` in the repository.
