# CR-0042: Gate checks for weakened tests and a commit base

| Field | Value |
|---|---|
| Status | implemented |
| Requested | 2026-11-28, by the software lead |
| Source | improvement: the corrective actions of Chapter 45's teaching CAPA; problem report MDQ-PR-111 |
| Decision | approved, 2026-11-28, by the coordinator under the software lead's standing delegation (2026-11-23) |
| Commits | b690d11, merged in 506b08e |

## Description

Chapter 45 constructs an incident in which an agent weakens a memory test until its change
passes, and a CAPA whose corrective actions are worth making real:

1. A gate check `weakened`: the agent gate reports, for a person to review, every change that
   removes an assertion from a test without adding one, or raises a limit in a test's assertion.
   Its known-bad case `13-weakened-memory-test` is the patch of Exercise 45.4, adapted to the
   real sink.
2. The commit policy refuses an assisted commit whose `Gate:` trailer does not name a commit as
   its base (today 9 of the 14 trailers in the history name `origin/main`, a branch name).
3. The change control checklist: for an agent's change, the reviewer reads the session's commands
   and exit status against its claims.

## Reason

The gate passes a change that weakens a test, and a trailer that names a branch does not say
which commit the gate compared against, so the record cannot be checked later. Both are gaps of
the gate's validation argument (CR-0041, ADR 0044).

## Impact analysis

### Requirements

Added, item `tools`, method T: SRS-AI-018, the agent gate reports, for a person to review, every change that removes an
assertion from a test without adding one or raises a limit in a test's assertion; SRS-AI-019, the commit
policy refuses an assisted commit whose `Gate:` trailer does not name a commit as its base. SRS-AI-010 is changed: the trailer stays optional, but when present on an assisted
commit its base is a commit. SRS-AI-005 and SRS-AI-006 are verified again with the known-bad
library.

### Software items and safety class

Development tools only (class "tools"). No product item changes.

### Risk

No hazard of the product changes. The check can only refuse, and a person decides; a false alarm
costs a review.

### SOUP

None.

### Interfaces and data formats

`tools/commit_policy.json` gains the rule; commits before the change are not judged by it (the
policy's start commit).

### Documents

SRS, the gate's known-bad library and its README, the commit policy, the change control checklist
(`docs/regulatory/changes/README.md`, new version), Chapter 45's CAPA text (it names this change).

### Regulatory

No change to the intended use or to a safety-relevant function.

## Verification

`tools.agent_gate` with the known-bad case 13; `tools.commits` with a trailer that names a branch
and one that names a commit; the gate on the whole known-bad library; `ctest -L unit`.

The tests that verify it include `Weakened.test_a_raised_limit_or_a_lost_assertion_is_for_a_person`
and `Rules.test_an_assisted_commit_names_the_commit_its_gate_judged_against`.

## Decision

Approved on 2026-11-28 by the coordinator, under the software lead's standing delegation of
2026-11-23 ("I am the customer, you are the planner and builder, you approve and decide"): the
change is to development tools only, adds no SOUP and changes no item of the product.
