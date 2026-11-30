# CR-0044: Control API 4.0, pushed events and an event-driven fault path

The decision records (ADR X-a to X-d) and the new requirements take the next free numbers when
they are merged; the requirements named here are the existing ones.

| Field | Value |
|---|---|
| Status | implemented |
| Requested | 2026-11-29, by the software lead (roadmap 3.0.0, Theme M) |
| Source | problem report MDQ-PR-006; improvement, roadmap 3.0.0, Theme M and Chapter 43 |
| Decision | approved, 2026-11-29, by the coordinator under the software lead's standing delegation (2026-11-23) |
| Commits | d34ca42 (control API 4.0), 0caf136 (static analysis), merged in d246ef9 |

## Description

The control API changes once, to version 4.0, so that a client is told what happens instead of
asking for it, and the service reacts to a port's fault when the port detects it instead of at
its next poll.

1. **Subscriptions** (item `protocol`). A new command, `subscribe`, with the list of event kinds
   the client wants (`state`, `fault`, `integrity`, `node`, `audit`). Its response holds the
   service's current snapshot (state, run, fault, integrity) and the sequence number `seq` of the
   last event already contained in it. From then on the server writes, on the same connection,
   event lines that have no `id` and have an `event` member:

   ```text
   -> {"api":"4.0","id":3,"cmd":"subscribe","events":["state","fault"]}
   <- {"api":"4.0","id":3,"ok":true,"state":"configured","seq":41,"snapshot":{...}}
   <- {"api":"4.0","event":"state","seq":42,"time_utc":"...","state":"running","run_id":7}
   <- {"api":"4.0","event":"fault","seq":43,"time_utc":"...","source":"detector","fault":"..."}
   ```

   `unsubscribe` ends it. Subscribing needs the observer role, as `status` does.
2. **Ordering guarantees**, decided in ADR X-a before the code: one sequence number per server,
   increasing by 1 for each event the service publishes; a subscriber receives its kinds in that
   order, never one twice, and a gap only with an `events_lost` event that says how many; a
   command's response is written after every event that the command caused (so a client that
   sent `start` and reads `ok` has already read the `running` event, when subscribed); the
   snapshot in `subscribe`'s response and the events after its `seq` together give every
   change, with nothing missed between them.
3. **A bounded queue per subscriber.** A client that does not read is never allowed to slow the
   service or the server: each subscription holds at most 256 events; when it is full the queue
   is emptied, the client gets one `events_lost` event with the count, and must read `status` to
   resynchronize. The acquisition does not wait for any client (ADR 0003 stays true).
4. **The event-driven fault path** (item `service`), which closes MDQ-PR-006. A port gets a
   listener from the service: when the detector, the sink or the hardware detects a fault on its
   own thread, it rings the listener, which only wakes the service's monitor thread; the monitor
   then checks the ports and stops the run at once. The listener takes no lock of the service and
   calls nothing in it, so the lock order of the service does not change: the bell is a
   condition variable that the monitor already waits on. The 20 ms poll stays as the fallback
   for a port that cannot ring (a port written before 4.0, a test double).
5. **The lock order**, decided in ADR X-a and documented in the architecture: the service's
   mutex, then the state machine's, then the event bus's, which is a leaf (no call out of it,
   no other lock taken under it). The server's thread never holds a lock of its own while it
   calls the service; it is woken by an eventfd when a subscriber's queue gets an event.
6. **Major version 4.** `configure` takes a configuration of schema 3.0 (CR-0045); `status` gains
   `nodes` (CR-0047) and an integrity verdict that can name a lost node; a request that names
   API 3.x is refused with `unsupported_api` and the migration note
   `docs/migration-3.0.md`. Every other command, parameter, error code and status field keeps
   its name and meaning.
7. **`minidaq_ctl wait STATE [SECONDS]`** subscribes to `state` and `fault` events and returns
   when the event comes, instead of reading `status` every 100 ms; `minidaq_ctl events` prints
   the events of a subscription, one line each, until interrupted or a deadline.

Not in this change: events over a second transport (a message bus); a history of past events
beyond the snapshot; clients written in other languages (Python's `analysis` package reads
files, not the API).

## Reason

MDQ-PR-006 has been open since 0.1.0: a run continues for up to 20 ms after a port's fault,
because the monitor polls. Each review kept it open because the fix needed a callback across the
layers and a new lock order to prove in class B code, for a run that ends in a fault anyway. The
roadmap's last release closes every open item, and Part XI needs the event path as its worked
example of an interface that a person decides before an agent builds on it (Chapter 43). Pushed
events also let `minidaq_ctl wait` and every script that waits stop polling the server, which
with several nodes (CR-0047) is how a client learns that a node was lost without reading `status`
in a loop.

If it is not made, MDQ-PR-006 stays open at the final release, which the roadmap's acceptance
refuses, and Chapter 43 has no interface to teach on.

## Impact analysis

### Requirements

Changed:

- **SRS-CTL-011**: "When a port reports a fault, the acquisition service shall stop the run,
  enter the fault state within 5 ms of the port's report when the port signals it and within
  one monitor period otherwise, report the fault in its status, and accept only `reset` until
  the fault is cleared."
- **SRS-CTL-022**: the version it names becomes 4 (the refusal names `docs/migration-3.0.md`).
- **SRS-CTL-042**: "The control client's `wait` shall subscribe to the state and fault events,
  return with the status `0` when the given state is reached, `1` at the deadline or on a fault
  when the state waited for is not the fault state, without reading the status more than once."

Added (control group, next free numbers):

- The control protocol shall answer `subscribe` with a snapshot of the state, the run, the fault
  and the integrity verdict and the sequence number of the last event the snapshot contains, and
  then send the subscribed events with sequence numbers that increase by one, none missing
  unless an `events_lost` event says how many.
- The control server shall write the response of a command after every event that the command
  caused, to every subscriber of those events.
- When a subscriber's queue holds 256 events, the control server shall discard them, send the
  subscriber one `events_lost` event with their number, and neither slow the acquisition nor
  delay any other client.
- A port shall signal a fault it detects on its own thread to the acquisition service without
  calling into the service or taking its locks.

Repeated: SRS-CTL-001, 002, 010 to 013, 020 to 023, 030 to 035, 040 to 044 (the protocol and the
service as a whole), SRS-SEC-* that cover the roles and the authentication (subscribe needs an
observer), SRS-PLT-001/002 (the server's heartbeat with the new wake).

### Software items and safety class

`protocol` (class B): the new commands, the event lines, the version. `server` (class B): the
subscriber queues, the eventfd wake, writing events. `service` (class B): the event bus, the
listener of the ports, the publishing of the events. `control` adapters (class B): the UDP
detector, the list-mode sink and the hardware port ring the listener. `ctl` (class A): `wait`
and `events`. No item's class or segregation changes.

### Risk

- H-01 and H-05 keep their controls. The event-driven fault path shortens the delay between a
  port's fault and the end of the run from at most 20 ms to at most 5 ms; RC-01's verdict does
  not change (a faulted run is incomplete whatever the delay), so no estimate changes, as the
  evaluation of MDQ-PR-006 said.
- New cause of H-05 (a hung server): a client that does not read its events could fill the
  server's memory or block its loop. Control: the bounded queue and `events_lost` (requirement
  above), verified by a test with a client that never reads.
- New cause of H-05: a deadlock between a port's thread, the monitor and the server. Control: the
  lock order of ADR X-a, the listener that takes no lock but the monitor's wait mutex, verified
  under ThreadSanitizer (preset `tsan`) with the fault injection tests, and the watchdog (RC-32)
  as before.
- H-08 (unauthorized control): events can carry the audit trail's entries; `subscribe` needs
  the observer role and goes through the same authentication, and the threat model's review
  (STRIDE of the control interface) gets a row for the event stream (information disclosure).

### SOUP

None. nlohmann/json and OpenSSL are used as before.

### Interfaces and data formats

Control API 4.0, not compatible with 3.x: a client of 3.x is refused with a message that names
`docs/migration-3.0.md`, never served with a guess. The ICD of the control interface (the
protocol's header comment and its document under `docs/formats/`, new: `control-api.md`) gets
version 4.0. The configuration (schema 3.0, CR-0045) and the list-mode format (CR-0046) change in
their own CRs; this one depends on CR-0045 for `configure`.

### Documents

The SRS (the requirements above); the risk file (the new causes of H-05, the controls'
evidence); the threat model (the event stream); the architecture (the event bus and the lock
order); ADR X-a (event schema, ordering, queue bound, lock order), written and accepted before
the code; `docs/formats/control-api.md` 4.0; `docs/migration-3.0.md` (API section); the problem
reports (MDQ-PR-006 closed); the known anomalies (MDQ-PR-006 removed); the CHANGELOG; Chapter 43
and the chapters that show API 3 (6, 16, 17, 19, 21, 38) updated where they show a request.

### Regulatory

The intended use does not change. The fault reaction is a safety-relevant function; it gets
faster, and the risk estimate does not change. A major version of a control interface is a
change a notified body would see in the technical documentation; MiniDAQ is a teaching project
with no clearance, and the text says what a manufacturer would assess (a change to the
interface of a connected device, IEC 62304 section 8 and the FDA's guidance on deciding when to
submit a 510(k) for a software change).

## Verification

- Unit tests of the protocol: `subscribe` and its snapshot, sequence numbers, `unsubscribe`, the
  observer role, API 3.x refused with the migration note (the old form refused clearly).
- Unit tests of the server: a command's response after its events; a subscriber that never
  reads gets `events_lost` while another client and the acquisition go on; a disconnect during a
  subscription.
- Fault injection: a detector double that rings its listener; with a monitor period of 10 s the
  service is in `error` within 5 ms of the fault (measured over 1,000 repeats, maximum recorded),
  which only the event path can do; the same with a port that does not ring, within one period.
- ThreadSanitizer (preset `tsan`) on the service, server and fault tests.
- `minidaq_ctl wait` system test: it returns on the event, reads `status` at most once.
- `docs.interfaces` and `tools.agent_gate --full`; MDQ-PR-006's closure verified by its tests.

The tests that verify it include `EventBus.NumbersEveryEventAndGivesEachSubscriptionItsKinds`,
`EventBus.AFullQueueBecomesOneEventsLostAndPublishingNeverWaits`,
`EventBus.ADroppedSubscriptionIsForgottenAndPublishersRaceSafely`,
`ControlProtocol.SubscribeAnswersWithASnapshotAndTheSequence`,
`ControlProtocol.VersioningAndMalformedInput`,
`ControlServer.AResponseFollowsTheEventsItsCommandCaused`,
`ControlServer.ASubscriberThatNeverReadsLosesEventsAndSlowsNobody`,
`AcquisitionService.ASignalledFaultStopsTheRunWithoutWaitingForThePoll`,
`AcquisitionService.AFaultOfAPortThatCannotSignalIsFoundAtTheNextPoll`,
`AcquisitionService.PublishesItsStateFaultAndVerdictInOrder`,
`SlowControl.RingsItsFaultListenerOnceAFaultHasLatched` and
`ClientAndServer.test_wait_returns_on_the_event_without_reading_the_status`.

## Implementation notes

- The requirements added are SRS-CTL-014 (a port signals its fault), SRS-CTL-024 (subscribe and
  the sequence), SRS-CTL-025 (a response after its events) and SRS-CTL-026 (the bounded queue);
  SRS-CTL-011, SRS-CTL-022 and SRS-CTL-042 are changed (SRS version 42). ADR X-a is ADR 0047.
- The 5 ms of SRS-CTL-011 is verified as the 99th percentile of 1,000 repeats, with every
  repeat under 100 ms (a fiftieth of the poll's 10 s in the test) and the maximum recorded as a
  test property: a test that asserted the maximum would fail on a loaded CI runner for reasons
  that are not the software's.
- Besides the bounded queue, the server stops moving events into a client's output while 64 KiB
  of it is unsent, so that the queue, not the output buffer, is what fills for a client that
  does not read; before a response, the events are always moved, so that ordering holds.
- The `node` kind is accepted now and published by CR-0047.
- H-05's sequence names the two new causes, and RC-13 gains SRS-CTL-026; the threat model's
  T-09 and T-11 name the event stream (version 21). The architecture description is version 30.

## Decision

Approved on 2026-11-29 by the coordinator, under the software lead's standing delegation of
2026-11-23 ("I am the customer, you are the planner and builder, you approve and decide").
ADR X-a is the next free ADR at its merge.
