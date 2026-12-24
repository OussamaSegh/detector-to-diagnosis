# MiniDAQ software architecture description

Version 36 (MiniDAQ 3.0.0). Status: approved as a correction after release 3.0.0, 2026-12-24, given by the coordinator under the software lead's standing delegation (2026-11-15 and 2026-11-23), in writing on 2026-12-24 at 00:48 UTC; written for CR-0058. Version 35 was approved as a correction after release 3.0.0, 2026-12-24, given by the coordinator under the software lead's standing delegation (2026-11-15 and 2026-11-23), in writing on 2026-12-24 at 00:25 UTC; written for CR-0057. Version 34 was approved as a correction after release 3.0.0, 2026-12-04, given by the coordinator under the software lead's standing delegation (2026-11-15 and 2026-11-23), in writing on 2026-12-04 at 13:48 UTC; written for CR-0055. Version 33 was approved for release 3.0.0, 2026-11-30, given by the coordinator under the software lead's standing delegation (2026-11-15 and 2026-11-23), in writing on 2026-11-30 at 07:00 UTC; written for CR-0051. Versions 32 (written for CR-0050), 31 (for CR-0044 to CR-0047) and 30 (for CR-0043) are not approved separately. Version 29 was approved for release 2.2.0, 2026-11-24, given by the author (software lead) in writing on 2026-11-24 at 08:25 UTC. Version 28 was approved for release 2.0.0, 2026-11-16, given by the coordinator under the software lead's standing delegation of 2026-11-15.

This document describes the current architecture of MiniDAQ. It follows the structure that an
architecture description in an IEC 62304 software development process is expected to cover
(software items, their interfaces, SOUP, segregation, verification), written for a teaching
project. It is not a document of any manufacturer's quality management system, and it does not
reproduce the standard: read the standard and your organization's procedures for the actual
requirements. The reasoning behind individual decisions is in the architecture decision records
in [`docs/adr/`](../adr/README.md).

## 1. Purpose and scope

MiniDAQ receives a stream of detector singles, decodes and time-sorts them, pairs them into
coincidences and hands the coincidences to a sink, while an operator configures, starts, stops
and monitors the acquisition over a control API. It covers:

- the acquisition pipeline (Chapters 2 to 5),
- the control plane: configuration, state machine, service, audit trail and TCP control API
  (Chapter 6),
- a detector simulator with ground truth (Chapter 8),
- a UDP readout link: MDQ-R1 packets, sequence tracking, the UDP detector adapter
  (Chapter 9, [ADR 0009](../adr/0009-udp-readout-link.md)),
- the coincidence sorter in the pair stage and a merger for many boards' streams
  (Chapter 10, [ADR 0010](../adr/0010-coincidence-sorter-and-merger.md)),
- a front-end dead-time and pile-up model in the simulator, and a replay source that drives
  the pipeline with a recorded stream to measure each stage's capacity
  (Chapter 11, [ADR 0011](../adr/0011-front-end-model-and-capacity-measurement.md)),
- list-mode files in the MDQ-L2 format ([specification](../formats/mdq-l2.md)), written by a
  two-thread sink with rotation, an fsync policy, crash-safe renames and a run record, and a
  sinogram histogrammer (Chapter 12, [ADR 0012](../adr/0012-mdq-l1-list-mode-format-and-writer.md));
  each record names the readout node of each single and the files of earlier releases, MDQ-L1
  ([specification](../formats/mdq-l1.md)), are still read (Chapter 41,
  [ADR 0049](../adr/0049-each-record-names-the-readout-node-of-each-single.md)).
- the regulatory file: intended use and regulatory context (Chapter 13), and the IEC 62304
  documents of Chapter 14: [development plan](../regulatory/sdp.md),
  [requirements](../regulatory/srs.md), [trace matrix](../regulatory/trace-matrix.md),
  software items and safety classes (section 4), [SOUP list](../regulatory/soup-list.md) and
  [known anomalies](../regulatory/known-anomalies.md).
- a property-based test harness for the units (Chapter 18,
  [ADR 0015](../adr/0015-property-based-tests-with-a-small-harness.md)), system tests with
  replayed data and a soak (Chapter 19), and a reproducible build with a release package of the
  programs and their evidence (Chapter 20, CR-0006); none of them is part of the shipped
  programs except the version and build ID they report.
- diagnostics: a flight recorder of recent events in memory (item core), a crash report
  written by the dying server (item rt) and the control command `diagnostics`, API 2.1
  (Chapter 21, [ADR 0016](../adr/0016-flight-recorder-and-crash-report.md)).
- the front-end boards: registers generated from one specification, a memory-mapped bus and a
  simulated board, and a slow control that keeps the SiPM bias right for the temperature and
  switches a faulty board off (item hw, control API 2.2, Chapter 22,
  [ADR 0017](../adr/0017-register-map-and-slow-control.md)).
- the receive path's drop counters: the datagrams dropped at MiniDAQ's socket, including the
  last ones of a run, and the host's and the network card's counters (Chapter 23,
  [ADR 0018](../adr/0018-kernel-udp-receive-with-drop-accounting.md)).
- the contract with the boards' firmware: an interface control document
  ([ICD-FEB](../hw/icd-feb.md)), a firmware check in every slow-control cycle, and a run whose
  triggers go on after its pipeline starts and whose stop waits until every board has sent what
  its output FIFO holds (items hw and service, control API 2.3, Chapter 24,
  [ADR 0019](../adr/0019-firmware-contract-and-run-sequencing.md)).
- calibration: a table per scanner of each crystal's energy curve and channel delay, which the
  pipeline's decode stage applies to every single, a photopeak monitor per block that names the
  blocks whose calibration has drifted, and the procedure that makes the table, `tools/calib`
  (items processing, pipeline, config and service, control API 2.4, Chapter 26,
  [ADR 0021](../adr/0021-calibration-table-and-procedure.md)).
- time markers and the datagrams the boards sent: register map 1.2 of firmware 1.3; the decoder
  reads a marker word as a promise of the board, the pipeline passes it to the sorter beside the
  singles, and the integrity verdict compares the boards' datagrams with the link's (items format, sorter,
  processing, pipeline, hw and service, control API 2.5, Chapter 24,
  [ADR 0033](../adr/0033-time-markers-in-the-readout-stream-and-a-count-of-datagrams-sent.md)).
- signatures: one implementation of Ed25519 and SHA-256 (`control/signing`, library
  `minidaq_signing`, item access) shared by the update tool, the server and `minidaq_listmode`;
  the server signs each run's record with the digests of its files and uses only signed
  calibration tables when the site installs keys (items access, output, service and server,
  [ADR 0034](../adr/0034-signed-run-records-calibration-tables-and-reports.md)).
- the time base: a monitor in the pair stage that estimates each detector block's clock offset,
  interval by interval, from the true coincidences, and each board's clock status of register
  map 1.3 (firmware 1.4); a block at alarm or a lock lost during a run makes the run incomplete
  (items processing, pipeline, config, hw and service, configuration schema 2.1, control API 3.1,
  Chapter 38, [ADR 0037](../adr/0037-watch-the-time-base-from-the-data-and-the-hardware.md)).
- the inputs of the corrections: a singles counter per crystal and per block in the pipeline and
  a `corrections` object in the run record (the windows, the singles, the prompts and delayeds),
  from which the corrections tool, `tools/recon`, computes the normalization, randoms, scatter,
  attenuation, dead-time and decay corrections after the acquisition (items processing and
  service, Chapter 27, [ADR 0022](../adr/0022-corrections-offline-from-list-mode.md)).
- the reconstruction: OSEM with the corrections in the model and a matrix-free Joseph projector
  whose backprojection is its exact adjoint, in the same tool, `tools/recon` (tool TL-31,
  Chapter 28, [ADR 0023](../adr/0023-iterative-reconstruction-with-the-corrections-in-the-model.md)).
- the reconstruction's projector in C++ (`recon/`, library `recon_projector`), called from
  Python through the pybind11 module `recon_cpp`, with the numpy projector as its reference;
  outside the product, part of tool TL-31 (Chapter 29,
  [ADR 0024](../adr/0024-cpp-projector-with-python-bindings.md)).
- image quality: filtered backprojection for the spatial resolution of point sources, and the
  figures of merit (widths, contrast recovery, background variability) by which a reconstruction
  protocol is measured and accepted, in `tools/recon` (tool TL-31, Chapter 30,
  [ADR 0025](../adr/0025-image-quality-figures-of-merit-after-nema.md)).
- the run analysis and the QC report: the installable Python package `analysis/`
  (`minidaq_analysis`, program `minidaq-qc`), which reads MDQ-L2 and MDQ-L1 runs through a memory map, fits
  peaks by Poisson maximum likelihood, checks a protocol's limits and records the provenance of
  every report; outside the product, tool TL-33, with its libraries pinned by a lock file (tools
  TL-34 to TL-36, Chapter 31,
  [ADR 0026](../adr/0026-analysis-package-poisson-fits-and-provenance.md)).
- the build as an interface for other projects: the projector library installs as the CMake
  package `recon` (target `recon::projector`), and its Python module builds as the wheel
  `minidaq-recon` with scikit-build-core from the same CMake project; every configuration is one
  workflow preset; C++ formatting is checked on changed lines (tools TL-37 and TL-38, Chapter 32,
  [ADR 0027](../adr/0027-installable-packages-presets-and-changed-line-formatting.md)).

- several readout nodes in one process: the simulator divides the scanner's blocks among up to
  eight nodes with their own clocks, and the node merge corrects the clocks and merges the
  nodes' streams in the source stage, before the sort stage; one node, the default, bypasses
  it (CR-0037, [ADR 0041](../adr/0041-merge-the-readout-nodes-in-the-source-stage.md)).

Not yet covered: a source that reads several readout links at once, and nodes that are separate
processes or machines (roadmap 3.0.0, Chapters 41 and 42). The control API's security is described in the
[threat model](../regulatory/security/threat-model.md) (Chapter 17).

## 2. Context and external interfaces

| External entity | Interface | Direction | Notes |
|---|---|---|---|
| Detector readout | MDQ-P1 words (`minidaq/format/packed_single.hpp`) through `DetectorPort`: in-process (`SimulatedDetector`) or in MDQ-R1 packets over UDP (`UdpDetector`, `minidaq/format/readout_packet.hpp`) | in | One link per adapter; the readout network must be dedicated (no authentication, [ADR 0009](../adr/0009-udp-readout-link.md)) |
| Data consumer | Batches of `Coincidence` through `CoincidenceSinkPort`: MDQ-L2 list-mode files and a run record (`ListModeSink`, [specification](../formats/mdq-l2.md)), MDQ-L1 files read, or a counting sink | out | `output.type` selects the sink; files carry no patient identity; the run record's `corrections` object is what `tools/recon` (tool TL-30) reads with the files |
| Front-end boards | 32-bit registers through `RegisterBus`: `MmioBus` over a UIO device or a PCI resource file, or `FakeBoard`; described by a hardware description, schema 1.1 ([register map](../hw/feb-register-map.md) 1.3, the contract [ICD-FEB](../hw/icd-feb.md)) | both | The slow control owns the bias; the board's own protection switches it off above 60 C ([ADR 0017](../adr/0017-register-map-and-slow-control.md)) |
| Operator, scripts, test harness | Control protocol 4.0 (major version 4: every request names its version, ADR 0036; a subscribed client is also sent events, ADR 0047): newline-delimited JSON over TCP, 127.0.0.1:7700 by default ([ADR 0003](../adr/0003-control-protocol.md)), with token authentication and optional TLS 1.3 ([ADR 0014](../adr/0014-control-api-authentication-and-tls.md)) | in/out | `minidaq_ctl` is the reference client; binding beyond loopback needs TLS and tokens |
| Configuration files | JSON, schema version 3.0 ([schema](acquisition-config.schema.json); files of earlier major versions refused, 2.x converted by `tools/migrate_config.py`) | in | Comments allowed; validated before use |
| Calibration table | JSON, schema version 1.0 ([format](../formats/calibration.md)), written by `tools/calib` and named by the configuration | in | Checked against its CRC-32, the scanner serial, its expiry and the limits of a working detector before use |
| Audit trail | JSON Lines file, one record per control action | out | Appended and flushed per record; optional fsync |
| Operating system | Linux: threads, CPU affinity, `SCHED_FIFO`, `mlockall`, sockets; the receive path's counters in `/proc/net` and `/sys/class/net` | both | Real-time settings from an `rt_profile_file` (Chapter 4); the platform is defined in `platform/platform.json` and checked at installation (Chapter 25) |
| Service manager (systemd) | sd_notify(3) datagrams to `NOTIFY_SOCKET`: READY, STOPPING, STATUS, and WATCHDOG while healthy (`packaging/systemd/minidaq.service`) | out | Restarts the server on a crash or a missed watchdog; starts the rollback unit after repeated failure ([ADR 0020](../adr/0020-platform-watchdog-and-signed-updates.md)) |
| Release process | Update bundles: Ed25519-signed manifest and archive, read by `minidaq_update` | in | Trusted only through the keys in `/etc/minidaq/update-keys` |

## 3. Requirements that shape the architecture

| Concern | Requirement (book level, not a product requirement) | Where it is met |
|---|---|---|
| Throughput | Sustain 10 M singles/s with margin, 30 M/s at high activity (assumption: confirm with team) | Batched SPSC pipeline, [performance budget](../performance-budget.md); capacity with a realistic stream measured per stage ([ADR 0011](../adr/0011-front-end-model-and-capacity-measurement.md)) |
| Data integrity | No silent loss inside the PC; every drop and every filtered item is counted; no stored record is returned unless its checksum is right | Stage counters; only the source may drop, by policy; the list-mode sink pushes back instead of dropping; CRC-32 per block header and payload ([ADR 0012](../adr/0012-mdq-l1-list-mode-format-and-writer.md)) |
| Durability | A file with a final name is complete; a crash loses at most the unsynced tail of one file | `.part` files, fsync, rename without replace, directory fsync; configurable fsync policy; crash test (`measurements/ch12/crash.txt`) |
| Ordering | Coincidences are never formed from out-of-order singles | Sort stage counts late singles; the service faults the run; the sorter and the merger count and drop singles they cannot place |
| Coincidence rules | Every sorting rule is explicit, configured and tested against ground truth | `CoincidenceSorter` and `SorterConfig` ([ADR 0010](../adr/0010-coincidence-sorter-and-merger.md)), `test_coincidence_sorter.cpp` |
| Latency | Bounded end-to-end latency, measured from when data was due | Per-stage and end-to-end histograms; `max_batch_delay_us` |
| Control | Commands are accepted only in states where they are safe | Table-driven state machine ([ADR 0005](../adr/0005-acquisition-state-machine.md)) |
| Availability of a run | A control client failure does not stop an acquisition | Service owns the run ([ADR 0003](../adr/0003-control-protocol.md)) |
| Accountability | Who did what, when, with what result | Audit trail of commands, transitions, connections and faults |
| Testability | Every hardware dependency can be simulated | Ports and adapters (section 4) |

## 4. Software items and layers

![MiniDAQ components. Arrows point from a component to what it uses.](components.svg)

Source: [components.dot](components.dot). MiniDAQ has four layers. A layer may use only the
layers below it; [`layers.json`](layers.json) states the rule and `tools/check_layers.py`
enforces it on every `#include` as part of the unit tests (`architecture.layers`).

| Layer | Items | Responsibility | May use |
|---|---|---|---|
| core (`minidaq_core`, and `minidaq_simulation` for sim and the simulated board) | core types, format, pipeline, metrics, processing, rt, sim, hw, the host counters (`net/`) | The hot path: decode, sort, pair, count, measure. No JSON, no sockets, no allocation after start | core |
| application (`minidaq_control`) | `AcquisitionService`, `StateMachine`, `AcquisitionConfig`, ports (`DetectorPort`, `CoincidenceSinkPort`, `AuditSink`) | Policy: what an acquisition is, which commands are allowed, how faults end a run | core, application |
| adapters (`minidaq_control`) | `SimulatedDetector`, `UdpDetector`, `SlowControlHardware`, `CountingSink`, `ListModeSink`, `FileOps`, `JsonLinesAuditLog`, control protocol, `ControlServer`, `TokenStore`, `TlsStream`, `ServiceManagerLink` and `Watchdog`; `minidaq_update_lib` (bundles, slots) | Details: where words come from, where results and records go, how commands arrive | core, application, adapters |
| apps | `minidaq_server`, `minidaq_ctl`, `minidaq_update`, `minidaq_jitter`, `minidaq_latency`, `minidaq_sim`, `minidaq_send`, `minidaq_listmode` | Wiring: choose adapters, parse command lines, handle signals | everything |

The application layer depends on interfaces (ports) that it owns; adapters implement them.
This is dependency inversion: the policy does not depend on the details, so the service can be
tested with scripted detectors and fault-injecting sinks, and a real receiver replaces the
simulator without changing the service.

The product build (preset `product`, CMake option `MINIDAQ_WITH_SIMULATOR` off, CR-0029) does not
link `minidaq_simulation` into the server: `SimulatedDetector` and the simulated boards of
`SlowControlHardware` are compiled out, and the service refuses the synthetic source at
`configure` (SRS-PLT-012). The development programs, the tests and the benchmarks link it.
The product also refuses the fsync policy `none` at `configure` (SRS-PLT-013, CR-0058): with it a
power loss can leave a short file under its final name. Development builds keep it for
measurements.

### Software items and safety classes

The layers say what may use what. The software items say what is classified, verified and
changed as a unit. [`software-items.json`](software-items.json) lists every item with the
files it owns, the process it runs in, its IEC 62304 safety class and the hazards it can
contribute to; `tools/check_items.py` (test `architecture.items`) checks that every source
file belongs to exactly one item, that each class is at least what its worst hazard implies,
that items in one process share the highest class there (section 10), and that every
requirement of the [SRS](../regulatory/srs.md) names an item. The hazards are preliminary,
written for this classification; Chapter 15's risk analysis replaces them, and the severities
assume risk controls outside the software (assumption: confirm with team).

| Item | Owns | Runs in | Class | Why |
|---|---|---|---|---|
| core | `core/` | server | B | Types, units, geometry, CRC-32 under every stage |
| format | `format/` | server | B | Decodes readout data, encodes list-mode files |
| pipeline | `pipeline/` | server | B | Moves every single between threads |
| metrics | `metrics/` | server | B | Observes only (A alone); B because nothing segregates it from the pipeline |
| rt | `rt/` | server | B | Scheduling and memory locking of the stages |
| processing | energy filter, sinogram, count rates, calibration table, photopeak monitor and singles counter | server | B | Hot-path filter and quality-control views; applies each crystal's calibration (H-11); counts the singles the randoms and dead-time corrections need (H-12) |
| sorter | `CoincidenceSorter` | server | B | Decides every coincidence |
| merger | `StreamMerger`, `NodeMerge` | server | B | Orders many boards' singles; merges the readout nodes' streams in true time (CR-0037) and declares a silent node lost (CR-0047) |
| sim | `sim/`, the simulated board | development programs and tests | not shipped | The product build leaves it out of the server (CR-0029) |
| config | `config/`, including the calibration table file | server | B | Validates the acquisition settings and the calibration table |
| service | service, state machine, ports | server | B | Owns the run and its faults |
| protocol | control protocol and server | server | B | Accepts commands from the network |
| access | tokens, roles, start-up token, TLS (`control/access`, `control/tls`) | server, ctl | B | Decides who may control the acquisition |
| readout | UDP detector, the multi-node UDP detector (`MergedNodesDetector`, CR-0047), default adapters, host counters (`net/`) | server | B | Receives the readout link and counts its losses, the kernel's drops included |
| hw | registers, buses, slow control, hardware description and its adapter | server | B | Sets the detectors' bias and switches it off on a fault (H-10) |
| output | list-mode sink, file operations | server | B | Makes the data durable with its run record |
| audit | JSON Lines audit log | server | B | Records actions (A alone); B for the same reason as metrics |
| platform | `ServiceManagerLink`, `Watchdog` (`control/service_manager`) | server | B | Tells systemd the server is ready and, while its loops beat, alive (Chapter 25) |
| update | `minidaq_update` and its library (`update/`) | its own process, as root | B | Installs only signed versions, and returns to the last good one (Chapter 25) |
| server | `minidaq_server` | server | B | Wiring and signals |
| ctl | `minidaq_ctl` | its own process | B | Holds an operator token and verifies the server before sending it (A until CR-0004) |
| tools | `minidaq_jitter`, `minidaq_latency`, `minidaq_send`, `minidaq_sim`, `minidaq_listmode` | not shipped | none | Development and verification tools (Chapter 20) |

The software system is class B: its highest item.

### Classification review for release 3.0.0

Since CR-0050 the risk file names, for every hazard, the items that can contribute to it and the
severity of its harm after the risk controls outside the software system, and `docs.risk` fails
if an item's class is lower than that severity implies. The classification uses only controls
outside the software (IEC 62304 4.3): it assumes that the software, its own risk controls
included, fails.

The one hazard whose two severities differ is H-18, the partial scan (CR-0047): its harm, a wrong
diagnosis, is serious (S3), and merger, service, readout and output contribute to it. They stay
class B because, after the controls outside the software, the harm is non-serious (S2), for the
reasons the risk file gives:

- **The controls counted** are those of HZ-1: image review by a trained reader, the daily quality
  control with a phantom, and clinical correlation.
- **Why they apply to a partial scan.** A lost node takes the data of whole detector blocks with
  it, so the missing sensitivity follows the detector's geometry: a band of lines of response,
  the same in every bed position and in the phantom. A reader knows that pattern from a failed
  block, and no physiology makes it. A node that stays down (a failed PC, link or switch port)
  fails the next daily quality control, before the next patient. A loss short enough to leave no
  visible pattern lowers the counts of the band by the lost fraction of the run, a few percent,
  which is within the variation a reader allows for. This is the reasoning that already keeps
  H-01, coincidences lost without notice, non-serious; H-18 is a new cause of the same situation.
- **What the argument rests on** (CR-0051, after the review of the release candidate). The
  external controls do not make a missed diagnosis less harmful; they make a partial scan
  detectable before a decision rests on it. A node that drops out and recovers, once or many
  times, passes the daily quality control, and nothing outside the software bounds the fraction
  it loses: the argument rests on the band's pattern, not on its size. A pattern is evidence to a
  physician who reads the image, not to a number computed from it, so the argument holds only
  because the intended use excludes quantitative decisions taken from a number on the image
  (an uptake ratio or a Centiloid value against a threshold), which brain PET for cognitive
  impairment often uses elsewhere.
- **Why RC-59 to RC-61 are not counted.** They are the software's own controls: the loss
  detection, the integrity verdict and the QC report's check. The classification asks what
  happens when the software fails, so it cannot count the software's detection of its own
  failure. These controls lower the probability of harm in the risk analysis (P3 to P2), not the
  class.
- **What would make the items class C.** Any one of these would: an intended use that includes
  quantitative decisions, where a band lowered by part of a run changes a number without a
  visible pattern (the intended use excludes them since CR-0051, and a product that claims them
  starts at class C); a reader study showing that
  readers take the band for a defect; or a workflow without the daily quality control or the
  trained reader. Class C would bring the detailed design and unit acceptance criteria of SDP
  section 9 to every item of the server process, since nothing segregates them (section 10).

- **The form of the argument** (CR-0055, the independent review of release 3.0.0). IEC 62304 4.3
  asks two questions in order: whether the risk of the hazardous situation is acceptable after
  the controls outside the software, and, if it is not, how severe the possible harm is. External
  controls enter the first question, where they lower a probability; the second has no place for
  them. H-18's entry says that its external controls do not make the harm less severe and
  records a lower severity after them, so the argument above is a probability argument written in
  a severity field. Its S2 is the harm when the reader or the quality control catches the band
  (a repeated scan, a delayed diagnosis); the wrong diagnosis (S3) stays possible when they miss
  it, and the risk file has no evidence of how often that is. In the standard's form the claim is
  that the risk is acceptable after the external controls. MiniDAQ keeps class B on that claim as
  a teaching choice (assumption: confirm with team). A manufacturer should expect a notified body
  to ask for the reader evidence, for class C for the server process, or for the node merge to be
  segregated from the other items (section 10).

The independent review of release 3.0.0 challenged this review; the last point is its result.

## 5. Interfaces between items

| Interface | Provider | Users | Contract |
|---|---|---|---|
| `DetectorPort` | adapters | pipeline source stage (via service) | `read()` fills a span and returns at once (0: no data); `fault()` and `counters()` are thread-safe and read from control threads; `due_times()` optional |
| `CoincidenceSinkPort` | adapters | pipeline write stage, service | `write()` on the writer thread, must not throw; `close(run_record)` once, by the service after the stages have drained, makes the run durable and stores the record (an error is a fault); `fault()` and `counters()` as above |
| `AuditSink` | adapters (file), tests | service, server | Called synchronously on control threads only, never on stage threads |
| `AcquisitionPipeline` | core | service | `start()`, `request_stop()`, `wait()`, `finished()`, counters and histograms readable from any thread |
| `AcquisitionService` | application | protocol, server, tests | `configure`, `start`, `stop`, `reset` return a `CommandResult`; `status()` returns a JSON snapshot; thread-safe |
| `HardwarePort` | hw (`SlowControlHardware`) | service | `not_ready()`, `fault()` and `boards()` read the last cycle's copy; `acknowledge()` and `set_triggers()` ask the next cycle, which `set_triggers()` starts at once; `triggers_are()` and `drained()` answer from that copy, and a board in fault is neither (Chapter 24) |
| `rt::Heartbeat`, `rt::HealthMonitor` | rt | service, protocol, hw, server | A loop calls `beat()` once per pass (wait-free); `silent()` lists the heartbeats older than their limit; the monitor is complete before the `Watchdog` reads it (Chapter 25) |
| `handle_request` | adapters | server | One request line in, one response line out; never throws |
| Configuration | application | apps, protocol | `parse_config` returns a validated `AcquisitionConfig` or all errors with JSON Pointer paths |

## 6. Dynamic behavior

### Threads

| Thread | Count | Created by | Real-time | Work |
|---|---|---|---|---|
| Pipeline stages | 5 | `AcquisitionPipeline::start` | Optional, from `rt_profile_file` | Source, decode, sort, pair, write |
| Service monitor | 1 | `AcquisitionService` | No | Every 20 ms, and at once when a port rings (ADR 0047): port faults, late singles, end of run, latency snapshots |
| List-mode I/O | 1 per run | `ListModeSink` | No | Writes blocks, calls fsync by policy, rotates and renames files, returns buffers to the writer |
| Control server | 1 | `ControlServer::start` | No | `poll()` over up to 8 clients |
| Slow control | 1 with front-end boards | `SlowControl::start` | No | Every cycle: reads each board's sensors and status, sets its bias for the temperature, switches it off on a fault (Chapter 22) |
| Watchdog | 1 under systemd with `WatchdogSec=` | `Watchdog` | No | Every half watchdog interval: pings systemd if every heartbeat is recent, reports changes of health (Chapter 25) |
| Main | 1 | process | No | Waits for SIGINT/SIGTERM, then shuts down in order |

Control threads take the service's mutex; stage threads never do. The only shared state
between them is atomics (counters, histograms, the stop request).

The lock order ([ADR 0047](../adr/0047-pushed-events-their-order-and-the-lock-order.md)): the
service's mutex, then the state machine's, then the event bus's, then a subscription's; the bus
is a leaf that calls nothing under its lock. A port that detects a fault on its own thread (the
UDP receiver on the source stage, the list-mode I/O thread, the slow control) rings the
service's bell: under the bell's own mutex it sets a flag under the monitor's wait mutex and
wakes the monitor. No port thread takes the service's mutex, and the monitor never holds the
wait mutex while it calls a port. The control server is woken by an eventfd when a subscriber's
queue gets an event, and writes a command's events before its response.

### Acquisition states

![The acquisition state machine](states.svg)

Source: [states.dot](states.dot) and [acquisition-states.json](acquisition-states.json),
which a unit test compares with the transition table in the code.

### A run

1. `configure`: the configuration is validated (and its `rt_profile_file` read) before the state
   changes; an invalid configuration changes nothing.
2. `start`: the service releases the previous run's pipeline and ports (a port may hold an
   exclusive resource, such as a UDP port), creates fresh ports from the factories, builds a
   pipeline and starts it. A factory failure is a `device_error` and leaves the state at
   configured.
3. The run ends when the source has delivered `source.stop_after_s` worth of data, or on `stop`
   (state stopping while the stages drain). The monitor sees all stages finished, closes the
   sink with the run record (the final status) and applies `drained`: back to configured,
   ready for another run with the same configuration. A sink that cannot make the run durable
   ends it in a fault instead.
4. A port fault or out-of-order singles: the monitor stops the source and applies `error`. The
   fault stays visible in `status` until a client sends `reset`, which waits for the stages to
   drain.

## 7. Configuration

A configuration file has a `schema_version` (`MAJOR.MINOR`). The reader accepts its own major
version and any minor version up to its own; a newer minor version is refused with a clear
message rather than half-understood. Unknown keys are errors with a "did you mean"
suggestion, so a misspelled key cannot silently fall back to a default. `status` reports the
effective configuration, defaults included, and the audit trail records it at every
`configure`. Schema 1.1 (Chapter 9) adds `source.type` `"udp"` and the `source.udp` section;
`stop_after_s` applies to the synthetic source only. Schema 1.2 (Chapter 10) adds the
`sorter` section: delayed window, window mode, multiples policy, energy window, minimum
sector difference and field of view. Files of 1.0 and 1.1 remain valid and get the sorter's
defaults, which include an energy gate and a delayed window that the earlier placeholder
pair stage did not have. Schema 1.3 (Chapter 12) adds the `output` section: the sink type
(`none` or `listmode`), directory, file prefix and size, fsync policy, block size, buffers and
the maximum block delay. Schema 1.4 (Chapter 26) adds the `calibration` section.

Schema 2.0 (CR-0030) is the first major change. It requires `source.type`, which 1.x
took to be `"synthetic"` when a file left it out (hazard H-06); moves `stop_after_s` into
`source` and `pipeline.coincidence_window_ps` to `sorter.window_ps`; and renames
`output.max_file_mb` to `max_file_mib` and `rt_profile` to `rt_profile_file`. No default
changed. A 1.x file is refused with a message that names `tools/migrate_config.py`, which
converts it and validates the result against the schema document; `docs/migration-2.0.md`
lists the changes of the configuration and of control API 3.0 together, and the additions of
schema 2.1 and API 3.1 that need no migration.

Schema 3.0 (CR-0045, ADR 0048) is the second: it requires a `topology` of named readout nodes,
each with its blocks, its clock offset and, for the UDP source, its address and port, which
move there from `source.udp`. A 2.x file is refused with the way to convert it; the tool's path
for 1.x files is removed. `docs/migration-3.0.md` lists the changes of schema 3.0, control API
4.0 and the list-mode format MDQ-L2 together.

## 8. Observability

- **Counters** per stage (in, out, dropped, filtered, batches, stalls, idle polls): relaxed
  atomics written by one thread each.
- **Latency histograms** per stage and end to end, cumulative for the run and for the last
  completed interval (`recent_latency_ns`, 1 s by default).
- **Status**: one JSON snapshot with state, run, fault, effective configuration, counters,
  latencies, late singles and the detector's own counters (`detector_counters`: for the UDP
  link, datagrams, packets delivered, lost, reordered and stale, rejections by reason,
  resyncs, the granted receive buffer, the datagrams dropped at the socket, and the host's and
  the network card's drop counters since the run began), the front-end boards (`hardware`:
  state, temperature, bias and fault of each board), and the sorter's eleven counters (`sorter_counters`: singles
  in, rejected by energy and order, windows by size, geometry rejections, prompts, delayed),
  and the sink's counters (`sink_counters`: for list mode, coincidences, blocks, bytes, files,
  buffer waits, fsyncs and their longest duration, dropped blocks after a fault).
- **Run record**: at the end of a run the list-mode sink stores the final status next to the
  data (`<prefix>-<run>.run.json`), so the files say how they were acquired without the logs.
- **Audit trail**: control actions, transitions, faults, client connections. The hot path does
  not log; the monitor thread turns counters and faults into records.

## 9. SOUP

| Item | Version | Used by | Why | Requirements on it |
|---|---|---|---|---|
| nlohmann/json | 3.12.0, SHA-256 pinned | application, adapters, apps (not core) | Configuration and control protocol ([ADR 0004](../adr/0004-json-library.md)) | Correct parsing of untrusted input; errors catchable; not on the hot path |
| OpenSSL | 3.0 or later, the platform's (3.5.5 on Ubuntu 26.04 from MiniDAQ 3.0; 3.0.13 until 2.3) | adapters (`access`, `tls`), linked privately into `minidaq_control` | TLS 1.3, SHA-256, random tokens ([ADR 0014](../adr/0014-control-api-authentication-and-tls.md)) | Correct TLS 1.3 and certificate verification; a cryptographically secure random generator; security updates from the platform |
| GoogleTest | 1.15.2 | tests only | Unit and exercise tests | Not shipped |
| Google Benchmark | 1.9.1 | benchmarks only | Performance measurements | Not shipped |
| C++ standard library, Linux C library and kernel interfaces, systemd, GNU tar | the exact package versions of `platform/platform.json` (minidaq-platform-2, Ubuntu 26.04, from MiniDAQ 3.0) | everything; tar by `minidaq_update` | Threads, atomics, sockets, real-time scheduling; service supervision; extraction of bundles | Checked at installation by `tools/platform_check.py`, which writes the platform's SBOM (Chapter 25) |

The full SOUP list, with requirements on each item and the anomaly review, is
[`docs/regulatory/soup-list.md`](../regulatory/soup-list.md) (Chapter 7); `tools/make_sbom.py` generates the CycloneDX SBOM from the same pins.

## 10. Segregation

- The hot path (`minidaq_core`) has no dependency on the control plane, JSON or sockets;
  `tools/check_layers.py` and the separate library target make this a build-time fact.
- Control clients run in separate processes and reach the service only through the protocol;
  a client crash cannot corrupt the service's memory.
- Within the server process there is no memory isolation between items: a memory error in
  any of them can corrupt any other. MiniDAQ therefore claims no segregation inside the
  process, and every item there has the class of the highest one, B (section 4). Items that
  would be class A alone, such as `metrics` and `audit`, are developed and verified as B.
- `minidaq_ctl` runs in its own process and reaches the server only through the protocol,
  whose input the server validates. Until Chapter 17 this segregation let `ctl` be class A.
  Since CR-0004 it holds an operator token and must verify the server before sending it, so a
  defect in it can disclose a token (HZ-4): process isolation no longer limits what its
  failure can cause, and `ctl` is class B.
- `minidaq_update` (item `update`) runs in its own process, as root, and shares nothing with the
  server but the files it installs; the server cannot write them (`ProtectSystem=strict`).
  The updater is installed by the platform image outside the slots, so that a defective update
  cannot replace the program that rolls it back (Chapter 25).
- A class C item, if the risk analysis ever finds one, would need either the whole process
  at class C or a segregation that holds against its neighbors' failures, such as a separate
  process with a validated interface. Chapter 15 decides whether any hazard needs it.

## 11. How this architecture is verified

| Check | How | Where |
|---|---|---|
| Layering | Include check on every test run | `tools/check_layers.py`, test `architecture.layers` |
| State machine | Every state/event pair, listener order, concurrency; JSON copy equals code | `test_acquisition_state.cpp` |
| Service behavior | Lifecycle, faults, illegal commands, conservation of counts, with simulated ports | `test_acquisition_service.cpp` |
| Protocol and server | Framing, versioning, errors, disconnects, overlong requests | `test_control_protocol.cpp` |
| Access control and TLS | Tokens, roles, secure defaults, deadlines, TLS 1.3 only, certificate verification, an intruder and an eavesdropper; the protocol fuzzer's authorization property | `test_security.cpp`, `fuzz/fuzz_protocol.cpp` |
| Threat model | Every element analyzed for each STRIDE category; mitigations verified | `tools/check_threats.py`, test `docs.threats` |
| Configuration | Reader rules; schema document agrees with the reader | `test_config.cpp` |
| Coincidence sorter and merger | Exact agreement with the simulator's truth counter, chunking independence, accounting, policies, randoms bias; merger order, waiting, late boards, ties; the node merge against the single-node oracle; fuzzing | `test_coincidence_sorter.cpp`, `test_stream_merger.cpp`, `test_readout_nodes.cpp` (with the loss of a node), `fuzz/fuzz_sorter.cpp` |
| Front-end model and capacity | Dead-time stage against both formulas and by hand, chunking, accounting; replay order and rate; count-rate and bottleneck measurements regenerated by one command each | `test_dead_time.cpp`, `test_count_rates.cpp`, `test_replay_source.cpp`, `measurements/ch11/` |
| Front-end hardware | Register access rules at compile time, the bus, the simulated board's failures, the slow control at simulated time, the service with simulated boards, a board that overheats in a run | `test_hw_registers.cpp`, `test_slow_control.cpp`, `test_hardware_service.cpp`, `system.hardware` |
| Receive path | Every datagram delivered or counted, the tail of a burst included; the kernel's counter formats from captured text | `test_udp_detector.cpp`, `test_host_counters.cpp`, `measurements/ch23/` |
| Platform and updates | The notification protocol against a socket the test binds, the health-gated watchdog, a hung bus; signatures, refusals, A/B switching, a power cut after every step; the unit rules and `systemd-analyze verify`; the platform check | `test_health.cpp`, `test_update.cpp`, `system.platform`, `tools.make_update`, `packaging.units`, `tools.platform_check` |
| Concurrency | All of the above under ThreadSanitizer | `tsan` preset |
| Review | This document and each ADR are reviewed with the code that implements them | pull requests |

## 12. Decisions and open issues

Decisions: [the ADR index](../adr/README.md) (ADR 0001 to 0034 at version 22). Known anomalies, with their evaluation:
[known-anomalies.md](../regulatory/known-anomalies.md).

Open issues:

- Residual security gaps (unsigned list-mode files, an audit trail that its own user can
  rewrite, no rate limiting): [threat model, section 7](../regulatory/security/threat-model.md#7-residual-gaps).
- Late singles end the run; whether a tolerance is acceptable is a physics and risk question
  for Chapter 15. The sorter itself counts and drops them, so a tolerance could be configured.
- The sorter holds its last 104 ns of singles until more data or the end of the run; a silent
  source needs time markers to flush them earlier.
- The dead-time model's parameters (1 µs per block, worst-case pile-up) are illustrations;
  the measured behavior of your scanner's front end must replace them before the count-rate curves
  are used for a decision.

## 13. Document history

| Version | Change |
|---|---|
| 1 | First version: layers, ports, control API and state machine (Chapter 6). |
| 2 | UDP readout link (Chapter 9). |
| 3 | Coincidence sorter and merger (Chapter 10). |
| 4 | Front-end model and count-rate capacity (Chapter 11). |
| 5 | Software items with their safety classes, layers and segregation (Chapter 14). |
| 6 | This history (Chapter 16), reconstructed from git for versions 1 to 5. Version 1 was also edited in Chapter 7 (the SOUP list, ADR 0008) and version 4 in Chapter 12 (the list-mode sink, the run record, configuration schema 1.3), each before its release and without a record of the change, which is what this history now provides. |
| 7 | Chapter 17: the control API's security (API 2.0, item `access`, `ctl` class B, OpenSSL as SOUP, CR-0004). Also corrects what version 6 left stale: the API version (1.1 since CR-0003), the nlohmann/json version (3.12.0 since CR-0002) and the range of ADRs. |
| 8 | Part IV, recorded at the release checks of 0.4.0 (MDQ-PR-031): the test harness, system tests and release package (Chapters 18 to 20), the diagnostics of Chapter 21 (ADR 0016, CR-0007) and control API 2.1. Also editorial: the text names no manufacturer. |
| 9 | Part V: the front-end boards and item `hw` (Chapter 22, ADR 0017, CR-0008, control API 2.2) and the receive path's drop counters (Chapter 23, ADR 0018, CR-0009). |
| 10 | Chapter 24: the firmware contract (ICD-FEB, version 1), the firmware check and the run's sequencing with the boards' triggers and FIFOs (ADR 0019, CR-0010, control API 2.3). |
| 11 | Chapter 25: the platform (definition, units, health-gated watchdog) and signed updates with rollback; items `platform` and `update`; the threads and SOUP that come with them (ADR 0020, CR-0011). Also corrects what version 10 left stale in section 2: the hardware description schema (1.1) and the control protocol (2.3). |
| 12 | Chapter 26: calibration (the table, its file format, the photopeak monitor, the procedure `tools/calib` as tool TL-29), configuration schema 1.4 and control API 2.4 (ADR 0021, CR-0012). |
| 13 | Chapter 27: the inputs of the corrections (the singles counter, the run record's `corrections` object) and the corrections tool `tools/recon` as tool TL-30 (ADR 0022, CR-0013). |
| 14 | Chapter 28: the reconstruction in `tools/recon` as tool TL-31 (ADR 0023, CR-0014). |
| 15 | Chapter 29: the C++ projector `recon/` and its Python module, pybind11 as SOUP (ADR 0024, CR-0015). |
| 16 | Chapter 30: FBP and the image quality figures of merit in `tools/recon` (ADR 0025, CR-0016). |
| 17 | Chapter 31: the analysis package `analysis/` as tool TL-33, its libraries as TL-34 to TL-36 (ADR 0026, CR-0017). |
| 18 | Chapter 32: the installed CMake package of the projector, its wheel, the workflow presets and the formatting check (ADR 0027, CR-0018). |
| 19 | The architecture appendix of the book: corrects what earlier versions left stale, the range of decisions in section 12 (ADR 0001 to 0032, not 0020) and the slow-control thread missing from section 6 since Chapter 22. Chapters 33 to 37 added no item, layer or interface to the server (Chapter 35 added the preliminary hazard HZ-5, which no server item carries); their tools are in the tool list. |
| 20 | Approved by the software lead for release 1.1.0; the content is that of version 19 (MDQ-PR-066). |
| 21 | Release 1.3.0: time markers and the datagrams sent, register map 1.2, control API 2.5 (ADR 0033, CR-0026). |
| 22 | Release 1.3.0: signed run records, calibration tables and reports, and the shared `minidaq_signing` library (ADR 0034, CR-0027). |
| 23 | Approved for release 1.3.0, given by the coordinator under the software lead's standing delegation of 2026-11-15; the content is that of version 22. |
| 24 | The product build without the simulator: the library `minidaq_simulation`, item sim not shipped (CR-0029). |
| 25 | Control API 3.0 and configuration schema 2.0 (ADR 0036, CR-0030). |
| 26 | Chapter 38: the time base monitor and the boards' clock status, configuration schema 2.1, control API 3.1, register map 1.3 (ADR 0037, CR-0031). |
| 27 | The external interfaces name the versions of release 2.0.0: control API 3.1, configuration schema 2.1, register map 1.3 (review of 2.0.0). |
| 28 | Approved for release 2.0.0, given by the coordinator under the software lead's standing delegation of 2026-11-15; the content is that of version 27. |
| 29 | Several readout nodes in the simulator and the node merge before the sort stage, configuration schema 2.2 (ADR 0041, CR-0037). Approved for release 2.2.0 by the author (software lead), in writing on 2026-11-24. |
| 30 | The platform is Ubuntu 26.04 (`minidaq-platform-2`) with OpenSSL 3.5 (CR-0043, ADR 0046). |
| 31 | Configuration schema 3.0, a topology of readout nodes (ADR 0048, CR-0045); control API 4.0, pushed events, the event bus and the lock order of the fault path, which closes MDQ-PR-006 (ADR 0047, CR-0044); list-mode format MDQ-L2, the readout node of each single (ADR 0049, CR-0046); the multi-node UDP detector and the loss of a readout node, which stops the run and keeps what is complete (ADR 0050, CR-0047) |
| 32 | The classification review for release 3.0.0, after the controls outside the software (CR-0050). |
| 33 | The classification review rests on the intended use's exclusion of quantitative decisions and says that the external controls act on detectability, including for a node that drops out and recovers (CR-0051). |
| 34 | Correction after release 3.0.0, from its independent review: the classification review says that its argument for H-18 answers the standard's question of risk after the external controls, not the question of severity, and what a manufacturer should expect (CR-0055, MDQ-PR-133). No class changes. |
| 35 | Correction after release 3.0.0: section 1 no longer names a development version, and section 2 names configuration schema 3.0 (CR-0057). |
| 36 | Correction after release 3.0.0: the product build refuses the fsync policy `none` (CR-0058, MDQ-PR-144). |
