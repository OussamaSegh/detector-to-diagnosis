# MiniDAQ software requirements specification

Version 51 (MiniDAQ 3.0.0). Status: approved as a correction after release 3.0.0, 2026-12-24, given by the coordinator under the software lead's standing delegation (2026-11-15 and 2026-11-23), in writing on 2026-12-24 at 00:48 UTC; written for CR-0058. Version 50 was approved as a correction after release 3.0.0, 2026-12-24, given by the coordinator under the software lead's standing delegation (2026-11-15 and 2026-11-23), in writing on 2026-12-24 at 00:25 UTC; written for CR-0057. Version 49 was approved as a correction after release 3.0.0, 2026-12-07, given by the coordinator under the software lead's standing delegation (2026-11-15 and 2026-11-23), in writing on 2026-12-07 at 10:33 UTC; written for CR-0056. Version 48 was approved as a correction after release 3.0.0, 2026-12-04, given by the coordinator under the software lead's standing delegation (2026-11-15 and 2026-11-23), in writing on 2026-12-04 at 13:48 UTC; written for CR-0054. Version 47 was approved for release 3.0.0, 2026-12-03, given by the coordinator under the software lead's standing delegation (2026-11-15 and 2026-11-23), in writing on 2026-12-03 at 21:31 UTC; written for CR-0053. Version 46 was approved for release 3.0.0, 2026-11-30, given by the coordinator under the software lead's standing delegation (2026-11-15 and 2026-11-23), in writing on 2026-11-30 at 07:00 UTC. Version 39 was approved for release 2.2.0, 2026-11-24, given by the author (software lead) in writing on 2026-11-24 at 08:25 UTC. Version 38 was approved for release 2.1.0, 2026-11-23, given by the author (software lead) in writing on 2026-11-23 at 00:25 UTC. Version 37 was approved for release 2.0.0, 2026-11-16, given by the coordinator under the software lead's standing delegation of 2026-11-15.

This document states what MiniDAQ's software shall do, one testable requirement per row. It
follows the content that IEC 62304 expects of software requirements (functional and
performance requirements, inputs and outputs, interfaces, alarms and faults, security, data
definitions, and requirements that implement risk controls) for a teaching project. It is not
a document of any manufacturer's quality management system and does not reproduce the standard.

## 1. How to read this document

- **ID** is permanent. A withdrawn requirement keeps its ID with the text "Withdrawn"; an ID
  is never reused. Test code names the requirement it verifies with a comment
  `// REQ: SRS-AREA-nnn` (or `# REQ:` in Python).
- **Item** is the software item that implements the requirement, as named in the
  [architecture description](../architecture/architecture.md#4-software-items-and-layers).
- **Method** is how the requirement is verified: T (test), A (analysis), I (inspection),
  D (demonstration), M (measurement). A requirement verified other than by test names its
  evidence in [section 3](#3-verification-other-than-test).
- The [trace matrix](trace-matrix.md) is generated from this file and the tags in the tests by
  `tools/trace_matrix.py`. The test `docs.trace` fails if a T requirement has no test, a test names a
  requirement that does not exist, or the committed matrix is out of date. The test
  `docs.srs` runs `tools/req_lint.py` on this file.
- Numbers marked as assumptions in the [performance budget](../performance-budget.md) are
  book-level numbers (assumption: confirm with team); the product's numbers come from the
  system requirements of the scanner.
- Requirements that implement a risk control are listed with their controls in the trace
  matrix, from the [hazard analysis](risk/hazards.json) (Chapter 15).

## 2. Requirements

### 2.1 Core types (CORE)

| ID | Requirement | Item | Method |
|---|---|---|---|
| SRS-CORE-001 | The core types shall represent times as integer picoseconds and energies in keV as distinct types, so that adding a time to an energy does not compile and arithmetic within one unit is exact. | core | T |

### 2.2 Data formats (FMT)

| ID | Requirement | Item | Method |
|---|---|---|---|
| SRS-FMT-001 | The raw single format shall store a single in 16 bytes from which the parser restores the time, crystal and energy unchanged. | format | T |
| SRS-FMT-002 | The raw single parser shall reject a record that is shorter than 16 bytes, has a negative time, a crystal outside the scanner, or an energy that is not finite or outside 0 to 2000 keV, and return the reason. | format | T |
| SRS-FMT-010 | The packed single format MDQ-P1 shall pack crystal, energy code and time code into 64 bits without overlapping fields. | format | T |
| SRS-FMT-011 | The packed single codec shall restore the crystal exactly and the time and energy within one quantization step of their codes. | format | T |
| SRS-FMT-012 | The time unwrapper shall reconstruct the full time across any number of wraps of the time code, provided consecutive singles are less than half a wrap period apart. | format | T |
| SRS-FMT-013 | The packed single decoder shall count and drop every word whose crystal ID is outside the scanner, except a time marker (SRS-FMT-014). | format | T |
| SRS-FMT-014 | The packed single decoder shall read a word with crystal ID 32767 and energy code 2047 as a time marker, not as a single: count it, unwrap its time like a single's, and report the latest marker time once. | format | T |

### 2.3 Readout link (RDO)

| ID | Requirement | Item | Method |
|---|---|---|---|
| SRS-RDO-001 | The MDQ-R1 packet codec shall encode and decode the header fields and the payload words of a readout packet unchanged, in little-endian byte order. | format | T |
| SRS-RDO-002 | The MDQ-R1 packet decoder shall reject every datagram that is too short or has a wrong magic number, version, flags, word count, length or reserved field, and return the reason. | format | T |
| SRS-RDO-003 | The sequence tracker shall compute the distance between packet sequence numbers modulo 2^32 packets, so that ordering is correct across the wrap of the counter. | readout | T |
| SRS-RDO-004 | The sequence tracker shall deliver packets in sequence order, holding at most the configured reorder window of packets. | readout | T |
| SRS-RDO-005 | When a gap in the sequence lasts longer than the configured hold time or exceeds the reorder window, the sequence tracker shall declare the missing packets lost, count them, deliver the packets that follow, and count and discard duplicates. | readout | T |
| SRS-RDO-006 | When the sequence jumps beyond the maximum gap, or a run of consecutive packets is stale relative to the delivered sequence, the sequence tracker shall resynchronize to the new numbering and count the resynchronization instead of counting the jump as loss. | readout | T |
| SRS-RDO-007 | When the link loses, reorders and duplicates packets, the sequence tracker shall deliver the words in order, declare lost exactly the packets that were lost, and count every duplicate as stale. | readout | T |
| SRS-RDO-010 | The UDP detector adapter shall refuse an address that is not a numeric IPv4 address and report the port it bound. | readout | T |
| SRS-RDO-011 | The UDP detector adapter shall deliver the words of the packets in sequence order and count every rejected datagram by reason and every lost packet. | readout | T |
| SRS-RDO-012 | When the configuration selects the UDP source, the acquisition service shall acquire from the network, report the link counters in its status, and release the previous run's port before it opens the next run's. | service | T |
| SRS-RDO-013 | The UDP detector adapter shall report the number of datagrams that the kernel dropped at its socket, including datagrams dropped after the last datagram it received. | readout | T |
| SRS-RDO-015 | The acquisition service's run integrity verdict shall count a nonzero socket drop count of the UDP detector adapter as a loss. | service | T |
| SRS-RDO-016 | When the UDP source has several readout nodes, the UDP detector adapter shall read each node's stream from that node's own address and port, decode each node's times with that node's own counter, and deliver the nodes' singles merged by the node merge. | readout | T |
| SRS-RDO-014 | The UDP detector adapter shall report the host's UDP, receive backlog and network interface drop counters as their changes since the adapter was opened, for the counters it can read and for no others. | readout | T |

### 2.4 Pipeline (PIPE)

| ID | Requirement | Item | Method |
|---|---|---|---|
| SRS-PIPE-001 | The single-producer single-consumer ring shall deliver items in the order they were pushed and report full and empty correctly. | pipeline | T |
| SRS-PIPE-002 | The single-producer single-consumer ring shall deliver every item exactly once when producer and consumer run on different threads. | pipeline | T |
| SRS-PIPE-003 | The multi-producer multi-consumer queue shall deliver every item exactly once with four producers and two consumers. | pipeline | T |
| SRS-PIPE-004 | The batch channel shall deliver every batch published before it was closed, even when the consumer observes the close before the last batch. | pipeline | T |
| SRS-PIPE-010 | The acquisition pipeline shall produce the same coincidences as the single-threaded reference implementation for the same input. | pipeline | T |
| SRS-PIPE-011 | When a downstream stage cannot keep up, the acquisition pipeline shall drop data only at the source, by the configured overflow policy, and count every dropped word. | pipeline | T |
| SRS-PIPE-012 | When a stop is requested, the acquisition pipeline shall process all data already read by the source before its stages finish. | pipeline | T |
| SRS-PIPE-013 | The acquisition pipeline shall pass each time marker from the decode stage to the coincidence sorter, moved earlier by the largest time offset of the calibration in use, count the markers apart from the filtered words, and give the same coincidences as without the markers. | pipeline | T |

### 2.5 Real-time behavior (RT)

| ID | Requirement | Item | Method |
|---|---|---|---|
| SRS-RT-001 | The real-time profile reader shall parse every key of a profile (CPU, policy, priority, memory locking, stack prefaulting) and reject unknown keys and invalid values with their line number. | rt | T |
| SRS-RT-002 | The real-time support shall pin the calling thread to a requested CPU and report an error when the CPU is not available. | rt | T |
| SRS-RT-003 | The real-time support shall prefault the stack of a thread, so that touching the prefaulted region causes no further page faults. | rt | T |
| SRS-RT-010 | The acquisition pipeline shall record the latency of each stage and from source to writer in histograms that any thread can read during the run. | pipeline | T |
| SRS-RT-011 | The acquisition pipeline shall apply the real-time profile to its stage threads before `start()` returns and report the settings that were granted. | pipeline | T |
| SRS-RT-012 | When the source reports when its data was due, the acquisition pipeline shall measure end-to-end latency from that time, not from when the data was read. | pipeline | T |

### 2.6 Performance (PERF)

| ID | Requirement | Item | Method |
|---|---|---|---|
| SRS-PERF-001 | The stream decoder shall not allocate memory after it has been constructed. | pipeline | T |
| SRS-PERF-010 | The latency histogram shall report every percentile within a relative error of 1/128 of the value, and never below the exact value. | metrics | T |
| SRS-PERF-020 | The acquisition pipeline shall sustain 10,000,000 singles/s with a margin of at least 2 times on the reference machine with the `hardened` preset. | pipeline | M |
| SRS-PERF-021 | The list-mode sink shall sustain at least 3,000,000 coincidences/s with the `close` fsync policy on the reference machine. | output | M |
| SRS-PERF-022 | When it acquires 1,000,000 singles/s, the acquisition pipeline shall keep the 99th percentile of the end-to-end latency at or below 10 ms in at least 99% of the 10 s intervals of an acquisition on the reference machine. | pipeline | M |

### 2.7 Processing (PROC, SRT, MRG, SNO, CNT)

| ID | Requirement | Item | Method |
|---|---|---|---|
| SRS-PROC-001 | The energy filter shall give the same result as the reference loop for every kernel and every batch size, including sizes that are not a multiple of the vector width. | processing | T |
| SRS-SRT-001 | The coincidence sorter shall pair two singles whose time difference is less than or equal to the coincidence window, and report the earlier single first. | sorter | T |
| SRS-SRT-002 | The coincidence sorter shall support a fixed window, opened by the first single and not extended, and a window per single, as configured. | sorter | T |
| SRS-SRT-003 | The coincidence sorter shall resolve windows with more than two singles by the configured multiples policy: kill all, take all good pairs, take the good pair with the highest summed energy, or keep the good pair only if it is the only one. | sorter | T |
| SRS-SRT-004 | The coincidence sorter shall reject a pair whose crystals are fewer than the configured minimum of sectors apart, or whose line of response passes outside the configured field-of-view radius in mm. | sorter | T |
| SRS-SRT-005 | The coincidence sorter shall pass only singles inside the inclusive energy window in keV, and count singles that arrive out of time order and drop them. | sorter | T |
| SRS-SRT-006 | When a nonzero delay is configured, the coincidence sorter shall form delayed coincidences from a second window opened at the configured delay in ps after each opening single, using the same window width and multiples policy as the prompt window. | sorter | T |
| SRS-SRT-007 | The coincidence sorter shall reject a configuration with a window outside 1 to 1,000,000 ps, a nonzero delay that does not exceed the window or exceeds 1,000,000,000 ps, an energy window that is empty or not finite, a sector difference above 12 sectors, or a field-of-view radius that is not inside the ring. | sorter | T |
| SRS-SRT-008 | The coincidence sorter shall produce the same coincidences whatever the sizes of the batches it receives. | sorter | T |
| SRS-SRT-009 | The coincidence sorter's counters shall account for every single it receives: rejected by energy, out of order, alone, or in a window of a counted size. | sorter | T |
| SRS-SRT-010 | When configured like the simulator's reference counter, the coincidence sorter shall find exactly the prompts that the reference counter finds in the simulator's ground truth. | sorter | T |
| SRS-SRT-011 | The coincidence sorter's delayed window shall estimate the randoms among the prompts to within 15% at 40 MBq. | sorter | T |
| SRS-SRT-012 | When the take-winner-of-goods policy finds good pairs with equal summed energy, the coincidence sorter shall keep the pair with the earliest first single, and among those the earliest second single. | sorter | T |
| SRS-SRT-013 | The coincidence sorter shall give the same coincidences, each with the same first and second single, whatever the order in which singles with equal times arrive, and take such singles in crystal order, and two of one crystal in energy order. | sorter | T |
| SRS-SRT-014 | When told that no later single has a time earlier than a given time, the coincidence sorter shall close and judge every window that no single at or after that time can join, without waiting for a later single, and give the same coincidences and counters as without the promise. | sorter | T |
| SRS-MRG-001 | The stream merger shall merge the time-ordered streams of several boards into one time-ordered stream, whatever the sizes of the chunks it receives. | merger | T |
| SRS-MRG-002 | The stream merger shall release a single only when every board has delivered a later single or a time marker. | merger | T |
| SRS-MRG-003 | When one board falls behind the others by more than the configured maximum skew in µs, the stream merger shall drop and count only that board's late singles. | merger | T |
| SRS-MRG-004 | The stream merger shall count and drop a single that is earlier than one its board already delivered or promised, and refuse a configuration with zero boards. | merger | T |
| SRS-MRG-005 | The stream merger shall release singles with equal times from different boards in an order fixed by the singles' time order and then by board. | merger | T |
| SRS-MRG-006 | The node merge shall subtract each node's configured clock offset and merge the nodes' streams into one stream in the pipeline's time order, releasing a single only when every node has delivered a later time or ended. | merger | T |
| SRS-MRG-007 | For any division of the blocks among nodes and any clock offsets within the bound, the coincidences of the merged run shall equal, coincidence for coincidence, those of the same singles sorted as one stream. | merger | T |
| SRS-MRG-008 | The node merge shall declare a node lost when nothing has arrived from it for the topology's loss timeout while another node has delivered within that time, stop holding the other nodes' singles for it and keep its last delivered time, and never declare a node lost while every node is silent. | merger | T |
| SRS-MRG-009 | For any division of the blocks among nodes, any clock offsets within the bound and any time at which one node is lost, the coincidences of the merged run up to the complete-until time shall equal, coincidence for coincidence, those of the same singles sorted as one stream. | merger | T |
| SRS-MRG-010 | The node merge shall count per node, and drop, every single whose crystal is not in that node's blocks. | merger | T |
| SRS-SNO-001 | The sinogram histogrammer shall give every transaxial line of response its own bin, at the radial position and angle of that line. | processing | T |
| SRS-SNO-002 | The sinogram histogrammer shall accept exactly the lines of response that the coincidence sorter's field-of-view cut accepts. | processing | T |
| SRS-SNO-003 | The sinogram histogrammer shall sort ring pairs into single-slice rebinning slices and a michelogram, and reject ring differences above the configured maximum. | processing | T |
| SRS-SNO-004 | The sinogram histogrammer shall place time-of-flight bins along the line of response from the time difference, and subtract the delay from delayed coincidences. | processing | T |
| SRS-SNO-005 | The sinogram histogrammer shall draw a point source as a sinusoid whose amplitude in mm is the source's distance from the axis. | processing | T |
| SRS-CNT-001 | The count-rate calculator shall compute prompts, the scatter fraction and the noise-equivalent count rate from the trues, scatters and randoms rates. | processing | T |

### 2.8 Simulation and replay (SIM, DTM)

These requirements belong to items that produce test data. They are part of the shipped
server today (section 4 of the architecture description explains the consequence).

| ID | Requirement | Item | Method |
|---|---|---|---|
| SRS-SIM-002 | The paced source shall never deliver a word before the time it is due. | sim | T |
| SRS-SIM-003 | The paced source shall give each word a due time that follows its configured rate from the moment of the first read. | sim | T |
| SRS-SIM-004 | The paced source shall report the words that are due but not yet read as its backlog. | sim | T |
| SRS-SIM-010 | The physics model shall compute the energy of a Compton-scattered photon from its angle within 0.000000001 keV of the Compton formula. | sim | T |
| SRS-SIM-011 | The physics model shall give the linear attenuation coefficient of water at 511 keV as 0.0096 per mm within 0.0001 per mm. | sim | T |
| SRS-SIM-012 | The detector simulator shall reject a configuration with a source outside the ring or with any parameter that is not finite or outside its range. | sim | T |
| SRS-SIM-013 | The detector simulator shall produce the same stream from the same seed. | sim | T |
| SRS-SIM-014 | The detector simulator shall produce singles in time order with valid crystals and energies. | sim | T |
| SRS-SIM-015 | The detector simulator shall reproduce the axial acceptance of a point source at the center within 0.005 of the geometric fraction. | sim | T |
| SRS-SIM-016 | The detector simulator shall produce photopeak singles with a mean of 511 keV within 1 keV and an energy resolution of 12% FWHM within 0.3%. | sim | T |
| SRS-SIM-017 | The detector simulator shall produce true pairs whose time difference has a FWHM of 300 ps within 10 ps. | sim | T |
| SRS-SIM-018 | The detector simulator shall scatter photons in the phantom so that the scatter fraction exceeds 20% in a 100 to 1000 keV window and falls below 70% of that value in a 435 to 650 keV window. | sim | T |
| SRS-SIM-019 | The detector simulator shall produce trues that grow linearly and randoms that grow with the square of the activity. | sim | T |
| SRS-SIM-020 | The replay source shall loop over a recording with times shifted by the recording's length, so that its output stays in time order. | sim | T |
| SRS-SIM-021 | The replay source shall replay a recording at its real-time rate or at a configured rate in words/s, paced like the paced source. | sim | T |
| SRS-SIM-022 | The detector simulator shall, when asked for an uncalibrated detector, report each crystal's energy multiplied by that crystal's gain after a saturation of the given energy scale and each crystal's time later by that crystal's delay, with gains and delays drawn once per simulator from the given spreads and kept within 0.6 to 1.6 and 4 ns, and deliver the singles in the order of their reported times. | sim | T |
| SRS-SIM-023 | The detector simulator shall, when asked for a spread of detection efficiencies, give each crystal a detection probability drawn once from a normal distribution of mean 1 minus twice the spread and of standard deviation the spread, kept within 0.05 to 1 and drawn from a random stream separate from the gains', and record a photon that deposits enough energy in a crystal with that crystal's probability, drawing every crystal's gain, delay and efficiency from the crystal seed when one is given, whatever the seed of the decays. | sim | T |
| SRS-SIM-024 | The readout link model shall give, for each single, the single that the server decodes from its MDQ-P1 word: the time truncated to a multiple of 5 ps across the wraps of the 38-bit counter, the energy rounded to a multiple of 0.5 keV, the crystal unchanged, and the truth fields kept, and refuse a single whose crystal is not in the scanner. | sim | T |
| SRS-SIM-025 | The simulator shall divide the scanner's blocks among 1 to 8 nodes, as configured, give each node a time-ordered stream of the singles of its blocks stamped with the node's clock offset of at most 1 µs either way, and with one node produce the stream it produces without nodes. | sim | T |
| SRS-DTM-001 | The non-paralyzable dead-time model shall lose every single that arrives while its unit is busy, without extending the dead time. | sim | T |
| SRS-DTM-002 | The paralyzable dead-time model shall restart the dead time with every arrival, recorded or lost. | sim | T |
| SRS-DTM-003 | When pile-up is enabled, the dead-time model shall add the energy of a lost single to the recorded single that made the unit busy. | sim | T |
| SRS-DTM-004 | The dead-time model shall keep one independent dead time per block or per crystal, as configured. | sim | T |
| SRS-DTM-005 | The dead-time model shall produce its output in time order whatever the sizes of the chunks it receives. | sim | T |
| SRS-DTM-006 | The dead-time model's recorded rates shall agree with the analytical non-paralyzable and paralyzable formulas within 1%. | sim | T |
| SRS-DTM-007 | The dead-time correction shall return the true rate from a recorded rate for both models, and report that no true rate exists above the paralyzable maximum. | sim | T |
| SRS-DTM-008 | The dead-time model shall reject a dead time that is not positive or longer than 100 µs, and an unknown model name. | sim | T |

### 2.9 Configuration (CFG)

| ID | Requirement | Item | Method |
|---|---|---|---|
| SRS-CFG-001 | The configuration reader shall give every key that a document omits its documented default, except the source type and the topology, which have none, and accept every older minor schema version of the same major version. | config | T |
| SRS-CFG-002 | The configuration reader shall reject a document without a schema version, with another major version, with a newer minor version, or with a version that is not a string of the form MAJOR.MINOR. | config | T |
| SRS-CFG-003 | The configuration reader shall reject every unknown key, with a suggestion when a known key is close to it. | config | T |
| SRS-CFG-004 | The configuration reader shall report every type and range error of a document at once, each with the JSON Pointer of the value. | config | T |
| SRS-CFG-010 | The configuration reader shall read the UDP link settings that every node shares and each node's address and port, and reject a port number above `65535`, a reorder window that is not a power of two, and a run duration for a non-synthetic source. | config | T |
| SRS-CFG-011 | The configuration reader shall accept only sorter settings that form a valid coincidence sorter configuration, and apply them to the sorter. | config | T |
| SRS-CFG-012 | The configuration reader shall read the output settings, select no output when the section is absent, and reject an unknown fsync policy, a prefix containing '/', and an empty directory. | config | T |
| SRS-CFG-013 | The configuration reader shall reject a document without a `source` section or without `source.type`, so that no source of data is ever assumed. | config | T |
| SRS-CFG-014 | The configuration reader shall reject a document of an older major schema version, and the keys that a newer major version renamed or moved, with a message that names the migration tool `tools/migrate_config.py` and the migration note of the current major version. | config | T |
| SRS-CFG-015 | The migration tool `tools/migrate_config.py` shall turn every 2.x acquisition configuration that the repository and the book have shown into a document that validates against schema 3.0, keeps every value of the old document at its new place and gives its readout nodes the blocks and clock offsets they had, and refuse a 1.x document with a message that names the tool of MiniDAQ 2.x. | tools | T |
| SRS-CFG-016 | The acquisition configuration shall accept, from schema 2.1 on, an optional `timing_monitor` object with the interval, the baseline intervals, the minimum of true coincidences, the half window, the warning and alarm limits and the significance of the time base monitor, each within its range, an alarm limit below the warning limit being an error. | config | T |
| SRS-CFG-017 | Withdrawn (CR-0045): schema 3.0 replaced `source.nodes` with the topology of SRS-CFG-018. | config | T |
| SRS-CFG-018 | The acquisition configuration shall require, from schema 3.0 on, a `topology` of 1 to 8 nodes with unique names that together read every block of the scanner exactly once, each with a clock offset of at most 1 µs either way and, for the UDP source only, its own address and port, no two the same, and a loss timeout from 20 ms to 10 s, and report each violation with the JSON Pointer of the value and the block or node at fault. | config | T |

### 2.10 Control (CTL)

| ID | Requirement | Item | Method |
|---|---|---|---|
| SRS-CTL-001 | The acquisition service shall reject a command that is illegal in the current state with the error code `illegal_transition`, leave the state unchanged, and record the rejection in the audit trail. | service | T |
| SRS-CTL-002 | The acquisition state machine shall make every state reachable from idle and lead from every other state to the fault state on the `error` event. | service | T |
| SRS-CTL-010 | The acquisition service shall run an acquisition from configure through start and stop back to configured, with stage counters that account for every word read. | service | T |
| SRS-CTL-011 | When a port reports a fault, the acquisition service shall stop the run, enter the fault state, when the port signals it, within 5 ms of the port's report for 99% of reports and within 100 ms for every report, and within one monitor period otherwise, report the fault in its status, and accept only `reset` until the fault is cleared. | service | T |
| SRS-CTL-012 | When the sort stage counts singles that arrived out of time order, the acquisition service shall end the run in the fault state and report the number of late singles. | service | T |
| SRS-CTL-013 | When the sink cannot make a run durable at its close, the acquisition service shall end the run in the fault state instead of reporting a clean stop. | service | T |
| SRS-CTL-014 | The detector, sink and hardware ports shall signal a fault they detect on their own threads to the acquisition service without calling into the service or taking its locks. | service | T |
| SRS-CTL-020 | The control protocol shall answer every command with `ok`, the state and the request's `id` unchanged, and give errors a code from the protocol's list with details. | protocol | T |
| SRS-CTL-021 | The control server shall answer a request longer than the 64 KiB limit with an error, close only that connection, and keep serving other clients. | protocol | T |
| SRS-CTL-022 | The control protocol shall reject a request without an API version, a request whose major API version is not version 4, malformed JSON, invalid UTF-8 and requests without a command, naming the migration note in the refusal of a version, and accept newer minor versions and unknown fields. | protocol | T |
| SRS-CTL-023 | When a control client disconnects during a run, the acquisition service shall continue the run. | protocol | T |
| SRS-CTL-024 | The control protocol shall answer `subscribe` with a snapshot of the state, the run, the fault and the integrity verdict and the sequence number of the last event the snapshot contains, and then send the subscribed events with sequence numbers that increase by one, none missing unless an `events_lost` event says how many. | protocol | T |
| SRS-CTL-025 | The control server shall write the response of a command after every event that the command caused, to every subscriber of those events. | protocol | T |
| SRS-CTL-026 | When a subscriber's queue holds 256 events, the control server shall discard them, send the subscriber one `events_lost` event with their number, and delay neither the acquisition nor any other client. | protocol | T |
| SRS-CTL-030 | The acquisition service shall report in its status whether the run's data is complete, list every nonzero loss counter, report a run with a fault as incomplete, and name every lost readout node with its last delivered time and the time up to which the run's coincidences are complete. | service | T |
| SRS-CTL-031 | When a run ends without a fault but with a nonzero loss counter, the acquisition service shall record every nonzero loss counter in the audit trail. | service | T |
| SRS-CTL-032 | The control server shall record every configure, start, stop and reset command, accepted or rejected, in the audit trail with the client's address and port. | protocol | T |
| SRS-CTL-033 | The control server's status shall have exactly the top-level fields that its API version defines, each field marked as always present in every status. | protocol | T |
| SRS-CTL-034 | The control protocol shall answer every request that is one JSON object with one response line, whatever the type of each of its fields, and keep serving other requests. | protocol | T |
| SRS-CTL-035 | The acquisition service shall close the sink exactly once at the end of a run without a fault or of a run that lost a readout node, after the sink's last write and with the run's record, and never after any other fault. | service | T |
| SRS-CTL-040 | The control client shall authenticate with its token before the command, print the server's response, and exit with the status `0` if the server accepted the command, `1` if it refused the command or the token, and `2` on a usage, token-file or connection error. | ctl | T |
| SRS-CTL-041 | When given a CA file, the control client shall connect with TLS and send nothing, neither token nor command, to a server whose certificate that CA did not sign or that is not certified for the address it connected to. | ctl | T |
| SRS-CTL-042 | The control client's `wait` shall subscribe to the state and fault events and exit with the status `0` when the given state is reached, and with the status `1` at the deadline or on a fault when the state waited for is not the fault state, without reading the status. | ctl | T |
| SRS-CTL-043 | The server program shall refuse contradicting or invalid options with a message and a nonzero exit status, and on SIGINT or SIGTERM stop and drain a running acquisition, record the shutdown in the audit trail, remove its start-up token and exit with the status `0`. | server | T |
| SRS-CTL-044 | When started with `--config FILE`, the server program shall configure the acquisition from the file, recorded in the audit trail as configured from the command line, or exit with a nonzero status and the file's errors if it cannot read the file or the file is invalid. | server | T |
| SRS-CTL-045 | When a readout node is lost, the acquisition service shall stop the run as a stop command does, close the sink once with a run record whose integrity verdict is incomplete and names the node, record `node_lost` in the audit trail and send a `node` event, and then enter the fault state. | service | T |

### 2.11 List-mode format (LMF)

| ID | Requirement | Item | Method |
|---|---|---|---|
| SRS-LMF-001 | The CRC-32 implementation shall compute the IEEE 802.3 CRC-32, with the check value 0xCBF43926 for "123456789", for every length, alignment and split of its input. | core | T |
| SRS-LMF-002 | The CRC-32 implementation shall detect every single-bit and double-bit error in a 256-byte block and every burst error of up to 32 bits. | core | T |
| SRS-LMF-003 | The list-mode codec shall restore a file header's metadata exactly, pad the header to a multiple of 8 bytes, and reject a header with any changed byte, a major version that is neither MDQ-L2's nor MDQ-L1's, or a record size that is not its major version's. | format | T |
| SRS-LMF-004 | The MDQ-L2 codec shall store coincidences and tags in one record stream and restore every field exactly, the readout node of each single and the node a tag concerns included, except energies, which it restores within their quantum of 1/32 keV. | format | T |
| SRS-LMF-005 | The MDQ-L1 block writer shall close a block when it is full, when a record's time is 2^32 ps or more after the block's first, or when a record is earlier than the previous one. | format | T |
| SRS-LMF-006 | The MDQ-L1 reader shall return every record of an intact file, lose only the damaged block when a byte is changed, and resynchronize after a damaged block header. | format | T |
| SRS-LMF-007 | The MDQ-L1 reader shall read a truncated file up to its last complete block and report the truncation, and stop at a damaged file header. | format | T |
| SRS-LMF-008 | The list-mode reader shall read an MDQ-L2 file and an MDQ-L1 file, each written from its specification by an independent implementation. | format | T |
| SRS-LMF-009 | The list-mode reader shall, in C++, in the reconstruction tool and in the analysis package, read MDQ-L1 files with their 16-byte records, reporting every node as unknown, and MDQ-L2 files with their 20-byte records, and refuse a file whose record size is not the one of its major version. | format | T |
| SRS-LMF-010 | The list-mode sink shall write each coincidence with the readout node that reads each of its singles' crystals in the run's topology. | output | T |
| SRS-LMF-011 | The list-mode verifier shall report and count every coincidence whose nodes are not the nodes that read its crystals in the file's topology, and fail such a file, reading the topology from the metadata as untrusted input. | format | T |

### 2.12 Output (OUT)

| ID | Requirement | Item | Method |
|---|---|---|---|
| SRS-OUT-001 | The list-mode sink shall write every coincidence it receives and, at the close of a run, give each file its final name. | output | T |
| SRS-OUT-002 | The list-mode sink shall start a new file so that no file exceeds the configured size, end each file with a closing block, and lose or repeat no coincidence at a file boundary. | output | T |
| SRS-OUT-003 | The list-mode sink shall make each file durable (fsync of the file, rename without replacing, fsync of the directory) before the file has its final name, with the fsync policies `close` and `interval` (with `none`, which only a development build accepts, SRS-PLT-013, it calls no fsync). | output | T |
| SRS-OUT-004 | The list-mode sink shall complete short writes. | output | T |
| SRS-OUT-005 | When a write fails, the list-mode sink shall report a fault with the system's error message, keep the file's `.part` name, and return its buffers to the writer. | output | T |
| SRS-OUT-006 | When the disk is slower than the data, the list-mode sink shall make the writer wait for a free buffer instead of dropping data. | output | T |
| SRS-OUT-007 | The list-mode sink shall write a partly filled block at the latest after the configured maximum block delay in ms. | output | T |
| SRS-OUT-008 | The list-mode sink shall refuse to open with an empty run name, a file size smaller than one block, or a file that already exists. | output | T |
| SRS-OUT-009 | When the configuration selects list-mode output, the acquisition service shall write real files that the reader reads back completely. | output | T |
| SRS-OUT-010 | The list-mode sink shall store the run record, the service's final status, next to the run's files. | output | T |
| SRS-OUT-011 | The list-mode sink shall store the run's integrity verdict in the run record. | output | T |
| SRS-OUT-012 | The list-mode sink shall state in every file's metadata whether its data is simulated, the effective configuration with its defaults, and the readout topology. | output | T |
| SRS-OUT-013 | When the server is given an Ed25519 signing key, the list-mode sink shall record in the run record the size and SHA-256 of every file of the run, as written, and the key's id, and write the Ed25519 signature of the run record's exact bytes to `<record>.sig`. | output | T |
| SRS-OUT-014 | The verification of a signed run shall accept it only when the record's signature verifies with a key of the given trust store and every file the record lists has the size and SHA-256 that the record states. | output | T |

### 2.13 Security (SEC)

The control API's security requirements (Chapter 17), from the threat model
([threat-model.md](security/threat-model.md)); they implement risk controls RC-21 to RC-24 of hazard H-08.

| ID | Requirement | Item | Method |
|---|---|---|---|
| SRS-SEC-001 | The control server shall refuse every command except `hello` and `auth`, with the error code `unauthenticated`, on a connection that has not authenticated with a valid token. | protocol | T |
| SRS-SEC-002 | The control server shall close a connection after an `auth` with an unknown token, and record the refusal in the audit trail with the client's address and without the token. | protocol | T |
| SRS-SEC-003 | The control server shall allow a client with the observer role only `hello`, `auth`, `status`, `diagnostics`, `subscribe` and `unsubscribe`, refuse other commands with the error code `forbidden`, and record each refusal in the audit trail. | protocol | T |
| SRS-SEC-004 | The control server shall close a connection that has not completed the TLS handshake and authenticated within the authentication deadline, 10 s by default. | protocol | T |
| SRS-SEC-005 | The control server shall refuse to start without a token store unless authentication is turned off explicitly, or on an address outside `127.0.0.0/8` without both TLS and a token store. | protocol | T |
| SRS-SEC-006 | When TLS is configured, the control server shall accept only `TLS 1.3` connections and answer no client that does not complete the handshake. | access | T |
| SRS-SEC-007 | The control client shall verify the server's certificate against the CA it trusts and against the name or address it connected to before it sends a token. | access | T |
| SRS-SEC-008 | The token store shall keep only the SHA-256 hashes of tokens and refuse a token file that is a symbolic link, belongs to another user, or is writable by another user. | access | T |
| SRS-SEC-009 | The server shall make its start-up token from 256 bits of the operating system's random generator and write it to a file that only its user can read, in a directory that only its user can use. | access | T |
| SRS-SEC-010 | The acquisition service shall resolve every file path a client gives in `configure` (the output directory, the calibration table and its signature, the real-time profile) against the server's data root, `--data-root` or the working directory at start-up, and refuse with `config_error` a path that has a `..` component or that, with its symbolic links followed, is not the data root or below it. | service | T |

### 2.14 System (SYS)

Requirements on the programs together, verified by the system tests of Chapter 19
(`minidaq/tests/system/`), which run the shipped programs as an operator would.

| ID | Requirement | Item | Method |
|---|---|---|---|
| SRS-SYS-001 | When an acquisition is commanded with the control client, the server shall write list-mode files that hold exactly the prompt and delayed coincidences that the server's status counts, and a run record with the status at the end of the run and the sink's final counters. | service | T |
| SRS-SYS-002 | When the readout link loses, delays and duplicates packets, the server shall account for each damaged packet exactly in its link counters and report the run incomplete with the loss counter named. | readout | T |
| SRS-SYS-003 | The server shall acquire at 1,000,000 singles/s for 8 hours without a loss, a fault or a growth of its resident memory of more than 1 MiB per hour after the first 10 minutes. | service | M |
| SRS-SYS-004 | The server shall write identical coincidence records in two acquisitions with the same configuration and seed, whatever the batch sizes and delays of the pipeline. | service | T |
| SRS-SYS-005 | When the seed differs from the golden run's, the server shall write an acquisition that agrees with the golden run in its prompt and delayed rates, energy spectrum and time differences, each comparison with a p-value above `0.001`. | service | T |
| SRS-SYS-006 | When the singles of an acquisition reach the server over a readout link that loses, delays and duplicates no packet, the server shall write list-mode files whose coincidence records are identical, record for record, to those that the offline sorter of `minidaq_sim` writes from the same singles quantized as on the link, with the same sorter configuration. | service | T |
| SRS-SYS-007 | The server's final status shall account for every single and every coincidence of an acquisition between its stages: packets delivered and lost equal to packets sent, packets received equal to delivered and stale, singles into the sorter equal to words delivered less invalid words, singles into the sorter equal to those rejected by energy, left alone, in multiples and twice the pair windows, pair windows equal to prompts and those rejected by geometry, coincidences written equal to prompts and delayed, and the files holding exactly those prompts and delayed. | service | T |
| SRS-SYS-008 | When an acquisition of the end-to-end phantom (an 80 mm radius cylinder of activity in a 90 mm radius water cylinder) is reconstructed, the chain of the server, the sinogram binning, the randoms and attenuation corrections and OSEM shall give an image in which the activity's radius at half its level is within 2 mm of 80 mm and the mean of the disc within 24 mm of the center is within 10% of the mean of the ring from 24 to 48 mm. | tools | D |

### 2.15 Diagnostics (DIAG)

What the server keeps and reports so that a failure can be analyzed after the fact (Chapter 21,
ADR 0016).

| ID | Requirement | Item | Method |
|---|---|---|---|
| SRS-DIAG-001 | The flight recorder shall keep the last 256 events of each recording thread, for up to 32 threads at a time, give a snapshot of complete events only, oldest first by time, and count the events of threads that find no free ring as dropped. | core | T |
| SRS-DIAG-002 | When the server receives SIGSEGV, SIGBUS, SIGFPE, SIGILL or SIGABRT, the crash report handler shall write a crash report with the signal, its address, the program's version and build ID and the last events of the flight recorder, and then end by the same signal. | rt | T |
| SRS-DIAG-003 | The `diagnostics` command shall return the program's version and build ID, the flight recorder's counts and its newest events, 64 events or as many as the request asks from 0 to 1024 events, and reject any other count with `bad_request`. | protocol | T |
| SRS-DIAG-004 | The server shall record in the flight recorder every change of the acquisition state, every control command but `hello` with its outcome, the begin and the end of each run with its completeness, each fault with its source, and each loss and resynchronization of the readout link. | service | T |
| SRS-DIAG-005 | The flight recorder shall record one event in at most 100 ns on the reference machine, without a lock, also with four threads recording at once. | core | M |

### 2.16 Front-end hardware (HW)

How the server talks to the front-end boards and keeps their bias right (Chapter 22, ADR 0017,
CR-0008). The numbers of the bias law are those of the SiPM this book models (Hamamatsu
S14160-3050HS: breakdown voltage 38 V at 25 C, 34 mV/C, recommended overvoltage 2.7 V); the
limits and alarm levels are book-level numbers (assumption: confirm with team).

| ID | Requirement | Item | Method |
|---|---|---|---|
| SRS-HW-001 | The slow-control loop shall, every cycle (100 ms by default), set each board's bias to V_bd(25 C) + k (T - 25 C) + V_ov for the board's measured temperature T, clamped to the configured limits (36 V to 43 V by default), and write a new setpoint only when it moved by at least the update step (5 mV). | hw | T |
| SRS-HW-002 | Before it enables a board's bias supply, the slow-control loop shall write the ramp rate and then the setpoint, so that the supply never drives a setpoint left from before. | hw | T |
| SRS-HW-003 | The slow-control loop shall report a temperature warning at or above 35 C that clears below 34 C, and latch a fault at or above 40 C or below 5 C, the latter as a sensor that is not believed. | hw | T |
| SRS-HW-004 | The slow-control loop shall latch a fault on a board, switch that board's bias and triggers off and record the cause in the flight recorder when the board does not answer in 3 cycles in a row, its identity is wrong, it reports overtemperature, its bias current exceeds the limit (500 uA), its supply cannot hold the setpoint, or its bias has not reached the setpoint within the ramp time plus 2 s. | hw | T |
| SRS-HW-005 | The slow-control loop shall keep a fault latched until an operator acknowledges it, and then clear the board's sticky error flags and power the board up again; a fault whose cause remains latches again in the next cycle. | hw | T |
| SRS-HW-006 | When a hardware port is given, the acquisition service shall refuse `start` with `device_error` while a board is not ready, and enter the fault state with a fault starting with "hw:" and the fault source `hardware` when a board's fault latches, in any state but fault. | service | T |
| SRS-HW-007 | The status and the run record shall contain the field `hardware`: null without a hardware port, otherwise whether every board is ready and, for each board, its slot, state, temperature, temperature level, target, setpoint and measured bias, bias current and fault, and since control API 2.3 its firmware version, triggers, FIFO level, whether its FIFO is empty and its FIFO overflows, with the run's drain timeouts, and since control API 2.5 whether its time markers are on and the datagrams it has sent (null with firmware older than version 1.3). | service | T |
| SRS-HW-008 | The register definitions shall be generated from the register map specification and make code that writes a read-only register, reads a write-only one or does a read-modify-write of a write-1-to-clear register fail to compile. | hw | T |
| SRS-HW-009 | The memory-mapped bus shall refuse an access that is not 4-byte aligned or lies outside the mapped region, and perform each register access as exactly one 32-bit load or store. | hw | T |
| SRS-HW-010 | The server shall read the hardware description given with `--hardware` as strictly as an acquisition configuration: schema version 1.0 or version 1.1, every key known, every value in its range, 1 to 64 boards, each problem reported with its JSON Pointer. | config | T |
| SRS-HW-011 | The slow-control loop shall, every cycle, latch a fault on a board whose firmware is older than version 1.2 or has a major version other than version 1, the versions that the interface control document `docs/hw/icd-feb.md` lists as supported. | hw | T |
| SRS-HW-012 | When a hardware port is given, the acquisition service shall switch the boards' triggers on only after the run's pipeline has started, and enter the fault state with a fault starting with "hw:" when the boards have not switched them on within the trigger timeout (2 s by default). | service | T |
| SRS-HW-013 | When a hardware port is given and a run is stopped, the acquisition service shall switch the boards' triggers off and stop the pipeline only once every board, in a slow-control cycle after the switch, reports its triggers off and its output FIFO empty, or once the drain timeout (2 s by default) has passed. | service | T |
| SRS-HW-014 | The acquisition service shall switch the boards' triggers off when a run ends on its own, enters the fault state or is reset. | service | T |
| SRS-HW-015 | The run's integrity verdict shall count as losses each board's FIFO overflows since its triggers were switched on, which the slow-control loop counts and clears every cycle, and a drain that ran out of time (risk control RC-30). | service | T |
| SRS-HW-016 | The slow-control loop shall, when it switches the triggers on of a board whose firmware is version 1.3 or later, write the time-marker interval (100 us by default) and switch the board's time markers on, and read every cycle the datagrams the board has sent since its triggers were switched on, and do neither for a board with older firmware. | hw | T |
| SRS-HW-017 | When every board reports the datagrams it has sent, the run's integrity verdict shall count as a loss the datagrams the boards sent beyond those the readout link delivered or counted as lost (risk control RC-30). | service | T |

### 2.17 Platform and updates (PLT)

How the server runs on the installed system, and how a new version reaches it (Chapter 25,
ADR 0020, CR-0011). The service manager's protocol is systemd's sd_notify(3); the platform the
units and the updates assume is `platform/platform.json`.

| ID | Requirement | Item | Method |
|---|---|---|---|
| SRS-PLT-001 | When the service manager names a notification socket (NOTIFY_SOCKET), the server shall send the message `READY` only after its control API listens, and the message `STOPPING` when its shutdown begins. | platform | T |
| SRS-PLT-002 | When the service manager sets a watchdog interval (WATCHDOG_USEC), the server shall send the message `WATCHDOG` every half interval only while the acquisition service's monitor has beaten within 2 s, the control server within 5 s and the slow-control loop within 3 s, and record each change of its health in the audit trail. | platform | T |
| SRS-PLT-003 | The updater (`minidaq_update`) shall install a bundle only when its manifest carries an Ed25519 signature that verifies with a key in the trusted keys directory, names the product minidaq and this PC's platform, and gives the archive's size and SHA-256, which the archive matches. | update | T |
| SRS-PLT-004 | The updater shall extract a bundle only into the slot that is not running, and refuse it when the archive has a member outside its directory or the extracted tree has a file that is not a regular file or a directory, a file not listed in its MANIFEST.sha256, a listed file missing or a file whose SHA-256 differs. | update | T |
| SRS-PLT-005 | The updater shall refuse a version that is not newer than the confirmed version, unless the downgrade is asked for. | update | T |
| SRS-PLT-006 | When the updater installs over a confirmed version, the updater shall make the new version a trial, which `confirm` makes the confirmed version and `rollback` replaces with the confirmed version. | update | T |
| SRS-PLT-007 | After a power cut at any step of an install, a confirmation or a rollback, the updater shall, at its next start, leave `current` naming a slot whose files all verify and that holds the confirmed version or a recorded trial. | update | T |
| SRS-PLT-008 | The service unit (`packaging/systemd/minidaq.service`) shall start the server as Type=notify with a watchdog, restart it on failure, start the rollback unit when it fails, run it as its own user without capabilities and with a real-time priority limit at least the highest priority of every real-time profile, and confirm a trial only after READY. | platform | I |
| SRS-PLT-009 | The installation qualification shall find no deviation of the installed system from the platform definition (`platform/platform.json`): distribution, kernel and its command line, package versions, kernel settings, the service's user, the installed unit and configuration files and the platform ID. | platform | I |
| SRS-PLT-010 | When no trial is installed, the updater's `rollback` shall change nothing and exit with the status `3`, so that the unit that started it fails. | update | T |
| SRS-PLT-011 | The updater shall refuse to run while another updater runs on the same root. | update | T |
| SRS-PLT-012 | The product build of the server (preset `product`) shall contain no code of the simulator and refuse, naming the reason, a configuration with the synthetic source and a hardware description with simulated boards. | service | T |
| SRS-PLT-013 | The product build of the server (preset `product`) shall refuse, naming the reason, a configuration with the fsync policy `none`. | service | T |

### 2.18 Calibration (CAL)

How the singles' energies and times are corrected for each crystal before they are sorted and
paired (Chapter 26, ADR 0021, CR-0012). A calibration table is a file that the calibration
procedure writes (`tools/calib`, tool TL-29); its format is `docs/formats/calibration.md`.

| ID | Requirement | Item | Method |
|---|---|---|---|
| SRS-CAL-001 | The server shall refuse a calibration table whose schema is not version 1.0, which has an unknown key, a number of crystals other than the scanner's, a coefficient that is not finite or outside the calibration limits (gain 0.5 to 2 times nominal, energy at the lowest code within 100 keV, a curve monotonic up to the highest code, where its quadratic term is at most 40% of the linear term below linear and 150% above, time offset within 5 ns), a CRC-32 that differs from that of its coefficients, an empty id, scanner serial or procedure, or timestamps not of the form YYYY-MM-DDTHH:MM:SSZ. | config | T |
| SRS-CAL-002 | The pipeline shall replace the energy of every decoded single by a + b c + q c^2 of its crystal's coefficients, with c the energy code that the board reported, before the energy window and the coincidence sorter use it. | pipeline | T |
| SRS-CAL-003 | The pipeline shall subtract its crystal's time offset from the time of every decoded single before the sort stage orders the singles, and hold back the singles that a later single's correction can still precede, so that the correction itself makes no single late. | pipeline | T |
| SRS-CAL-004 | The acquisition service shall refuse to configure an acquisition whose calibration table was made for another scanner serial than the configuration names, or whose validity ended before the time of configuration. | service | T |
| SRS-CAL-005 | The run record and the list-mode file's metadata shall name the calibration table the run used: its id, version, scanner serial, creation time and the CRC-32 of its coefficients, or "identity" when none is configured. | output | T |
| SRS-CAL-006 | The status shall give, for each detector block, the number of calibrated singles between 430 and 590 keV in the run and their mean energy, and name the blocks whose mean differs from 511 keV by more than the drift tolerance (2% by default) once they have at least 1,000 singles in that window. | service | T |
| SRS-CAL-007 | The calibration tool shall write a table only when every crystal has at least the minimum number of photopeak counts (500 counts by default), a photopeak fit that converged with a sigma of 2 to 10% of its center, a gain of 0.6 to 1.6 times nominal, an energy curve within 1% of the response from 200 to 700 keV, at least 100 pairs in coincidence, partners in at least 40 crystals, and a delay within 5 ns, and when the residual of the timing solution is within its limit (400 ps rms by default); otherwise it reports each crystal that failed, and why, and writes no table. | tools | T |
| SRS-CAL-008 | When the server is given a directory of calibration keys, the acquisition service shall refuse a calibration table unless `<table>.sig` holds an Ed25519 signature of the table's exact bytes that one of the keys verifies, checked before the table is parsed. | service | T |

### 2.19 Corrections (COR)

What the acquisition records for the corrections that turn counts into activity: normalization,
randoms, scatter, attenuation, dead time and decay (Chapter 27, ADR 0022, CR-0013). The
corrections themselves are computed after the acquisition (`tools/recon`, tool TL-30).

| ID | Requirement | Item | Method |
|---|---|---|---|
| SRS-COR-001 | The pipeline shall count, for each crystal, the decoded and calibrated singles whose energy is within the coincidence sorter's energy window, count for each detector block every decoded single whatever its energy, and keep the earliest and the latest time of the singles it counted. | pipeline | T |
| SRS-COR-002 | The run record shall carry the coincidence sorter's energy window, coincidence window, window mode and delayed window offset, the singles counted for each crystal and their sum, the singles counted for each block, the earliest and latest time, and the numbers of prompt and delayed coincidences. | output | T |
| SRS-COR-003 | The corrections tool shall refuse to normalize a run with a normalization scan whose run record names another energy window, coincidence window, window mode or calibration table than the run's, or has no corrections object, and name each difference. | tools | T |

### 2.20 Reconstruction (REC)

The image from the corrected sinogram: the system model, maximum-likelihood expectation
maximization and its ordered subsets (Chapter 28, ADR 0023, CR-0014), and the projector in C++
with its Python module (Chapter 29, ADR 0024, CR-0015). The reconstruction runs
after the acquisition (`tools/recon`, tool TL-31).

| ID | Requirement | Item | Method |
|---|---|---|---|
| SRS-REC-001 | The reconstruction tool shall project an image along the line of each sinogram bin, at the bin's own normal angle and distance from the axis for a stated radius of the lines, and backproject with the adjoint of that projection, so that the dot-product test holds to 1e-6 relative. | tools | T |
| SRS-REC-002 | The reconstruction tool shall estimate the image by maximum likelihood for Poisson counts whose mean is the multiplicative corrections times the projection plus the additive corrections, without changing the measured counts, keeping every pixel non-negative and giving bins whose multiplicative correction is zero no weight. | tools | T |
| SRS-REC-003 | The reconstruction tool shall divide the views into subsets that hold every view once, each subset every k-th view for k subsets, update the image once per subset with that subset's own sensitivity, and refuse fewer than one subset or more subsets than views. | tools | T |
| SRS-REC-004 | The reconstruction tool's compiled projector `recon_cpp` shall give the forward and back projections of its numpy projector to 1e-6 relative to the largest value, and pass the same tests. | tools | T |
| SRS-REC-005 | The reconstruction tool's compiled projector `recon_cpp` and its Python module shall refuse lines, images, sinograms and views that do not fit the geometry with an error that names the sizes, convert arrays of another dtype or memory layout instead of reading them as they are, and leave their inputs unchanged. | tools | T |
| SRS-REC-006 | The reconstruction tool's compiled projector `recon_cpp` shall give the same forward projection for every number of threads, and a backprojection that is the same in every run with the same number of threads and within 1e-12 relative between numbers of threads. | tools | T |
| SRS-REC-007 | The reconstruction tool's projectors with time of flight shall weight each step of a line by the probability that a Gaussian timing error of the stated resolution puts its time difference in each TOF bin, with the histogrammer's TOF bins and its sign of tau (t_a - t_b, endpoint a at negative positions along the line), so that the TOF bins of a line add up to its projection without TOF and the dot-product test holds to 1e-6 relative. | tools | T |
| SRS-REC-008 | The reconstruction tool shall refuse a reconstruction with time of flight of a run whose record has no time base verdict, an interval at alarm or a board clock that lost its lock, with a message that names the intervals, blocks or boards; a simulated run is accepted. | tools | T |
| SRS-REC-009 | The reconstruction tool's compiled projector `recon_cpp` shall write a projection into an output array the caller gives, without a copy, and refuse, without writing anything, an output that is not a writeable, C-contiguous float64 NumPy array of the result's shape or that shares memory with the input. | tools | T |
| SRS-REC-010 | When it is built with `MINIDAQ_BUILD_OPENMP`, the reconstruction tool's compiled projector shall give a backprojection with the same bits as the build without OpenMP, for every thread count. | tools | T |
| SRS-REC-011 | The reconstruction tool's GPU projector shall give the forward projection of `recon_cpp`, on the geometries and images of its tests, on all views and on subsets, to n × 1.19e-7 relative to the largest value in single precision for an image n pixels wide (about 7.6e-6 for 64 pixels and 1.5e-5 for 128 pixels) and to 1e-12 in double precision. The single-precision figure is the bound of the rounding of a line's additions, two per pixel, and a test tolerance, not a bound for every image and geometry: the interpolation weights are rounded too, and an image whose neighbouring pixels differ by its full range can exceed it (MDQ-PR-132, `measurements/mdq-pr-132/`). | tools | T |
| SRS-REC-012 | The reconstruction tool's GPU projector shall give the backprojection of `recon_cpp` to the tolerances of SRS-REC-011, and be the adjoint of its forward projection by the dot-product test. | tools | T |
| SRS-REC-013 | The reconstruction tool's GPU projector shall give results with the same bits for every thread count and in every run. | tools | T |
| SRS-REC-014 | The reconstruction tool's OSEM with the GPU projector shall give the image of OSEM with `recon_cpp` to 1e-3 relative to the largest value after 10 iterations of 4 subsets. | tools | T |
| SRS-REC-015 | The reconstruction tool's GPU projector shall refuse, with an error that names the reason, a geometry with more than 4294967295 lines or more than 65535 pixels a side, a view out of range, and the device `cuda` when no device is present. | tools | T |

### 2.21 Image quality (IQ)

The figures of merit by which the reconstruction's images are measured and accepted, after the
methods of NEMA NU 2 in 2D: the spatial resolution of point sources by filtered backprojection,
and the contrast recovery and background variability of a phantom of hot rods (Chapter 30,
ADR 0025, CR-0016). They are part of the reconstruction tool (`tools/recon`, tool TL-31).

| ID | Requirement | Item | Method |
|---|---|---|---|
| SRS-IQ-001 | The reconstruction tool shall measure the full width of a profile's peak at a stated fraction of its maximum, with the maximum from the parabola through the highest sample and its two neighbors and each side interpolated linearly between the samples around the level, and refuse a profile that does not fall below the level on both sides. | tools | T |
| SRS-IQ-002 | The reconstruction tool shall reconstruct a sinogram by filtered backprojection, with each view interpolated onto the central bins' spacing and an unwindowed ramp filter, giving a uniform disc its value within 1% and a point its position within 0.5 mm. | tools | T |
| SRS-IQ-003 | The reconstruction tool shall compute a hot region's contrast recovery as its mean over the background's, less one, over the true ratio less one, and the background variability as the sample standard deviation of the means of background regions of one size over their mean, with the regions placed the same way every time at stated distances from the hot objects and the phantom's edge, and refuse a placement that does not fit. | tools | T |
| SRS-IQ-004 | The reconstruction protocol (OSEM with the corrections in the model, 4 iterations of 8 subsets, 2 mm pixels, a Gaussian post-filter of 4 mm FWHM) shall give the hot-rod phantom of `measurements/ch28` a contrast recovery between 90% and 110% of the true contrast for the 12 mm rod and of at least 75% for the 8 mm rod, and a background variability of at most 6% for regions of 12 mm radius. | tools | M |

### 2.22 Analysis (ANA)

The analysis package `minidaq-analysis` (`analysis/`, tool TL-33): list-mode files read through a
memory map, fits of histograms with uncertainties, and the acquisition quality control report
(Chapter 31, ADR 0026, CR-0017). It is a tool, not part of the shipped software.

| ID | Requirement | Item | Method |
|---|---|---|---|
| SRS-ANA-001 | The analysis package shall read MDQ-L1 files through a memory map, chunk by chunk of whole blocks with the memory of one chunk, return the same coincidences for every chunk size, skip and count tags, and refuse a file whose header, block headers, record CRCs, sequence numbers or closing block are not as the format specifies, and a run whose files do not end as their place in the run requires, with an error that names the file, the block and the reason. | tools | T |
| SRS-ANA-002 | The analysis package shall fit histograms by maximum likelihood for Poisson counts, with models integrated over each bin and parameter bounds, give each parameter's standard error from the inverse of the Fisher information so that over repeated synthetic histograms the differences between estimate and truth have a mean between -0.15 and 0.15 times the standard error and a standard deviation between 0.85 and 1.15 times the standard error, propagate the covariance to derived quantities, and raise an error instead of returning a value when a fit does not converge. | tools | T |
| SRS-ANA-003 | The analysis package shall measure the coincidence time resolution on the time of the single in the lower-numbered crystal minus that of the higher-numbered one, with the delayed window removed from delayed coincidences, and fill its histograms identically for every chunk size. | tools | T |
| SRS-ANA-004 | The analysis package shall test the prompt rate of a run for constancy (dispersion statistic against chi-square) and for a dip (the lowest bin's Poisson probability times the number of bins), and find the loss of 16% of one bin's counts at 1,000 counts per bin. | tools | T |
| SRS-ANA-005 | The analysis package's QC report shall check every limit of its protocol file (photopeak position and resolution, time resolution and offset, fit quality, constancy, no dip, prompts in the files equal to the prompts the run record states, time order), write the result as JSON and Markdown with figures and the provenance of every input, exit with status `0` when every check passes, `1` when one fails and `2` when the run cannot be analyzed, and write no report for a damaged run. | tools | T |
| SRS-ANA-006 | The analysis package shall record every input of a report by path, size and SHA-256 in a manifest whose own SHA-256 does not depend on the order of the inputs, and report every file of a manifest that is missing or whose size or SHA-256 differs. | tools | T |
| SRS-ANA-007 | When given a directory of public keys, the analysis package shall make no report of a run whose signature or files do not verify. | tools | T |
| SRS-ANA-008 | When given an Ed25519 private key, the analysis package shall write the signature of each file of the report next to it. | tools | T |
| SRS-ANA-009 | When a run's record names a lost readout node, the analysis package's QC report shall fail the run and name each lost node with its last delivered time and the time up to which the run's coincidences are complete. | tools | T |

### 2.23 Build (BLD)

How the project is built, installed and packaged (Chapter 32, ADR 0027, CR-0018): the CMake
package of the projector library, the presets, the wheel of the projector's Python module, the
formatting check, the pre-commit hook and the companion zip (CR-0049). These are properties of
the build system, a tool; the shipped programs do not change.

| ID | Requirement | Item | Method |
|---|---|---|---|
| SRS-BLD-001 | The build shall install the projector library with a CMake package (targets, configuration and version files) under any prefix, such that no installed CMake file names a path of the build or the source tree, and a project that calls `find_package(recon)` with only that prefix on its search path builds against `recon::projector` and runs. | tools | T |
| SRS-BLD-002 | The build's presets shall give every configuration that is not hidden a build preset, a test preset and a workflow preset of its name that configures, builds and tests with those three in that order, and allow in the CI workflow's matrix only configurations that exist. | tools | T |
| SRS-BLD-003 | The build shall produce, from the same CMake project and with scikit-build-core, a wheel of the projector's Python module that installs into an empty directory as that one module and passes the module's tests with nothing of the build tree on the Python path. | tools | T |
| SRS-BLD-004 | The project's formatting check shall find every added or changed C++ line, staged or between two commits, that clang-format with the project's `.clang-format` would rewrite, and leave unchanged lines unchecked. | tools | T |
| SRS-BLD-005 | The pre-commit hook shall refuse a commit that adds a C++ line the formatting check finds, an e-mail address other than a placeholder or a no-reply address, or a whitespace error, and name the check that refused it. | tools | T |
| SRS-BLD-006 | The companion zip tool shall make, from a commit or a tag, a zip of every file tracked at that commit except the project's internal handover note `HANDOFF.md` and those under `book/` and `measurements/` that its include list does not name, with a `COMPANION.md` at its root that names the version and the commit, its entries sorted, every entry with the commit's time, files with mode `0644` (`0755` when git records them executable) and directories with `0755`, such that the same commit gives the same bytes from any clone. | tools | T |
| SRS-BLD-007 | The companion zip, unpacked in an empty directory with no git history and no book sources, shall configure with the `debug` preset, build, pass every test that is not a starter, a system test or labeled `repository`, and fail at least one test of each starter of the companion check's sample, none timing out. | tools | D |

### 2.24 Codebase survey (SVY)

The survey of the codebase for an engineer who takes it over (Chapter 34, ADR 0029, CR-0021): what
the documents say about each software item set beside what the history says, the files that
change most, and the checks of the item map. A tool of the development process; the shipped
programs do not change.

| ID | Requirement | Item | Method |
|---|---|---|---|
| SRS-SVY-001 | The codebase survey shall count, for every file, the commits that changed it and the lines added and deleted since a given date, from `git log --numstat`, counting a renamed file under its new name and a binary file with its commits and no lines. | tools | T |
| SRS-SVY-002 | The codebase survey shall give every product source file the software item whose path prefix is the longest that matches it, list the files that no item claims and the files that two items claim with prefixes of the same length, and exit with a failure status when there is one of either. | tools | T |
| SRS-SVY-003 | The codebase survey shall report, for every software item, its safety class, its hazards, its files, code lines, commits and changed lines, its requirements with those verified by test and those a test names, and its problem reports with those still open; and list the files with the highest product of commits and code lines. | tools | T |

### 2.25 DICOM export (DCM)

The export of a reconstructed image to the hospital's archive (Chapter 35, ADR 0030, CR-0022): a
series of PET Image objects in DICOM files, sent with the C-STORE service through a queue that
keeps every instance until the archive has stored it. A tool outside the shipped programs, as the
reconstruction is (TL-44).

| ID | Requirement | Item | Method |
|---|---|---|---|
| SRS-DCM-001 | The DICOM export shall write data sets in Explicit VR Little Endian with every element in ascending tag order and every value of even length, padded as its value representation requires, and files with the 128-byte preamble, the DICOM prefix and the file meta information led by its group length, with the writer refusing, never truncating, a value longer than its value representation allows or made of characters it does not allow, and the reader refusing an odd length, a length past the end of its input, elements out of order, nesting deeper than eight sequences and any other transfer syntax. | tools | T |
| SRS-DCM-002 | The DICOM export shall make one PET Image object per slice with every attribute of `type 1` of the mandatory modules present and not empty and every attribute of `type 2` present, the same patient, study, series and frame of reference in every object, a distinct instance UID per object and consecutive image indices from one, and with a series that fails any of these checks refused before it is written. | tools | T |
| SRS-DCM-003 | The DICOM export shall store each slice as 16-bit integers with a rescale intercept of 0 and a rescale slope of its own, unsigned when the slice has no negative value and signed otherwise, computed with the slope as written in the file, so that every stored value times the written slope is within half a slope of the image value, and with an image that has a value that is not finite refused. | tools | T |
| SRS-DCM-004 | The DICOM export shall give every slice an image position, an image orientation and a pixel spacing that place the center of every pixel at its position in the patient coordinate system for the patient positions head first supine and feet first supine, number the slices in the order of their position along the slices' normal, and refuse any other patient position. | tools | T |
| SRS-DCM-005 | The DICOM export shall take the patient and study attributes only from the order it is given, unchanged; refuse an order without a patient ID, without a patient name or with a study UID that is not a valid UID; refuse an acquisition time without a UTC offset; and derive the series, instance and frame of reference UIDs from the content, so that the same image and metadata give the same UIDs and any change gives different ones. | tools | T |
| SRS-DCM-006 | The DICOM export shall send each object with C-STORE over an association whose presentation contexts it proposed and the archive accepted, cut every message into fragments that fit the archive's maximum PDU length, end the attempt with an error when the association is rejected or aborted, when the archive does not answer within the time limit, or when a PDU is longer than it accepts, and report for each object the status the archive gave. | tools | T |
| SRS-DCM-007 | The DICOM export shall keep every object in its outbox until the archive answers with a success or warning status for it, keep it pending after a transient failure or a network error, set it apart for a person after any other failure, record every attempt in an append-only journal, and send again only what is still pending. | tools | T |

### 2.26 Commit policy (GIT)

The checks of the team's history (Chapter 36, ADR 0031, CR-0023): every commit since the policy
began has a no-reply identity, a message git and people can read, a review trailer that git
parses, and a trace to a change request or a problem report when it changes a requirement, a
hazard or a software item. A tool of the development process; the shipped programs do not
change (TL-46).

| ID | Requirement | Item | Method |
|---|---|---|---|
| SRS-GIT-001 | The commit policy check shall find the trailers of a commit message as git does: in the last paragraph and never in the subject's, when every line of that paragraph is a trailer or a continuation, or when it has a line that git generates and at least a quarter of its lines are trailers. | tools | T |
| SRS-GIT-002 | The commit policy check shall report every commit, merges included, whose author or committer address is neither a no-reply address nor a placeholder address of the policy, without repeating the address in its report. | tools | T |
| SRS-GIT-003 | The commit policy check shall report a subject that is empty, longer than the policy allows, ends with a period or marks a fixup, squash or work in progress; a second line that is not blank; a body line longer than the policy allows that is not a trailer, an indented line or a URL; and a merge with more than two parents or a subject that does not say what it merges. | tools | T |
| SRS-GIT-004 | The commit policy check shall report every commit other than a merge that has no review trailer in the trailer block that git parses, and say when the review line is present outside that block. | tools | T |
| SRS-GIT-005 | The commit policy check shall report every commit other than a merge that changes the text, item or methods of a requirement of the SRS, adds or removes one, or changes the hazards or the software items, and neither names a change request or problem report that exists in the repository nor is listed in the commits of a change request. | tools | T |
| SRS-GIT-006 | The commit policy check shall check the commits from the policy's first commit to the head unless given another range, skip an exception only for the commit and the rule the policy names, and exit with the status `1` when a commit breaks a rule and `2` when git cannot resolve the range. | tools | T |
| SRS-GIT-007 | The commit-msg hook shall refuse a commit whose message, author or committer breaks the rules identity, subject, layout or review, after removing the comment lines that git removes. | tools | T |

### 2.27 AI-assisted changes (AI)

The record of which changes an AI assistant helped make (Chapter 37, ADR 0032, CR-0024): the
commits that name one, the items and classes they changed, and whether a test came with each
change of product code. A tool of the development process (TL-47); the shipped programs do not
change.

| ID | Requirement | Item | Method |
|---|---|---|---|
| SRS-AI-001 | The provenance report shall count a commit as assisted when a `Co-Authored-By`, `Assisted-by` or `Generated-by` trailer in the trailer block that git parses, with its key compared without regard to case, has a value that matches one of the policy's assistant patterns, and in no other case. | tools | T |
| SRS-AI-002 | The provenance report shall give each changed source file that is not a test the software item whose path prefix is the longest that matches it, with that item's safety class, and take as a test every file under a directory named `tests` and every Python file whose name starts with `test_`. | tools | T |
| SRS-AI-003 | The provenance report shall give the number of commits, merges and assisted commits of a range, the assisted commits per item, the assisted commits with a review trailer git parses, and the list of assisted commits that change product code without changing a test, as text and as JSON. | tools | T |
| SRS-AI-004 | The commit policy check shall report every assisted commit other than a merge that changes the code of an item with a safety class and neither changes a test nor has a `Tests` trailer that names the tests covering the change. | tools | T |
| SRS-AI-005 | The agent gate shall run each of its checks, in the version of the gate that judges, on the change between a base commit and a checked-out commit or the working tree, and give the verdict FAIL with each failing check's reasons when a check fails, PASS otherwise, and report a check whose tool is not installed as skipped. | tools | T |
| SRS-AI-006 | The agent gate shall report as a failure, for a person to review, every change that edits the gate or a check the gate runs. | tools | T |
| SRS-AI-007 | The agent file checker shall report every agent file that lacks a field its kind requires, that names a repository path, a command or a test that does not exist, that allows a tool outside its kind's least-privilege list, or that holds a secret, an e-mail address or an absolute path outside the repository. | tools | T |
| SRS-AI-008 | The command hook shall refuse, naming the rule, a command that writes to an absolute path outside the repository and the temporary directories, or that pushes to a branch other than the session's own and `main`, and allow every other command. | tools | T |
| SRS-AI-009 | The edit hook shall format an edited C++ file of the repository with the repository's formatter, and leave every other file unchanged. | tools | T |
| SRS-AI-010 | The provenance report and the commit policy shall read an optional `Gate:` trailer that names the gate's report, report each assisted commit with it, and not require it, except for the base of an assisted commit's trailer (SRS-AI-019). | tools | T |
| SRS-AI-011 | The run-records tool server shall answer only reads (the run records, their recorded and recomputed integrity verdicts, the problem reports and the runs made with the releases a report affects), and refuse an id that is not in the index it builds at start without opening any file by that id. | tools | T |
| SRS-AI-012 | The run-records tool server shall speak the Model Context Protocol over standard input and output: `server/discover` (revision `2026-07-28`) and `initialize` (revisions `2025-06-18` and `2025-11-25`); refuse an unsupported version in a request's `_meta` with error -32022 and the supported versions; report a tool's failure as a result with `isError` and a malformed request with its JSON-RPC error code; and send no response to a notification. | tools | T |
| SRS-AI-013 | The run-records tool server shall leave the repository unchanged. | tools | T |
| SRS-AI-014 | The record tool shall create a change request with the next free number from the template, refuse a title already used, and append a problem report with the next free id, status open and its safety relevance and decision unset, leaving every other report and the file's layout unchanged. | tools | T |
| SRS-AI-015 | The commands check shall report a command that lacks a required field, that the model is allowed to start, whose version is not the last row of its history, that allows a tool other than the read-only tools and a project tool that a CTest test runs, that names a path or test that does not exist, or that holds private data. | tools | T |
| SRS-AI-016 | The eval cases check shall report a case without its fixtures, its prompt or an expectation that a correct report meets. | tools | T |
| SRS-AI-017 | The templates check shall report each template of Appendix C that fails the check of its kind. | tools | T |
| SRS-AI-018 | The agent gate shall report, for a person to review, every change that removes an assertion from a test without adding one, or that raises a limit in a test's assertion. | tools | T |
| SRS-AI-019 | The commit policy shall refuse an assisted commit whose `Gate:` trailer does not end with the abbreviated or full hash of the commit the gate judged against. | tools | T |

### 2.28 Time base (TIM)

The agreement of the detector blocks' clocks during a run (Chapter 38, ADR 0037, CR-0031): risk
controls RC-53 and RC-54 of hazard H-02, for a time error that keeps the order of the singles.

| ID | Requirement | Item | Method |
|---|---|---|---|
| SRS-TIM-001 | For each interval of acquisition time (1 s by default), the pair stage shall compute, for each pair of detector blocks, the shift of the mean time difference of its true coincidences (its prompt coincidences less its delayed coincidences, over the differences within the half window of 2 ns by default) from the pair's reference, which the first 2 intervals of the run give by default, leaving out a pair with fewer than 10 trues (true coincidences) by default in the interval or in the baseline. | processing | T |
| SRS-TIM-002 | The pair stage shall estimate one clock offset per detector block, with its standard deviation, as the weighted least squares solution of the pairs' shifts with a mean of zero over each group of blocks connected by pairs, report a block in no group of two or more blocks as unobserved, and give the fit's chi-square per degree of freedom. | processing | T |
| SRS-TIM-003 | The time base monitor shall put a block at alarm when its offset exceeds the alarm limit (250 ps by default) and 5 times its standard deviation by default, at warning when it exceeds the warning limit (100 ps by default) and that multiple of its standard deviation, and at normal otherwise, counting per block and for the scanner the intervals at alarm and giving the end of each block's first interval at alarm (risk control RC-53). | processing | T |
| SRS-TIM-004 | The status shall give, once configured, the time base monitor's limits and, during and after a run, its latest evaluation: per block the level, offset, standard deviation, largest offset, intervals at alarm and the time of the first, and for the scanner the level, the pairs and groups used, chi-square per degree of freedom, the intervals at alarm and the blocks that were at alarm; the integrity verdict counting the intervals at alarm as a loss (risk control RC-53). | service | T |
| SRS-TIM-005 | The detector simulator shall stamp each single with the clock error of its block (an offset, a drift in parts per billion and a step at a given time, each configured per block, also with `minidaq_send --block-clock`), leaving the decays, crystals and energies those of the same seed without clock errors and refusing a clock error above 1 us or a drift above 100,000 parts per billion. | sim | T |
| SRS-TIM-006 | The slow-control loop shall read every cycle the clock status of a board whose firmware is version 1.4 or later, reporting whether its phase-locked loop is locked and how many times it lost lock since the triggers were last switched on, keeping an acquisition from starting while a board's clock is not locked, recording an audit event when a board's count of lock losses grows during a run, and counting those losses in the integrity verdict (risk control RC-54). | hw | T |

### 2.29 Maintenance (MNT)

The records and checks of the software maintenance plan (Chapter 40, CR-0033,
[maintenance-plan.md](maintenance-plan.md)): the tools that keep MiniDAQ's own records, not the
shipped programs.

| ID | Requirement | Item | Method |
|---|---|---|---|
| SRS-MNT-001 | The problem report check shall require, of every open report and every report from MDQ-PR-065 on, the list of released versions that contain the defect, empty when none did, and refuse a version that CHANGELOG.md does not record as released, and write each open report's released versions into the known anomalies. | tools | T |
| SRS-MNT-002 | The SOUP check shall require, of every item of the shipped software, the date its supplier's support ends or "no announced end", and refuse an item whose support ends within 24 months of its last review unless it records an end-of-support plan. | tools | T |
| SRS-MNT-003 | The problem report trends shall count each report in the first release whose tag contains the commit that recorded it, and give per release window the commits, the reports, the reports per 100 commits against a u-chart's upper control limit, how the reports were found, their root causes' categories and the reports whose defect reached a release. | tools | T |

## 3. Verification other than test

| ID | Method | Evidence |
|---|---|---|
| SRS-PERF-020 | M | [Performance budget](../performance-budget.md), version 4: whole pipeline with the coincidence sorter in the `hardened` build, median 36.6 M words/s (27.3 ns per single), margin 3.7 times at 10 M singles/s, release 0.4.0 (`measurements/release-0.4.0/perf-pipeline.txt`); release 0.3.0 measured 37.9 M words/s in the `release` build. Until version 5 this row quoted 86 M words/s, measured before Chapter 10 (MDQ-PR-014). Re-measure on the acquisition PC. |
| SRS-PERF-021 | M | [Performance budget](../performance-budget.md), list-mode writer section: 14.0 to 16.4 M coincidences/s with fsync at close, release 0.4.0 (`measurements/release-0.4.0/perf-writer.txt`; about 19 M in Chapter 12, `measurements/ch12/`), at least 4.7 times the 3 M required; the pair stage produces 2.7 M coincidences/s at 70 M singles/s. |
| SRS-DIAG-005 | M | `bm_flight_recorder` (`measurements/ch21/bm_flight_recorder.txt`): 32.7 ns per event with one thread, 40.9 ns real time with four, 32.5 ns while another thread takes snapshots; a first version with one shared counter took 213 ns with four threads. The limit of 100 ns is a book-level number (assumption: confirm with team). |
| SRS-PLT-008 | I | `tools/check_units.py` (test `packaging.units`) checks these rules on every build and runs `systemd-analyze verify` on the units; `systemd-analyze security --offline=true` scores their exposure at 1.7 ("OK") on systemd 255 (`measurements/ch25/`). The units' effect on a running system is part of the installation qualification. |
| SRS-PLT-009 | I | `tools/platform_check.py`, run on the acquisition PC at installation and after every platform change; its fact file and the platform SBOM it writes are the installation record. The repository keeps no fact file of an installed platform: every machine it was run on is a build machine, not the platform. An installation makes the first one. |
| SRS-IQ-004 | M | `measurements/ch30/quality.txt`, section 4: over six independent realizations of the phantom, a contrast recovery of 0.976 (SD 0.027, lowest 0.951) for the 12 mm rod and 0.877 (SD 0.040, lowest 0.809) for the 8 mm rod, and a background variability of 3.2% (SD 0.9%, highest 4.1%). The limits are book-level numbers (assumption: confirm with team the acceptance values of the scanner's image quality specification). Re-measure after every change to the reconstruction, its corrections or the protocol. |
| SRS-SYS-003 | M | Soak test `tools/soak.py`, 100 minutes at 1,000,000 singles/s on the reference machine (30 minutes until 2.1.0, CR-0035; `measurements/ch19/soak/`): no loss, no fault, resident memory growth within the limit. The 8-hour run is part of the system test on the acquisition PC (assumption: confirm with team the duration the scanner's system requirements set). |
| SRS-BLD-007 | D | `tools/companion_check.sh` in the CI job `companion`, on every change and on the release tag: the zip made twice is the same bytes, and the unpacked tree builds, passes its tests and its starters' sample fails. The release record cites the run on the tag and the zip's SHA-256 from the job `release-package` (roadmap 3.0.0, The deliverable). |
| SRS-SYS-008 | D | `tools/e2e.py`, run by the release checks (part 3) on the release build: its phantom acquisition, reconstructed by OSEM with 4 iterations of 8 subsets and 2 mm pixels, and the two image checks in `e2e/e2e.json` (`measurements/ch33/e2e/`: radius 80.25 mm, center over periphery 1.042). Without the attenuation correction the same data give 0.86 (`measurements/ch33/README.md`). The limits are book-level numbers (assumption: confirm with team the scanner's acceptance tests). |
| SRS-PERF-022 | M | The soak of SRS-SYS-003 samples the end-to-end latency of every 10 s interval (`tools/soak.py`, `soak.txt` of each release): release 0.7.0 measured a highest 99th percentile of 4.42 ms over 30 minutes (`measurements/release-0.7.0/soak.txt`). The limit of 10 ms is a book-level number, about twice the measured value (assumption: confirm with team what the scanner's real-time display and the gating need). Until version 27 every interval had to meet it; the share of 99% and the steal time the soak records with each interval are CR-0025's (`measurements/cr-0025/`). Since 2.1.0 the share is judged over a 100-minute soak, six intervals of 600, not one of 180 (CR-0035, MDQ-PR-064, `measurements/mdq-pr-064/`): at the rate measured at 2.0.x, at most 0.36%, a 30-minute soak failed a compliant release up to 14% of the time. Evaluated by `tools/acceptance.py`, criterion ACC-04. |

## 4. Changes

| Version | Change |
|---|---|
| 1 | First version (Chapter 14), from the requirement tags of Chapters 1 to 12. Added SRS-CFG-004, SRS-PERF-020 and SRS-PERF-021, which had tests or measurements without an ID. |
| 2 | Chapter 15: requirements of the risk controls for silent data loss and for the audit of control actions (SRS-CTL-030 to SRS-CTL-032, SRS-OUT-011, SRS-OUT-012), SRS-FMT-013, a counter the integrity verdict relies on, and SRS-SRT-012, a gap found by the sorter's FMEA. |
| 3 | Chapter 16: SRS-CTL-033, the status fields of API 1.1 (ADR 0013, CR-0003, problem report MDQ-PR-012). |
| 4 | Chapter 17: security requirements SRS-SEC-001 to SRS-SEC-009, from the threat model (ADR 0014, CR-0004, problem report MDQ-PR-008). |
| 5 | Part III review: SRS-CTL-034, after an `auth` whose token was a number ended the server (problem report MDQ-PR-013, CAPA-0003). |
| 6 | Release 0.3.0: the verification of SRS-PERF-020 re-measured with the coincidence sorter; the requirement is unchanged and met (problem report MDQ-PR-014, CAPA-0004). |
| 7 | Chapter 18: SRS-CTL-035, the order of the service's calls to its sink, which the service did and no requirement or test stated; SRS-SRT-007 states the upper limit of the delay (1 ms), which the sorter enforced and the requirement left out (found by mutation testing). |
| 8 | Chapter 19: the control client and the server program (SRS-CTL-040 to SRS-CTL-044, items ctl and server, problem report MDQ-PR-015), the system requirements SRS-SYS-001 to SRS-SYS-005, and SRS-SRT-013, the order of singles with equal times, which a system test found (problem report MDQ-PR-017). |
| 9 | Chapter 21: the diagnostics requirements SRS-DIAG-001 to SRS-DIAG-005 (ADR 0016, CR-0007); SRS-SEC-003 lets an observer use `diagnostics`, which only reads. SRS-SRT-013 also orders two singles of one crystal with equal times by energy (problem report MDQ-PR-027). |
| 10 | Release 0.4.0: the verification of SRS-PERF-020 and SRS-PERF-021 re-measured; both requirements unchanged and met. |
| 11 | Chapter 22: the front-end hardware requirements SRS-HW-001 to SRS-HW-010 (ADR 0017, CR-0008); control API 2.2. |
| 12 | Chapter 23: the receive path's drop counters, SRS-RDO-013 to SRS-RDO-015 (ADR 0018, CR-0009). |
| 13 | Chapter 24: the firmware check and the run's sequencing with the boards, SRS-HW-011 to SRS-HW-015; SRS-HW-004, SRS-HW-007 and SRS-HW-010 extended (ADR 0019, CR-0010); control API 2.3. |
| 14 | Chapter 25: the platform and updates, SRS-PLT-001 to SRS-PLT-011 (ADR 0020, CR-0011). |
| 15 | Chapter 26: calibration, SRS-CAL-001 to SRS-CAL-007 (ADR 0021, CR-0012). |
| 16 | Chapter 27: what the corrections need from the acquisition and the check of a normalization against a run, SRS-COR-001 to SRS-COR-003, and crystals that detect differently in the simulator, SRS-SIM-023 (ADR 0022, CR-0013). SRS-CAL-007 names the criterion on distinct partners, which the tool applied (ADR 0021) and the requirement left out. |
| 17 | Chapter 28: the reconstruction tool, SRS-REC-001 to SRS-REC-003 (ADR 0023, CR-0014). |
| 18 | Chapter 29: the reconstruction tool's C++ projector and its Python module, SRS-REC-004 to SRS-REC-006 (ADR 0024, CR-0015). |
| 19 | Chapter 30: image quality, SRS-IQ-001 to SRS-IQ-004 (ADR 0025, CR-0016). |
| 20 | Chapter 31: the analysis package, SRS-ANA-001 to SRS-ANA-006 (ADR 0026, CR-0017). |
| 21 | Chapter 32: the build, SRS-BLD-001 to SRS-BLD-005 (ADR 0027, CR-0018). |
| 22 | Chapter 33: the readout link model, SRS-SIM-024; the chain end to end, SRS-SYS-006 to SRS-SYS-008; the end-to-end latency, SRS-PERF-022, which the soak measured since Chapter 19 and no requirement stated (ADR 0028, CR-0020). The requirements are frozen against the baseline `srs-baseline.json` (version 21) from this version on. |
| 23 | Chapter 34: the codebase survey, SRS-SVY-001 to SRS-SVY-003 (ADR 0029, CR-0021). |
| 24 | Chapter 35: the DICOM export, SRS-DCM-001 to SRS-DCM-007 (ADR 0030, CR-0022). |
| 25 | Chapter 36: the commit policy, SRS-GIT-001 to SRS-GIT-007 (ADR 0031, CR-0023). |
| 26 | Chapter 37: AI-assisted changes, SRS-AI-001 to SRS-AI-004 (ADR 0032, CR-0024). |
| 27 | Release 1.0.0: SRS-PERF-022 holds in at least 99% of the 10 s intervals, not in every one; the reference machine's tail latency varies from day to day (CR-0025). |
| 28 | Approved by the software lead for release 1.1.0; the content is that of version 27 (MDQ-PR-066). |
| 29 | Release 1.3.0, Chapter 24: time markers in the readout stream, SRS-FMT-014, SRS-PIPE-013, SRS-SRT-014 (problem report MDQ-PR-007); register map 1.2 of firmware 1.3, SRS-HW-016, and the datagrams the boards sent in the integrity verdict, SRS-HW-017; SRS-FMT-013 leaves markers out and SRS-HW-007 names the boards' new fields (ADR 0033, CR-0026); control API 2.5. |
| 30 | Release 1.3.0, Chapter 25: signed run records, SRS-OUT-013 and SRS-OUT-014 (threat T-27), signed calibration tables, SRS-CAL-008 (threat T-54), and the analysis package's check and signature, SRS-ANA-007 and SRS-ANA-008 (ADR 0034, CR-0027). |
| 31 | Approved for release 1.3.0, given by the coordinator under the software lead's standing delegation of 2026-11-15; the content is that of version 30. |
| 32 | SRS-PLT-012: the product build without the simulator (CR-0029, MDQ-PR-009). |
| 33 | Control API 3.0 and configuration schema 2.0 (CR-0030): SRS-CTL-022 and SRS-CFG-001 changed; SRS-CFG-013, SRS-CFG-014 and SRS-CFG-015 added. |
| 34 | The time base monitor (CR-0031, ADR 0037, Chapter 38): SRS-TIM-001 to SRS-TIM-006 and SRS-CFG-016 added. |
| 35 | Time of flight in the reconstruction tool (CR-0032, ADR 0038, Chapter 39): SRS-REC-007 and SRS-REC-008 added. |
| 36 | Maintenance (CR-0033, ADR 0039, Chapter 40): SRS-MNT-001 to SRS-MNT-003 added. |
| 37 | Approved for release 2.0.0, given by the coordinator under the software lead's standing delegation of 2026-11-15; the content is that of version 36. |
| 38 | The projector's output array (CR-0034, Chapter 29): SRS-REC-009 added. The soak of SRS-SYS-003 and SRS-PERF-022 lasts 100 minutes (CR-0035); the requirements' text does not change. Approved for release 2.1.0 by the author (software lead), in writing on 2026-11-23. |
| 39 | The agent gate and the agent files (CR-0036, roadmap 2.2.0, themes P1 and P2): SRS-AI-005 to SRS-AI-010 added. Several readout nodes in the simulator (CR-0037, theme S): SRS-SIM-025, SRS-MRG-006, SRS-MRG-007 and SRS-CFG-017 added. Approved for release 2.2.0 by the author (software lead), in writing on 2026-11-24. |
| 40 | The agent's tool server, record tool, commands and their checks (CR-0041, roadmap 3.0.0, Chapters 44 and 45): SRS-AI-011 to SRS-AI-017 added. Gate checks for weakened tests and a commit base (CR-0042): SRS-AI-018 and SRS-AI-019 added, SRS-AI-010 changed. The optional parallel and GPU paths of the reconstruction tool (CR-0040, roadmap 3.0.0, Part XII): SRS-REC-010 to SRS-REC-015 added. The companion zip (CR-0049, roadmap 3.0.0, The deliverable): SRS-BLD-006 and SRS-BLD-007 added. |
| 41 | Configuration schema 3.0, a topology of readout nodes (CR-0045, roadmap 3.0.0, Theme M, Chapter 41): SRS-CFG-001, SRS-CFG-010, SRS-CFG-014 and SRS-CFG-015 changed; SRS-CFG-017 withdrawn; SRS-CFG-018 added. |
| 42 | Control API 4.0, pushed events and an event-driven fault path (CR-0044, roadmap 3.0.0, Theme M, Chapter 43; closes MDQ-PR-006): SRS-CTL-011, SRS-CTL-022 and SRS-CTL-042 changed; SRS-CTL-014, SRS-CTL-024, SRS-CTL-025 and SRS-CTL-026 added. |
| 43 | List-mode format MDQ-L2, each record names the readout node of each single (CR-0046, roadmap 3.0.0, Theme M, Chapter 41): SRS-LMF-003, SRS-LMF-004, SRS-LMF-008 and SRS-OUT-012 changed; SRS-LMF-009 to SRS-LMF-011 added. |
| 44 | The loss of a readout node and the integrity verdict across nodes (CR-0047, roadmap 3.0.0, Theme M, Chapter 42; hazard H-18): SRS-CTL-030 and SRS-CTL-035 changed; SRS-MRG-008 to SRS-MRG-010, SRS-CTL-045, SRS-RDO-016 and SRS-ANA-009 added. |
| 45 | A data root for the paths a client gives (CR-0048, MDQ-PR-118, threat T-58): SRS-SEC-010 added. |
| 46 | The fault path's time bound states what its test verifies, the 99th percentile and the maximum (CR-0052, MDQ-PR-120): SRS-CTL-011 changed. |
| 47 | The GPU projector's single-precision tolerance is the worst case of the roundings along a line, 2n × 2^-24 for an image n pixels wide, instead of 1e-5 for every geometry (CR-0053, MDQ-PR-131): SRS-REC-011 changed. |
| 48 | Correction after release 3.0.0, from its independent review: SRS-REC-011's single-precision tolerance is stated as the tolerance of its tests, not as a worst case for every geometry, which it is not (CR-0054, MDQ-PR-132). The number and the tests are unchanged. |
| 49 | Correction after release 3.0.0, at the author's question about the companion zip's contents: SRS-BLD-006 leaves the project's internal handover note `HANDOFF.md` out of the zip (CR-0056). |
| 50 | Correction after release 3.0.0, from the fact check of the book: SRS-SEC-003 names `subscribe` and `unsubscribe`, which the observer role may send since control API 4.0 (CR-0044); the inspection record of SRS-PLT-009 no longer names a measurement file that does not exist (CR-0057). |
| 51 | Correction after release 3.0.0, from the fact check of the book: SRS-PLT-013 added, the product build refuses the fsync policy `none`; SRS-OUT-003 says what holds for each policy (CR-0058, MDQ-PR-144). |
