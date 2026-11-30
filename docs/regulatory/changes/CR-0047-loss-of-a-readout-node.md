# CR-0047: The loss of a readout node, and the integrity verdict across nodes

The decision records (ADR X-a to X-d) and the new requirements take the next free numbers when
they are merged; the requirements named here are the existing ones.

| Field | Value |
|---|---|
| Status | implemented |
| Requested | 2026-11-29, by the software lead (roadmap 3.0.0, Chapter 42) |
| Source | improvement, roadmap 3.0.0, Chapters 41 and 42; risk "partitioning loses coincidences at the boundaries" (roadmap section 6) |
| Decision | approved, 2026-11-29, by the coordinator under the software lead's standing delegation (2026-11-23), including the risk analysis of the new hazard H-X |
| Commits | fa0304b (loss of a readout node), 45527ce (the node_lost tag), 0caf136, merged in d246ef9 |

## Description

With several readout nodes (CR-0037, CR-0045), the node merge holds every single until every node
is past its time. A node that stops sending (its PC, its link or its switch port fails) holds
the whole run: nothing more is sorted, and the run neither ends nor reports why. This change
detects the loss, keeps what is complete, and says so everywhere a run is judged.

1. **Several UDP nodes** (item `control` adapters): with `source.type` `"udp"` and more than one
   node, the detector reads one UDP receiver per node (Chapter 9's receiver, unchanged), decodes
   each node's words, merges them with the node merge, and passes the merged stream on, as the
   multi-node synthetic source of CR-0037 does. Each single keeps the node that delivered it
   (CR-0046).
2. **Detecting the loss** (item `merger`): the node merge knows, for each node, the steady-clock
   time of its last single or time marker. A node from which nothing has arrived for the
   topology's `loss_timeout_ms` while another node has delivered within that time is **lost**.
   A lost node is ended in the merge (it holds nothing back any more), its last delivered time
   `t_last` is kept, and a `node_lost` event is raised. A node that is silent while every node is
   silent is not lost (the run is idle, or the detector has no activity); the source's own
   timeouts cover that, as before.
3. **What the run keeps.** The service stops the run as a stop command does: the boards'
   triggers off, the other nodes drained, the sink closed with the run record (so the data is
   made durable, which a fault would not do), and then enters the fault state with the fault
   `"node <name> lost"`, so that an operator acknowledges it with `reset` before the next run.
   Every coincidence whose earlier single is at or before
   `complete_until_ps = t_last − (coincidence window + delayed window delay)` was formed with
   every node's singles and is complete; later ones lack the lost node's blocks.
4. **The integrity verdict across nodes** (item `service`): `status.nodes` lists each node with
   its name, blocks, state (`delivering`, `silent`, `lost`, `ended`), singles delivered, last
   delivered time and, for a lost node, `t_last` and `complete_until_ps`. A lost node is a loss
   counter of the integrity verdict (`/nodes/N/lost`), so the run is incomplete, and the verdict
   names the node and `complete_until_ps`. The run record, the audit trail (`node_lost`), the
   event stream (`node` events, CR-0044) and the list-mode data (the `node_lost` tag, CR-0046) all
   carry it. A single whose crystal its node does not read is counted per node
   (`/nodes/N/foreign_singles`), a loss counter too, and dropped.
5. **Fault injection** for the tests and Chapter 42: the multi-node synthetic source and a test
   UDP sender can stop one node at a given time; on Linux with the capability, the chapter's
   measurement runs the nodes in network namespaces with `tc netem` delay and loss. The unit suite
   uses the in-process injection only, so CI needs no privilege.

Not in this change: continuing a run without the lost node, reconstructing a partial scan with
its sensitivity corrected, a node that reconnects during a run (it stays lost until the next
run), redundancy between nodes.

## Reason

Without it, the loss of one of several acquisition PCs freezes the run silently, or, if the merge
were given a skew limit to avoid that, releases past the lost node and gives a run that looks
complete with a sector of the detector missing, which a reconstruction would show as a cold
sector or a falsely low uptake. The roadmap names this the risk of Part XI, and Chapter 42 has
the engineer analyze it (ISO 14971) rather than delegate it: this CR is that analysis, for a
person to approve.

## Impact analysis

### Requirements

Changed:

- **SRS-CTL-030**: the integrity verdict also names every lost node with its last delivered time
  and the time up to which the run's coincidences are complete.
- **SRS-CTL-035**: "...and never after a fault, except after the loss of a readout node, when it
  closes the sink once after the other nodes' data has drained, with a run record that is
  marked incomplete."

Added:

- (merger) The node merge shall declare a node lost when nothing has arrived from it for the
  topology's loss timeout while another node has delivered within that time, stop holding the
  other nodes' singles for it, and keep its last delivered time; it shall not declare a node
  lost while every node is silent.
- (service) When a readout node is lost, the acquisition service shall stop the run, drain the
  other nodes, close the sink with a run record whose integrity verdict is incomplete and names
  the node, its last delivered time and the time up to which the coincidences are complete,
  record `node_lost` in the audit trail, and then enter the fault state.
- (merger) For any division of the blocks, any offsets within the bound and any node lost at any
  time, every coincidence of the merged run up to the verdict's complete-until time shall equal
  the single-node oracle's coincidence for coincidence, and none after it shall involve the lost
  node's blocks after its last delivered time.
- (readout) With the UDP source and several nodes, the detector shall read each node's stream
  from its own address and port and keep the node of each single.
- (merger) The node merge shall count and drop, per node, a single whose crystal its node does
  not read.

Repeated: SRS-MRG-006, SRS-MRG-007, SRS-SIM-025 (the merge and the oracle), SRS-CTL-010 to 013,
SRS-CTL-030 to 035, SRS-OUT-010 and 011, SRS-RDO-* (the UDP receiver), SRS-PIPE-010 and
SRS-PERF-020 with one node.

### Software items and safety class

`merger` (class B): the loss detection. `service` (class B): the node-loss path and the verdict.
`control` adapters (class B): the multi-node UDP detector. `output` (class B): the tag and the
run record. `sim` (not shipped): the injection. No item's class or segregation changes. The
merge becomes part of the product's UDP path (in 2.2 it was used with the simulator only), so its
tests become part of the product's verification.

### Risk

New hazard, written by the engineer (Chapter 42), for the software lead to approve:

- **H-X: A scan with part of the detector missing for part of the run (a partial scan).**
  - *Sequence:* a readout node's PC, link or switch port fails during a run; its blocks' singles
    stop arriving; the merge holds the run without a word, or (with a skew limit) releases past
    the node; the run's data lacks the node's blocks from the failure on; it is reconstructed as
    if complete.
  - *Hazardous situation:* an image with a sector of reduced or no sensitivity, read as a real
    reduction of uptake.
  - *Harm:* a wrong diagnosis (a defect of perfusion or metabolism that is not there, or one
    hidden by the artefact); severity **S3**.
  - *Probability before control:* **P3** (a few times a year at a site: one of several PCs and
    their network, each a few failures a year).
  - *Controls:*
    - **RC-Xa** (protective): the loss detection and the stop of the run (requirements above),
      verified by fault injection in the unit suite and with `tc netem` in Chapter 42's
      measurement.
    - **RC-Xb** (protective): the integrity verdict, the run record, the audit trail, the event
      and the list-mode tag name the lost node and the complete-until time; the run is
      incomplete. Verified by test.
    - **RC-Xc** (protective, existing control extended): the QC report refuses an incomplete
      run (RC-46), and from 3.0 names the lost node and the complete-until time in its refusal;
      `minidaq_listmode` and the analysis package can cut a run at `complete_until_ps` only when
      told to explicitly, and the cut run's record says so. (The reconstruction tool reads
      sinograms, not run records; the converter that makes them is where the cut is applied.)
  - *Probability after:* **P2**; S3 + P2 = 5, acceptable.
  - *Residual:* a node that slows down without stopping (a congested link) delays the run up to
    the loss timeout; one whose clock drifts beyond its offset is H-02's (RC-53, the time base
    monitor, per block). The scan that lost a node must be repeated or used in part, which is
    H-05's harm (an extra dose).
- H-01 gets a new cause, the timeout set shorter than a node's normal silence at low rates,
  which would declare a healthy node lost: the run ends incomplete (fails safe), and the loss
  timeout's lower bound (20 ms) and the chapter's measurement of the silence at the lowest rate
  give the default (200 ms).
- H-05: a run that loses a node ends; this is the control's intended effect.

### SOUP

None. `tc netem` (iproute2) is used by a measurement only, not shipped; listed in the tool list
as a T1 tool.

### Interfaces and data formats

Status field `nodes` (API 4.0, CR-0044), the `node` events, the `node_lost` audit event, the
run record's `nodes`, the list-mode tag (CR-0046), the topology's `loss_timeout_ms` (CR-0045). All
are new in the major versions those CRs make.

### Documents

The SRS; the risk file (H-X, RC-Xa to RC-Xc, H-01's new cause), the fault tree of data loss
(a branch for a lost node), the FMEA of the merge (new, `fmea-merge.json`); the architecture (the
multi-node detector); ADR X-d (stop and keep, rather than continue without the node); the
performance budget (the cost of the per-node timers, measured); `docs/migration-3.0.md`; the
CHANGELOG; Chapter 42.

### Regulatory

The intended use does not change. A new protective function in the safety-relevant chain is a
change a manufacturer would assess for significance; MiniDAQ is a teaching project, and the
chapter says what that assessment would weigh.

## Verification

- Property tests with the single-node oracle and an injected loss (random divisions, offsets,
  loss times): the coincidences up to complete-until equal the oracle's; none after it involve
  the lost node after `t_last`.
- Unit tests of the merge: a node silent while others deliver is lost after the timeout and not
  before; all nodes silent: none lost; a foreign single counted and dropped.
- Service tests: the node-loss path closes the sink once, with an incomplete run record that
  names the node, then enters the fault state; `reset` clears it.
- The multi-node UDP detector with test senders on the loopback (one stopped), in the unit suite.
- Chapter 42's measurement: nodes in network namespaces with `tc netem` (delay, loss, a node cut
  off), the time to detect the loss against the timeout, recorded in `measurements/ch42/`.
- `tools.agent_gate --full`; the release checks with one node.

The tests that verify it include
`NodeMerge.ANodeSilentWhileAnotherDeliversIsLostAfterTheTimeoutAndNotBefore`,
`NodeMerge.NoNodeIsLostWhileEveryNodeIsSilent`,
`NodeMerge.ASingleOfACrystalItsNodeDoesNotReadIsCountedAndDropped`,
`NodeMerge.UpToCompleteUntilARunThatLostANodeEqualsTheOracle`,
`MergedNodesDetector.ReadsEachNodeFromItsOwnPortAndDeclaresAStoppedNodeLost`,
`AcquisitionService.ALostNodeEndsTheRunWithItsDataClosedIncompleteAndThenAFault`,
`AcquisitionService.ReportsNoNodesForATopologyOfOne`,
`RunIntegrity.ALostNodeAndForeignSinglesMakeTheRunIncompleteAndTheVerdictNamesTheNode`,
`ListModeSink.RecordsALostNodeAsATagAfterItsLastCoincidenceAndBeforeTheClosingBlock` and
`test_a_run_that_lost_a_readout_node_fails_and_names_the_node`.

## Implementation notes

- The requirements added are SRS-MRG-008 (the loss detection), SRS-MRG-009 (the oracle up to
  the complete-until time), SRS-MRG-010 (the foreign single), SRS-CTL-045 (the service's path),
  SRS-RDO-016 (several UDP nodes) and SRS-ANA-009 (the QC report); SRS-CTL-030 and SRS-CTL-035
  are changed (SRS version 44). The hazard H-X is H-18, its controls RC-Xa to RC-Xc are RC-59,
  RC-60 and RC-61, and ADR X-d is ADR 0050.
- **H-18 refines the preliminary hazard HZ-5, not HZ-1.** The risk file requires every hazard's
  severity to be at most that of the preliminary hazard it refines (`docs.risk`), and HZ-1
  (coincidences lost without notice) is non-serious after the external controls, while this
  analysis rates the partial scan serious (S3), as approved. HZ-5 already covers an image read
  with wrong values, which is the hazardous situation here. The items' classes do not change:
  merger, service, readout and output are class B, and the software controls RC-59 to RC-61
  bring the partial scan to acceptable. Whether a serious hazard to which class B items
  contribute should make any of them class C is a question for the review of the
  classification at release 3.0.0; this change records it rather than decides it.
- **RC-Xc as built.** The QC report fails a run whose record names a lost node, with a check
  "readout nodes lost" and a sentence naming the node, its last time and the complete-until
  time; a record without a lost node gets no such check, so the reports of earlier runs are
  unchanged. The cut of a run at `complete_until_ps` (by `minidaq_listmode` or the analysis
  package, only when told) is not in 3.0: the residual risk of H-18 says that a partial use
  needs a person's explicit cut outside MiniDAQ.
- **The `node_lost` tag** is appended at close, after the run's last coincidence. A node lost
  earlier than the last coincidence gives the tag a block of its own (MDQ-L2's rule for an
  earlier time); the sink does not count that block in `time_resets`, a loss counter, because
  no clock went back and the lost node is already a loss of the verdict.
- **The loss clock** of the UDP path is the reading thread's steady clock
  (`MergedNodesDetector`), injectable for tests, so the loopback test does not wait for the
  timeout; the simulator's is the true time of its singles.
- The merge's FMEA is `docs/regulatory/risk/fmea-merge.json`, checked by `tools/check_risk.py`
  as the sorter's is; the fault tree of H-01 gains the basic event E9, a lost node.
- The status field `nodes` is always present (`null` for one node), as SRS-CTL-033 requires of
  every field of API 4.0.
- Chapter 42's `tc netem` measurement is not part of this change's commit; see the chapter.

## Decision

Approved on 2026-11-29 by the coordinator, under the software lead's standing delegation of
2026-11-23 ("I am the customer, you are the planner and builder, you approve and decide"). The
change of SRS-CTL-035 for the loss of a readout node and the risk analysis of the new hazard
H-X, which takes number 18 in the risk file (severity S3, probability P3 before and P2 after its
three protective controls), are approved as written.
