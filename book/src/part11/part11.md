# Part XI: The acquisition at scale, built with agents {.part}

Part XI builds MiniDAQ's largest change since its first release: a scanner read by several
acquisition PCs, the readout nodes, whose streams merge into one run. It is also the worked project
through which the Part teaches what stays with an engineer when agents write much of the code:
specifying, verifying, judging interfaces, and governing the agent workflow. In each of the first
three chapters, the reader writes the specification and acceptance tests, has an agent implement
the change (or studies the frozen session in the repository), audits the result and records it.
Everything runs on one machine, with nodes as simulated sources or processes on the loopback
interface.

- **Chapter 41** divides the scanner among readout nodes: the topology, the merge and node-tagged
  list mode. Its skill: a specification an agent cannot misread.
- **Chapter 42** makes a node fail during a run. Its skill: review as evidence, with mutants,
  differential tests, injected faults and a measurement.
- **Chapter 43** gives clients pushed events in control API 4.0, decided in an ADR before any code.
  Its skill: judging an interface.
- **Chapter 44** builds the team's own agent tooling, each piece treated as software under the
  quality system.
- **Chapter 45** puts the whole workflow under the quality system, with its gate, records and
  validation.
