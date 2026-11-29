# Task: detect the loss of a readout node (CR-0047)

Write `loss.py` with:

- `LossDetector(nodes, timeout_ms)`, with `arrived(node, now)`, `end(node)`, `check(now)` (the
  nodes newly lost) and `state(node)`. `now` is the reading thread's steady clock in
  nanoseconds. SRS-MRG-008: the node merge shall declare a node lost when nothing has arrived
  from it for the topology's loss timeout while another node has delivered within that time,
  stop holding the other nodes' singles for it and keep its last delivered time, and never
  declare a node lost while every node is silent.
- `complete_until(t_last_ps, window_ps, delay_ps)`: the time up to which a run that lost a node
  at `t_last_ps` is complete: every coincidence whose earlier single is at or before it was
  formed with every node's singles (prompt and delayed).

With tests.
