# 0050. Stop and keep what is complete when a readout node is lost

Date: 2026-11-29
Status: Accepted

## Context

With several readout nodes (CR-0045, ADR 0048) the node merge releases a single only when every
node is past its time. A node that stops sending, because its PC, its link or its switch port
fails, holds the whole run: nothing more is sorted, and the run neither ends nor says why. The
roadmap names this the risk of Part XI, and Chapter 42 has the engineer analyze it rather than
delegate it: the new hazard H-18, a partial scan read as a whole one (severity S3). CR-0047
makes the change; this record is the decision on what the run does once the loss is known.

## Options

1. **Hold, as before.** Nothing is lost that was not lost already, but the run never ends, and
   whoever ends it by hand gets a fault with no record of why. An operator who adds a skew limit
   to escape it gets option 2 without its records.
2. **Continue without the node.** The merge releases past the lost node and the run goes on with
   the other nodes' blocks. The scan is completed in time, but from the loss on a sector of the
   detector is missing; a reconstruction that does not know it shows a cold sector or a falsely
   low uptake, and one that knows it needs the sensitivity of a partial detector, which MiniDAQ
   does not model.
3. **Fault at once.** The service enters the fault state as for any other detector fault. Every
   fault path skips the sink's close (SRS-CTL-035), so the other nodes' data, complete up to the
   loss, is not made durable and has no run record.
4. **Stop and keep.** The run ends as a stop command ends it: the triggers off, the other nodes
   drained, the sink closed once with a run record that is marked incomplete and names the node,
   then the fault state, which an operator acknowledges with `reset`.

## Decision

Option 4.

- **Detected by the merge, on the steady clock.** A node from which nothing has arrived for the
  topology's `loss_timeout_ms` while another node has delivered within that time is lost; a
  node silent while every node is silent is not (the run is idle, and the source's own timeouts
  cover a dead detector). The loss clock is the reading thread's steady clock, never the data's
  times: a node that stopped sends no time to compare. The lost node is ended in the merge, so
  it holds nothing back; what it sends afterwards is counted (`after_loss`) and dropped.
- **What is complete is stated, not guessed.** Every coincidence whose earlier single is at or
  before `complete_until_ps = t_last − (coincidence window + delayed window delay)` was formed
  with every node's singles, because its partners, prompt or delayed, are at most that much
  later. The property test checks it against the single-node oracle (SRS-MRG-009).
- **Stop, then fault.** The service's path is the stop path, so the drain, the close and the run
  record are those of every clean run (SRS-CTL-035 changed for this one fault); the fault comes
  after the sink closed, so that an operator cannot start the next run without seeing it.
- **Said everywhere a run is judged.** The integrity verdict counts the lost node as a loss and
  names it with `t_last` and `complete_until_ps` (SRS-CTL-030); the run record carries the
  verdict, the audit trail a `node_lost` entry, the event stream a `node` event (ADR 0047), the
  list-mode data a `node_lost` tag (ADR 0049), and the QC report fails the run and names the
  node (RC-61).
- **No cut in 3.0.** MiniDAQ does not cut a run at `complete_until_ps` itself. A partial use of
  the scan is a person's decision, made outside MiniDAQ with the verdict in hand.

## Consequences

### Positive

- A lost node can no longer freeze a run silently or leave a partial scan that looks complete.
- The data that is complete is kept and made durable with its record, so a repeat scan is a
  choice, not the only way out.
- The loss path reuses the stop path and its tests; the only new state is the loss itself.

### Negative

- A scan that loses a node ends: it must be repeated or used in part, which is H-05's harm (an
  additional dose). Continuing without the node (option 2) would avoid it only with a
  reconstruction that models a partial detector.
- A loss timeout shorter than a healthy node's silence at a low rate ends a good run (H-01's new
  cause). The topology's lower bound and the chapter's measurement of that silence set the
  default of 200 ms.
- A node that slows down without stopping delays the run by up to the loss timeout before it is
  declared lost; a node that reconnects during a run stays lost until the next run.
