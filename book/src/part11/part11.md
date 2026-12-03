# Part XI: The acquisition at scale, built with agents {.part}

Part XI (five chapters) builds the largest change MiniDAQ has had since its first release: a
scanner whose blocks are read by several acquisition PCs, the readout nodes, with their streams
merged into one run. The change is real work for the product, and it is also the worked project
through which this Part teaches what stays with an engineer when agents write much of the code:
specifying, verifying, judging interfaces, and building and governing the agent workflow itself.
Each of the first three chapters adds a part of the multi-PC scanner and trains one of those
skills on it. In each, the reader writes the specification and the acceptance tests, has an agent
implement the change or studies the session frozen in the repository, written for the book, in which one did, audits the result with the
chapter's methods, and puts it on the record. Everything runs on one machine, with nodes as
simulated sources, processes on the loopback interface or network namespaces.

- **Chapter 41** divides the scanner among readout nodes: a required topology in the
  configuration, a merge of the nodes' streams whose release rule, ties and late singles each have
  one meaning, and list-mode records that name each single's node. Its skill is a specification an
  agent cannot misread, with the single-node sorter as the oracle of every division.
- **Chapter 42** makes a node fail during a run: detecting the loss, stopping the run and keeping
  what is complete, and the integrity verdict across nodes. Its skill is review as evidence, with
  mutants of the changed lines, a differential test, injected faults and a measurement, and the
  risk analysis of a partial scan, which the engineer writes.
- **Chapter 43** gives clients pushed events: control API 4.0, its event schema, its ordering
  guarantees and the lock order of the fault path, all decided in an ADR before any code. Its skill
  is the judgment of interfaces, with a refusal that keeps old clients safe and compatibility
  checked by a program.
- **Chapter 44** builds the team's own agent tooling: a context file, guardrails, a subagent, a
  skill, commands and a tool server, each treated as software under the quality system.
- **Chapter 45** puts the whole workflow of the Part under the quality system, with its gate, its
  records and its validation.
