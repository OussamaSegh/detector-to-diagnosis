```{=latex}
\cleardoublepage\phantomsection
\addcontentsline{toc}{part}{\texorpdfstring{\protect\dtochead{A}{}{Appendices}}{Appendices}}
\appendix
```

# Software architecture and design {#app-architecture}

Chapter 6 gave MiniDAQ its shape: four layers, ports owned by the application, a table-driven state
machine, a validated configuration and a control API. Forty-five chapters later the shape has held.
This appendix looks at the whole architecture as a reviewer, an auditor or a new team member would,
in four directions:

- **what IEC 62304 expects of an architecture**, and where MiniDAQ's records meet it;
- **the software items and their boundaries**: why they are drawn there, and where the SOUP sits;
- **the patterns and their tradeoffs**: each design move, its decision record and its cost;
- **keeping the architecture true and designing for change**: the checks that fail when code and
  description drift apart, and the versioned interfaces that let one part change alone.

Every number or rule here comes from the architecture description
`docs/architecture/architecture.md`, the item list `docs/architecture/software-items.json`, the
layer rules `docs/architecture/layers.json`, the SOUP list and the 50 decision records in
`docs/adr/`.

## What IEC 62304 asks of an architecture

The standard has a separate architecture activity, between the requirements and the detailed design.
In the book's words, as in Chapter 14 (the exact clauses per class are in the edition your
organization works to; the 2015 amendment changed several), the manufacturer must:

1. **Turn the requirements into an architecture** that describes the software's structure and
   identifies its software items: any part identified for classification, verification and change,
   from a whole system to a single unit.
2. **Describe the interfaces** between the items, and with what lies outside the software: hardware,
   the operating system, other software.
3. **State the functional and performance requirements of every SOUP item** the architecture uses,
   and the hardware and software each needs to run correctly.
4. **Identify any segregation that a risk control relies on**, and state how it is made effective.
5. **Verify the architecture**: it implements the requirements, supports the interfaces and risk
   controls, and is consistent with the items.

The detailed design subdivides items into units; for an item of the highest class it adds a verified
design of every unit and interface between units. So an item's boundary matters: the class, decided
per item, decides how much design and verification it needs (Chapter 14).

The standard names no notation. MiniDAQ uses Markdown text and tables, two Graphviz diagrams, and
three JSON files that tools check (ask your team which templates and notations your
quality system prescribes).

The map from these expectations to MiniDAQ's records:

| Expectation | Where MiniDAQ meets it | What checks it |
|---|---|---|
| Structure and items | `architecture.md` sections 4 and 5; `software-items.json` (22 items, 20 shipped) | `tools/check_items.py`: every source file in exactly one item |
| Interfaces between items | `architecture.md` section 5; the port headers in `minidaq/include/minidaq/control/ports.hpp` | Unit tests with fake ports; the layer check |
| External interfaces | `architecture.md` section 2; the format specifications in `docs/formats/`, the register map, ICD-FEB, the DICOM conformance of Chapter 35 | Format tests against independent readers; `docs.regmap` |
| SOUP requirements | `docs/regulatory/soup-list.md`, one table per SOUP item | `tools/check_soup.py` against the pins in `cmake/Dependencies.cmake` |
| Hardware and software SOUP needs | The same tables, and `platform/platform.json` | `tools/platform_check.py` at installation |
| Segregation | `architecture.md` section 10 | `check_items.py` rule 3 (same process, same class) |
| Verification of the architecture | `architecture.md` section 11; review of each ADR with its code | The checks above, run by `ctest` on every push |
| Change control | Document version and history; the change requests | `tools/design_file.py`, the commit policy (Chapter 36) |

## The software items and why they are drawn where they are

`software-items.json` lists MiniDAQ's 22 items, each with its files, process, class, hazards and
rationale. This section explains the boundaries.

### Items follow responsibility, not files or layers

An item is classified, verified and changed as a unit, so its boundary should enclose one
responsibility that can fail in one way. If a typical change touches three items, the boundaries are
wrong. Three of MiniDAQ's boundaries show the rule:

- **The sorter, the merger and the energy filter are in three items, though all live in
  `processing/`.** They decide different things: which singles pair, in which order many boards'
  singles go downstream, which energies are worth keeping. The sorter and the merger are items of
  their own (`sorter`, `merger`); the energy filter belongs to `processing`. Each has its own
  requirements (SRS-SRT, SRS-MRG, the energy window rows), tests and failure. The item map draws
  them by path prefix (`processing/coincidence_sorter`, `processing/stream_merger`,
  `processing/energy_filter`); the longest prefix wins.
- **The item `hw` spans three layers:** the typed registers (`hw/`) in the core, the hardware
  description reader (`config/hardware_config`) in the application, and the slow-control adapter
  (`control/hardware`). They are one responsibility: keeping the boards' bias right for their temperature
  and off on a fault (hazard H-10). A layer says what may depend on what; an item says what is
  classified and changed together.
- **`sim` was an item of the shipped server, and is now a tool.** Until 2.0 the simulated detector
  was linked into `minidaq_server` (MDQ-PR-009). It was test code in the process that acquires
  patient data, carrying the server's class. An acquisition configured with it would produce
  plausible but invented data (HZ-3). The run record named the source, a control by information. CR-0029 made
  it a control by design:
  - the simulator and simulated board are the library `minidaq_simulation`;
  - the `product` preset (option `MINIDAQ_WITH_SIMULATOR` off) does not link it into the server;
  - the service refuses the synthetic source at `configure`;
  - a system test reads the product's symbols to show no simulator code is in it.

  The development builds keep it for the tests.

Figure [](#fig-app-items) draws every item with the hazards the item list gives it.

```{.figure #fig-app-items src="book/figures/plots/appendix/items.py" caption="MiniDAQ's shipped software items, grouped by the process they run in, and the hazards each can contribute to, read from the item list. No item of the device contributes to HZ-5: the DICOM export that could is a tool in this book." alt="A grid with one column per shipped item and one row per hazard. Under minidaq_server, 18 items from core to server; under minidaq_update, update; under minidaq_ctl, ctl. Colored cells mark the hazards: coincidences lost or altered for core, format, pipeline, processing, sorter, merger, service, readout, output and hw; acquisition stops for pipeline, rt, service, protocol, hw, platform, server and update; wrong or unknown settings for config, service and output; unauthorized control for protocol, access, update and ctl; no item for image filed wrongly. metrics and audit have no hazard." width="100%" inputs="docs/architecture/software-items.json"}
```

### Processes are the only segregation MiniDAQ claims

Inside `minidaq_server` there is no memory isolation between items, so MiniDAQ claims no segregation
there, and every item has the class of the highest one (section 10). `metrics` and `audit` would be
class A alone; their rationales say why they are class B.

`check_items.py`'s rule 3 (all items of one process share its highest class) is a statement about
C++: an out-of-bounds write in a histogram can overwrite a sorter's window. A separate address space
or a hypervisor partition changes that argument; a namespace or a library boundary does not. The
figure shows the boundaries that do segregate:

```{.dot include="book/src/diagrams/app-boundaries.dot" caption="MiniDAQ's boundaries. A thick box is a process; the dashed boxes inside the server are its layers, which order dependencies but do not isolate memory. A dashed arrow crosses a process boundary through an interface that validates its input. The component shapes are SOUP." width="100%"}
```

- **`minidaq_ctl`** reaches the server only through the control protocol, which validates every
  request. Until Chapter 17 that made `ctl` class A. Since CR-0004 the client holds an operator
  token and must check the server's certificate, so a defect can hand a token to an impostor (HZ-4).
  So `ctl` became class B: segregation lowers a class only when it bounds the consequence, not
  merely the memory.
- **`minidaq_update`** runs as root in its own process, sharing with the server only the files it
  installs, which the server cannot write (`ProtectSystem=strict`). The updater sits outside the two
  slots, so a defective update cannot replace the program that rolls it back (Chapter 25).
- **The offline chain** (corrections, reconstruction, analysis, DICOM export) runs after the
  acquisition, in other processes, from files. In this book it is a set of tools. The corrections
  and reconstruction (TL-30, TL-31) and the DICOM export (TL-44) are class T3, and the analysis
  package TL-33 is class T2. In a scanner it is device software, and Chapter 35's serious HZ-5 would make the
  export class C unless a control outside the software is credited (ask your team).

### What class C would add

No MiniDAQ item is class C. A hazard only a class C item could carry would leave two choices:

1. **Raise the process.** Every item in `minidaq_server` becomes class C: for about 9,800 lines
   (Chapter 34's survey), a large, permanent cost paid by code unrelated to the hazard.
2. **Segregate the item.** Move the class C responsibility into its own process, behind a validating
   interface. The boards' bias control is the natural candidate: its own thread, a port, and the
   board's hardware protection above 60 C.

Devices usually take the second: keep the most dangerous responsibilities small, behind ports.

## The interfaces

### Interfaces inside the server

The internal interfaces are C++ classes owned by the layer that uses them: the application declares
`DetectorPort`, `CoincidenceSinkPort`, `HardwarePort` and `AuditSink` in `control/ports.hpp`
(Chapter 6). The contracts worth repeating are about threads and failure, which a compiler does not
check:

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
- **Failures are values, not exceptions, at a thread boundary:** an exception on a stage thread has
  nowhere useful to go.
- **Each call has one owner thread**, written in the header comment.

One level lower, a `RegisterBus` is the only way to reach a board, and every implementation reports
every failure in its return type:

```{.cpp include="minidaq/include/minidaq/hw/register.hpp" snippet="bus"}
```

The memory-mapped bus, the simulated board and a bus a test makes hang implement these two
functions. The typed registers above them are generated (`tools/regmap_gen.py`, TL-25), so a write
to a read-only register is a compile error.

### External interfaces and their versions

Every external interface MiniDAQ owns carries a version that every reader checks. MiniDAQ
{{version}} uses:

| Interface | Version | Rule for a reader |
|---|---|---|
| Control protocol (NDJSON over TCP) | API 4.0 | Every request names its API; one whose major version differs, or that names none, is refused with `unsupported_api` (ADR 0036); the status fields are part of the API (ADR 0013); a subscriber is sent events in one numbered order, each command's after its events (ADR 0047) |
| Acquisition configuration | schema 3.0 | Its own major version and any minor up to its own; a newer minor is refused, not half understood; unknown keys are errors; the topology of readout nodes is required, and every path it names must be below the server's data root (CR-0048) |
| Hardware description | schema 1.1 | As the configuration |
| Calibration table | format 1.0 | Version, CRC-32, scanner serial, expiry and the limits of a working detector, checked before use |
| Readout packets | MDQ-R1, words MDQ-P1 revision 1.1 | A sequence number per source; a bad packet is counted by reason, never silently dropped; a time marker is a word no single can be, which an older reader drops as invalid |
| List-mode files | MDQ-L2 (reads MDQ-L1) | A versioned header with JSON metadata and the topology; CRC-32 per block header and payload; the readout node of each single |
| Firmware contract | ICD-FEB version 6, register map 1.3 | The firmware's identity and version checked every slow-control cycle (ADR 0019); the registers of map 1.2 used only with firmware 1.3 or later (ADR 0033), the clock status of map 1.3 only with firmware 1.4 or later (ADR 0037) |
| Update bundles | Ed25519-signed manifest | Trusted only through the keys installed by the platform |
| DICOM export | the conformance of Chapter 35 | The archive's status per instance decides delivery |

Two habits make these versions useful rather than decorative:

- **A reader refuses what it does not understand.** A reader that skipped an unknown key would run
  an acquisition with settings the operator did not choose.
- **The version is in the data, not in the file name or the build,** so a record read years later
  can still be interpreted.

Figure [](#fig-app-interfaces) puts the nine on one page.

```{.figure #fig-app-interfaces src="book/figures/tikz/appendix/interfaces.tex" caption="The external interfaces MiniDAQ owns, each with the version its readers check." alt="MiniDAQ in the center with nine interfaces around it: control protocol API 4.0; acquisition configuration schema 3.0; hardware description schema 1.1; calibration table format 1.0 with a CRC; readout packets MDQ-R1; list-mode files MDQ-L2; firmware contract ICD-FEB 6; update bundles with an Ed25519 manifest; DICOM export to the conformance of Chapter 35. A note says a reader refuses what it does not understand and the version is in the data, not the file name." width="80%"}
```

## Concurrency architecture

Concurrency is an architectural decision: the threads decide which data is shared and who may block
whom. MiniDAQ's server has a fixed set of threads, decided at start:

- **Five pipeline stages** (source, decode, sort, pair, write), joined by batched SPSC channels
  (ADR 0002), each optionally real-time from an `rt_profile_file` (Chapter 4).
- **The service's monitor**, woken by a port's fault bell and otherwise every 20 ms: port faults,
  lost readout nodes, late singles, the end of the run, latency snapshots (ADR 0047).
- **One list-mode I/O thread per run**, which writes blocks, calls fsync by policy and returns
  buffers to the writer stage.
- **The slow control**, which owns the boards' bias and runs its cycle.
- **The control server**, a `poll()` loop over up to eight clients.
- **The watchdog** under systemd, which pings only while every heartbeat is recent (ADR 0020).
- **The main thread**, which waits for a signal and shuts down in order.

Stage threads share only the channels between neighbors, and with the control plane only atomics:
counters, histograms, the stop request and the heartbeats. Control threads take the service's mutex;
stage threads never do, and allocate nothing after start.

Figure [](#fig-app-threads) draws the threads and what they share.

```{.figure #fig-app-threads src="book/figures/tikz/appendix/threads.tex" caption="The server's threads, fixed at start. The five stages share only their channels; the control plane reaches them only through atomics." alt="Top row: source, decode, sort, pair and write, joined by SPSC channels, noted as the hot path with no lock, no allocation after start and no system call per batch. The write stage feeds the list-mode I/O thread, which returns buffers. A dashed line marks atomics only: counters, histograms, stop request and heartbeats. Bottom row: the service monitor every 20 ms, the slow control, the control server with poll and 8 clients, the watchdog under systemd, and the main thread that shuts down in order; they take the service's mutex, which stage threads never do." width="95%"}
```

The channel's ring (Chapter 3, F7) hands off each slot with one release store and one acquire load:
no lock or system call on the hot path. A full pipeline shows up as *no empty batch available* at
the producer, the one place the drop policy acts and counts.

Figure [](#fig-app-ring) draws one channel.

```{.figure #fig-app-ring src="book/figures/tikz/appendix/ring.tex" caption="A batched SPSC channel. One release store and one acquire load order each hand-off; empty batches come back through a second ring, and the drop policy acts only when none is left." alt="A ring of eight slots, three filled with full batches. On the left the producer stage writes a slot and then stores the tail index with release; on the right the consumer stage loads it with acquire and then reads the slot. An arrow below returns empty batches through a second ring; when no empty batch is available, the drop policy acts and counts. A note says each side caches the other's index and reads the shared atomic only when the ring looks full or empty." width="90%"}
```

ThreadSanitizer runs every test (the `tsan` preset), and the stress run repeats the concurrent tests
a hundred times under it each release. It found Chapter 6's lock-order inversion before any test
hung. Each loop that matters stamps a heartbeat, so the watchdog can tell a hung server from a slow
one.

## SOUP boundaries

A SOUP item's requirements are in `soup-list.md` (Chapter 7). The architecture decides **where** it
may be used, because the boundary decides what a defect in it can reach.

| SOUP | Allowed in | Forbidden in | Why the boundary is there |
|---|---|---|---|
| nlohmann/json 3.12.0 | application, adapters, apps | core (`layers.json`) | Allocates and throws; parses untrusted input. Kept off the hot path, so a parser defect cannot alter a coincidence |
| OpenSSL 3 (platform) | `access` (`control/access`, `control/tls`, `control/signing`) and `update` (linked privately) | core and application, and every public header | Large and security critical; reaches the network. Confined to the items that need TLS and signatures |
| C++ and C libraries, kernel, systemd, GNU tar | everywhere; tar only in `update` | nowhere | The platform. Pinned as one definition (`platform/platform.json`) and checked at installation |
| GoogleTest, Google Benchmark | tests and benchmarks | the shipped programs | Never shipped; qualified as tools |
| pybind11 3.1.0 | the projector's Python module | the server | The offline chain only |
| pydicom, pynetdicom | the DICOM export's tests | the export itself | Independent oracles; nothing of them is needed to export |

The first two rows are enforced: `tools/check_layers.py` fails the unit tests if a core file
includes `nlohmann/`, `openssl/` or a socket header:

```{.json include="docs/architecture/layers.json"}
```

So a JSON library defect can misread a configuration, the same hazard as the simulator's invented
data, but cannot change a run's data. And an OpenSSL advisory concerns two items and three programs,
not the whole server. The triage (threat model, section 8) can say whether MiniDAQ uses the touched
features, because the SOUP entry lists them.

Figure [](#fig-app-soup) draws the boundaries on the layers.

```{.figure #fig-app-soup src="book/figures/tikz/appendix/soup.tex" caption="Where each SOUP item may be used. The layers of layers.json with the boundaries check_layers.py enforces, and the SOUP that stays outside the shipped server." alt="Four stacked layers, apps, adapters, application and core. nlohmann/json is allowed in apps, adapters and application; OpenSSL only in adapters, for access and update. A thick line below application says no nlohmann, openssl or socket headers in the core, which is the hot path; a line below adapters says no openssl or sockets in application. A dashed box says the platform is everywhere, tar in update only. On the right, outside the shipped server: GoogleTest and Benchmark for tests only, pybind11 for the projector module, pydicom and pynetdicom for the export's tests." width="95%"}
```

The last boundary is the test oracle. A SOUP item used only by tests, such as pydicom, can let a
defect through, so the export's own strict reader checks the same files. `measurements/ch35` records
a tag in the wrong byte order that pydicom read without a warning.

## Patterns, and the decisions that chose them

A few design moves recur through the book, each chosen in a decision record and given here with its
cost: a pattern without its cost is advice.

### Ports and adapters

The application owns interfaces for everything it needs from outside, and adapters implement them
(Chapter 6). The service is tested with a backwards detector, a failing sink or an overheating
board; in Chapter 9 a UDP receiver replaced the simulator without a change to the service.

*Cost:* a virtual call per batch, and one more class per external thing. *Revisit when:* a profile
shows the call on the hot path; then make the port a template parameter.

### Batched, single-producer single-consumer channels (ADR 0002)

Each stage has one producer and one consumer, exchanging batches through pre-allocated pools. The
decision rejected three options:

- a mutex-protected queue: below the throughput requirement, and a lock on the hot path invites
  priority inversion;
- a bounded MPMC queue: it pays for safety one producer does not need, and several consumers break
  ordering;
- one thread doing everything: no stage can be pinned, measured or isolated.

*Cost:* a stage cannot be parallelized without a merger to restore the order, and the batch size
trades latency for throughput (`max_batch_delay_us` bounds the wait). *Revisit when:* a stage cannot
keep up on one core; then split by sector, joined by ADR 0010's watermark merger.

### An explicit state machine (ADR 0005)

States and events are enums, and the transitions are one `constexpr` table. A test compares a JSON copy of the
table with the code. Rejected: flags spread over functions, the State pattern, and a library (SOUP
for five states).

*Cost:* actions live in the service, around the table. *Revisit when:* guards depend on data, such
as `start` only with a valid calibration; the guard then belongs in the service.

### Validate at the boundary, refuse what is not understood

Every input from outside is parsed by a reader before anything acts on it: configuration, hardware
description, calibration table, control requests, readout packets, update bundles, archive
responses. The reader checks types, ranges and versions, and reports **every** error with its
location. Inside the
boundary, code works with validated types.

*Cost:* long readers and longer tests. *Revisit when:* never in a device. Chapter 7's fuzzers found
crashes in the readers, not behind them.

### Count everything, drop only by policy

Every stage counts what it received, passed, filtered and dropped. Only the source may drop, by
policy; the sink pushes back. Chapter 33 turns the counters into conservation equations; the UDP
receiver also asks the kernel for its drops (ADR 0018).

*Cost:* relaxed atomics on separate cache lines, and status fields that are part of the versioned
API (ADR 0013). *Revisit when:* never. A DAQ that loses data silently is HZ-1.

### Generate from one specification

The register map, the design file index and the SBOM are generated from one source each; the schema
document and the state diagram are compared with the code. The typed registers (ADR 0017) are the
strongest case: the compiler refuses an access the specification forbids.

*Cost:* a generator is a tool to qualify, as the register generator was. *Revisit when:* the firmware team has a register
tool; then generate from its output.

### Own the small, buy the large

MiniDAQ wrote its own framing, property harness, flight recorder, register generator, list-mode
format and DICOM encoder. It bought JSON, TLS, the test framework, the benchmark library, the
binding generator and the numerical libraries. The rule comes from ADRs 0003, 0004, 0012, 0014,
0015, 0016, 0017 and 0030. Write a part when it is small, central and testable byte for byte; buy
it when it is large, security critical or specialist.

*Cost:* a product would more likely replace its own DICOM encoder with a toolkit (ADR 0030). MiniDAQ's own
property harness has fewer generators than RapidCheck. *Revisit when:* a part of its own grows beyond what
one engineer can review in an afternoon.

### Durable before acknowledged

The same pattern appears four times:

- a list-mode file gets its final name only after its data and directory are synced;
- a run is complete only when the sink's `close` has stored the run record;
- a DICOM instance leaves the outbox only on the archive's success status;
- an update switches slots only after the new slot is verified and written.

Write to a temporary place, make it durable, then make it visible in one atomic step, so a crash
leaves the old state or the new one. *Cost:* fsync time and tests that cut the power after every
step (Chapters 12 and 25). *Revisit when:* the fsync policy limits throughput; then change the
policy, not the pattern.

### Offline what can be offline (ADR 0022)

The corrections, reconstruction, analysis and DICOM export run after the acquisition, from the
list-mode files and the run record. A new correction method changes a tool, not the class B server.

*Cost:* no image during the scan, and a run record that must carry what the tools need (the
`corrections` object). *Revisit when:* a workflow needs an image before the patient leaves the
table; then a reconstruction service beside the server, fed by files it cannot write back to.

## Tradeoffs at a glance

Reversing a decision is a new ADR that supersedes the old one, as ADR 0012 superseded ADR 0007.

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

An architecture description is a claim about the code, and claims drift. MiniDAQ turns every claim a
machine can check into a test:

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

Chapter 34's survey also checks the item map for unclaimed files, files two items claim and empty
prefixes. Two items whose changes always come together suggest a misplaced boundary.

Figure [](#fig-app-checks) arranges the table by when each check runs.

```{.figure #fig-app-checks src="book/figures/tikz/appendix/checks.tex" caption="Keeping the architecture true: each claim a machine can check, by when it runs. Only whether the architecture is still the right one is left to the review." alt="Five lanes. Every ctest run: layers and forbidden headers, every file in one item, requirements and the trace matrix, state diagram equals table, register map equals specification, SOUP pins equal the list and the SBOM. CI: a change of a requirement, hazard or the item map names a change request. Release checks: a changed controlled document has a new version. On demand: the survey of hotspots, unclaimed files and empty prefixes. Review: whether the architecture is still the right one, with every ADR and at every release." width="90%"}
```

Whether the architecture is still the right one is the review's question. Every ADR is reviewed
with its code. At each release the description, the item list and the open issues of section 12 are
read again.

Writing this appendix found two pieces of drift. Section 12 listed "ADR 0001 to 0020", twelve
records behind. Section 6 had no row for the slow control's thread, which Chapter 22 added (fixed
in version 19). A sentence that summarizes a list goes stale as soon as the list grows; link
to the list instead.

## Designing for change

A scanner's DAQ lives ten years or more, through new detectors, platforms and teams. The
architecture makes each change local:

- **A new detector or readout.** The detector is a port (Chapters 9 and 22): a new packet format
  adds a decoder in `format/` and an adapter, and changes nothing above them.
- **A new acquisition setting.** Schemas 1.1 to 1.4 each added a section with defaults, and every
  earlier file stayed valid. Removing or redefining a key is a new major version, which old readers
  refuse.
- **A new client of the control API.** A new console needs the protocol document and a token, not
  MiniDAQ's code; `minidaq_ctl` is only the reference client.
- **A new compiler or standard library.** Code is written against `minidaq::Expected`, a shim for
  Clang 18 that became an alias of `std::expected` (3.0, ADR 0046), without changing a call site.
  The presets build with two compilers.
- **A new platform release.** A new `platform/platform.json`, a SOUP review and the platform tests,
  not a search through the code for assumptions.
- **A new reconstruction or correction method.** A new tool version, run again on the same data;
  the class B server does not change.
- **A new team.** The ADRs keep their rejected options and every requirement change names its change
  request, so a new engineer can answer *why is it like this?* from the repository.

Each likely change has one place to happen, and a check that notices when it happens elsewhere.

Figure [](#fig-app-change) collects the list.

```{.figure #fig-app-change src="book/figures/tikz/appendix/change.tex" caption="Designing for change: each change a scanner's software is likely to meet in ten years, and the one place where it happens." alt="Seven rows, each a change with an arrow to its place: a new detector or readout to a decoder in format and an adapter; a new acquisition setting to a new minor schema version; a new client of the API to the protocol document and a token; a new compiler or library to the Expected shim becoming an alias; a new platform release to a new platform.json and SOUP review; a new reconstruction method to a new tool version on the same data; a new team to the ADRs, document histories and commits." width="80%"}
```

## Checklist for an architecture review

Use it on MiniDAQ at a release, or adapt it to your team's procedure (ask your team which review
records your quality system requires).

::: {.box-steps #steps-app-architecture title="On the job: review an architecture"}
1. Check that every item in the item list still has one responsibility, and that the history shows
   no two items that always change together.
2. Check that every class follows from the worst hazard of the item and of its process, and that the
   rationale names the hazards.
3. Check that every crossing between processes validates its input, and that every claimed
   segregation bounds the consequence of a failure, not only the memory.
4. Check that every SOUP item is used only where the layer rules allow it. Its requirements list the
   features used, and its anomaly review is current.
5. Check that every internal interface states its threads and its failure reporting, and every
   external one its version and its reader's rule.
6. Check that every decision record that the release touched is current, or superseded by a new one.
7. Check that the architecture description's version and history record what the release changed.
   No summary in it (a version, a range, a count) may be older than the thing it summarizes.
8. Read the open issues of section 12 of the description again. Each is still open, closed by a
   change request or accepted with a reason.
:::
