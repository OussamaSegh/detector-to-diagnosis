# Software architecture for a long-lived DAQ {#ch06}

::: box-why
As DAQ lead, the structure is yours: which parts may depend on which, how an operator controls
it, what it records, and how it can change for ten years without becoming untouchable. A PET
scanner's acquisition software outlives several detector boards, operating systems and
developers. Each change is cheap if hardware access, processing and control are separated by
stable interfaces. In a regulated product the structure is also a deliverable, which an auditor
or a new colleague reads before your code.
:::

**A day in the life.** It is a Thursday. The detector team asks whether new firmware with a
different link protocol can be tested on Monday. A site engineer reports that a scan stopped when
the operator's laptop went to sleep. Quality assurance asks which configuration last Thursday's
phantom acquisition used. In MiniDAQ after this chapter, these are three short answers. The new
link is a new adapter behind `DetectorPort`, tested with a simulator. The scan cannot have stopped
because of the laptop: the run belongs to the service, and a disconnect is one audit line. The
same audit trail holds the full effective configuration of every `configure`, with who and when.

**Before you start.** Chapters 1 to 5, in particular the pipeline and its counters (Chapter 3) and
the latency histograms (Chapter 4). The patterns at the level of the code, such as strategy,
observer and type erasure, are in Chapter F6. You need Graphviz (`dot`) for the diagrams and `nc`
(netcat) to talk to the server by hand. Reading: about 3 hours. Exercises: 9 to 12 hours. Milestone:
4 hours.

MiniDAQ grows a second library in this chapter. `minidaq_core` keeps the hot path: types,
formats, the pipeline, histograms, real-time settings and the simulator. The new
`minidaq_control` holds everything an operator touches: configuration, the state machine, the
acquisition service, the audit trail and the TCP control API. Two programs use it:
`minidaq_server` and the command-line client `minidaq_ctl`.

## Layers, ports and adapters

### The intuition

Architecture is the set of decisions that are expensive to change later. For a DAQ the most
expensive ones are about *dependencies*. If the sorter calls the network receiver, you cannot test
it without a network. If the acquisition loop reads command-line flags, a GUI cannot reconfigure
it. If socket code is mixed with pipeline start-up, a change in one breaks the other.

The remedy is old: group code by its reason to change, give each group a stable interface, and
let dependencies point one way, from the parts that touch the outside world towards the parts
that hold the policy. Chapter F6 teaches the pattern, Alistair Cockburn's *ports and adapters*:
the application owns interfaces called *ports*, and *adapters* implement them for a device, a
protocol or a test. Appendix A records why MiniDAQ chose it and what it costs.

### MiniDAQ's four layers

```{.dot include="book/src/diagrams/ch06-components.dot" caption="MiniDAQ's components after this chapter. An arrow means \"uses\". Every arrow points down or within a layer; the dashed arrow is a network connection, not a code dependency." width="100%"}
```

| Layer | What is in it | May use |
|---|---|---|
| core | types, packed format and decoder, pipeline and channels, histograms, real-time settings, simulator | core |
| application | acquisition service, state machine, configuration, ports | core, application |
| adapters | simulated detector, counting sink, audit file, control protocol, TCP server | core, application, adapters |
| apps | `minidaq_server`, `minidaq_ctl` and the Chapter 4 tools | everything |

The hot path stays in *core*, which knows nothing of JSON, sockets or operators. The
*application* layer is MiniDAQ's policy. *Adapters* are replaceable details: today the detector is
a simulator and the sink counts and discards. Chapter 9 adds a UDP receiver and Chapter 12 a
list-mode writer, and neither touches the application layer. *Apps* wire everything together:
they choose the adapters, parse command lines and handle signals.

### Dependency inversion: ports owned by the application

The interesting arrows point from adapters *up* to the application. The service needs a detector
but must not depend on one in particular, so the application defines what it needs as an
interface, and the adapters implement it:

```{.cpp include="minidaq/include/minidaq/control/ports.hpp" snippet="ports"}
```

The service creates its ports through factories someone else supplies, so its source has no
`#include` of any adapter. The application chooses the production adapters in one place:

```cpp
control::ServiceOptions opt = control::with_default_adapters({}, run_key);  // minidaq_server.cpp
```

(the run key, when the server has one, signs each run's record, Chapters 12 and 25), and a test
chooses its own. Three details of the port are deliberate. `read()` returns 0 at once when nothing
is available, because the source thread must also notice a stop request. A monitor thread polls
`fault()`, never the hot path, so a device can report trouble without the pipeline knowing what a
fault is. And the factories run at every `start`, so each run gets a fresh detector whose clock
and counters start at zero.

Why virtual functions here, after Chapter 5 removed an indirect call from the sort? The cost is
paid once per *read* of up to a batch of words, not per single. At the hardware boundary,
swapping implementations at run time is worth an indirect branch per batch. Inside the per-event
loops, concepts and templates stay the tool (Chapter 1). Figure [](#fig-ch06-ports) shows the whole arrangement.

```{.figure #fig-ch06-ports src="book/figures/tikz/ch06/ports.tex" caption="Ports and adapters. The acquisition service owns three ports; replay, UDP, simulator and test fake all implement the same detector port, and every dependency points inward." alt="Hexagon labelled acquisition service with DetectorPort, ControlPort and SinkPort on its edge. Four adapters on the left (replay file, UDP receiver, simulator, test fake) point to DetectorPort; a TCP server points to ControlPort and a list-mode writer to SinkPort." width="95%"}
```

### Worked example: testing the sorter without hardware

Which component would you simulate to test the sorter without hardware? The detector port, and
nothing else. The sorter, the pairing, the counters and the fault handling are all real; only the
words come from a test. This detector, from MiniDAQ's tests, sends two full batches, the second
*older* than the first:

```{.cpp include="minidaq/tests/unit/test_acquisition_service.cpp" from="class BackwardsDetector" to="};"}
```

The test configures the real service with it, starts a run, and expects the fault state with the
message `sort: 512 singles arrived out of time order`. In 10 ms, on any laptop, it exercises the
sort stage's late-single counter, the service's monitor, the state machine and the status report.
Chapter 1 promised that out-of-order input would raise a fault instead of silently producing
coincidences; this test makes the promise checkable. Exercise 6.5 builds a general
fault-injecting adapter on the same idea.

### Rules that a machine checks

A layer diagram in a document is a claim. Six months later someone adds one convenient adapter
`#include` to the service, the build passes, and the diagram is wrong. Two mechanisms keep the
claim true in MiniDAQ.

First, the libraries: `minidaq_core` does not link `nlohmann_json`, so a JSON include in core does
not compile. Second, `tools/check_layers.py` reads the layer assignment from
`docs/architecture/layers.json` and checks every `#include` in the library and application
sources. It runs as the unit test `architecture.layers`. Add an adapter include to the service and
a JSON include to a core header, and the test fails with:

```text
minidaq/include/minidaq/pipeline/backoff.hpp: core may not include <nlohmann/json.hpp>
minidaq/src/control/acquisition_service.cpp: application may not include adapters (minidaq/control/adapters.hpp)
check_layers: 51 files, 2 violation(s)
```

The first version of the service did contain that adapter include: it filled in the default
detector itself when none was given. Writing the rule down exposed it, and the fix,
`with_default_adapters()` in the adapter layer, made the service honest. Architecture rules that
nobody checks are usually already broken.

::: box-mistakes
- **Layers by technical type instead of by reason to change.** "utils", "models" and
  "managers" say nothing about what may change independently.
- **Interfaces with one implementation and no test double.** In a DAQ the test double is the
  second implementation that makes an interface pay. Without one, it is ceremony.
- **Leaking the adapter through the port.** A `socket_fd()` on `DetectorPort`, or a `udp_port`
  the application reads, ties the policy to one transport.
- **Virtual calls inside per-event loops.** Ports are for boundaries crossed once per batch.
:::

## The acquisition state machine

### The intuition

The most dangerous bugs in instrument control software are commands accepted in the wrong state:
a reconfiguration while data flows, a second start that leaks the first run's threads, a reset
that hides a fault before anyone saw it. Booleans such as `running_` and `configured_` invite
them: they allow nonsense combinations ("running but not configured"), and the rules spread over
every command handler. An explicit state machine puts all the rules in one place, for a
reviewer, a tester and a risk analyst. Chapter F6 compares a table with the State pattern;
Appendix A records the decision (ADR 0005).

### Five states, six events, one table

```{.dot include="docs/architecture/states.dot" caption="The acquisition state machine. Operators send configure, start, stop and reset; the system sends drained (all stages finished) and error (a device or the pipeline reported a fault)." width="100%"}
```

```{.cpp include="minidaq/include/minidaq/control/acquisition_state.hpp" snippet="table"}
```

The table is the single source of truth. `next_state(state, event)` searches it; a missing pair
is an illegal transition, which changes nothing and says "cannot start in state idle". Two rows
are design decisions. There is no `reset` from running: to abandon a run you stop it, the stages
drain, and every single in flight is counted before the state changes. And the only way out of
fault is `reset`: a fault stays visible in `status` until someone acknowledges it, so a script's
next `start` cannot overwrite it.

Events have two origins. *Operator* events (configure, start, stop, reset) come from the control
API. *System* events come from inside: `drained` when every stage has finished (a finite run that
reached its `source.stop_after_s`, or a stopped run that emptied its channels), and `error` when
a port reports a fault or the sort stage saw out-of-order singles. Both kinds are events of one
machine, so "a fault during stopping" or "the run ended while the operator pressed stop" are
well-defined instead of races.

A machine-readable copy of the table, `docs/architecture/acquisition-states.json`, feeds the
diagram above and the documentation. A unit test fails if it differs from the code, and Exercise
6.1's test fails if the drawing differs from the JSON. Three artifacts, one truth.

### Thread safety, and a deadlock ThreadSanitizer found

Commands arrive on the control server's thread and system events on the monitor thread, so the
machine must be thread-safe. The obvious implementation holds a mutex in `apply()`, changes the
state, and calls a listener (which writes the transition to the audit trail) before releasing it,
so listener calls arrive in transition order.

MiniDAQ's first machine did something close: it held the state mutex while taking a second mutex
that serialized listener calls. The listener, which belongs to the service, read the state to
publish it to waiting threads. Under the `tsan` preset the tests did not hang, but ThreadSanitizer
reported a *lock-order inversion* and failed the run: one path took the state mutex then the
notification mutex, the listener path the reverse. At the wrong moment, two threads would have
deadlocked the control plane. The fix keeps the order without ever holding both locks:

```{.cpp include="minidaq/src/control/acquisition_state.cpp" snippet="apply"}
```

Each transition takes a ticket (a sequence number) under the state lock, releases the lock, then
waits on the notification mutex until all earlier tickets are served. Listener calls stay
serialized and in order, the state lock is never held during one, and the two mutexes are never
held in the state-then-notification order. A listener may call `state()`; a slow listener delays
other listeners but never a `status` request. The machine's test suite runs 4 threads applying
random events while the listener reads the state, and checks that the recorded history is one
consistent chain of legal transitions. It runs under `tsan` in CI.

### The service around the machine

`AcquisitionService` owns the machine, the current configuration, the ports and the current run's
pipeline. Its public face is four commands and a snapshot:

```{.cpp include="minidaq/include/minidaq/control/acquisition_service.hpp" snippet="commands"}
```

Each command takes the service mutex, checks the state, does its work, and only then applies the
event. `configure` validates everything, including reading the real-time profile file, before the
state changes, so an invalid configuration leaves the previous one in force:

```{.cpp include="minidaq/src/control/acquisition_service.cpp" snippet="configure"}
```

`start` creates fresh ports, builds the pipeline and starts it; a factory failure returns
`device_error` and stays in configured. `stop` only *requests* a stop and moves to stopping,
because draining takes time and a command must not block the control thread. The transition back
to configured comes later, from the monitor.

::: box-mistakes
- **State as booleans.** Make the impossible states unrepresentable.
- **Calling listeners or callbacks under the state lock.** Sooner or later one calls back in.
  Run them after unlocking, ordered by a ticket or a queue.
- **Letting `start` from fault mean "reset and start".** It loses the evidence of every
  fault. Require an explicit reset.
- **Blocking commands.** A `stop` that waits for the drain blocks every other client.
:::

## Configuration you can trust

### The intuition

A configuration file is an interface with the most careless client there is: a person with a text
editor at the end of a long day. Everything that can go wrong will. A misspelled key
(`pair_fracton`) that is silently ignored means the default applies, unnoticed until the data
looks odd. An accepted rate of `2e9` means a stage that cannot keep up. A newer file read by an
older program means half the settings are understood. The rule for a long-lived instrument:
*reject anything you do not fully understand, explain exactly why, and record what you accepted.*

### Validation that reports everything

MiniDAQ's configuration is JSON with comments allowed (`parse_config` passes
`ignore_comments = true`, because operators annotate files). The reader walks the document with a
helper that checks each value's presence, type and range. Instead of stopping at the first
problem, it records each error with the value's location as a JSON Pointer (RFC 6901). This part
of the helper reads a number:

```{.cpp include="minidaq/src/config/object_reader.hpp" snippet="reader_number"}
```

The helper also remembers every key it was asked for, so `finish()` reports any other key as
unknown, with a suggestion when an expected key is within edit distance 2. Here is the server's
answer to a file with five mistakes, from `minidaq_ctl configure bad.json`:

```text
/schema_version: written for a newer MiniDAQ (3.1 > 3.0)
/source/rate_hz: must be between 1.0 and 1000000000.0
/source/pair_fracton: unknown key (did you mean "pair_fraction"?)
/pipeline/batch_size: must be between 1 and 1048576
/pipeline/overflow: must be one of "block", "drop"
```

All five at once, each with its path, so the operator fixes the file in one pass. Over the control
API the same errors come back as a `details` array of `{path, message}` objects, so a GUI can
highlight the fields. Figure [](#fig-ch06-config) summarises the path from file to object.

```{.figure #fig-ch06-config src="book/figures/tikz/ch06/config.tex" caption="Configuration validation. Every key is read and checked, unknown keys are reported with suggestions, and a Config object exists only when there are no errors." alt="Pipeline from run.json through parse, read every key and unknown keys to a Config object. Arrows from the two checking stages lead down to a red box listing three path-prefixed error messages." width="95%"}
```

### Versioning the format

Every file states the version of the format it was written for, as `MAJOR.MINOR`:

```{.cpp include="minidaq/src/config/acquisition_config.cpp" snippet="version"}
```

The rules follow from what each change means for an old reader. Adding an optional key with a
default is *minor*: a file without it means what it always meant. But a 1.0 reader must refuse a
1.1 file, which may rely on the new key; ignoring it would silently change the acquisition.
Renaming or removing a key, or changing a unit, is *major*: the program refuses other major
versions, and a conversion tool or a documented migration moves old files forward. Because
unknown keys are errors, a minor mismatch cannot slip through as an unnoticed unknown key.

MiniDAQ has made two such changes. Schema 2.0 (CR-0030) moved `stop_after_s` into `source` and the
coincidence window into `sorter`, renamed two keys to say their units and meaning, and made
`source.type` required, where 1.x had defaulted to the simulator. Schema 3.0 (Chapter 41) made the
readout nodes a required `topology`, where 2.x assumed one PC reading every block. A 3.0 reader
refuses a 2.x file with a message naming `tools/migrate_config.py`, which converts it, says what
it changed and checks the result against the schema document; `docs/migration-3.0.md` lists every
change.

### The schema document, and keeping it honest

People and tools (an editor, a GUI, a script that generates configurations) need the format as a
document: `docs/architecture/acquisition-config.schema.json`, a JSON Schema (draft 2020-12) of
version 3.0. Two descriptions of one format drift apart unless something compares them. The unit
test `Config.SchemaDocumentAgreesWithTheReader` reads the schema and, for every property, checks
that the reader knows the key, accepts every enum value and rejects others, and accepts the
minimum and maximum and rejects values just outside. The C++ reader stays the authority; the test
makes the document trustworthy.

Finally, `status` reports the *effective* configuration, every default filled in, and the audit
trail stores it at every `configure`. That answers the opening question from quality assurance
without anyone keeping a copy of the file.

::: box-mistakes
- **Ignoring unknown keys "for forward compatibility".** In a control file that is how typos
  become defaults. Forward compatibility comes from version numbers.
- **Stopping at the first error,** or **errors without a location.**
- **Validating in the middle of applying.** A bad file then leaves the system
  half-configured.
- **A schema document that no test reads.**
:::

## A control API that lasts

### The intuition

The control API is the contract between MiniDAQ and everything that drives it: the operator
console, scripts, the test harness, and systems you have not met yet. It changes more slowly than
any code behind it, so its design is mostly about *change*: adding a command without breaking old
clients, an old server answering a new client, and what neither side may ever assume.

### Choosing a transport

| | gRPC | REST/JSON over HTTP | ZeroMQ | Newline-delimited JSON over TCP |
|---|---|---|---|---|
| Interface definition | Protocol Buffers, generated code | OpenAPI (optional) | none (you define messages) | none (you define messages) |
| Streaming telemetry | built in | needs SSE or WebSocket | PUB/SUB sockets | poll `status` |
| Dependencies to qualify | gRPC, protobuf, abseil and their build | an HTTP server library | libzmq | none beyond the JSON library |
| Debug by hand | `grpcurl` | `curl` | small script | `nc` |
| Security (TLS, auth) | built in | built in with HTTPS | CURVE mechanism | build or tunnel it yourself |

There is no universal answer. For one acquisition PC with local clients, MiniDAQ chose the last
column (ADR 0003, `docs/adr/0003-control-protocol.md`): one request per line, one response per
line, no new dependency, readable in logs and testable with `nc`. Message handling is independent
of the transport, so moving to gRPC or HTTP later replaces the server, not the service or its
tests. If the operator console sits on another computer, Chapter 17's security requirements
(authentication, encryption) weigh heavily towards a transport that has them built in.

### The protocol

A session, recorded against `minidaq_server` started with `--no-auth` (line breaks added,
responses shortened only where marked):

```text
-> {"api": "4.0", "id": 1, "cmd": "hello"}
<- {"api":"4.0","auth":"none","commands":["hello","auth","configure","start",
    "stop","reset","status","diagnostics","subscribe","unsubscribe"],
    "events":["state","fault","integrity","node","audit"],"id":1,"ok":true,
    "server":"minidaq ...","simulator":true}
-> {"api": "4.0", "id": 2, "cmd": "start"}
<- {"api":"4.0","error":{"code":"illegal_transition",
    "message":"cannot start in state idle"},"id":2,"ok":false,"state":"idle"}
-> {"api": "4.0", "id": 3, "cmd": "configure",
    "config": {"schema_version": "3.0",
               "source": {"type": "synthetic", "rate_hz": 1e6},
               "topology": {"nodes": [{"name": "node-0", "blocks": [[0, 71]]}]}}}
<- {"api":"4.0","id":3,"ok":true,"state":"configured"}
-> {"api": "4.0", "id": 4, "cmd": "start"}
<- {"api":"4.0","id":4,"ok":true,"state":"running"}
-> {"api": "5.0", "id": 5, "cmd": "status"}
<- {"api":"4.0","error":{"code":"unsupported_api",
    "message":"this server speaks API 4.0 and every request names it (\"api\");
    see docs/migration-3.0.md"},"id":5,"ok":false,"state":"running"}
```

These commands are from the API's first version. The server you build speaks API 4.0, whose later
commands (`auth` from Chapter 17, `diagnostics` from Chapter 21, `subscribe` and `unsubscribe`
from Chapter 43) the `hello` response lists. Without `--no-auth`, the server asks a client to
authenticate before anything but `hello`; `minidaq_ctl` does that for you, so this chapter's
commands work as shown.

The compatibility rules are few and strict. Every response carries the server's `api` version,
and every request names the version it was written for. A request of another major version is
refused, and so is one that names none: until API 3.0 such requests were accepted, and a 2.x
client would have misread 3.0's renamed status fields without noticing (ADR 0036). Unknown request
fields are ignored, so a newer client may send fields an older server does not know. New response
fields and new commands appear only in minor versions, so an older client never meets a response
it cannot parse. The request's `id` is echoed unchanged. Every response says `ok`; responses to
commands and errors also carry the state after the command. Every error has a fixed, documented
`code` that programs branch on and a `message` that people read. Codes are part of the contract;
messages are not.

Note the asymmetry with the configuration file, where unknown keys are errors. A request is a
message between programs, written by versioned, tested code, and tolerance lets clients and
servers upgrade independently. A configuration is written by a person, and tolerance hides
mistakes.

### Framing and the server

TCP delivers bytes, not messages: one `recv()` can hold half a request or three. The `LineFramer`
turns a byte stream into lines and refuses lines over 64 KiB, then closes the connection, since
there is no safe way to find the next request's start:

```{.cpp include="minidaq/include/minidaq/control/control_protocol.hpp" snippet="framer"}
```

`handle_request` turns one line into one response and never throws: a malformed request gets a
`bad_request` response. The server is one thread with `poll()` over the listening socket, up to 8
clients and an `eventfd` that wakes it for shutdown. It binds to 127.0.0.1 unless told otherwise,
because the protocol as designed here has no authentication; Chapter 17 adds it, and today's
server asks for it, as the session above shows. The control plane carries a few requests per
second; a thread per client, or an asynchronous framework, would add complexity for nothing.

### What happens when the client disconnects

This is a design decision, not an accident of the code. In MiniDAQ, **nothing happens to the
acquisition**. The run belongs to the service, not to the connection that started it. The server
records the disconnect in the audit trail and closes the socket; the pipeline keeps running, and
any client, including the same operator reconnecting, sees it in `status` and can stop it.
Continuing the session above with a second client after the first disconnected:

```text
-> {"api": "4.0", "id": 1, "cmd": "status"}
<- {"api":"4.0","id":1,"ok":true,"status":{...,"state":"running",...}}    (shortened)
-> {"api": "4.0", "id": 2, "cmd": "stop"}
<- {"api":"4.0","id":2,"ok":true,"state":"stopping"}
```

Stopping on disconnect is sometimes right: a motion controller that keeps moving when its
operator vanishes is dangerous. Even if a risk analysis finds an unattended acquisition
hazardous, the answer is not "stop when the TCP connection drops", because connections drop for
harmless reasons. It is an explicit *lease*: the client holds the run with a heartbeat, and the
service stops when the lease expires, visibly, configurably and testably.

Figure [](#fig-ch06-session) traces the default behavior: the run belongs to the service, not to the
connection that started it.

```{.figure #fig-ch06-session src="book/figures/tikz/ch06/session.tex" caption="A control session. Client A configures and starts a run, then disconnects; the run continues and client B stops it." alt="Sequence diagram with lifelines for client A, service and client B. Client A sends hello, start (rejected as illegal in idle), configure and start; the service replies running. Client A disconnects, the service audits it and keeps running, then client B asks status and sends stop." width="85%"}
```

::: box-mistakes
- **Tying the run to the session.** A sleeping laptop stops a patient scan.
- **No version in the messages.** The first incompatible change then needs a flag day.
- **Error strings as the contract.** Give every error a code.
- **One read, one message.** It works on a quiet localhost and fails under load or over a WAN. Frame the stream, and fuzz
  the framer (Chapter 7).
- **Listening on all interfaces by default** with no authentication.
:::

## Logging, telemetry and audit without touching the hot path

### The intuition

A DAQ needs three kinds of output that are often confused. *Telemetry* answers "how is it doing
now?": rates, drops, queue depths and latencies, for dashboards and alarms. *Diagnostic logs*
answer "what happened before it broke?", for developers. An *audit trail* answers "who did what,
when, and with what result?", for operators, quality assurance and investigations. Their readers,
retention and integrity differ, and none may slow the stages that process 10 million singles a
second.

### What MiniDAQ records, and where

| Output | Written by | How | Read through |
|---|---|---|---|
| Stage counters (in, out, dropped, filtered, batches, stalls) | each stage, its own counters | relaxed atomic increments (Chapter 3) | `status` |
| Latency histograms, cumulative | each stage, its own histogram | single-writer `record()` (Chapter 4) | `status` `latency_ns` |
| Latency over the last interval | monitor thread | snapshot of bucket counts once per second | `status` `recent_latency_ns` |
| Late singles | sort stage | one relaxed counter | `status`, and a fault |
| Commands, transitions, faults, connections | control threads and monitor | audit records, appended and flushed | the audit file |

The stages never format text, take a lock or make a system call to report anything. They
increment counters and record into histograms that other threads read. The service's *monitor
thread* wakes every 20 ms and turns those numbers into events. A port fault or a late single
becomes an `error` event and an audit record; a finished pipeline becomes `drained`. Once per
second it copies the histogram buckets, so that `status` can report the last interval.

```{.cpp include="minidaq/src/control/acquisition_service.cpp" snippet="monitor"}
```

The interval percentiles are Exercise 4.3's, now in the library: two snapshots of the bucket
counts, subtracted. The cumulative histogram is never reset, because a reset would race with its
single writer. Figure [](#fig-ch06-telemetry) shows who writes and who reads.

```{.figure #fig-ch06-telemetry src="book/figures/tikz/ch06/telemetry.tex" caption="Telemetry off the hot path. Stages only bump counters and record into histograms; the monitor thread turns them into status, events and audit records." alt="Five pipeline stages, each with a small counters-and-histogram box beneath it. Dashed arrows run from every box to a monitor thread polling every 20 ms, which feeds the status reply, error and drained events, and the audit file." width="95%"}
```

```{.cpp include="minidaq/include/minidaq/metrics/histogram_interval.hpp" snippet="interval"}
```

### The audit trail

Each record is one JSON object per line (JSON Lines): UTC time with milliseconds, who (a TCP peer,
`service`, `signal`), action, detail and whether it succeeded. The session above produced this
trail (`configure` detail shortened):

```text
{"action":"listen","detail":"127.0.0.1:7712","ok":true,"time":"2026-10-24T14:55:08.084Z","who":"server"}
{"action":"connect","detail":"","ok":true,"time":"2026-10-24T14:55:08.609Z","who":"tcp:127.0.0.1:60772"}
{"action":"start","detail":"rejected: cannot start in state idle","ok":false,"time":"2026-10-24T14:55:08.610Z","who":"tcp:127.0.0.1:60772"}
{"action":"configure","detail":"{...}","ok":true,"time":"2026-10-24T14:55:08.610Z","who":"tcp:127.0.0.1:60772"}
{"action":"transition","detail":"idle -> configured (configure)","ok":true,"time":"2026-10-24T14:55:08.610Z","who":"service"}
{"action":"start","detail":"run 1, simulated detector, 1e+06 singles/s, seed 1","ok":true,"time":"2026-10-24T14:55:08.627Z","who":"tcp:127.0.0.1:60772"}
{"action":"transition","detail":"configured -> running (start)","ok":true,"time":"2026-10-24T14:55:08.627Z","who":"service"}
{"action":"disconnect","detail":"","ok":true,"time":"2026-10-24T14:55:08.627Z","who":"tcp:127.0.0.1:60772"}
{"action":"connect","detail":"","ok":true,"time":"2026-10-24T14:55:09.127Z","who":"tcp:127.0.0.1:60776"}
{"action":"stop","detail":"run 1","ok":true,"time":"2026-10-24T14:55:09.128Z","who":"tcp:127.0.0.1:60776"}
{"action":"transition","detail":"running -> stopping (stop)","ok":true,"time":"2026-10-24T14:55:09.128Z","who":"service"}
{"action":"run_ended","detail":"run 1","ok":true,"time":"2026-10-24T14:55:09.131Z","who":"service"}
{"action":"transition","detail":"stopping -> configured (drained)","ok":true,"time":"2026-10-24T14:55:09.131Z","who":"service"}
```

Rejected commands are recorded too: "someone tried to start while idle" helps when you reconstruct
an incident. Each record is flushed as written, so a crash loses at most the line in progress; the
`sync` option also calls `fsync` per record, slower but safe against power failure. "Who" is only
a TCP address today. A real audit trail needs an authenticated user, a protected file and a
retention rule, which come with the cybersecurity and QMS chapters (17 and 16).

::: box-mistakes
- **`printf` or a logger call in a stage loop.** Count in the stage; report from another
  thread.
- **Resetting a histogram that a stage writes.** Subtract snapshots instead.
- **Telemetry only as text logs.** Expose numbers as data.
- **An audit trail that only records successes.**
- **Local time without a zone in records.** Use UTC with an explicit `Z`.
:::

## Decisions and the architecture description

### Architecture decision records

Code shows what the system does, rarely why it does not do something else. An *architecture
decision record* (ADR), proposed by Michael Nygard in 2011, is a short file per decision: context,
options, decision and consequences, numbered and never rewritten. A changed decision gets a new
record that supersedes the old one. MiniDAQ keeps them in `docs/adr/`, and this chapter wrote the
first seven:

| Number | Decision | Status |
|---|---|---|
| 0001 | Record architecture decisions, and the format | Accepted |
| 0002 | Batched SPSC channels between stages (with Chapter 3's measurements) | Accepted |
| 0003 | Control protocol: NDJSON over TCP; the service owns the run | Accepted |
| 0004 | nlohmann/json, in the control plane only | Accepted |
| 0005 | A table-driven acquisition state machine | Accepted |
| 0006 | C++20 with a `std::expected` shim (Chapter 1) | Accepted (superseded by 0035 in 2.0) |
| 0007 | List-mode file format | Proposed |

The most valuable section is *Options*. A record with one option is a description, not a decision.
Listing the rejected alternatives, and why, stops the next team from re-running the discussion,
or shows them that the context has changed and the decision should too. *Negative consequences*
is a close second: a decision without a cost was not a decision. ADR 0006 shows the life cycle at
work. It said when to look again ("revisit when the toolchain baseline changes"), was superseded
by ADR 0035 when C++23 became the baseline, and ADR 0046 retired the shim on Ubuntu 26.04
(Chapter 1 tells the story).

Exercise 6.3 writes a linter for the format; MiniDAQ's own records pass it in every CI run. Record
0007 is *Proposed* on purpose: writing down an open question with its options keeps it from being
decided by whoever writes the first line of a file writer. Figure [](#fig-ch06-adr) shows the life cycle.

```{.figure #fig-ch06-adr src="book/figures/tikz/ch06/adr.tex" caption="The life of an architecture decision record. A record is never rewritten; a changed decision gets a new record that supersedes it." alt="State diagram: Proposed leads to Accepted by review or down to Rejected; Accepted leads to Superseded when the context changes. A side box lists what each record contains: context, options, decision and negative consequences." width="90%"}
```

### The architecture description

`docs/architecture/architecture.md` is version 1 of MiniDAQ's architecture description. Its
structure follows what an IEC 62304 process asks of an architecture (software items, interfaces,
SOUP, segregation, verification), without reproducing the standard; read your organization's
licensed copy. Its sections are:

1. purpose and scope, and what is not yet covered;
2. context: every external interface (detector, data consumer, control clients, configuration
   files, audit trail, operating system);
3. the requirements that shape the architecture, and where each is met;
4. software items and layers, with the component diagram and the layer rule;
5. interfaces between items, with their contracts (threads, blocking, errors);
6. dynamic behavior: threads, the state machine, the life of a run, fault handling;
7. configuration;
8. observability;
9. SOUP, with what is required of each item;
10. segregation, and what is *not* claimed;
11. how the architecture is verified;
12. decisions and open issues.

Section 10 deserves a second look. In a regulated product, separating items so a failure in one
cannot affect another can be part of a risk control, and then the separation must be real and
justified. MiniDAQ's layers are separated at build time (libraries and the include check) and its
clients by process boundaries, but the control plane and the pipeline share one address space.
The document says so plainly instead of implying a segregation that does not exist. Section 11
lists, for each architectural claim, the test that verifies it. Both habits matter when Chapter 14
builds the full IEC 62304 file.

::: box-mistakes
- **ADRs written after the fact.** Write them in the same change, so review can still change
  the decision.
- **Editing an accepted ADR.** Supersede it; history is the point.
- **An architecture document that describes the intended system.** Describe the one in the
  repository, and list the gaps as open issues.
:::

::: box-regulated
Architecture is where software design meets the regulatory file, and auditors read it closely.

- **The architecture is a design output.** An IEC 62304 process expects it documented, its
  items and interfaces (including to SOUP) identified, and the documentation verified against
  the requirements. Review the description and the ADRs like code, in the same change; the
  review records are evidence.
- **SOUP needs requirements.** For each third-party item, state what you require of it
  (function and performance) and what it requires (platform, other items). Keep its exact
  version and anomaly list under configuration management (Chapters 7 and 14).
- **Segregation is a claim to justify.** If the risk analysis relies on one item being unable to
  affect another, the architecture must show how, and verification must test it (Chapter 15).
- **The control API is an interface with requirements.** Its commands, states, errors and
  compatibility rules are specified, versioned and verified, and a breaking change is a change
  request with impact analysis.
- **Audit trails may become records.** If the quality system or a customer treats acquisition
  logs as records, retention, integrity and access control follow (Chapter 16), and in some
  markets electronic-record rules too (ask your regulatory team which apply).
:::

::: box-askteam
1. Is there an architecture description of the current DAQ software, which version is current,
   and who reviews changes to it? Are decisions recorded anywhere (ADRs, design reviews, wiki)?
2. How is the acquisition controlled today (GUI, script, protocol)? Which transport and message
   format, is the API versioned, and which clients depend on it?
3. What happens to a running acquisition when the operator console crashes or loses its
   network connection? Is that behavior specified, and was it ever tested?
4. Which acquisition states exist, and are fault states acknowledged explicitly? Where are the
   allowed transitions written down?
5. How are acquisition configurations validated, versioned and stored with the data, and can
   QA reconstruct the exact settings of any past acquisition?
:::

## Exercises {.unnumbered}

**Exercise 6.1 (E): Draw the MiniDAQ component diagram and its acquisition state machine.** *Goal:*
the two diagrams a newcomer needs, as Graphviz files that a test compares with the code. *Time:* 90
minutes. The starter, the acceptance tests and the hints are in `exercises/ch06/e1_diagrams/`.

**Exercise 6.2 (M): Implement the state machine with illegal-transition tests.** *Goal:* a state
machine built from a written specification that adds a calibrating state to MiniDAQ's, correct for
all 42 state/event pairs and under concurrent events. *Time:* 2 hours. The starter, the acceptance
tests and the hints are in `exercises/ch06/e2_state_machine/`.

**Exercise 6.3 (M): Write three ADRs: queue choice, file format, control protocol.** *Goal:* three
decision records in the format of ADR 0001, and a linter that keeps every future record in that
format. *Time:* 3 hours. The starter, the acceptance tests and the hints are in
`exercises/ch06/e3_adrs/`.

**Exercise 6.4 (M, extra): Framing a binary protocol.** *Goal:* a reader for length-prefixed frames
that survives every chunking of the stream, refuses hostile lengths from the header alone, and costs
time linear in the bytes received. *Time:* 2 hours. The starter, the acceptance tests and the hints
are in `exercises/ch06/e4_frame_reader/`.

**Exercise 6.5 (H, extra): Inject faults through the detector port.** *Goal:* an adapter that wraps
any `DetectorPort` and makes it fail like real readout (link down, corrupted words, a stall,
out-of-order data), and end-to-end tests of MiniDAQ's reaction with the real service. *Time:* 3
hours. The starter, the acceptance tests and the hints are in `exercises/ch06/e5_fault_injection/`.

## MiniDAQ milestone: control API, state machine and architecture document v1 {.unnumbered}

::: box-milestone
**Goal.** MiniDAQ is controlled through a versioned API by a service that owns the acquisition,
follows an explicit state machine, validates its configuration, records an audit trail and
reports counters and latencies while it runs. Its architecture is described, its decisions are
recorded, and its layering is checked by a test. **Start:** tag `ch05`. **End:** tag `ch06`.
:::

1. Add `minidaq/include/minidaq/config/acquisition_config.hpp` and its source: the configuration
   model, `parse_config` with all errors and JSON Pointer paths, schema versions, `to_json` and
   `to_pipeline_config`. Add nlohmann/json 3.11.3 to `cmake/Dependencies.cmake`, pinned by hash.
2. Add `minidaq/include/minidaq/control/`: `acquisition_state.hpp` (table and thread-safe
   machine), `ports.hpp`, `audit.hpp`, `acquisition_service.hpp`, and the adapters
   (`adapters.hpp`, `audit_log.hpp`, `control_protocol.hpp`, `control_server.hpp`), built as
   the `minidaq_control` library. `minidaq_core` must not link the JSON library.
3. Add `minidaq/include/minidaq/metrics/histogram_interval.hpp`, and in the service, fault the
   run on late singles and report `recent_latency_ns`.
4. Add the applications `minidaq_server` and `minidaq_ctl`, and `minidaq/configs/default.json`
   and `short-run.json`.
5. Add four unit test files (for the state machine, the configuration, the service, and the
   protocol and server: `test_acquisition_state.cpp`, `test_config.cpp`,
   `test_acquisition_service.cpp`, `test_control_protocol.cpp`) and the interval test in
   `test_latency_histogram.cpp`.
6. Add `docs/architecture/` (`architecture.md`, `components.dot`, `states.dot`,
   `acquisition-states.json`, `acquisition-config.schema.json`, `layers.json`), `docs/adr/`
   (0001 to 0007 and an index), and `tools/check_layers.py` as the test `architecture.layers`.
7. Add the `release` preset to `ci/run_all.sh` and the CI matrix. (This step once added a
   `gcc-cxx23` preset; it was retired when C++23 became the baseline, as the section on decision
   records explains, and `release` took its place.)

**Definition of done.** `ci/run_all.sh` is green on all five presets (debug, clang-release,
release, asan-ubsan, tsan), and the control tests pass ten times in a row under `tsan`
(`ctest --preset tsan -R "AcquisitionState|AcquisitionService|ControlServer" --repeat
until-fail:10`). By hand: start `minidaq_server --audit audit.jsonl`, run `minidaq_ctl
configure minidaq/configs/short-run.json`, `minidaq_ctl start` and `minidaq_ctl wait configured
5`; the audit trail shows the configuration, both transitions and the end of the run. A
configuration with a misspelled key is rejected with a suggestion. Every ADR passes the Exercise
6.3 linter. Tag `ch06`.

## Summary {.unnumbered}

- Architecture is about dependencies: four layers, dependencies inwards, and a test that fails
  when an include breaks the rule.
- The application owns its ports and adapters implement them, so every hardware dependency can
  be simulated.
- Acquisition control is one table of 12 transitions over 5 states and 6 events. Faults need
  an explicit reset; a run is stopped and drained, never reset away.
- Run listeners outside the state lock, in order (tickets).
- Validate configurations completely, report every error with its path, reject unknown keys,
  version the format, and record the effective configuration.
- The control API is versioned, with error codes, and the service, not the session, owns the
  run.
- The hot path only counts; a monitor thread turns counts into faults, telemetry and audit
  records.
- ADRs record options and costs; the architecture description states what it does not claim.

## Further reading {.unnumbered}

- Robert C. Martin, *Clean Architecture: A Craftsman's Guide to Software Structure and Design*,
  Prentice Hall, 2017. The dependency rule, component principles and boundaries.
- John Ousterhout, *A Philosophy of Software Design*, second edition, Yaknyam Press, 2021. Deep
  modules, information hiding, and defining errors out of existence.
- Alistair Cockburn, "Hexagonal Architecture" (ports and adapters), 2005,
  <https://alistair.cockburn.us/hexagonal-architecture/>.
- Michael Nygard, "Documenting Architecture Decisions", 2011,
  <https://cognitect.com/blog/2011/11/15/documenting-architecture-decisions>, and the
  community collection at <https://adr.github.io/>.
