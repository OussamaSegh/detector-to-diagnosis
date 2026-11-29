# Exercise 42.1: notes

The starter fails every test: it declares a node lost whenever it is quiet, so an
idle scanner loses every node at once, and its clocks start at zero rather than at the run.

Design choices:

- **The steady clock, not the data's time.** A node that stopped sends no time to compare with,
  so a detection based on its data's times can only see the loss when another single arrives,
  that is, never.
- **Silence counts only while another node delivers.** The two cases look the same from one
  node's side: nothing arrives. They differ in the others: a lost node is quiet while the run
  goes on. Resetting the clocks of a silent run is what keeps the first node to resume from
  making all the others lost at once.
- **Lost once, lost until the next run.** A node that comes back has missed part of the run; its
  later singles cannot be merged into a stream that has already moved past them (MiniDAQ counts
  them as `after_loss`).
- The C++ version is `NodeMerge::check` (`minidaq/src/processing/node_merge.cpp`); its tests
  are `NodeMerge.ANodeSilentWhileAnotherDeliversIsLostAfterTheTimeoutAndNotBefore` and
  `NodeMerge.NoNodeIsLostWhileEveryNodeIsSilent`.
