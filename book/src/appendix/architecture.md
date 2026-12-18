```{=latex}
\cleardoublepage\phantomsection
\addcontentsline{toc}{part}{Appendices}
\appendix
```

# Software architecture and design {#app-architecture}

Chapter 6 gave MiniDAQ its shape: four layers, ports owned by the application, a table-driven
state machine, a validated configuration and a control API. Forty-five chapters later the shape has
held, with much built inside it, from the readout link to a GPU projector. This appendix looks at
the whole architecture at once, as a reviewer, an auditor or a new team member would. It goes
deeper than Chapter 6 in four directions:

- **what IEC 62304 expects of an architecture**, and where MiniDAQ's records meet each
  expectation;
- **the software items and their boundaries**: which items exist, why they are drawn there, what
  processes and layers separate, and where the SOUP sits;
- **the patterns and their tradeoffs**: each recurring design move, the decision record that chose
  it, what it cost, and what would change the choice;
- **keeping the architecture true and designing for change**: the checks that fail when code and
  description drift apart, and the versioned interfaces that let one part change alone.

It quotes the repository's records: the architecture description
`docs/architecture/architecture.md`, the item list `docs/architecture/software-items.json`, the
layer rules `docs/architecture/layers.json`, the SOUP list and the 50 decision records in
`docs/adr/`. Every number or rule here comes from one of those files.

## What IEC 62304 asks of an architecture

The standard's development process has a separate architecture activity, between the requirements
and the detailed design. This section describes it in the book's words, as Chapter 13 did for the
whole standard. The exact clauses, and which apply to which safety class, are in the edition your
organization works to; read it, since the 2015 amendment changed several.

In outline, the architecture activity asks the manufacturer to:

1. **Turn the requirements into an architecture** that describes the software's structure and
   identifies its software items. An item is any part of the software identified for
   classification, verification and change: a whole system, a component or a single unit.
2. **Describe the interfaces** between the items, and between the items and what lies outside the
   software: hardware, the operating system, other software.
3. **State the functional and performance requirements of every SOUP item** the architecture uses,
   and the hardware and software each needs to run correctly.
4. **Identify any segregation that a risk control relies on**, and state how it is made effective.
5. **Verify the architecture**: it implements the system and software requirements, supports the
   interfaces and risk controls, and is consistent with the requirements and the items.

The detailed design that follows subdivides items into units. For an item of the highest class it
adds a design of every unit and every interface between units, detailed enough to implement, and a
verification of that design. For a lower class the subdivision is enough. So an item's boundary
matters: the class is decided per item, and the class decides how much design, documentation and
verification the item needs (Chapter 14).

The standard names no method, notation or layout, as long as the description identifies the items,
interfaces, SOUP and segregation, and is verified and under change control. MiniDAQ uses Markdown
text and tables, two Graphviz diagrams, and three JSON files that tools read: tools can check JSON
and reviewers can read tables. A company may require something else (assumption: confirm with team
which templates and notations your quality system prescribes).

The map from these expectations to MiniDAQ's records:

| Expectation | Where MiniDAQ meets it | What checks it |
|---|---|---|
| Structure and items | `architecture.md` sections 4 and 5; `software-items.json` (22 items, 21 shipped) | `tools/check_items.py`: every source file in exactly one item |
| Interfaces between items | `architecture.md` section 5; the port headers in `minidaq/include/minidaq/control/ports.hpp` | Unit tests with fake ports; the layer check |
| External interfaces | `architecture.md` section 2; the format specifications in `docs/formats/`, the register map, ICD-FEB, the DICOM conformance of Chapter 35 | Format tests against independent readers; `docs.regmap` |
| SOUP requirements | `docs/regulatory/soup-list.md`, one table per SOUP item | `tools/check_soup.py` against the pins in `cmake/Dependencies.cmake` |
| Hardware and software SOUP needs | The same tables, and `platform/platform.json` | `tools/platform_check.py` at installation |
| Segregation | `architecture.md` section 10 | `check_items.py` rule 3 (same process, same class) |
| Verification of the architecture | `architecture.md` section 11; review of each ADR with its code | The checks above, run by `ctest` on every push |
| Change control | Document version and history; the change requests | `tools/design_file.py`, the commit policy (Chapter 36) |

## The software items and why they are drawn where they are

`software-items.json` lists MiniDAQ's 22 items, each with the files it owns, its process, its
class, the hazards it can contribute to and a rationale. Section 4 of the architecture description
repeats them in a table. This section explains the reasoning behind the boundaries.

### Items follow responsibility, not files or layers

An item is classified, verified and changed as a unit, so its boundary should enclose one
responsibility that can fail in one way. Test it on every change: *which item does this change, and
does it stay inside it?* If a typical change touches three items, the boundaries are wrong.

Three of MiniDAQ's boundaries show the rule at work.

- **The sorter, the merger and the energy filter are in three items, though all live in
  `processing/`.** Each decides something different: which singles pair into a coincidence, in which
  order many boards' singles go downstream, and which singles have an energy worth keeping. The
  sorter and the merger are items of their own (`sorter`, `merger`). The energy filter belongs to
  `processing`, with the calibration and the singles counter. Each has its own requirements
  (SRS-SRT, SRS-MRG, the energy window rows), its own ground-truth tests and its own failure. One
  `processing` item would make every energy filter change a change to the item that decides every
  coincidence. The item map draws them by path prefix (`processing/coincidence_sorter`,
  `processing/stream_merger`, `processing/energy_filter`), and the longest prefix wins.
- **The item `hw` spans three layers.** The typed registers and bus interface (`hw/`) are in the
  core; the hardware description reader (`config/hardware_config`) in the application layer; the
  adapter reporting slow control to the service (`control/hardware`) in the adapters layer. They are
  one item because they are one responsibility: keeping the boards' bias right for their temperature
  and switching it off on a fault (hazard H-10). A layer says what code may depend on what; an item
  says what is classified and changed together. They need not coincide.
- **`sim` was an item of the shipped server, and is now a tool.** Until 2.0 the simulated detector
  was linked into `minidaq_server`, and MDQ-PR-009 recorded the cost. Test code ran in the process
  that acquires patient data, so it carried the server's class and verification. An acquisition
  configured with a simulated source would produce plausible but invented data (HZ-3). The run
  record names the source, but that is a control by information. CR-0029 made it a control by
  design:
  - the simulator and simulated board are the library `minidaq_simulation`;
  - the `product` preset (option `MINIDAQ_WITH_SIMULATOR` off) does not link it into the server;
  - the service refuses the synthetic source at `configure`;
  - a system test reads the product's symbols to show no simulator code is in it.

  The development builds keep it for the tests.

Figure [](#fig-app-items) draws every item with the hazards the item list gives it.

```{.figure #fig-app-items src="book/figures/plots/appendix/items.py" caption="MiniDAQ's shipped software items, grouped by the process they run in, and the hazards each can contribute to, read from the item list. No item of the device contributes to HZ-5: the DICOM export that could is a tool in this book." alt="A grid with one column per shipped item and one row per hazard. Under minidaq_server, 19 items from core to server; under minidaq_update, update; under minidaq_ctl, ctl. Colored cells mark the hazards: coincidences lost or altered for core, format, pipeline, processing, sorter, merger, service, readout, output and hw; acquisition stops for pipeline, rt, service, protocol, hw, platform, server and update; wrong or unknown settings for sim, config, service and output; unauthorized control for protocol, access, update and ctl; no item for image filed wrongly. metrics and audit have no hazard." width="100%" inputs="docs/architecture/software-items.json"}
```

### Processes are the only segregation MiniDAQ claims

Section 10 of the architecture description is short and blunt. Inside `minidaq_server` there is no
memory isolation between items, so a memory error in any of them can corrupt any other. MiniDAQ
claims no segregation inside the process, and every item there has the class of the highest one.
`metrics`, which only observes latencies, and `audit`, which only records, would be class A on their
own. They are developed and verified as class B, and their rationales say so.

`check_items.py`'s rule 3 (all items of one process share the highest class there) is a statement
about C++, not about MiniDAQ. One out-of-bounds write in a histogram can overwrite a sorter's
window; a use-after-free in the audit log can corrupt a batch in flight. Memory safety, a separate
address space or a hypervisor partition changes that argument. A namespace, a library boundary or a
code review does not.

The figure below shows the boundaries that do segregate: three processes, each an item or a group
of items, and the interfaces between them. Each crossing validates what comes in.

```{.dot include="book/src/diagrams/app-boundaries.dot" caption="MiniDAQ's boundaries. A thick box is a process; the dashed boxes inside the server are its layers, which order dependencies but do not isolate memory. A dashed arrow crosses a process boundary through an interface that validates its input. The component shapes are SOUP." width="100%"}
```

- **`minidaq_ctl`** runs in its own process and reaches the server only through the control
  protocol, which validates every request. Until Chapter 17 that let `ctl` be class A: a defect
  could only send a wrong but valid command, which the server reports back. Since CR-0004 the
  client holds an operator token and must check the server's certificate before sending it, so a
  defect can hand a token to an impostor (HZ-4). Process isolation still separates its memory but
  no longer limits what its failure can cause, and `ctl` became class B. Segregation lowers a class
  only when it bounds the consequence, not merely the memory.
- **`minidaq_update`** runs as root in its own process. It shares nothing with the server but the
  files it installs, which the server cannot write (`ProtectSystem=strict` in the unit). The
  platform image installs the updater outside the two slots, so a defective update cannot replace
  the program that rolls it back (Chapter 25).
- **The offline chain** (corrections, reconstruction, analysis, DICOM export) runs after the
  acquisition, in other processes, from files. In this book it is a set of tools, not items of the
  device, because MiniDAQ's images are never used for a diagnosis: the corrections and
  reconstruction TL-30 and TL-31 and the DICOM export TL-44 are class T3, the analysis package
  TL-33 class T2. In a scanner the same code is device software. Chapter 35's HZ-5 (an image filed
  under the wrong patient) is serious, which would make the export class C unless a control outside
  the software is credited (assumption: confirm with team).

### What class C would add

No MiniDAQ item is class C, and `check_items.py` would refuse one in the server process unless
every item there became C. If a risk analysis found a hazard only a class C item could carry, the
architecture would have two choices.

1. **Raise the process.** Every item in `minidaq_server` becomes class C: a detailed design of every
   unit and every interface between units, its verification, and the other activities reserved for
   that class. For about 10,700 lines of code in the server's items (Chapter 34's survey), that is a
   large, permanent cost, paid by code unrelated to the hazard.
2. **Segregate the item.** Move the class C responsibility into its own process, with an interface
   that validates everything it receives and a failure mode the rest cannot corrupt. The boards'
   bias control is MiniDAQ's natural candidate. It already runs on its own thread, owns the bias,
   reports through a port, and is backed by the board's hardware protection above 60 C (ADR 0017). A
   process would cost an interprocess protocol and its tests, and bound the class C work to one
   small program.

Devices usually take the second, so keep the most dangerous responsibilities small, behind ports,
and free of dependencies on the rest.

## The interfaces

The architecture description lists both internal and external interfaces; this section adds the
rules that keep them stable.

### Interfaces inside the server

The internal interfaces are C++ classes, and every one that crosses a layer is owned by the layer
that uses it. The application layer declares `DetectorPort`, `CoincidenceSinkPort`, `HardwarePort`
and `AuditSink` in `control/ports.hpp`, and adapters implement them. The core does not know they
exist; the service knows only the ports. Chapter 6 showed the declarations. The contracts worth
repeating are about threads and failure, which a compiler does not check:

| Interface | Called on | Must not | Reports failure by |
|---|---|---|---|
| `DetectorPort::read` | the source stage thread | block for long, allocate, throw | `fault()`, read by the monitor thread when the port rings its fault bell or at the next poll (ADR 0047) |
| `CoincidenceSinkPort::write` | the writer stage thread | throw | `fault()`; `close()` returns an error |
| `CoincidenceSinkPort::close` | the service, once, after the stages drained | be called twice | an error string: the run ends in a fault |
| `HardwarePort` queries | control threads | touch the bus | `fault()` and `not_ready()` from the last cycle's copy |
| `AuditSink` | control threads only | be called from a stage | the audit write's own error, counted |
| `rt::Heartbeat::beat` | any loop, once per pass | wait | nothing: the watchdog reads its age |

Three rules run through the table:

- **The hot path never waits on the control plane.** A stage thread calls only `read` or `write`;
  everything else is polled from the monitor or control threads.
- **Failures are values, not exceptions, at a thread boundary.** A fault is a string the monitor
  reads, because an exception thrown on a stage thread has nowhere useful to go.
- **Each call has one owner thread**, written in the header comment, so ThreadSanitizer and a reader
  can check it.

The hardware interface goes one level lower. A `RegisterBus` is the only way to reach a board, and
every implementation reports every failure in its return type:

```{.cpp include="minidaq/include/minidaq/hw/register.hpp" snippet="bus"}
```

The memory-mapped bus, the simulated board and the bus a test makes hang are three implementations
of these two functions. The typed registers above them are generated from one specification
(`tools/regmap_gen.py`, TL-25), so a write to a read-only register is a compile error, not a review
finding.

### External interfaces and their versions

Every external interface MiniDAQ owns carries a version, and every reader checks it. The versions
MiniDAQ {{version}} uses:

| Interface | Version | Rule for a reader |
|---|---|---|
| Control protocol (NDJSON over TCP) | API 4.0 | Every request names its API; one whose major version differs, or that names none, is refused with `unsupported_api` (ADR 0036); the status fields are part of the API (ADR 0013); a subscriber is sent events in one numbered order, each command's after its events (ADR 0047) |
| Acquisition configuration | schema 3.0 | Its own major version and any minor up to its own; a newer minor is refused, not half understood; unknown keys are errors; the topology of readout nodes is required, and every path it names must be below the server's data root (CR-0048) |
| Hardware description | schema 1.1 | As the configuration |
| Calibration table | format 1.0 | Version, CRC-32, scanner serial, expiry and the limits of a working detector, checked before use |
| Readout packets | MDQ-R1, words MDQ-P1 revision 1.1 | A sequence number per source; a bad packet is counted by reason, never silently dropped; a time marker is a word no single can be, which an older reader drops as invalid |
| List-mode files | MDQ-L2 (reads MDQ-L1) | A versioned header with JSON metadata and the topology; CRC-32 per block header and payload; the readout node of each single |
| Firmware contract | ICD-FEB version 5, register map 1.3 | The firmware's identity and version checked every slow-control cycle (ADR 0019); the registers of map 1.2 used only with firmware 1.3 or later (ADR 0033), the clock status of map 1.3 only with firmware 1.4 or later (ADR 0037) |
| Update bundles | Ed25519-signed manifest | Trusted only through the keys installed by the platform |
| DICOM export | the conformance of Chapter 35 | The archive's status per instance decides delivery |

Two habits make these versions useful rather than decorative:

- **A reader refuses what it does not understand.** A configuration of a newer minor version is
  refused, because a reader that skipped an unknown key would run an acquisition with settings the
  operator did not choose.
- **The version is in the data, not in the file name or the build.** A list-mode file names its own
  format and a response names its API, so a record read years later can still be interpreted.

Figure [](#fig-app-interfaces) puts the nine on one page.

```{.figure #fig-app-interfaces src="book/figures/tikz/appendix/interfaces.tex" caption="The external interfaces MiniDAQ owns, each with the version its readers check." alt="MiniDAQ in the center with nine interfaces around it: control protocol API 4.0; acquisition configuration schema 3.0; hardware description schema 1.1; calibration table format 1.0 with a CRC; readout packets MDQ-R1; list-mode files MDQ-L2; firmware contract ICD-FEB 5; update bundles with an Ed25519 manifest; DICOM export to the conformance of Chapter 35. A note says a reader refuses what it does not understand and the version is in the data, not the file name." width="80%"}
```

## Concurrency architecture

Concurrency is an architectural decision: the threads decide which data is shared, who may block
whom, and what a failure on one thread does to the others. MiniDAQ's server has a fixed set of
threads, decided at start:

- **Five pipeline stages** (source, decode, sort, pair, write), joined by batched SPSC channels
  (ADR 0002), each optionally real-time from an `rt_profile_file` (Chapter 4).
- **The service's monitor**, woken by a port's fault bell and otherwise every 20 ms: port faults,
  lost readout nodes, late singles, the end of the run, latency snapshots (ADR 0047).
- **One list-mode I/O thread per run**, which writes blocks, calls fsync by policy and returns
  buffers to the writer stage (ADR 0012).
- **The slow control**, which owns the boards' bias and runs its cycle (ADR 0017).
- **The control server**, a `poll()` loop over up to eight clients.
- **The watchdog** under systemd, which pings only while every heartbeat is recent (ADR 0020).
- **The main thread**, which waits for a signal and shuts down in order.

The sharing rules are few and strict. Stage threads share only the channels between neighbors.
With the control plane they share only atomics: per-thread counters with relaxed stores,
histograms, the stop request and the heartbeats. Control threads take the service's mutex; stage
threads never do. No stage thread allocates after start: every batch comes from a pool the channel
allocated at construction, and returns through a second ring.

Figure [](#fig-app-threads) draws the threads and what they share.

```{.figure #fig-app-threads src="book/figures/tikz/appendix/threads.tex" caption="The server's threads, fixed at start. The five stages share only their channels; the control plane reaches them only through atomics." alt="Top row: source, decode, sort, pair and write, joined by SPSC channels, noted as the hot path with no lock, no allocation after start and no system call per batch. The write stage feeds the list-mode I/O thread, which returns buffers. A dashed line marks atomics only: counters, histograms, stop request and heartbeats. Bottom row: the service monitor every 20 ms, the slow control, the control server with poll and 8 clients, the watchdog under systemd, and the main thread that shuts down in order; they take the service's mutex, which stage threads never do." width="95%"}
```

The channel's ring shows how small the shared surface is. The producer writes a slot and publishes
its index with a release store. The consumer reads the index with an acquire load, then reads the
slot. Each side caches the other's index and reads the shared atomic only when the ring looks full
or empty. The hot path needs no sequential consistency, lock or system call. A full pipeline shows
up as *no empty batch available* at the producer, the one place the drop policy acts and counts.

Figure [](#fig-app-ring) draws one channel.

```{.figure #fig-app-ring src="book/figures/tikz/appendix/ring.tex" caption="A batched SPSC channel. One release store and one acquire load order each hand-off; empty batches come back through a second ring, and the drop policy acts only when none is left." alt="A ring of eight slots, three filled with full batches. On the left the producer stage writes a slot and then stores the head index with release; on the right the consumer stage loads it with acquire and then reads the slot. An arrow below returns empty batches through a second ring; when no empty batch is available, the drop policy acts and counts. A note says each side caches the other's index and reads the shared atomic only when the ring looks full or empty." width="90%"}
```

ThreadSanitizer runs every test with these threads (the `tsan` preset), and the stress run repeats
the concurrent tests a hundred times under it each release; it found Chapter 6's lock-order
inversion before any test had hung. And because each loop that matters stamps a heartbeat, the
watchdog can tell a hung server from a slow one.

## SOUP boundaries

A SOUP item is software the project did not develop for the device and cannot fully verify: a
library, the operating system, a toolkit. Chapter 7 wrote its requirements and needs in
`soup-list.md`. The architecture decides **where** each SOUP item is allowed, because the boundary
decides what a defect in it can reach.

| SOUP | Allowed in | Forbidden in | Why the boundary is there |
|---|---|---|---|
| nlohmann/json 3.12.0 | application, adapters, apps | core (`layers.json`) | Allocates and throws; parses untrusted input. Kept off the hot path, so a parser defect cannot alter a coincidence |
| OpenSSL 3 (platform) | `access` (`control/access`, `control/tls`) and `update` (linked privately) | core and application, and every public header | Large and security critical; reaches the network. Confined to the items that need TLS and signatures |
| C++ and C libraries, kernel, systemd, GNU tar | everywhere; tar only in `update` | nowhere | The platform. Pinned as one definition (`platform/platform.json`) and checked at installation |
| GoogleTest, Google Benchmark | tests and benchmarks | the shipped programs | Never shipped; qualified as tools |
| pybind11 3.1.0 | the projector's Python module | the server | The offline chain only |
| pydicom, pynetdicom | the DICOM export's tests | the export itself | Independent oracles; nothing of them is needed to export |

The first two rows are enforced, not only documented. `layers.json` lists the headers each layer may
not include, and `tools/check_layers.py` fails the unit tests if a core file includes `nlohmann/`,
`openssl/` or a socket header:

```{.json include="docs/architecture/layers.json"}
```

The records show two consequences. A JSON library defect can misread a configuration (HZ-3) or crash
the control plane, but cannot change the data of a run in progress; so the nlohmann/json SOUP entry
names no hot-path requirement. And an OpenSSL advisory concerns two items and the three programs
that link them, not the whole server. The vulnerability triage (threat model, section 8) can say
which features the advisory touches and whether MiniDAQ uses them, because the SOUP entry lists the
features used and not used.

Figure [](#fig-app-soup) draws the boundaries on the layers.

```{.figure #fig-app-soup src="book/figures/tikz/appendix/soup.tex" caption="Where each SOUP item may be used. The layers of layers.json with the boundaries check_layers.py enforces, and the SOUP that stays outside the shipped server." alt="Four stacked layers, apps, adapters, application and core. nlohmann/json is allowed in apps, adapters and application; OpenSSL only in adapters, for access and update. A thick line below application says no nlohmann, openssl or socket headers in the core, which is the hot path; a line below adapters says no openssl or sockets in application. A dashed box says the platform is everywhere, tar in update only. On the right, outside the shipped server: GoogleTest and Benchmark for tests only, pybind11 for the projector module, pydicom and pynetdicom for the export's tests." width="95%"}
```

The last boundary is the test oracle. A SOUP item used only by tests, such as pydicom checking the
export's files, is not in the product but is part of its verification. Its failure cannot harm a
patient directly; it can let a defect through. So the export's own strict reader checks the same
files. measurements/ch35 records a sequence with its item tag in the wrong byte order that pydicom
read without a warning and the export's reader refused. Two independent checks that disagree are
worth more than one that is trusted.

## Patterns, and the decisions that chose them

A few design moves recur through the book, each chosen in a decision record. This section gives
each with its cost: a pattern without its cost is advice, which does not survive a change of
requirements.

### Ports and adapters

The application owns interfaces for everything it needs from outside (a detector, a sink, the
hardware, an audit trail), and adapters implement them (Chapter 6). The service can be tested
without hardware, with a backwards detector, a sink that fails on its third block or a board that
overheats. In Chapter 9 a UDP receiver replaced the simulator without a change to the service.

*Cost:* a virtual call per batch on the hot path, which batching makes rare, and one more class
per external thing. *Revisit when:* never for the control plane. For the hot path only if a profile
shows the call, and then by making the port a template parameter, not by removing it.

### Batched, single-producer single-consumer channels (ADR 0002)

Each stage has exactly one producer and one consumer, exchanging batches of a few thousand items
through pre-allocated pools. The decision rejected three options:

- a mutex-protected queue: below the throughput requirement, and a lock on the hot path invites
  priority inversion;
- a bounded MPMC queue: it pays for safety one producer does not need, and several consumers break
  ordering;
- one thread doing everything: no stage can be pinned, measured or isolated.

*Cost:* a stage cannot be parallelized by adding workers without a merger to restore the order, and
the batch size trades latency for throughput (`max_batch_delay_us` bounds the wait). *Revisit
when:* a stage cannot keep up on one core. Then split it by sector into several pipelines joined by
ADR 0010's watermark merger, which keeps each channel SPSC.

### An explicit state machine (ADR 0005)

States and events are enums, transitions are one `constexpr` table, and a small wrapper applies
events under a lock and notifies listeners outside it. A test compares a JSON copy of the table with
the code, so the architecture description's diagram cannot drift. The rejected options were flags
spread over functions, the State pattern (each state local, the whole set spread over classes), and
a state machine library (SOUP and templates for five states).

*Cost:* actions are not in the table; the service implements them around it, so a reader looks in
two places. *Revisit when:* the machine grows guards that depend on data, such as a calibration
state allowing `start` only with a valid table. Then the guard belongs in the service, and the
table stays a table.

### Validate at the boundary, refuse what is not understood

Every input from outside is parsed by a reader that checks types, ranges and versions and reports
**every** error with its location, before anything acts on it. That covers the configuration, the
hardware description, the calibration table, control requests, readout packets, update bundles and
archive responses. An invalid configuration changes nothing; an unknown key is an error with a
suggestion; a newer minor version is refused. Inside the boundary, code works with validated types
and does not check again.

*Cost:* long readers and longer tests; a field added to a format needs a reader change, a schema
change and a test. *Revisit when:* never in a device. Chapter 7's fuzzers test this pattern hardest,
which is why they found crashes in the readers and not in the code behind them.

### Count everything, drop only by policy

Every stage counts what it received, passed, filtered and dropped. Only the source may drop, by a
configured policy; the sink pushes back instead. Chapter 33's end-to-end check turns this into
conservation equations over the counters, so a lost single becomes a failed equation with a name.
The UDP receiver also asks the kernel for the drops it caused (ADR 0018).

*Cost:* counters on every stage, relaxed atomics on separate cache lines, and status fields that
are part of the versioned API (ADR 0013), so a counter cannot be renamed freely. *Revisit when:*
never. A DAQ that loses data silently is the hazard HZ-1.

### Generate from one specification

The register map, the design file index and the SBOM are generated from one source each. The
configuration's schema document and the state diagram are compared with the code. Either way, a
test fails while a copy differs from its source. The typed registers (ADR 0017) are the strongest
case: the compiler refuses an access the specification forbids.

*Cost:* a generator is a tool to qualify (TL-25), and generated code must be readable enough to
review. *Revisit when:* the firmware team already has a register tool; then generate from its output
instead of keeping a second specification.

### Own the small, buy the large

MiniDAQ wrote its own framing, property harness, flight recorder, register generator, list-mode
format and DICOM encoder. It bought JSON, TLS, the test framework, the benchmark library, the
binding generator and the numerical libraries. The rule, visible across ADRs 0003, 0004, 0012,
0014, 0015, 0016, 0017 and 0030: write a part in house when it is small, central to what the book
teaches and testable byte for byte; buy it when it is large, security critical or specialist. Every
bought part is SOUP with requirements; every own part is code to maintain.

*Cost:* both columns have one. A product would more likely replace the own DICOM encoder with a
toolkit (ADR 0030 says so); the own property harness has fewer generators than RapidCheck.
*Revisit when:* an own part grows beyond what one engineer can review in an afternoon, or a second
product needs it.

### Durable before acknowledged

The same pattern appears four times:

- a list-mode file gets its final name only after its data and directory are synced;
- a run is complete only when the sink's `close` has stored the run record;
- a DICOM instance leaves the outbox only on the archive's success status;
- an update switches slots only after the new slot is verified and written.

Write to a temporary place, make it durable, then make it visible in one atomic step. A crash at any
point leaves either the old state or the new one.

*Cost:* fsync time, temporary files, journals, and tests that cut the power after every step
(Chapters 12 and 25). *Revisit when:* a measurement shows the fsync policy limits throughput; then
change the policy, not the pattern.

### Offline what can be offline (ADR 0022)

The corrections, reconstruction, analysis and DICOM export run after the acquisition, from the
list-mode files and the run record. The server records; the physicists' tools compute; the run
record ties them together. A new correction method changes a tool, not the class B server, and the
same data can be processed again with a better method.

*Cost:* no corrected image during the scan, and a run record that must carry everything the tools
need (the `corrections` object). *Revisit when:* a clinical workflow needs an image before the
patient leaves the table. Then a reconstruction service beside the server, fed by files or a stream
it cannot write back to, keeps the boundary.

## Tradeoffs at a glance

The table collects the main decisions with a reasonable alternative, the cost of MiniDAQ's choice,
and the evidence that would reverse it. Reversing a decision is not a failure: it is a new ADR that
supersedes the old one, as ADR 0012 superseded ADR 0007.

| Decision | Chosen | Main alternative | Cost of the choice | What would reverse it |
|---|---|---|---|---|
| Stage hand-off (0002) | Batched SPSC rings | MPMC queue, workers per stage | One core per stage | A stage that cannot keep up on one core |
| Control transport (0003) | NDJSON over TCP | gRPC, REST | Own framing and server loop | Many clients in other languages, streaming needs |
| JSON (0004) | nlohmann/json | simdjson, Boost.JSON | Allocation, exceptions | JSON on the hot path (it must not be) |
| State machine (0005) | `constexpr` table | State pattern, library | Actions outside the table | Data-dependent guards in many states |
| Language level (0046, superseding 0035) | C++23 as GCC 15 and Clang 21 with libstdc++ 15 accept it, `std::expected` itself, on Ubuntu 26.04 | Ubuntu 24.04 with a shim of `std::expected` for Clang 18 (0035) | Every developer machine and acquisition PC on the new platform | A feature the product needs that the platform's compilers lack |
| Readout link (0009) | UDP with sequence numbers | TCP, a dedicated link | Loss possible, made visible | A loss rate the counters show is too high |
| List mode (0012) | Own block format | HDF5, PETSIRD | A format to specify and keep | A reconstruction that reads a standard format |
| Control security (0014) | Tokens over TLS 1.3 | Mutual TLS, Unix sockets | Tokens to store and rotate | A site that runs its own certificate authority |
| Property tests (0015) | Own small harness | RapidCheck | Fewer generators | Many new properties per release |
| Crash evidence (0016) | Flight recorder and report | Crashpad | Own signal-safe code | A fleet large enough to need minidumps |
| Registers (0017) | Generated typed C++ | Hand constants, SystemRDL | A generator to qualify | The firmware team's own register tool |
| Receive path (0018) | Kernel sockets, full accounting | AF_XDP, DPDK | Copies and stack cost per packet | Measured drops at the socket at target rate |
| Updates (0020) | Signed bundles, A/B slots | Package manager | Two slots of disk | A platform with its own signed image updates |
| Corrections (0022) | Offline from list mode | In the server | No image during the scan | A workflow that needs one |
| Projector (0024) | C++ with pybind11 | numpy, Numba | Two languages in one tool | A reconstruction moved entirely to C++ or a GPU |
| GPU projector (0045) | Optional, kernels shared with a CPU path, `JosephProjector` as oracle | A CUDA-only projector | A gather per pixel; the device path runs only where a GPU is | A scatter with atomics fast enough to give up the same bits |
| DICOM (0030) | Own encoder, checked by toolkits | A toolkit as SOUP | Code to maintain | A product, which would likely choose the toolkit |

## Keeping the architecture true

An architecture description is a claim about the code, and claims drift. MiniDAQ makes every claim
a machine can check into a test, and leaves to reviewers only the claims that need judgment.

| Claim | Check | When it runs |
|---|---|---|
| An include respects the layers and the forbidden headers | `tools/check_layers.py` (`architecture.layers`) | Every `ctest` run |
| Every source file is in exactly one item; classes follow the rules | `tools/check_items.py` (`architecture.items`) | Every `ctest` run |
| Every requirement names an item; the trace matrix is complete | `tools/trace_matrix.py`, `tools/req_lint.py` | Every `ctest` run |
| The state diagram equals the transition table | a unit test against `acquisition-states.json` | Every `ctest` run |
| The register map equals its specification | `docs.regmap` | Every `ctest` run |
| SOUP pins equal the SOUP list and the SBOM | `tools/check_soup.py`, `tools/make_sbom.py` | Every `ctest` run, every release |
| A controlled document that changed has a new version | `tools/design_file.py --since` | Release checks |
| A change of a requirement, a hazard or the item map names a change request | `tools/check_commits.py` (Chapter 36) | CI, from the policy's first commit |
| Where the changes concentrate; no file without an owner, no prefix without a file | `tools/survey.py` (Chapter 34) | On demand, at a release |

The last row looks forward. Chapter 34's survey counts commits and changed lines per item from the
history, finds the file hotspots, and checks the item map itself: product files no item claims,
files two items claim, prefixes that claim no file. Two items whose changes always come together
suggest a misplaced boundary; an item that never changes is finished or unused. Neither fails a
test, but both feed the next architecture review.

Figure [](#fig-app-checks) arranges the table by when each check runs.

```{.figure #fig-app-checks src="book/figures/tikz/appendix/checks.tex" caption="Keeping the architecture true: each claim a machine can check, by when it runs. Only whether the architecture is still the right one is left to the review." alt="Five lanes. Every ctest run: layers and forbidden headers, every file in one item, requirements and the trace matrix, state diagram equals table, register map equals specification, SOUP pins equal the list and the SBOM. CI: a change of a requirement, hazard or the item map names a change request. Release checks: a changed controlled document has a new version. On demand: the survey of hotspots, unclaimed files and empty prefixes. Review: whether the architecture is still the right one, with every ADR and at every release." width="90%"}
```

No check can decide whether the architecture is still the right one. That is the review's job, with
two triggers in MiniDAQ's process. Every ADR is reviewed with the code that implements it, in the
same change. And at each release, the architecture description, the item list and the open issues
in the description's section 12 are read again against what the release changed; the description's
version and history record the result.

The reviews find drift the checks miss. Writing this appendix found two pieces. Section 12 of the
description listed "ADR 0001 to 0020" as its decisions, twelve records behind. Its table of threads
in section 6 had no row for the slow control's thread, which Chapter 22 added. No test compared the
range with the directory, or the table with the threads the code starts. Both fixes were a line
each and a new document version (version 19). The lesson is general: a sentence that summarizes a
list goes stale as soon as the list grows. A link to the list, or a check, is better.

## Designing for change

A scanner's DAQ lives ten years or more, through new detectors, operating systems, compilers and
teams. The architecture's job is to make each change local:

- **A new detector or readout.** The detector is a port (Chapters 9 and 22). A new packet format
  adds a decoder in `format/` and an adapter, and changes no item above them.
- **A new acquisition setting.** Schemas 1.1 to 1.4 each added a section with defaults, and every
  earlier file stayed valid. Removing or redefining a key is a new major version, which old readers
  refuse.
- **A new client of the control API.** A new console needs the protocol document and a token, not
  MiniDAQ's code; `minidaq_ctl` is only the reference client.
- **A new compiler or standard library.** Code is written against `minidaq::Expected`. It held a
  shim for Clang 18 and became an alias of `std::expected` everywhere once the platform's compilers
  all had it (3.0, ADR 0046), without changing a call site. The workflow presets build with two
  compilers, and the hardened release build is checked by reading the binaries, not the flags.
- **A new platform release.** A new `platform/platform.json`, a SOUP review and the platform tests,
  not a search through the code for assumptions.
- **A new reconstruction or correction method.** A new tool version, run again on the same data;
  the class B server does not change.
- **A new team.** The ADRs keep their rejected options, each controlled document keeps its history,
  and every commit since the policy's first names its change request when it changes a requirement.
  A new engineer can answer *why is it like this?* from the repository, the question that otherwise
  costs a team the most time.

Each likely change has one place to happen, and a check that notices when it happens elsewhere. In a
regulated product, that is what an architecture is for: boundaries that make the next change cheap
to make and cheap to verify.

Figure [](#fig-app-change) collects the list.

```{.figure #fig-app-change src="book/figures/tikz/appendix/change.tex" caption="Designing for change: each change a scanner's software is likely to meet in ten years, and the one place where it happens." alt="Seven rows, each a change with an arrow to its place: a new detector or readout to a decoder in format and an adapter; a new acquisition setting to a new minor schema version; a new client of the API to the protocol document and a token; a new compiler or library to the Expected shim becoming an alias; a new platform release to a new platform.json and SOUP review; a new reconstruction method to a new tool version on the same data; a new team to the ADRs, document histories and commits." width="80%"}
```

## Checklist for an architecture review

Use it on MiniDAQ at a release, or adapt it to your team's procedure (assumption: confirm with
team which review records your quality system requires).

1. Every item in the item list still has one responsibility, and the history shows no two items
   that always change together.
2. Every class follows from the worst hazard of the item and of its process; the rationale names
   the hazards.
3. Every crossing between processes validates its input, and every claimed segregation bounds
   the consequence of a failure, not only the memory.
4. Every SOUP item is used only where the layer rules allow it; its requirements list the features
   used; its anomaly review is current.
5. Every internal interface states its threads and its failure reporting; every external one its
   version and its reader's rule.
6. Every decision record that the release touched is current, or superseded by a new one.
7. The architecture description's version and history record what the release changed, and no
   summary in it (a version, a range, a count) is older than the thing it summarizes.
8. The open issues of section 12 of the description were read again, and each is still open,
   closed by a change request or accepted with a reason.
