# Git and the workflow of a regulated team {#ch36}

::: box-why
A regulated team's history is a record. Change requests name commits, release records name the
commit they were built from, and an auditor may ask for any of them years later. All of it points
into Git, and Git does not care what a commit means. This chapter checks MiniDAQ's history against a
policy, and finds that a line written in 191 commits as the record of review was never read by Git
at all.
:::

**A day in the life.** An auditor picks the coincidence window of release 2.3. Its change request
names two commits. The first is gone: its branch was rebased before the merge. The second is a web
squash merge, "Sorter fixes (#212)", under the personal address of an engineer who left two years
ago, and the review discussion was on a service the company has since left. The team can show the
code is right by testing it, but not, from its own records, that it was reviewed.

**Before you start.** Chapter 16 (change control), Chapter 20 (CI and the release procedure),
Chapter 21 (code review and bisecting) and Chapter 34 (reading a codebase through its history).
Daily use of Git. Reading: about 3 hours. Exercises: 7
hours. Milestone: 2 hours. If time is short, do Exercise 36.3.

## What a commit is

Git stores four kinds of objects, each named by the hash of its content:

- A **blob** is a file's content, without its name.
- A **tree** is a directory: for each entry, a mode, a name and the name of a blob or a tree.
- A **commit** is a tree (the whole snapshot), the names of its parents, an author and a committer
  with times and time zones, and a message.
- A **tag** object names another object, usually a commit, with its own message and tagger.

A branch is only a file holding a commit's name, and it moves.

An object's name is the SHA-1 of a short header (its type, a space, its size in bytes and a zero
byte) followed by its content. You can compute it yourself:

```python
import hashlib
data = open("VERSION", "rb").read()
print(hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest())  # = git hash-object VERSION
```

Changing one bit of MiniDAQ's `VERSION` file changes all 20 bytes of its name
(`measurements/ch36/`). A tree holds its entries' names, and a commit its tree's and parents', so a
commit's name stands for every byte of its snapshot and every earlier commit. Exercise 36.2 builds
these names by hand; the order of a tree's entries and a directory's mode `40000` are the usual
traps.

So a release record that names a commit is a strong record: anyone can check out exactly the
release's files, and a rewrite shows because the name no longer resolves. MiniDAQ's release records
give full names; its change requests give at least seven characters, which `docs.changes` resolves.

A name proves *which content*, and no more: not who (the author field is whatever the maker's
configuration said), not when (the maker's clock), not that anything was reviewed.

SHA-1 is no longer collision resistant: in 2017 a team from CWI Amsterdam and Google published two
PDF files with the same SHA-1. Since version 2.13 Git uses a hardened SHA-1 that detects such
collisions, and it can create SHA-256 repositories (`git init --object-format=sha256`), though
hosting support has lagged. Names protect against accidents; against an adversary you need
signatures.

Figure [](#fig-ch36-objects) draws the objects behind one commit.

```{.figure #fig-ch36-objects src="book/figures/tikz/ch36/objects.tex" caption="What a commit is. A commit names a tree and its parent; trees name trees and blobs; every name is a hash of the content, so one changed bit renames everything above it." alt="A commit box, 34cf130 with author and message, points to its parent commit and that one to its parent. The commit also points to the root tree, which holds a docs tree and the blobs VERSION, c70836ca5cf3, and README.md; the docs tree holds sdp.md. A note gives the hash of the VERSION blob and says one changed bit changes all 20 bytes of its name, and the names of the tree and commit above it." width="90%"}
```

## The history as a record

ISO 13485 asks for retrievable records with identifiable changes, and IEC 62304 clause 8 for
configuration management. Git does the mechanical work but cannot decide what the history should
prove. For MiniDAQ that is in four places:

- **Change requests** (Chapter 16) list, in their field `Commits`, the commits that implemented
  them. `tools/check_changes.py` checks that those commits exist.
- **Release records** (Chapter 20) name the commit the release was built from, and the annotated tag
  `book-v0.8.0` names the same one. Every chapter and release tag in MiniDAQ's repository is an
  annotated tag (43 of 43 when measured), with its own message and tagger; a lightweight tag is
  only a name.
- **The review record.** Every change is reviewed against the change control checklist, and every
  commit message has carried the line `Review: change control checklist, items 1 to 6.` as the
  record (items 1 to 7 since the checklist gained an item for agent changes in Chapter 45).
- **Problem reports** (`docs/regulatory/problem-reports.json`) name the commits that fixed them.

One rule matters most: **a published history is not rewritten.** A rebase, an amend or a filter
makes new commits with new names, and every record that named the old ones names nothing.

MiniDAQ's history was rewritten once, early, to remove personal data, and 188 cited commit names
had to be remapped by script, reviewed, and checked from a fresh clone. A rewrite is sometimes
necessary, for a secret committed by mistake; then it is a change with a request, an impact
analysis of every record that names a commit, and a decision. Otherwise `git revert` corrects a
published commit with another commit that names it, and both records stay.

## Branches and the shape of the work

A branching model says where finished work goes and where fixes for released versions go.

**Trunk-based development** has one main branch, always releasable, and short-lived branches merged
within a day or two. The longer a branch lives, the less its review covered what the merged code
does.

**Release branches** carry fixes: once 2.3 is at sites, someone will need 2.3.1 with one fix and
nothing else.

1. Make the fix on the main branch first, through the normal review.
2. Create `release/2.3` from the release's tag, if it does not exist.
3. Bring the fix over with `git cherry-pick -x`. The `-x` adds `(cherry picked from commit ...)` to
   the message, the trace from copy to original.

The release branch gets its own CI, release checks and record. A fix that cannot go on main first
is a separate change with its own review. **Git flow**, with develop, feature, release and hotfix branches, suits scheduled releases.
Whichever you use, write it in the development plan and check the history against it.

MiniDAQ has one main branch and no maintained release. Each Part's review (Chapter 37) was merged
with `git merge --no-ff`, so a merge commit marks where it entered. The measurement counts 260
commits, 6 merges, and 249 commits on `main`'s first-parent line, the states `main` was actually in.
If every first-parent commit passed CI, `git bisect --first-parent` (Chapter 21) never lands in
someone's unfinished branch.

## Merging, rebasing and squashing

Three ways bring a reviewed branch into the main branch, and each leaves a different record:

- **A merge commit** keeps every commit of the branch with its name and adds a commit with two
  parents. Every name a change request cites stays valid; the history is less tidy.
- **A rebase** replays the branch's commits on top of the main branch as new commits with new names.
  The history is a line. Any name cited before the rebase, in a change request, a CI log or a
  reviewer's comment, is gone.
- **A squash** makes one new commit with the combined change and discards the branch's commits. The
  history is short, and what each commit said about itself is reduced to one message.

None is wrong in itself; choosing one after records name the commits it will discard is. A team
that rebases or squashes cites commits after the merge. MiniDAQ merges, and writes the field
`Commits` when a change request is implemented.

Figure [](#fig-ch36-integrate) puts the three side by side.

```{.figure #fig-ch36-integrate src="book/figures/tikz/ch36/integrate.tex" caption="Three ways to bring a branch to main. A merge keeps the branch's commits and their names; a rebase rewrites them; a squash folds them into one." alt="Three panels, each with main and a branch of two commits a and b. Merge: a merge commit M with two parents, and a and b keep their names. Rebase: new commits a prime and b prime on top of main, so every cited name of a and b is gone. Squash: a single commit ab on main whose one message merges what a and b said." width="100%"}
```

Whichever way you integrate, Git combines changes file by file with a **three-way merge**. It finds
the merge base, the last commit both sides share, and compares it with each side:

- where only one side changed a region, it takes that side;
- where both made the same change, it takes it once;
- where both changed the same region differently, it stops and writes a **conflict**, both versions
  between markers, for a person to resolve.

Exercise 36.3 writes that merge for lines. Its starter compares lines at the same index, which
fails silently the moment one side inserts a line; the solution diffs the base against each side to
find the lines both kept.

Two cases surprise people. Changes to two **adjacent** lines conflict. And a **clean** merge is not
a correct program: one side changes a time from microseconds to nanoseconds, the other adds a
comparison with a constant in microseconds, and the result compiles and is wrong.

So CI runs on the merged result, which GitHub builds for a pull request, and a long-lived branch,
or one whose merge needed conflicts resolved, gets its merged result reviewed. Resolving a conflict
is writing code.

## Messages that people and tools can read

A commit message has two readers: a person in `git log`, who wants what changed and why, and a tool, which wants
the change request and the reviewer. One form serves both (an invented example):

```
Sorter: drop a pair whose second single is late (MDQ-PR-nnn)

The coincidence sorter kept a pair when its second single arrived after
the window had closed, because the comparison used the first single's
time. A late single now ends the pair; SorterProperties.LateSingle shows
the old behavior failing.

Review: change control checklist, items 1 to 6.
Reviewed-by: J. Reviewer <reviewer@example.org>
```

- The **subject** says what, in at most 72 characters (50 is a common target).
- The **body**, after a blank line, says why, wrapped at 72: the defect, the approach, the test.
- The last paragraph holds **trailers**: `Key: value` lines.

Git has one precise rule for trailers, used by `git interpret-trailers` and
`git log --format=%(trailers)`. The trailer block is the message's last paragraph, never the
subject. It counts if every line is a trailer or a continuation, or if it holds a line Git generates
(`Signed-off-by:` or `(cherry picked from commit ...)`) and at least a quarter of its lines are
trailers. MiniDAQ's check implements the rule and tests it against Git's own parser:

```{.python include="tools/check_commits.py" snippet="trailers"}
```

That rule produced the finding that started this chapter's tool. The procedure asked for the line
`Review: change control checklist, items 1 to 6.` in every commit, and the commits wrote it like
this:

```
Review: change control checklist, items 1 to 6.

Co-Authored-By: ...
```

The blank line makes the review line its own paragraph. The measurement found it in 191 of the 260
commits, and Git parses it as a trailer in none: `git log --format='%(trailers:key=Review)'` prints
nothing. People read the line and saw a record; a CI job counting reviewed commits would have found
zero. From Chapter 36 on, MiniDAQ's commits end with one paragraph:

```
Review: change control checklist, items 1 to 6.
Co-Authored-By: ...
```

Exercise 36.1's starter takes any `Key: value` line, so it finds a "trailer" in `Fix: the sorter`
or in a URL. The URL also shows that an oracle has a version: git 2.43 takes `https` for a key, and
git 2.56, on CI's runners, does not. CI failed on exactly this line before the tests knew it.

Figure [](#fig-ch36-message) labels the three parts on one of the project's own messages.

```{.figure #fig-ch36-message src="book/figures/tikz/ch36/message.tex" caption="The parts of a commit message: a subject that says what, a body that says why, and a block of trailers that tools read." alt="A sample commit message divided into three braced parts: the subject line, labelled what, at most 72 characters; the body, labelled why and what changed, wrapped at 72; and the trailers at the end, labelled read by tools, holding the review line and the co-author." width="85%"}
```

## A policy the history is checked against

A rule nobody checks drifts, and all of MiniDAQ's commit conventions were unchecked. Chapter 36
writes them down as a **commit policy**, `tools/commit_policy.json`, with six rules, checked over a
range of commits by `tools/check_commits.py` (TL-46):

```{.python include="tools/check_commits.py" snippet="rules"}
```

- **identity:** no-reply or placeholder addresses only, since an address in a public commit is
  published forever. The report does not repeat the address it found.
- **subject** and **layout:** the form above, and no `fixup!`, `squash!` or work-in-progress commit
  on the main branch.
- **review:** a `Review:` trailer that Git parses.
- **reference:** the trace to a change request or problem report (next section).
- **merge:** a merge has two parents and a subject that says what it merges.

Two rules came later in the same policy: **assisted**, an assisted commit names its assistant
(Chapter 37), and **gate**, an assisted commit's `Gate:` trailer names the commit the agent gate
judged against (Chapter 45).

The first decision is **where the policy begins.** Over the whole history, commits breaking each
rule number: identity 3, subject 91, layout 151, review 254, reference 3 (`measurements/ch36/`).
Almost all of it is the old convention, which only a rewrite could fix, and a gate that always
fails gets ignored. So the policy has a field `since`, and the check covers `since..HEAD` (ADR
0031). Later exceptions are explicit: the list `accepted` names a commit, the one rule it may break
and the reason.

The second decision is **where the check runs.** A commit-msg hook, `tools/hooks/commit-msg`,
installed with Chapter 32's pre-commit hook, checks the message and the identities Git will record
(`git var GIT_AUTHOR_IDENT`) when a mistake is cheapest to fix. But `--no-verify` skips it and a web
merge never runs it, so CI is the gate, with the whole history fetched (`fetch-depth: 0`).

For a pull request, the CI step checks up to the branch's own head
(`github.event.pull_request.head.sha`), not GitHub's merge made for the run. A shallow clone lacks
the policy's first commit, so the check exits with status 2 instead of passing on an empty range.
It takes about a second over all 260 commits.

Figure [](#fig-ch36-policy) shows what the check found when it was first run on this repository.

```{.figure #fig-ch36-policy src="book/figures/plots/ch36/policy.py" caption="The project's own history checked against the commit policy, before any accepted exception. The review rule fails almost everywhere because the review line was not in the trailer block; the identity, reference and merge rules almost never fail." alt="A grouped bar chart of the percentage of commits breaking each rule, for the whole history of 260 commits and since CR-0001 with 194. Identity 3 and 3, subject 91 and 75, layout 151 and 130, review 254 and 188, reference 3 and 0, merge 0 and 0." width="90%" inputs="measurements/ch36/history.txt"}
```

## What is under control

The rule **reference** is the trace from the history to change control. A commit that changes
something under change control names the change request or problem report it implements
(`CR-0022`, `MDQ-PR-059`), and that record exists in the repository.

The rule's first version put files under control. Over the 194 commits since the first change
request, it fired on eleven, and not one changed a requirement, a hazard or a class: they updated
evidence (a service unit's measured exposure from 1.8 to 1.7), reworded a plan, or bumped a version line. A rule
that fires on these gets satisfied with request numbers that mean nothing.

So the unit of control is what Chapter 16's procedure controls: a requirement's text, item or
methods, the hazards and risk controls, the items and their classes. For the SRS, the check parses
the file before and after with the trace matrix's parser and compares requirements, not lines:

```{.python include="tools/check_commits.py" snippet="controlled"}
```

With that unit, the rule fires on no commit since the first change request, and on three before
it. The SOUP list and threat model are left out, since they change at every periodic review. A team
whose procedure differs changes the policy, not the tool.

The trace works in **either direction**: a commit names an existing request, or a request's field
`Commits` lists the commit. The check does not prove the trace true; a commit can name `CR-0022` and
do something else. That is what the review is for.

## Identity, signatures and who may push

The rule **identity** found three web merges authored under the account's personal address, which no
hook could see. The owner left them in the history; MiniDAQ's pull requests are merged locally since,
and the policy now fails such a merge in CI.

The author field is text that any script or assistant can set. To make authorship more than a
claim, sign the commit: Git signs with GPG, X.509 or, since version 2.34, SSH keys
(`gpg.format = ssh`, `user.signingkey`, `commit.gpgSign = true`), and `git verify-commit` checks a
signature against trusted keys (`gpg.ssh.allowedSignersFile`). A signature proves someone holding
the key made the commit, not that they reviewed it, and is worth as much as the team's key
management.

The hosting service adds controls a repository alone cannot have:

- **protected branches**, on which nobody pushes directly;
- **required reviews** before a merge, with approvals dismissed when new commits arrive;
- **required status checks**, CI green on the merged result;
- **code owners** who must approve changes to their paths (the requirements, the risk file, the
  sorter);
- a rule that commits on the branch be signed.

They are settings outside the repository's change control, so a team records them in its
development plan and checks them at each release (assumption: confirm with team which of them your
repository uses, and who can change them).

MiniDAQ, with one maintainer, uses none of them, and its threat model's gap "The build runs the
repository's code" (version 11) says so. A scanner's repository is part of its supply chain, and
IEC 81001-5-1 asks for the development environment's security to be managed; these settings are
where that starts.

Figure [](#fig-ch36-identity) puts the three layers in order.

```{.figure #fig-ch36-identity src="book/figures/tikz/ch36/identity.tex" caption="Who made a commit, in three layers. The name in it is a claim; a signature binds it to a key; the server's rules decide what reaches main." alt="Four boxes in a row joined by arrows: author and committer, whatever user.name and user.email say, noted as a claim, not a proof; a signature by SSH or GPG that binds the commit to a key, verified against the person's registered key; the server's push rules, protected main and required review and CI, the control that actually holds; and main, the record, where no-reply addresses keep emails private." width="100%"}
```

## Review in the workflow

Chapter 21 teaches how to review a change. A **pull request** is a good place to review and a poor
place to keep the record: the discussion lives in the hosting service's database, and is gone when
the team changes services. So the review's outcome goes where the history goes:

- The review trailer in each commit says the checklist was applied.
- The change request records the decision and lists the commits.
- A finding the change does not fix becomes a numbered problem report.
- A merge commit says what it merged (`Merge the Part VIII review (PR #6, branch ...)`), so the pull
  request can still be found.
- A pull request template (`.github/pull_request_template.md` on GitHub) asks for the change
  request, the items and classes touched, and the checklist, while the author still knows.

Each Part's independent review found defects the author's checks had passed, such as an acceptance
rule that matched a commit by a single character. Each became a problem report and a commit that
names it, in the repository. Records: MDQ-PR-059, MDQ-PR-060. Chapter 51 covers giving and
receiving a review as colleagues.

## Releases from the history

Chapter 20 teaches the release procedure, ending in an annotated tag such as `book-v0.8.0`. Three
details make the tag trustworthy:

- **It is made after CI is green, and never moved.** `git fetch` does not update a tag a clone
  already has unless forced.
- **It is a reviewed change.** A workflow (`.github/workflows/tags.yml`) creates MiniDAQ's tags from
  a list in the repository (`.github/tags.txt`), so adding a tag is a commit.
- **It can be checked against the record.** `git rev-parse book-v0.8.0^{commit}` must print the name
  the release record gives.

`git describe --match 'book-v*' 34cf130` prints `book-v0.8.0-7-g34cf130`, 7 commits after the tag.
MiniDAQ takes its version from `VERSION` instead, so a build from a source archive still knows it.

Figure [](#fig-ch36-releases) draws the releases from the CHANGELOG itself.

```{.figure #fig-ch36-releases src="book/figures/plots/ch36/releases.py" caption="The project's releases, read from its CHANGELOG: when each was made and how long its entry is. Releases came fast and their entries shrank as the work moved from building to fixing." alt="A stem plot with release dates on the horizontal axis from 24 October and the number of non-blank lines in each CHANGELOG entry on the vertical axis. 0.1.0 has 105 lines, 0.2.0 113, 0.3.0 127, 0.4.0 152, then 0.5.0 79, 0.6.0 82, 0.7.0 62, 0.8.0 65, 0.9.0 58 and 1.0.0 34, with the major release in the Part color." width="90%" inputs="CHANGELOG.md"}
```

::: box-mistakes
- **`git push --force` to "fix" a pushed commit.** Others may have fetched it, and records may
  cite it; revert instead.
- **A commit that mixes a refactor with a fix.** The review and a later bisection both lose the
  fix in the noise; make two commits.
:::

## What this leaves out

Git LFS, submodules, monorepositories, Gerrit and Sigstore are left out, and so is the FDA's
21 CFR Part 11 on electronic records (assumption: confirm with team which records your quality
system treats as electronic records). *Pro Git* covers the Git side.

::: box-regulated
- **Configuration management.** IEC 62304 clause 8: the repository identifies every configuration
  item and its version, the history records every change, and each release names a commit. The
  development plan says which branches exist, how they are integrated and who may create release
  tags.
- **Change control.** Clause 8.2 and ISO 13485 clause 7.3.9: a change to what the procedure
  controls traces to its request or problem report. The check verifies that the trace exists; the
  review verifies that it is right.
- **Records.** ISO 13485 clause 4.2.5: the history is a record, so it is not rewritten without a
  change request, and the review outcome lives in the repository, not only on the hosting service.
- **Tools.** The commit policy check is TL-46, class T2 (a defect lets a commit through without its
  record), with its validation in `tools/test_check_commits.py`.
- **Security.** The repository is part of the supply chain (IEC 81001-5-1); identity, signatures,
  protected branches and required checks are recorded in the threat model, version 11.
- **Records of this chapter.** CR-0023, ADR 0031, SRS version 25 (SRS-GIT-001 to SRS-GIT-007),
  TL-46, the threat model version 11, `tools/commit_policy.json`, `measurements/ch36/`.
:::

::: box-askteam
1. What is our branching model, and where is it written? Which released versions do we maintain,
   and how does a fix reach them?
2. Do we merge, rebase or squash pull requests, and do our change requests cite commits from
   before or after that step?
3. Where does the record of a review live: in the repository, in the hosting service, in the
   quality system? What happens to it if we change services?
4. Which branches are protected, which checks and approvals are required, and who can change those
   settings? Are they checked at each release?
5. Do we sign commits or tags? Who manages the keys, and how are they revoked?
6. Has our history ever been rewritten? How did we update the records that cited it?
7. Who may create a release tag, and what checks the tag against the release record?
8. Which of our records count as electronic records for our markets?
:::

## Exercises {.unnumbered}

**Exercise 36.1 (E): The trailers git sees.** *Goal:* find the trailers of a commit message as Git
does, and the values of one key without regard to case. *Time:* 1 hour. The starter, the acceptance
tests and the hints are in `exercises/ch36/e1_trailers/`.

**Exercise 36.2 (M): The name of an object.** *Goal:* compute the names of a blob, a tree and a
commit, and of a directory on disk. *Time:* 2 hours. The starter, the acceptance tests and the hints
are in `exercises/ch36/e2_object_names/`.

**Exercise 36.3 (H): A merge that knows when to stop.** *Goal:* merge two versions of a file with
their common base, with conflicts written as Git writes them. *Time:* 3 hours. The starter, the
acceptance tests and the hints are in `exercises/ch36/e3_merge3/`.

**Exercise 36.4 (M): A bisection that knows what an untestable commit leaves open.** *Goal:* bisect
a first-parent history with a test that can answer "skip", and name the first bad commit only when
the tests pin it down. *Time:* 1 hour. The starter, the acceptance tests and the hints are in
`exercises/ch36/e4_bisect/`.

**Exercise 36.5 (A): Audit an agent's push guard.** *Goal:* an agent wrote the guard that stops
another agent from rewriting published history, refusing a `git push` that forces, deletes or
reaches a branch the session does not own; its eight tests pass, and it says the guard covers every
form. Check that against git's own syntax. *Time:* 45 minutes. The starter, the acceptance tests and
the hints are in `exercises/ch36/audit-push-guard/`.

## MiniDAQ milestone: a history that can be checked {.unnumbered}

::: box-milestone
**Goal.** Every commit from now on carries a review trailer Git parses, a no-reply identity and a
trace to a change request when it changes a requirement, a hazard or an item, and CI fails a commit
that does not. **Start:** tag `ch35`. **End:** tag `ch36`.
:::

1. Write change request CR-0023 and ADR 0031; add SRS-GIT-001 to SRS-GIT-007 (SRS version 25) and
   TL-46; review the threat model (version 11).
2. Add `tools/commit_policy.json` with `since` at the last commit before it,
   `tools/check_commits.py`, the commit-msg hook and the test `tools.commits`; add the step to CI's
   job document-control.
3. Measure the history (`measurements/ch36/`), and move the review line into the trailer block in
   your own commits.
4. Add Exercises 36.1 to 36.4.

**Definition of done.** `tools.commits` passes, including the check of the repository from the
policy's first commit; CI's step passes on `main`; `docs.trace`, `docs.tools` and `docs.baseline`
(the seven requirements named by CR-0023) pass; every starter of the chapter fails. Tag `ch36`.

## Summary {.unnumbered}

- A commit's name proves which content, not who, when, or whether anyone reviewed it; records
  point into the history, so a published history is not rewritten.
- Choose merge, rebase or squash before anyone cites a commit; CI runs on the merged result.
- Trailers are the last paragraph by Git's rule; ask Git what it parses.
- The commit policy starts at a named commit, runs in a hook and in CI, and controls what the
  procedure controls, not files.
- An author is a claim; signatures and protected branches make it more, and the review's outcome
  is recorded in the repository.

## Further reading {.unnumbered}

- S. Chacon and B. Straub, *Pro Git*, 2nd edition, Apress, 2014, <https://git-scm.com/book>:
  chapter 10 on Git's internals (objects, trees, commits), chapter 5 on workflows.
- The Git documentation, <https://git-scm.com/docs>: `git-interpret-trailers`, `git-merge-file`,
  `git-cherry-pick`, `git-verify-commit`, `gitformat-signature`, and the hash function transition
  plan.
- M. Stevens, E. Bursztein, P. Karpman, A. Albertini and Y. Markov, "The first collision for full
  SHA-1", CRYPTO 2017.
- T. Pope, "A Note About Git Commit Messages", 2008, on the short subject and the wrapped body.
