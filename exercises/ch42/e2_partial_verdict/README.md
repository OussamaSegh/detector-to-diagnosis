# Exercise 42.2 (M): What a run that lost a node keeps

**Goal.** Judge a run of several readout nodes from its status, as MiniDAQ's integrity verdict
does (SRS-CTL-030, CR-0047), and state exactly which of its coincidences are complete.

**Time.** 2 hours.

**What to write** (`verdict.py`):
- `verdict(status, window_ps, delay_ps)`: a dict with `complete` (bool), `losses` (a list of
  `{"counter": pointer, "count": n}`) and, when a node was lost, `lost_nodes` (a list of
  `{"node", "name", "t_last_ps", "complete_until_ps"}`). `status["nodes"]` is `null` or a list
  of nodes, each with `name`, `state`, `foreign_singles` and, when lost, `t_last_ps`. A lost node
  is the loss `/nodes/N/lost` with count 1; a nonzero `foreign_singles` is the loss
  `/nodes/N/foreign_singles`; a `fault` that is not `null` makes the run incomplete;
  `complete_until_ps = t_last_ps - (window_ps + delay_ps)`, or `null` when the node delivered
  nothing.
- `cut(coincidences, verdict)`: the coincidences whose earlier single (`c[0][0]`) is at or before
  the earliest `complete_until_ps` of the lost nodes; all of them if no node was lost; none if a
  lost node's `complete_until_ps` is `null`. MiniDAQ does not cut a run itself: this is the
  function a person runs, explicitly.

**Starter.** `starter/verdict.py` subtracts only the window, and does not count foreign singles.

**Acceptance** (`tests/test_verdict.py`): a clean run is complete; each loss alone; two lost
nodes, the earlier one governing the cut; the cut keeps a delayed coincidence that the lost node
could not have touched and drops one it could have.
