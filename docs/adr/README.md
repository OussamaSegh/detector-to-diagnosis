# Architecture decision records

One file per decision, numbered in the order the decisions were made, never renumbered.
A decision that changes is not edited away: write a new record and mark the old one
"Superseded by NNNN". The format is in [0001](0001-record-architecture-decisions.md);
`exercises/ch06/e3_adrs` contains a checker for it.

| Number | Title | Status |
|---|---|---|
| [0001](0001-record-architecture-decisions.md) | Record architecture decisions | Accepted |
| [0002](0002-batched-spsc-channels.md) | Batched SPSC channels between pipeline stages | Accepted |
| [0003](0003-control-protocol.md) | Control protocol: newline-delimited JSON over TCP | Accepted |
| [0004](0004-json-library.md) | JSON library for the control plane | Accepted |
| [0005](0005-acquisition-state-machine.md) | A table-driven acquisition state machine | Accepted |
| [0006](0006-cpp20-with-expected-shim.md) | C++20 with a std::expected shim | Superseded by [0035](0035-cpp23-baseline.md) |
| [0007](0007-list-mode-file-format.md) | List-mode file format | Superseded by [0012](0012-mdq-l1-list-mode-format-and-writer.md) |
| [0008](0008-hardened-release-builds.md) | Hardened release builds | Accepted |
| [0009](0009-udp-readout-link.md) | UDP readout link with sequence numbers and a bounded reorder buffer | Accepted |
| [0010](0010-coincidence-sorter-and-merger.md) | A streaming coincidence sorter with configurable policies, and a watermark merger | Accepted |
| [0011](0011-front-end-model-and-capacity-measurement.md) | Front-end dead time in the simulator, and capacity measured with a replayed stream | Accepted |
| [0012](0012-mdq-l1-list-mode-format-and-writer.md) | MDQ-L1, a custom block format for list-mode data, written by a two-thread sink | Accepted |
| [0013](0013-versioned-status-fields.md) | The status object is part of the versioned control API (API 1.1) | Accepted |
| [0014](0014-control-api-authentication-and-tls.md) | Control API authentication with bearer tokens and roles, over TLS 1.3 | Accepted |
| [0015](0015-property-based-tests-with-a-small-harness.md) | Property-based tests with a small in-house harness | Accepted |
| [0016](0016-flight-recorder-and-crash-report.md) | A flight recorder in memory and a crash report written by the dying process | Accepted |
| [0017](0017-register-map-and-slow-control.md) | Registers generated from one specification, a bus interface, and a slow-control loop that owns the bias | Accepted |
| [0018](0018-kernel-udp-receive-with-drop-accounting.md) | Kernel UDP sockets with full drop accounting, and no kernel bypass until a measurement asks for it | Accepted |
| [0019](0019-firmware-contract-and-run-sequencing.md) | An interface control document with the firmware, a firmware check every cycle, and a run stop that waits for the boards to drain | Accepted |
| [0020](0020-platform-watchdog-and-signed-updates.md) | A defined platform, a watchdog that sees inside the server, and signed updates into two slots with rollback | Accepted |
| [0021](0021-calibration-table-and-procedure.md) | A calibration table per scanner, applied by the server, made by a Python procedure with acceptance criteria | Accepted |
| [0022](0022-corrections-offline-from-list-mode.md) | Corrections computed after the acquisition from the list mode and the run record | Accepted |
| [0023](0023-iterative-reconstruction-with-the-corrections-in-the-model.md) | Iterative reconstruction with the corrections in the model | Accepted |
| [0024](0024-cpp-projector-with-python-bindings.md) | The projector in C++, called from Python through pybind11 | Accepted |
| [0025](0025-image-quality-figures-of-merit-after-nema.md) | Image quality measured by figures of merit after NEMA NU 2, with fixed methods and limits from repeatability | Accepted |
| [0026](0026-analysis-package-poisson-fits-and-provenance.md) | The run analysis as an installable Python package, with Poisson fits and provenance | Accepted |
| [0027](0027-installable-packages-presets-and-changed-line-formatting.md) | Installable CMake packages, a workflow preset per configuration, a wheel from the same project, and formatting checked on changed lines | Accepted |
| [0028](0028-end-to-end-reference-acceptance-specification-and-requirements-freeze.md) | The chain checked end to end against an offline reference, a written acceptance specification, and a requirements freeze | Accepted |
| [0029](0029-codebase-survey-from-the-projects-own-records.md) | A codebase survey from the project's own records, with hotspots and checks of the item map | Accepted |
| [0030](0030-dicom-export-own-encoder-content-derived-uids-and-an-outbox.md) | The DICOM export: an own encoder checked by independent peers, UIDs derived from the content, and an outbox | Accepted |
| [0031](0031-a-commit-policy-checked-in-ci-from-its-first-commit.md) | A commit policy checked in CI from its first commit, with git's own trailer rule and a trace at the level of a requirement | Accepted |
| [0032](0032-ai-assisted-changes-recorded-in-trailers-and-verified-like-any-other.md) | AI-assisted changes: recorded in trailers, verified like any other change, with a test for each change of product code | Accepted |
| [0033](0033-time-markers-in-the-readout-stream-and-a-count-of-datagrams-sent.md) | Time markers in the readout stream as words no single can be, and a count of the datagrams each board sent | Accepted |
| [0034](0034-signed-run-records-calibration-tables-and-reports.md) | Signed run records with the digests of their files, signed calibration tables and reports | Accepted |
| [0035](0035-cpp23-baseline.md) | C++23 as the baseline, keeping the Expected alias for Clang | Superseded by [0046](0046-ubuntu-2604-and-cpp23-without-the-shim.md) |
| [0036](0036-control-api-3-every-request-names-its-api.md) | Control API 3.0: renamed fields, and every request names its API | Accepted |
| [0037](0037-watch-the-time-base-from-the-data-and-the-hardware.md) | Watch the time base from the data and from the hardware's lock status | Accepted |
| [0038](0038-time-of-flight-in-the-projector-and-only-on-a-trusted-time-base.md) | Time of flight in the projector, and only on a time base the run says held | Accepted |
| [0039](0039-maintain-releases-from-the-records-the-project-already-keeps.md) | Maintain releases from the records the project already keeps | Accepted |
| [0040](0040-judge-agent-changes-by-the-projects-own-checks.md) | Judge an agent's changes by the project's own checks, and keep its files under control | Accepted |
| [0041](0041-merge-the-readout-nodes-in-the-source-stage.md) | Merge the readout nodes in the source stage, waiting for every node | Accepted |
| [0042](0042-a-read-only-tool-server-with-the-standard-library.md) | A read-only tool server, in the standard library, for the run records | Accepted |
| [0043](0043-commands-are-thin-wrappers-started-only-by-a-person.md) | Commands are thin wrappers over tested tools, started only by a person | Accepted |
| [0044](0044-validate-the-agent-workflow-as-a-process.md) | Validate the agent workflow as a process; the model is an untrusted author | Accepted |
| [0045](0045-an-optional-gpu-projector-with-the-cpu-as-its-oracle.md) | An optional GPU projector, whose kernels also run on the CPU as their own oracle | Accepted |
| [0046](0046-ubuntu-2604-and-cpp23-without-the-shim.md) | Ubuntu 26.04 LTS as the one platform, and C++23 without the shim | Accepted |
| [0047](0047-pushed-events-their-order-and-the-lock-order.md) | Pushed events, their order, and the lock order of the fault path | Accepted |
| [0048](0048-a-topology-of-named-readout-nodes.md) | A topology of named readout nodes, required in every configuration | Accepted |
| [0049](0049-each-record-names-the-readout-node-of-each-single.md) | Each list-mode record names the readout node of each single | Accepted |
| [0050](0050-stop-and-keep-when-a-readout-node-is-lost.md) | Stop and keep what is complete when a readout node is lost | Accepted |
