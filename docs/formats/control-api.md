# Control API 4.0: the interface between MiniDAQ's server and its clients

Version 3 of this document, for control API 4.0 (MiniDAQ 3.0.0). Owner: software lead.
Status: approved for release 3.0.0, 2026-11-30, given by the coordinator under the software lead's standing delegation (2026-11-15 and 2026-11-23), in writing on 2026-11-30 at 07:00 UTC.
Changes: CR-0044 (ADR 0047), CR-0047 (ADR 0050); MDQ-PR-122. The code is the reference where this text is silent:
`minidaq/include/minidaq/control/control_protocol.hpp`, its tests in
`minidaq/tests/unit/test_control_protocol.cpp` and `test_events.cpp`.

## 1. Transport

Newline-delimited JSON over TCP, one JSON object per line, UTF-8, at most 64 KiB per request.
The server listens on 127.0.0.1:7700 by default; beyond loopback it requires TLS 1.3 and tokens
(ADR 0014). A connection that has not authenticated within 10 s is closed.

## 2. Requests and responses

Every request is an object with `api` (a string `"4.<minor>"`), `cmd`, and an optional `id`
that the response echoes unchanged. A request whose `api` is missing, not a string, or of
another major version is refused with the code `unsupported_api` and a message that names
`docs/migration-3.0.md`. Unknown fields are ignored; a newer minor version is accepted.

```text
-> {"api": "4.0", "id": 7, "cmd": "start"}
<- {"api": "4.0", "id": 7, "ok": true, "state": "running"}
<- {"api": "4.0", "id": 8, "ok": false, "state": "running", "error": {"code": "illegal_transition", "message": "cannot start in state running"}}
```

| Command | Role | Parameters | Response besides `ok` and `state` |
|---|---|---|---|
| `hello` | none | | `server`, `simulator`, `auth`, `commands`, `events` (the kinds) |
| `auth` | none | `token` | `identity`, `role` |
| `status` | observer | | `status` (the fields of `status_fields`) |
| `diagnostics` | observer | `events` (0 to 1,024) | `diagnostics` |
| `subscribe` | observer | `events`: a non-empty list of kinds | `seq`, `events`, `snapshot` |
| `unsubscribe` | observer | | `subscribed` (whether there was a subscription) |
| `configure` | operator | `config` (schema 3.0) | |
| `start`, `stop`, `reset` | operator | | |

Error codes: `bad_request`, `unsupported_api`, `unauthenticated`, `forbidden`,
`unknown_command`, `illegal_transition`, `config_error` (with `details`, a list of `path` and
`message`), `device_error`, `busy`.

### The readout nodes in the status (CR-0047)

`status.nodes` is `null` for a topology of one node. For several, it lists each node in the
topology's order:

| Member | Meaning |
|---|---|
| `name`, `blocks` | as in the configuration's topology |
| `state` | `delivering`, `silent` (every node is silent), `lost` or `ended` |
| `singles` | singles the node delivered and the merge kept |
| `foreign_singles` | singles of a crystal the node does not read: counted and dropped, a loss |
| `after_loss` | singles that arrived after the node was declared lost: dropped |
| `last_ps` | the latest time the node delivered, in the true time; `null` before its first |
| `t_last_ps`, `complete_until_ps` | a lost node only: its last delivered time, and the time up to which the run's coincidences are complete |

A lost node makes the run incomplete: the integrity verdict lists `/nodes/N/lost` among its
losses and names the node in `lost_nodes`, each with `node`, `name`, `t_last_ps` and
`complete_until_ps`. The service stops the run, closes the sink with that verdict in the run
record, and then enters the fault state with the fault `node <name> lost` (ADR 0050).

## 3. Events

After `subscribe`, the server also writes event lines on the same connection. An event line
has `event` and `seq` and no `id`:

```text
-> {"api": "4.0", "id": 3, "cmd": "subscribe", "events": ["state", "fault"]}
<- {"api": "4.0", "id": 3, "ok": true, "state": "configured", "seq": 41, "events": ["state", "fault"], "snapshot": {"state": "configured", "run_id": 6, "run": null, "fault": null, "integrity": {"complete": true, "losses": []}}}
<- {"api": "4.0", "event": "state", "seq": 42, "time_utc": "2026-11-29T08:00:00.000Z", "state": "running", "from": "configured", "cause": "start", "run_id": 7}
```

| Kind | Members besides `api`, `event`, `seq`, `time_utc` |
|---|---|
| `state` | `state`, `from`, `cause` (the state machine's event), `run_id` |
| `fault` | `source` (`detector`, `sink`, `sorter`, `hardware`, `other`), `fault`, `run_id` |
| `integrity` | `run_id`, `integrity` (the verdict of the run that ended, as in `status`) |
| `node` | `run_id`, `node` (its index), `name`, `state` (`lost`), `t_last_ps`, `complete_until_ps`: a readout node lost (CR-0047) |
| `audit` | `who`, `action`, `detail`, `ok`: each entry of the audit trail |
| `events_lost` | `count`, `last_seq`: sent to one subscriber whose queue overflowed |

### Guarantees (ADR 0047)

1. One sequence per server: each event the service publishes has the number one more than the
   last, whatever its kind. A subscriber sees gaps only for kinds it did not subscribe to, or
   after an `events_lost` that says how many were lost and the last one's number.
2. The snapshot of `subscribe` and the events after its `seq` give every change of state, fault
   and integrity, with nothing missed between them. An event published while the server
   handles `subscribe` comes before its response (rule 3): a client keeps the event lines it
   reads before that response and applies those after the `seq` to the snapshot
   (MDQ-PR-122).
3. The response of a command is written after every event the command caused, to every
   subscriber: a client that reads the response of `start` has already read the `running`
   event.
4. A subscription holds at most 256 events; the server stops moving events into a client's
   output while 64 KiB of it is unsent. A full queue is emptied and becomes one `events_lost`;
   the client then reads `status`. The acquisition and the other clients never wait for a
   subscriber.
5. At the end of a run the `integrity` event comes before the `state` event of the state after
   the run; after a fault, the `state` event of the fault state comes first, then `fault`, then
   `integrity`.
6. A second `subscribe` replaces the first; a disconnect ends the subscription.

## 4. Versions

| API | Change |
|---|---|
| 1.0 to 2.5 | Chapters 6 to 26 (see the protocol header's history) |
| 3.0, 3.1 | CR-0030, CR-0031: every request names its API; renamed status fields; status.timing |
| 4.0 | CR-0044: `subscribe`, `unsubscribe`, event lines, responses after their events; `configure` takes schema 3.0. CR-0047: `status.nodes`, the `node` event |

## 5. Document history

| Version | Change |
|---|---|
| 1 | First version, for control API 4.0 (CR-0044). |
| 2 | The readout nodes in the status and the `node` event (CR-0047, ADR 0050). |
| 3 | Rule 2 says that events after the snapshot can come before the response of `subscribe` (MDQ-PR-122); the protocol is unchanged. |
