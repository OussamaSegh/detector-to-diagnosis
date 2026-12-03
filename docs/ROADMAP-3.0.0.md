# Roadmap for release 3.0.0, and after

Status: accepted and carried out; section 10 records what was built against this plan, as of the
release candidate of 2026-12-03. Proposed on 2026-11-16, revised the same day at the author's
direction, and on 2026-11-24: **3.0.0 is the final version** (the author, 2026-11-24, section 8,
answer 6; section 9). The author's answers are in section 8; section 7 holds the questions that
were open and how each was decided.
Revised on 2026-11-25 at the author's request (section 8, answer 7): Part 0, the foundations from
zero, and Part XII, parallel computing and GPUs, planned in
[`ROADMAP-3.0.0-foundations.md`](ROADMAP-3.0.0-foundations.md) as Themes F and G.
Work on 3.0.0 starts after release 2.3.0 (`docs/ROADMAP-2.3.0.md`), the last 2.x release.
Nothing here changes 2.0.1 to 2.3.0.

## 1. Why this edition changes its aim

The first two editions teach an engineer to write a regulated medical-imaging system in C++, from
memory layouts to the release record. Agentic AI changes the work they prepare for. Agents now
write much of the code: whole functions, tests, scripts and documents. They read a repository,
run commands and propose complete changes.

What stays scarce is what an agent cannot give itself:

- a precise statement of what must be true;
- the judgment of whether a fluent change is right;
- the architecture that keeps changes small;
- the risk reasoning behind a medical device;
- the evidence that a notified body accepts.

The engineer who leads a data acquisition system now does more of the following:

1. **Specify** requirements and acceptance tests precisely enough that a wrong change fails them.
2. **Review and verify** code they did not write, with tests as review, mutation, differential
   tests and measurement.
3. **Judge architecture and interfaces**: the decisions that are expensive to undo.
4. **Reason about risk and safety**: what a failure does to a patient's scan.
5. **Bring AI tools under the quality system**: traceability, tool validation, controlled
   context files and records (IEC 62304, ISO 13485).
6. **Debug and measure systems**, including parts that nobody on the team wrote by hand.
7. **Run agent workflows**: specifications, context, permissions, guardrails and CI gates.
   This includes building the team's own agent tooling: subagents, skills, hooks, commands,
   tool servers and context files, composed, tested and kept under control.
8. **Know the domain physics** well enough to see a plausible result that is wrong.

They do less of this:

- writing routine code from a blank file;
- remembering library details;
- typing tests one by one.

The fundamentals stay. Nobody can review lock-free code, a coincidence window or a real-time
thread without understanding them, so Parts I to X keep teaching them. What changes is how the
book trains them: it asks more often for a judgment of code than for code.

Chapter 37 (Part IX) began this. It covers the assistant as tool TL-48, provenance in every
commit, a checked context file and a review written as tests. The Third Edition makes this the
spine of the book instead of one chapter.

## 2. Where 2.x will leave the project

- **The book.**
  - 40 chapters in ten Parts and Appendix A, 819 pages.
  - KDP's paperback limit is 828 pages.
  - Release 2.1.0 makes room and spends it on depth in Parts VI to X.
- **Exercises.**
  - There are 171.
  - Almost all ask the reader to write code from a starter that fails.
  - Only a handful ask for a judgment of someone else's code, for example 1.4 (undefined
    behavior), 18.5 (surviving mutants), 21.1 (a review) and 37.3 (a review written as tests).
- **Left out of 2.0.0 on purpose:**
  - scaling the acquisition beyond one PC;
  - GPU reconstruction.
- **The 2.x interfaces.** These cannot change in a minor release:
  - The control API only answers requests.
  - The service polls its ports every 20 ms (MDQ-PR-006).
  - The configuration and the list-mode format describe one acquisition PC.
- **The platform.** C++23 is limited to what GCC 13 (Ubuntu 24.04) supports. Ubuntu 26.04 LTS
  is next (verify: its compilers and when its GitHub runner image is generally available).
- **AI tools under the quality system.**
  - In place: the assistant is in the tool list (TL-48, class T3) and in the threat model, and
    the commit policy's rule `assisted` asks for tests.
  - Missing: a gate that an agent's change must pass before a person reviews it.
  - Missing: context and prompt files under document control.
  - Missing: a validation argument for an agent workflow, as opposed to a single assistant.
  - Missing: any agent tooling of the team's own. The repository has no subagent, skill, hook,
    command or tool server, and the book does not teach how to build one.

## 3. What 3.0.0 is for

A major version: a Third Edition of the book and a breaking release of MiniDAQ.

1. **An engineer for the agentic era.** The book trains the eight skills of section 1 on
   MiniDAQ. Agents are in the loop, and the reader is the one who specifies, verifies and signs.
2. **A scanner with more than one acquisition PC.** This is the system work the author chose
   (section 8, answer 1). It is the worked project through which Part XI teaches those skills.
3. **Run control that tells instead of being asked.** API 4.0 pushes events to clients, which
   closes MDQ-PR-006.
4. **The full C++23 on the next LTS platform.**
5. **Room for the whole book**, in two volumes.
6. **A book a beginner can start** (section 8, answer 7): Part 0 teaches C++ to C++23, Linux,
   concurrency, design patterns and data structures up to lock-free queues from zero, and Part
   XII teaches parallel computing, CUDA, GPU reconstruction and deep learning, with every GPU
   path optional.

## 4. Themes and scope

### Theme P: the agent workbench in MiniDAQ (new)

These are the tools that make agent work verifiable, built and validated like any other tool.

- No agent runs in CI.
- No exercise needs a particular vendor's agent. Claude Code is the book's example, as in
  Chapter 37.

**`tools/agent_gate.py`**, the gate an agent's change must pass before a person reviews it.

- Its checks:
  - build and tests on the presets the change touches;
  - coverage of the changed lines;
  - mutation score on the changed lines;
  - a requirement tag on each new test, and the trace checks;
  - static analysis;
  - the performance gate where the change touches a benchmarked path.
- It gives one verdict, with a reason for each failure.
- The gate is itself shown to fail: it must reject every change in a library of known-bad
  changes.

**Recorded agent sessions** as exercise material.

- Each session is a specification, the agent's transcript and its patch.
- Each is produced once, frozen in the repository and reviewed. Every reader audits the same
  change, and CI can check the audit.
- A reader with their own agent can also run it on the same specification. The same gate judges
  the result.

**Context and prompt files as controlled documents.**

- The repository's context files, the agent's permissions and its guardrails are versioned,
  reviewed and checked (Exercise 37.2's checker, extended).
- A change to them follows change control.

**Provenance, extended.** An agent's commit names the specification or change request that it
implements and the gate report it passed (`tools/ai_provenance.py`).

**Validation of the agent workflow.**

- A risk-based argument, in the manner of computer software assurance, for the workflow as a
  whole.
- Its evidence: the gate's known-bad library and every change the gate judged.
- It is recorded in the tool list as a process, not as a product.
- verify: the current FDA guidance on computer software assurance and ISO/TR 80002-2 before the
  text cites them.

**The team's own agent tooling**, kept in the repository as worked examples of Chapter 44.

- **A review subagent for IEC 62304 traceability.** Given a change, it checks that each new
  requirement has a test, each test a requirement tag, and each risk control its verification.
  It reports, and does not edit.
- **A release-check skill.** It runs `tools/release_checks.sh` with `resume`, reads
  `release-checks.txt`, applies the rerun rule of SDP section 8, and drafts the release record
  with `tools/release_record.py`. Every step it takes is a command a person could run.
- **Hooks.** A hook before each command refuses writes outside the repository and pushes to
  protected branches. A hook after each edit runs the formatter and the fast tests of the
  changed item.
- **Commands.** Slash commands for the recurring steps, such as a change request, a problem
  report and a post-release bump, each a thin wrapper over a tested tool.
- **A tool server over the run records (MCP).** It gives read-only access to the run records,
  integrity verdicts and problem reports, so an agent can answer "which runs did MDQ-PR-064
  affect" without shell access. It speaks JSON-RPC over standard input and output, and is
  written with the standard library (section 8, answer 4); a sidebar shows the same server with
  the official SDK.
- **Evals and checks for all of them.**
  - A static check, run in CI, of every agent file: frontmatter, the paths and tests it names,
    the tools it may use, and least privilege (Exercise 37.2's checker, extended).
  - Evals with recorded inputs and expected findings for the subagent and the skill. They run
    by hand with an agent, and their results are kept as evidence for each version.
- **Under document control.** Each agent file has a version, an owner and a change history,
  and the tool list records each one's class.

**Records.**

- A change request and an ADR.
- New SRS-AI requirements, from SRS-AI-005 on.
- New tools from TL-51 on.
- A threat model review of an agent with shell access: its permissions, secrets and network,
  and the supply chain of what it installs.

### Theme L: Part XI, building the acquisition at scale with agents (five chapters)

Each chapter adds part of the multi-PC scanner to MiniDAQ and teaches one or two skills of
section 1 by doing them. In each chapter the reader:

1. writes the specification and the acceptance tests;
2. has an agent implement the change, or studies the recorded session;
3. audits the result with the chapter's methods;
4. puts it on the record.

Everything runs on one machine, with nodes as processes on the loopback interface or in network
namespaces.

**Chapter 41, specifications an agent cannot misread.**

- *Worked example:* several acquisition PCs.
  - Blocks are divided among readout nodes.
  - The coincidence search is partitioned at node boundaries.
  - Time-ordered streams are merged.
- *Skill:* requirements and acceptance tests precise enough that a wrong merge fails them.
  - Property tests use the single-node sorter as the oracle.
  - The boundary overlap is stated as a requirement.
  - The recorded session shows an ambiguity in a first draft that an agent filled the wrong
    way.

**Chapter 42, verifying code you did not write.**

- *Worked example:* a node that fails.
  - Detecting the loss of a node.
  - What a run keeps and what it marks incomplete.
  - The integrity verdict across nodes.
- *Skill:* review as evidence. The reader audits a recorded agent change that passes its own
  tests and holds three seeded defects. The methods are:
  - mutation of the changed lines;
  - differential testing;
  - fault injection with tc netem;
  - a measurement that shows a wrong timeout.
- The engineer writes the risk analysis of a partial scan (ISO 14971: new hazards and controls)
  and does not delegate it.

**Chapter 43, interfaces and architecture an agent builds on.**

- *Worked example:* control API 4.0 with pushed events, and the service's event-driven fault
  path, which closes MDQ-PR-006.
- *Skill:* judgment of interfaces and architecture.
  - Why the event schema, the ordering guarantees and the lock order are decided by a person and
    written as an ADR before any agent writes code against them.
  - How a migration note and a refusal test protect existing clients.

**Chapter 44, building your own agent tooling.**

- *Worked example:* the team's own agent tooling of Theme P, built step by step for MiniDAQ:
  - the review subagent for traceability;
  - the release-check skill;
  - the hooks and commands;
  - the tool server over the run records.
- *Skill:* building agents and skills, and composing them.
  - Context files that stay true.
  - A subagent with one job, its own context and the fewest tools that do the job.
  - A skill as a procedure that the team already trusts, written down so an agent can follow
    it.
  - Hooks as guardrails that do not depend on the agent's judgment.
  - A tool server that gives data, not a shell.
- *Best practices,* each shown on MiniDAQ:
  - narrow scope and least privilege;
  - read-only by default;
  - deterministic tools underneath and the agent on top;
  - tested and versioned agent files;
  - evals with recorded cases;
  - review of an agent file like code;
  - no secrets or patient data in context;
  - knowing when a script is better than an agent.
- The formats are Claude Code's, as the book's example (verify: the current formats of
  subagents, skills, hooks and MCP before writing). The principles are stated so that they
  apply to other agents.

**Chapter 45, the agent workflow under the quality system.**

- *Worked example:* the whole workflow of Part XI, recorded as evidence.
  - Theme P's gate.
  - Chapter 44's tooling, with its evals as validation evidence.
  - Context and agent files under document control.
  - Permissions and guardrails.
  - Provenance and the validation argument.
  - An incident: an agent's change that passed the gate and failed in a soak. It is analyzed
    with Chapter 21's postmortem, and a CAPA improves the gate.
- *Skills:* running agent workflows, and debugging and measuring a system that agents helped
  build.

### Theme Q: the skills threaded through the existing book

Parts I to X keep their subjects, and their exercises shift toward judgment.

**One audit exercise per chapter, marked (A).**

- The reader receives a recorded agent change to the chapter's code and finds what is wrong
  with it, using that chapter's tools. Examples:
  - Chapter 3: a data race that TSan finds only under one schedule.
  - Chapter 10: a coincidence window that is off by one at the wrap.
  - Chapter 15: a risk control that does not reduce the risk it cites.
  - Chapter 28: a projector that converges to the wrong image.
- The acceptance tests the audit itself: the reader's tests or report must reject the change and
  accept the corrected one.
- 3.0.0 adds one audit exercise per Part, ten in all. No release follows to add the others
  (section 9): the ten are the audit exercises of Parts I to X. The chapters of Parts 0 and XII
  are new and each is written with its own audit exercise (Themes F and G).

**Specification first in the milestones.** Each chapter's MiniDAQ milestone starts from a
requirement and an acceptance test that the reader writes before any code, whoever writes the
code.

**A skills map (new Appendix B).**

- It maps the eight skills to the chapters, exercises and records that train them.
- It ends with a self-assessment: what a reviewer of your work should be able to see.
- The front matter's reading path gets a second route through the book, ordered by skill.

**An appendix of agent patterns (new Appendix C).**

- A catalog of the patterns in Chapter 44 and their best practices.
- For each pattern: when to use it, its least-privilege tool list, how to test it, and how to
  put it under document control.
- Templates for a subagent, a skill, a hook, a command and a tool server, each with its check.

**Chapter 37, revised.** It becomes the bridge from an assistant that suggests to an agent that
acts, and it points ahead to Part XI.

**Less rote.**

- Exercises that only ask for code an agent writes reliably, such as a boilerplate parser, are
  shortened or turned into audits.
- The fundamentals they taught stay in the text.

### Theme M: breaking changes, grouped once

Each change has a change request, an ADR, a section in the migration note
(`docs/migration-3.0.md`) and a test that the old form is refused clearly.

- **Control API 4.0.**
  - Clients can subscribe to the run's events and faults, as well as send requests.
  - `minidaq_ctl wait` stops polling.
- **Configuration schema 3.0.**
  - It describes a topology of nodes.
  - A 2.x configuration for a single PC is a one-node topology, and `tools/migrate_config.py`
    converts it.
- **List-mode format MDQ-L2** (named MDQ-P2 here until 2026-11-29; MDQ-P1 is the boards'
  word, CR-0046).
  - Each event carries its node.
  - The readers of 3.0 still read MDQ-L1.
- **Removed:** the path of `tools/migrate_config.py` that converts 1.x configurations.

### Theme N: the platform

- The compiler of Ubuntu 26.04, if its runner image is available by 3.0.0-dev.
- C++23 in full where it makes the code clearer: `std::print`, explicit object parameters and
  `std::ranges::to`.
- Modules stay out.
- A SOUP review for 3.0.
- The Mac setup follows the new platform.

### Theme O: the regulatory chapters, checked again

Chapters 13 to 17 are checked against what is in force at 3.0.0-rc:

- IEC 62304 and the state of its second edition;
- IEC 81001-5-1;
- the MDR's harmonized standards;
- FDA's cybersecurity guidance;
- FDA's guidance on computer software assurance, for the validation of AI tools in the quality
  system.

AI inside the device stays out of this edition, as Chapter 37 says. That covers
machine-learning-enabled software, predetermined change control plans and the EU AI Act. It is a
topic the final chapter names as further study; no later edition covers it (section 9).

### Theme F: Part 0, the foundations from zero (new)

Seven lettered chapters before Part I, F1 to F7, for a reader who has never used these topics.
The plan, with each chapter's sections, exercises and the MiniDAQ code it reads, is
[`ROADMAP-3.0.0-foundations.md`](ROADMAP-3.0.0-foundations.md), section 3.

- F1 C++ from the ground up; F2 modern C++, from C++11 to C++23; F3 Linux for the C++ engineer:
  the shell and the toolchain; F4 Linux systems programming; F5 concurrency from zero; F6 design
  patterns in modern C++; F7 data structures and algorithms for a DAQ, up to lock-free.
- Lettered, so the forty chapters after them keep their numbers, exercise IDs and directories.
- Each ends where a Part I chapter starts, with a "Reading MiniDAQ" section instead of a
  milestone. Part 0 changes no product code, requirement or interface.
- Each chapter has an audit exercise, marked (A), as Theme Q's are.

### Theme G: Part XII, parallel computing, GPUs and learned reconstruction (new)

Four chapters after Part XI, on the reconstruction tool, not the acquisition product
([`ROADMAP-3.0.0-foundations.md`](ROADMAP-3.0.0-foundations.md), section 4):

- 46 parallel computing on the CPU (Amdahl, roofline, OpenMP, reproducible reductions);
- 47 GPU programming from zero with CUDA;
- 48 GPU image reconstruction, with the optional projector `recon_cuda` and new SRS-REC
  requirements;
- 49 deep learning for PET from zero, in numpy, as a research tool kept outside the product.

GPU code is optional: every kernel has a CPU oracle, the CUDA target is built only when the
toolkit is found, tests that need a device are labeled `gpu` and skipped without one, and a CI
job compiles the CUDA target without a GPU. The dependencies (the CUDA toolkit, OpenMP, PyTorch as
an optional test oracle) are change request CR-0040, approved on 2026-11-25 on the condition that all three stay
optional. Each
chapter has an audit exercise, marked (A).

### Theme K: the Third Edition's format

- Two volumes (decided by the author, section 8, answer 5):
  - Volume 1, "The System and the Process", holds Part 0 and Parts I to V.
  - Volume 2, "From Data to Diagnosis", holds Parts VI to XII and Appendices A to C.
- The two-volume build comes first in 3.0.0-dev (with Theme N), because a single volume cannot
  take Parts 0 and XII (`ROADMAP-3.0.0-foundations.md`, section 6).
- Each volume has its own index.
- A cross-reference to the other volume names that volume.
- The solutions manual and the web edition stay single.
- verify: KDP's rules on a new edition and on a set of volumes, before the files are made.

## 5. Order and milestones

| Milestone | Content | Exit criterion |
|---|---|---|
| 2.1.0 | Its own roadmap | Released |
| 2.2.0 | Groundwork that breaks nothing: Theme P's gate with its known-bad library, context files under document control, extended provenance, the first agent tooling (the traceability subagent, the release-check skill, the hooks) with their static check, the simulator with several nodes, and the merge inside one process | The gate rejects every known-bad change; every agent file passes its check; release checks pass |
| 2.3.0 | Its own roadmap (`docs/ROADMAP-2.3.0.md`): illustrations and photos, the latency judged against the previous release (CR-0038), the housekeeping of 2.2.0 | Released |
| 3.0.0-dev, first | Theme N; Theme K's two-volume build and the numbering of the F chapters | Every preset green on the new compiler; Part I updated; both volumes build under 828 pages |
| 3.0.0-dev, second | Theme F: Chapters F1 to F7 | Chapter recipe complete; starters fail and solutions pass in `ctest -L unit`; Volume 1 under 828 pages |
| 3.0.0-dev, third | Theme M, with the earlier chapters updated | `docs.interfaces` passes; migration note complete |
| 3.0.0-dev, fourth | Chapters 41 to 45 (Theme L), each with its recorded agent sessions; the tool server over the run records | Chapter recipe complete; the gate's report in each chapter's record |
| 3.0.0-dev, fifth | Theme G: Chapters 46 to 49; `recon_cuda`; the compile-only CUDA job | CPU-only CI green; `gpu` tests pass on one GPU machine, recorded |
| 3.0.0-dev, sixth | Theme Q: ten audit exercises (one per Part I to X), milestones written specification first, Appendices B and C, Chapter 37 revised | Each audit exercise's acceptance rejects the bad change and accepts the fixed one |
| 3.0.0-rc | Theme O, the rest of Theme K, the review of the whole book | Each volume within 828 pages; KDP files built |
| 3.0.0 | Third Edition: internal audit and the full release checks | CI green on the release commit; tag `book-v3.0.0` |

The rhythm stays as before:

- Every release gets an independent review on an Opus model.
- That review's fixes go out in the next release.
- Breaking changes are grouped in one milestone.

## 6. Risks

| Risk | Effect | Response |
|---|---|---|
| Recorded sessions date as agents improve | The examples look old | What the book teaches is the audit, not the agent. The changes are kept for the defects they hold, and the text names the agent and version that made each one |
| A reader has no agent, or a different one | Exercises cannot be done | Every audit exercise works from the recorded session alone. Running one's own agent is optional, and the same gate judges it |
| Seeded defects are artificial | Readers learn to find planted bugs | Defects are taken from MiniDAQ's own history (80 problem reports). One session per chapter keeps defects that the agent made itself |
| The gate gives false confidence | Wrong changes pass | The gate is verified against the known-bad library. Chapter 45's incident shows what it misses. A person's review stays required (SRS-AI) |
| The book reads as one vendor's manual | No longer generic | The text and the records are vendor-neutral. Claude Code is named only as an example |
| Partitioning loses coincidences at the boundaries | Wrong counts, which is a hazard | Specified first (Chapter 41), tested against the single-node oracle, and measured |
| One machine hides network effects | The text is contradicted by real clusters | Network namespaces with delay and loss (verify: that CI's runners allow them). The text states the limits |
| Agent file formats change quickly | Chapter 44's examples break | The principles are taught first and the formats second; the static check fails CI when a format changes; Appendix C's templates are updated in minor releases |
| An agent file has more power than it needs | A subagent or hook changes what it should only read | Least privilege is checked statically; the tool server is read-only; the threat model reviews each agent file |
| Scope grows | The edition never ships | The Part XI list (five chapters), Parts 0 and XII (eleven chapters) and the ten audit exercises are fixed at the start; if 3.0.0 is late, Chapter 49 is cut first, then Chapter 48 is folded into 47 (`ROADMAP-3.0.0-foundations.md`, section 8). Nothing is deferred to a later release, since none follows (section 9): anything else is dropped, or named as further study in the final chapter |

## 7. Questions for the author

1. **Format.** Decided: two volumes (section 8, answer 5).
2. **Part XI.** Decided as recommended by the coordinator under the author's delegation, and
   built so: five chapters where the multi-PC acquisition is the worked project and the
   agentic-era skills are the subject. The alternatives were:
   - Part XI on scaling alone, with the skills only in Theme Q.
   - A separate Part on agents.
3. **Audit exercises.** Decided by the coordinator, 2026-11-24, after answer 6: one per Part,
   ten in 3.0.0; the other thirty are not written, since no 3.1.0 follows.
4. **GPU reconstruction.** Decided by the author, 2026-11-25 (section 8, answer 7): in, as Part
   XII, with every GPU path optional.
5. **Breaking changes.** Decided as recommended, and built so (CR-0044 to CR-0046): API 4.0,
   schema 3.0 and MDQ-L2, grouped in one milestone.
6. **Platform.** Decided as recommended, and built so (CR-0043): Ubuntu 26.04 and the full C++23.

No question is open. Where the author did not answer, the coordinator decided under the
author's standing delegation of 2026-11-23 ("you approve and decide").

## 8. Answers (author)

1. **New material, 2026-11-16, on a decision card:** Part XI on the acquisition at scale
   (several acquisition PCs, a node that fails, run control for a distributed system).
2. **Direction, 2026-11-16:** "See long term, plan 3.0.0" and "Think about engineer in agentic
   AI era, skills wont be the same!" This revision follows that direction:
   - The acquisition at scale stays Part XI's system work.
   - The Part's subject becomes the engineer's skills when agents write much of the code
     (sections 1 and 4).
3. **Addition, 2026-11-16:** "How to create agents and skills, nest practices..etc." This is
   read as best practices: the book teaches readers to build their own agent tooling, not only
   to use and audit agents. That is Chapter 44 (subagents, skills, hooks, commands, tool servers
   and context files, composed, tested and under document control, on MiniDAQ), Appendix C
   (patterns and templates), and the MiniDAQ agent tooling of Theme P.
4. **The tool server, 2026-11-16** (answered by the coordinator under the author's standing
   delegation of 2026-11-15): standard library only, no new dependency. Chapter 44 adds a short
   sidebar that shows the same server written with the official MCP SDK, printed and not built,
   so that readers recognize the common pattern.
5. **Format, 2026-11-16:** "3.0.0 is a two volumes book." The Third Edition is printed in two
   volumes, as in Theme K.
6. **The final version, 2026-11-24:** "3.0.0 is the final version." No release is planned after
   3.0.0. The remaining 2.x step (2.3.0) leads straight to 3.0.0-dev, and 3.0.0 closes every open
   item (section 9).
7. **More C++ from zero, and GPUs, 2026-11-25:** "I think we need more C++ content", for a
   reader who has never worked with multithreading and concurrency, C++23, Linux, design
   patterns, or advanced data structures such as lock-free queues; and "maybe a part about
   CUDA", parallel computing, GPUs for image reconstruction and deep learning. Planned as Themes F and G
   ([`ROADMAP-3.0.0-foundations.md`](ROADMAP-3.0.0-foundations.md)): Part 0 before Part I, Part
   XII after Part XI, GPU code optional (the coordinator's direction, under the author's
   delegation, that the book build and its CI pass without a GPU). This answers question 4.

## 9. 3.0.0 is the final version

The author decided on 2026-11-24 that 3.0.0 is the final version of the book and of MiniDAQ. The
long-term plan that stood here (3.1.0 with thirty more audit exercises, 3.2.0 on fleet operations,
4.0.0 on AI inside the device) is withdrawn. So:

- **The path.** 2.3.0 is the last 2.x release. Its independent review's fixes go into
  3.0.0-dev's first milestone instead of a 2.3.1 or a 2.4.0. Then the milestones of section 5,
  in order.
- **Nothing is deferred past 3.0.0.** Every item that a 2.x document sends to "3.0.0" or to "a
  later release" is done in 3.0.0 or closed with a decision recorded. The topics left out of the
  book (AI inside the device, fleet operations, GPU reconstruction, the other thirty audit
  exercises) are named as further study in the final chapter, not promised. GPU reconstruction
  is no longer among them: the author asked for it on 2026-11-25, and Part XII covers it.
- **3.0.0 closes every open item.** Its exit criterion, beside section 5's, is a project with
  nothing open:
  - no problem report open: MDQ-PR-006 closes with the control API 4.0 (Theme M); MDQ-PR-096
    closes when ACC-04 passes on a release soak, or with a decision on SRS-PERF-022 or on the
    reference machine that CR-0038's comparison supports (the question of a quieter machine,
    from `docs/ROADMAP-2.3.0.md`, is decided here);
  - no CAPA open: each evaluated at 3.0.0's internal audit, closed effective or closed with a
    decision;
  - no change request proposed or approved but not implemented;
  - no controlled document in draft;
  - every deferral of the 2.x roadmaps closed (Theme I's P3 figures, the list-mode format MDQ-L2,
    schema 3.0, Ubuntu 26.04 and the full C++23);
  - the known-anomalies list empty, or each entry closed with its rationale.
- **The deliverable** (the author, 2026-11-24: "I need a final perfect sellable book + one zip
  file for minidaq and exercices"). 3.0.0 is accepted when both are there:
  - *A book ready to sell.* Copy-edited from the first page to the last; the two volumes' print
    PDFs and covers, the EPUB, each within the store's limits (828 pages a volume, EPUBCheck
    clean, no overfull box, figures readable in gray); front matter ready for an ISBN (title and
    copyright pages, edition, a place for the ISBN of each volume and format); the store
    metadata written (title, subtitle, description, keywords, categories, the author's line).
    Obtaining the ISBNs and uploading to a store stay the author's own steps.
  - *One companion zip.* `detector-to-diagnosis-companion-3.0.0.zip`: MiniDAQ's source, the
    exercises with their starters, solutions, tests and data, the build presets and a README
    that builds and runs them from a clean Ubuntu machine. Built by CI from the release tag,
    reproducibly (the same tag gives the same bytes), with its SHA-256 in the release record,
    and checked by a job that unpacks it, builds it and runs its unit tests and the starters'
    expected failures.
- **Each step toward it.** 2.3.0 adds the illustrations and photos and keeps the page budget.
  3.0.0-dev adds, beside section 5's milestones: the companion zip and its CI job (first
  milestone, so every later build exercises it); the copy-edit of each chapter as it is revised;
  the ISBN-ready front matter and the store metadata (3.0.0-rc); and a last proofread of both
  volumes in print profile before the tag.
- **After 3.0.0.** No release is planned. Errata found by readers are recorded in
  `book/errata.json` and shown on the download page. The maintenance plan's next version, at
  3.0.0, states that support of MiniDAQ ends with it: the archive is kept, and a problem relevant
  to safety found later is recorded with the decision that no release follows (a teaching
  project has no installed devices).

The direction stays the same throughout. The reader should leave able to say what must be true,
to show that it is, and to put it on the record, whoever or whatever wrote the code.

## 10. Outcome

Written on 2026-12-03, after a review of this plan against the release candidate (`67e0753`) and
the preview PDF built at `3e32406`. Its findings are in the project files
(`3.0.0/review-plan-structure/findings.md`); the decisions below were taken the same day by the
coordinator under the author's delegation.

**Built as planned.** Themes P, L, M, N, O, F, G and K: the sixteen new chapters (F1 to F7, 41
to 49), each with four exercises of which one is an audit; the ten audits of Parts I to X;
Appendices B and C; the agent tooling and its checks; control API 4.0, configuration schema 3.0
and MDQ-L2 with the migration note; Ubuntu 26.04 and the full C++23; two printed volumes, each
with its index; the companion zip.

**Built smaller than planned.**

| | Planned | Built, in the preview PDF |
|---|---|---|
| Part 0 | about 168 pages, 24 a chapter | 77 pages, 9 to 15 a chapter |
| Part XI | about 110 pages | 58 pages |
| Part XII | about 110 pages | 57 pages |
| Appendices B and C | about 40 pages | about 10 pages |

Parts XI and XII and the appendices are accepted at their length. Part 0 was judged too thin for
a reader starting from zero, which is whom the author asked it for: Chapters F3 to F6 were
deepened after the review, from 15,600 to 24,600 words, with worked steps and printed code and
no change to an exercise. The release build gives the final page counts.

**Dropped, with the reason.**

- *Specification first in the milestones* (Theme Q). No milestone of Parts I to X was rewritten.
  The skill is trained where it is the subject (Chapters 14, 18, 33 and 41) and in the audits;
  rewriting forty milestones would have changed text that three reviews had already checked.
- *Less rote* (Theme Q). One exercise, 7.5, got a note. The other chapters reviewed had no
  exercise that only asks for code an agent writes reliably.
- *ISBN-ready front matter and store metadata* (section 9). Left out: the author decided on
  2026-11-09 not to upload the book to a store.

**Different from the plan.**

- *The agent sessions.* The plan promised sessions produced once by an agent and frozen, with
  the agent and its version named, and one per chapter that keeps the agent's own defects. The
  sessions in the repository were written for the book. Those of Parts I to X hold defects from
  MiniDAQ's problem reports; those of Parts 0, XI and XII hold the defects their chapters
  teach. The front matter, Appendix B and the Part openers now say so, and so does section 6's
  first risk, whose response ("the text names the agent and version") does not apply.
- *The GPU.* The fifth milestone's exit criterion, "`gpu` tests pass on one GPU machine,
  recorded", is not met: no GPU was available, and none is rented. The CUDA path is compiled in
  CI and tested against its CPU twin and on the SIMT emulator. Part XII's opener and Chapter 48
  state the limitation, the book prints no GPU timing, and MDQ-PR-121 is closed with the
  limitation accepted.
- *Network emulation.* Chapter 42's `tc netem` measurement was not made (the build machine's
  kernel has no netem module); the chapter says so and the fault injection is in the unit suite.
- *The ending.* What the book leaves out is named in an afterword after Chapter 49, not in "the
  final chapter" as section 9 says.

**Added after the review: Part XIII, the engineer among people.** On 2026-12-03 the author asked
whether the book covers soft skills, communication and management. It covered them only in
passing: Chapter 34 said outright that the job, as against the codebase, was left to other books;
Chapter 21 taught the mechanics of review and blameless analysis; nothing taught writing for other
disciplines, estimates, meetings, disagreement or the way toward technical lead. Part XIII adds
two chapters for an individual contributor, in the book's recipe: Chapter 50, writing and speaking
across disciplines, and Chapter 51, working in a small regulated team, with eight exercises
(Exercise 50.4 an audit, whose defects come from MDQ-PR-023, 029, 032, 087, 089 and 096), the
writing guide (`docs/writing-guide.md`) and the code review checklist's version 5. No product
code, requirement, risk control, interface or format changes, so no change request is needed;
the checklist's new version is approved with the release like the other drafts. Appendix B gains a
ninth skill, and the afterword names Part XIII. Decided by the coordinator under the author's
delegation; the release build gives the page count (Volume 2 had room: about 410 pages).

**Still to be shown by the release itself.** Section 9's "nothing open" (MDQ-PR-096 on the
release soak, the CAPAs, the documents in draft) is judged in the release record of 3.0.0, not
here.
