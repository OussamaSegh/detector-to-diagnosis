# 0050. Validate the agent workflow as a process; the model is an untrusted author

Date: 2026-11-28
Status: Accepted

## Context

A coding agent changes MiniDAQ's code, tests and records. The model changes between sessions and
its output differs from run to run, so it cannot be validated as a tool with a fixed behavior.
The FDA's computer software assurance guidance (revised 2026-02-03) and ISO/TR 80002-2:2017 ask
for a risk-based validation of the software used in the quality system, in proportion to the
risk of its intended use (CR-0041).

## Options

1. **Validate the model**: test it on fixed prompts. Its version and its output change; the result
   says little about the next session.
2. **No validation**: treat the agent as an editor, like any other.
3. **Validate the workflow**: the model is an untrusted author; what is validated is that the
   project's own checks, the gate and the review find a wrong change whoever wrote it, with
   evidence from the gate's known-bad library.

## Decision

Option 3, recorded in `docs/regulatory/verification/agent-workflow-validation.md`: intended use,
a risk-based decision per function, the assurance activities and the record, with the gate matrix
of Chapter 45 (TL-69) as evidence.

## Consequences

### Positive

- The validation holds when the model changes, because it does not depend on the model.
- A gap the gate does not cover is a missing known-bad case, which can be added and tested
  (CR-0042 adds the weakened test).

### Negative

- The validation is only as good as the known-bad library; a kind of error it lacks is not
  covered.
- An agent's account of its work is not evidence: the reviewer reads the gate's report and the
  session's commands, which costs review time.
