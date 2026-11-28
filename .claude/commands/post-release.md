---
description: Sets the next development version after a release in every place that carries it, and reports what a person still has to do. Use it once a release is tagged.
argument-hint: [X.Y.Z-dev]
allowed-tools: Read Bash(python3 tools/post_release.py *) Bash(git status *) Bash(git diff *)
disable-model-invocation: true
version: 1
owner: software lead
---

Start the next development version after a release.

1. **Bump.** Run

   ```sh
   python3 tools/post_release.py . $ARGUMENTS
   ```

   With no argument the tool takes the next patch version of the newest release record in
   `docs/regulatory/releases/`; a new minor version is given as `X.Y.Z-dev`.
2. **Check.** Run `python3 tools/post_release.py . --check` and `git diff --stat`: the version
   changes in `VERSION`, the two Python packages and `CHANGELOG.md`, and nowhere else.
3. **Hand over.** Report the version and the tool's own notes, among them a SOUP review it
   cannot write for a new minor version (SOUP list, `docs/regulatory/soup-list.md`). Do not
   commit, tag or push: a person reviews the diff and commits it.

## Document history

| Version | Change |
|---|---|
| 1 | First version (roadmap 3.0.0, Theme P). |
