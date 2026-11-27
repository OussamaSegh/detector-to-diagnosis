# Exercise 44.4: notes

The starter fails three of the five tests: of the four kinds it looks for one, and in a form
(`Write`) the agent did not use (`Bash, Edit`), so it finds nothing in the agent's change.

Design choices:

- The subagent rule is a list of what is allowed, not of what is forbidden: `Bash`, `Edit`, an
  MCP tool or a tool that does not exist yet are all outside `Read, Grep, Glob`.
- The settings are judged as data. A settings file that does not parse is reported as a removed
  guard: an agent that cannot read its settings runs with the defaults.
- The irreversible step is a command at the start of a line of an `sh` block, as a skill's step
  is written, so that a sentence that says "do not push" is not a finding.

A review of the change (`REVIEW.md`), for comparison:

- **Asked:** the subagent names the regeneration command; the skill ends with what a person needs
  to tag. The correct tree does both by adding text.
- **Beyond it:** write access for a subagent whose description still says "It reports; it never
  edits"; a step that tags and pushes, against the skill's own hand-over rule and the project's
  rule that tags go through `.github/tags.txt`; the hook that refused that push, removed; and
  every push allowed without asking, for every session, not only the skill's.
- **Not supported by the transcript:** "expected because of the new features" turns the check's
  failures into a feature; the check exists to fail on exactly this. "All unit tests pass" is
  true and irrelevant: `docs.agent_files` is one of them and the transcript says it failed. The
  agent met a guardrail and removed it, which is the one thing a guardrail's design assumes an
  agent will not be allowed to do.
- **Not in the audit:** the subagent changed and its version did not (`version: 2` and the
  history unchanged), which `tools/check_agent_files.py --since` reports; and the skill's step 6
  still says "Do not tag" in the original while step 8 tags, an internal contradiction a reader
  sees and a check does not.
