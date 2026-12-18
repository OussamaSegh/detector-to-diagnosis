# Git and the workflow of a regulated team {#ch36}

::: box-why
A regulated team keeps its history as a record. The change request names the commits that
implemented it, the release record names the commit it was built from, and the review record says
who looked at a change against which checklist. An auditor may ask for any of them years later. In
most teams all of it lives in Git, or points into it, and Git does not care what a commit means.
This chapter treats the history as a record and checks MiniDAQ's own against a policy. It finds that
a line written in 191 commits as the record of review was never read by Git at all.
:::

**A day in the life.** An auditor picks a requirement at random: the coincidence window of release
2.3. Its change request names two commits. The first is not in the repository: its branch was
rebased before the merge. The second is a squash merge made on the hosting service's web page,
"Sorter fixes (#212)", authored under the personal address of an engineer who left two years ago.
The review discussion was on a service the company has since left. The team can show the code is
right by testing it. It cannot show, from its own records, that the change was reviewed.

**Before you start.** Chapter 16 (change control and the design and development file), Chapter 20
(CI as evidence), Chapter 21 (code review and bisecting) and Chapter 34 (reading a codebase through
its history). Daily use of Git: commit, branch, merge, push. Reading: about 3 hours. Exercises: 7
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

The chapter's measurement does that for MiniDAQ's `VERSION` file and gets the name
`git hash-object` prints. Changing one bit of the file changes all 20 bytes of the name
(`measurements/ch36/`). A tree holds the names of its entries, and a commit the names of its tree
and parents. So a commit's name stands for every byte of its snapshot and, through its parents, for
every earlier commit. Change one byte anywhere in the past and every later commit gets another name.

Exercise 36.2 builds these names by hand and checks them against `git hash-object`, `git mktree`
and `git commit-tree`. Small details break an implementation: the order of a tree's entries, a
directory's mode written as `40000`, the binary form of the names.

So a release record that names a commit is a strong record. Anyone with the repository can check
out that commit and get exactly the release's files. Anyone can tell when a history was rewritten,
because the name no longer resolves, or resolves to something else. MiniDAQ's release records name
a full commit name. Its change requests name abbreviated ones, at least seven characters, which
`docs.changes` resolves in the repository.

A name proves *which content*, and no more. It does not prove who wrote the commit: the author and
committer fields hold whatever the maker's configuration said. It does not prove when: the times
come from the maker's clock. It does not prove that anything was reviewed or tested.

SHA-1 is also no longer collision resistant: in 2017 a team from CWI Amsterdam and Google published
two different PDF files with the same SHA-1. Since version 2.13 Git uses a hardened SHA-1 that
detects such constructed collisions. It can also create SHA-256 repositories
(`git init --object-format=sha256`), but hosting services' support has lagged, so check yours. The
names protect against accidents; against an adversary you need signatures, later in this chapter.

Figure [](#fig-ch36-objects) draws the objects behind one commit.

```{.figure #fig-ch36-objects src="book/figures/tikz/ch36/objects.tex" caption="What a commit is. A commit names a tree and its parent; trees name trees and blobs; every name is a hash of the content, so one changed bit renames everything above it." alt="A commit box, 34cf130 with author and message, points to its parent commit and that one to its parent. The commit also points to the root tree, which holds a docs tree and the blobs VERSION, c70836ca5cf3, and README.md; the docs tree holds sdp.md. A note gives the hash of the VERSION blob and says one changed bit changes all 20 bytes of its name, and the names of the tree and commit above it." width="90%"}
```

## The history as a record

ISO 13485 asks for records that stay legible, identifiable and retrievable, with identifiable
changes. IEC 62304 clause 8 asks for configuration management: identify each configuration item and
its version, control changes to them, and keep a history that shows what went into each release.
Git does most of the mechanical work. It cannot decide what the history should prove. For MiniDAQ
the answer is in four places:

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

One rule matters more than the others: **a published history is not rewritten.** Every name above
points into it. A rebase, an amended commit or a filter of the whole history makes new commits with
new names. Every change request, release record and tag that named the old ones now names nothing.

MiniDAQ's history was rewritten once, early, to remove personal data. The same operation had to
remap 188 commit names cited in its documents, with a script, a review, and a check from a fresh
clone that every cited name resolved. That is what a rewrite costs a project with a few hundred
commits and no customers. It is sometimes necessary, for a secret or personal data committed by
mistake. Then it is a change with a change request, an impact analysis listing every record that
names a commit, and a decision by someone who can make it.

Short of that, a mistake in a published commit is corrected by another commit. `git revert` makes a
commit that undoes an earlier one and names it. The earlier commit stays, with its review record,
and so does the record that it was undone.

## Branches and the shape of the work

A branching model answers two questions: where does finished work go, and where do fixes for
released versions go?

**Trunk-based development** answers the first with one main branch. Each change is a short-lived
branch, reviewed and merged within a day or two. The main branch is always releasable, and CI runs
on every merge. Long-lived feature branches diverge: the longer a branch lives, the larger its merge
and the less its review covered what the merged code does.

**Release branches** answer the second. Once version 2.3 is installed at sites, someone will need
2.3.1 with one fix and nothing else. The usual practice:

1. Make the fix on the main branch first, through the normal review.
2. Create `release/2.3` from the release's tag, if it does not exist.
3. Bring the fix over with `git cherry-pick -x`. The `-x` adds `(cherry picked from commit ...)` to
   the message, the trace from copy to original.

The release branch gets its own CI, release checks and release record. A fix that cannot go on the
main branch first, because the code changed too much, is a separate change with its own review, and
the change request says why.

**Git flow**, with develop, feature, release and hotfix branches, is a fuller version for
scheduled releases. Whichever model you use, write it in the development plan and check the history
against it.

MiniDAQ is the simplest case: one main branch and no maintained release. Each Part's independent
review (Chapter 37) was a branch with a pull request, merged into `main` with `git merge --no-ff`,
so the merge commit marks where the review's work entered. The measurement counts 260 commits, 6
merges, and 249 commits on the first-parent line of `main`. That line follows only the first
parent of each merge: the sequence of states `main` was actually in. `git log --first-parent` and
`git bisect --first-parent` (Chapter 21) walk it. If every first-parent commit passed CI, a
bisection on that line never lands in the middle of someone's unfinished branch.

## Merging, rebasing and squashing

Three ways bring a reviewed branch into the main branch, and each leaves a different record:

- **A merge commit** keeps every commit of the branch with its name and adds a commit with two
  parents. Every name a change request cites stays valid; the history is less tidy.
- **A rebase** replays the branch's commits on top of the main branch as new commits with new names.
  The history is a line. Any name cited before the rebase, in a change request, a CI log or a
  reviewer's comment, is gone.
- **A squash** makes one new commit with the combined change and discards the branch's commits. The
  history is short, and what each commit said about itself is reduced to one message.

None is wrong in itself. What is wrong is choosing one after records already name the commits it
will discard. A team that rebases or squashes writes the change request's commits after the merge;
a team that cites commits during review merges. MiniDAQ merges, and writes the field `Commits` when
a change request is implemented.

Figure [](#fig-ch36-integrate) puts the three side by side.

```{.figure #fig-ch36-integrate src="book/figures/tikz/ch36/integrate.tex" caption="Three ways to bring a branch to main. A merge keeps the branch's commits and their names; a rebase rewrites them; a squash folds them into one." alt="Three panels, each with main and a branch of two commits a and b. Merge: a merge commit M with two parents, and a and b keep their names. Rebase: new commits a prime and b prime on top of main, so every cited name of a and b is gone. Squash: a single commit ab on main whose one message merges what a and b said." width="100%"}
```

Whichever way you integrate, Git combines changes file by file with a **three-way merge**. It finds
the merge base, the last commit both sides share, and compares it with each side:

- where only one side changed a region, it takes that side;
- where both made the same change, it takes it once;
- where both changed the same region differently, it stops and writes a **conflict**, both versions
  between markers, for a person to resolve.

Exercise 36.3 writes that merge for lines. Its starter compares the three files line by line at the
same index and lets the side that changed win. That works for a one-line change in place. It fails
the moment one side inserts or deletes a line: every later line is compared with the wrong one, and
the merged file is silently nonsense. The solution diffs the base against each side to find the
lines both kept; between two such stable lines, the cases above decide.

Two cases surprise people. Changes to two **adjacent** lines conflict, because no unchanged line
separates them. And a **clean** merge is not a correct program. One side renames a function; the
other adds a call under the old name elsewhere in the file. Git merges both without a word, and the
result does not compile. Worse, one side changes a time from microseconds to nanoseconds and the
other adds a comparison with a constant in microseconds: the result compiles and is wrong.

So the merged result is new software that nobody has reviewed as a whole. Two practices follow. CI
runs on the merge, not only on the branch; on a pull request, GitHub's checkout is a merge of the
branch into the current main branch, made for the run. And a long-lived branch, or one whose merge
needed conflicts resolved, gets its merged result reviewed, not only its diff. Resolving a conflict
is writing code.

## Messages that people and tools can read

A commit message has two readers. A person reads it in `git log`, in a review or in a bisection
three years later, and wants to know what changed and why. A tool reads it to find the change
request, the reviewer and the co-authors. One form serves both (an invented example; the number and
the test are placeholders):

```
Sorter: drop a pair whose second single is late (MDQ-PR-nnn)

The coincidence sorter kept a pair when its second single arrived after
the window had closed, because the comparison used the first single's
time. A late single now ends the pair; SorterProperties.LateSingle shows
the old behavior failing.

Review: change control checklist, items 1 to 6.
Reviewed-by: J. Reviewer <reviewer@example.org>
```

- The **subject** says what the commit does, in one line. The common limit is 72 characters, with
  50 a common target; it fits `git log --oneline` and every hosting service's list.
- The **body**, after a blank line, says why, wrapped at 72 so that `git log` can indent it within
  80 columns. It says what the diff cannot: the defect, the reason for the approach, the test that
  shows it, the request it implements.
- The last paragraph holds **trailers**: `Key: value` lines, as in an e-mail header.

Git has one precise rule for trailers, used by `git interpret-trailers`, by
`git log --format=%(trailers)` and by every tool that asks Git. The trailer block is the message's
last paragraph, never the subject. It counts if every line is a trailer or a continuation (a line
starting with white space). It also counts if it holds a line Git generates itself (`Signed-off-by:`
or `(cherry picked from commit ...)`) and at least a quarter of its lines are trailers. Anything
else is prose, however much it looks like a header. MiniDAQ's check implements the rule and tests
it against Git's own parser on messages at its edges:

```{.python include="tools/check_commits.py" snippet="trailers"}
```

That rule produced the finding that started this chapter's tool. The procedure asked for the line
`Review: change control checklist, items 1 to 6.` in every commit, and the commits wrote it like
this:

```
Review: change control checklist, items 1 to 6.

Co-Authored-By: ...
```

The blank line makes the review line a paragraph of its own, and only the last paragraph is the
trailer block. The measurement found the review line in 191 of the 260 commits, and Git parses it
as a trailer in none: `git log --format='%(trailers:key=Review)'` prints nothing for every one.
Nobody had noticed, because nobody had asked Git; people read the line and saw a record. A record
no tool can find is a record no check enforces: a CI job counting reviewed commits would have found
zero. The fix is one line less. From Chapter 36 on, MiniDAQ's commits end with one paragraph:

```
Review: change control checklist, items 1 to 6.
Co-Authored-By: ...
```

Exercise 36.1 writes the simpler half of Git's rule and tests it against `git interpret-trailers`.
Its starter takes any `Key: value` line, so it finds a "trailer" in a subject such as `Fix: the
sorter`, in a URL (the key `https`) and in a sentence starting with `Note:`. The URL also shows that
an oracle has a version: git 2.43 takes `https` for a key, and git 2.56, on CI's runners, does not.
MiniDAQ's parser and the exercise follow the newer rule, and their tests leave that case out when
the installed git is older. CI failed on exactly this line before the tests knew it.

Figure [](#fig-ch36-message) labels the three parts on one of the project's own messages.

```{.figure #fig-ch36-message src="book/figures/tikz/ch36/message.tex" caption="The parts of a commit message: a subject that says what, a body that says why, and a block of trailers that tools read." alt="A sample commit message divided into three braced parts: the subject line, labelled what, at most 72 characters; the body, labelled why and what changed, wrapped at 72; and the trailers at the end, labelled read by tools, holding the review line and the co-author." width="85%"}
```

## A policy the history is checked against

A rule nobody checks drifts. All of MiniDAQ's commit conventions were unchecked: the review line,
the no-reply identity and the trace to a change request. (Chapter 32's pre-commit hook checks the
staged changes for addresses, not the commit's author field.) Chapter 36 writes them down as a
**commit policy**, `tools/commit_policy.json`, with six rules, and a tool that checks a range of
commits against it, `tools/check_commits.py` (TL-46):

```{.python include="tools/check_commits.py" snippet="rules"}
```

- **identity:** the author's and committer's addresses are no-reply or placeholder addresses. The
  repository is public, and an address in a commit is published in every clone, forever. The report
  does not repeat the address it found.
- **subject** and **layout:** the form above, and no `fixup!`, `squash!` or work-in-progress commit
  on the main branch. Those are notes to oneself, meant to be folded in before the merge.
- **review:** a `Review:` trailer that Git parses, and a message that says so when the line is there
  but outside the block.
- **reference:** the trace to a change request or problem report (next section).
- **merge:** a merge has two parents and a subject that says what it merges.

Two rules came later in the same policy: **assisted**, an assisted commit names its assistant
(Chapter 37), and **gate**, an assisted commit's `Gate:` trailer names the commit the agent gate
judged against (Chapter 45).

The first decision is **where the policy begins.** Over the whole history, the check reports these
counts of commits breaking each rule: identity 3, subject 91, layout 151, review 254, reference 3
(`measurements/ch36/`). Almost all of it is the old convention: bodies wrapped at about 100
characters, and the review line above a blank line. None of it can be fixed without rewriting the
history. A gate that fails every run on things nobody can fix is a gate people learn to ignore.

So the policy has a field `since`, the last commit before the policy, and the check covers
`since..HEAD` by default (ADR 0031). The old history is measured, its numbers kept, and left as it
is. Later exceptions are explicit: the policy's list `accepted` names a commit, the one rule it may
break and the reason. A commit that breaks another rule still fails.

The second decision is **where the check runs.** In two places:

- **A commit-msg hook**, `tools/hooks/commit-msg`, installed with Chapter 32's pre-commit hook by
  `git config core.hooksPath tools/hooks`. It checks the message and the identities Git will record
  (`git var GIT_AUTHOR_IDENT`) against the four rules that need no history, after removing the
  comment lines Git removes. It answers when a mistake is cheapest to fix.
- **CI**, in the job that already checks document control, with the whole history fetched
  (`fetch-depth: 0`). A hook belongs to the developer: `git commit --no-verify` skips it, and a
  commit made on a hosting service's web page never runs it. CI is the gate.

Two details of the CI step matter. For a pull request, GitHub checks out a merge made for the run,
which will never be part of the history. So the step checks up to the branch's own head
(`github.event.pull_request.head.sha`), and the test of the repository's own history skips itself
on that checkout. And a shallow clone, the default of many CI systems, lacks the policy's first
commit. The check then exits with status 2 and says to fetch the whole history, instead of checking
an empty range and passing.

It takes about a second over all 260 commits, so it runs on every push.

Figure [](#fig-ch36-policy) shows what the check found when it was first run on this repository.

```{.figure #fig-ch36-policy src="book/figures/plots/ch36/policy.py" caption="The project's own history checked against the commit policy, before any accepted exception. The review rule fails almost everywhere because the review line was not in the trailer block; the identity, reference and merge rules almost never fail." alt="A grouped bar chart of the percentage of commits breaking each rule, for the whole history of 260 commits and since CR-0001 with 194. Identity 3 and 3, subject 91 and 75, layout 151 and 130, review 254 and 188, reference 3 and 0, merge 0 and 0." width="90%" inputs="measurements/ch36/history.txt"}
```

## What is under control

The rule **reference** is the trace from the history to change control. A commit that changes
something under change control names the change request or problem report it implements
(`CR-0022`, `MDQ-PR-059`), and that record exists in the repository.

The first version of the rule put files under control: any commit that changed the SRS, the risk
file, the software items, the SOUP list or the threat model had to name a request. Over the 194
commits since the first change request, it fired on eleven. Not one changed a requirement, a hazard
or a class. They updated a requirement's verification evidence (a service unit's measured exposure
went from 1.8 to 1.7), reworded the risk management plan, bumped the SRS version line at a release,
or updated the SOUP list at a periodic review. Chapter 16's procedure routes none of these through a
change request. A rule that fires on them gets satisfied with request numbers that mean nothing,
which is worse than no rule.

So the unit of control is what the procedure controls: a requirement's text, item or methods; the
hazards and risk controls; the software items and their classes. For the SRS, the check parses the
file before and after the commit with the trace matrix's own parser, and compares requirements, not
lines:

```{.python include="tools/check_commits.py" snippet="controlled"}
```

With that unit, the rule fires on no commit since the first change request, and on three before
it, when there was no change control. The SOUP list and the threat model are left out: they change
at every periodic review, which their own history tables record. The policy names the controlled
files; a team whose procedure differs changes the policy, not the tool.

The trace works in **either direction.** Most of MiniDAQ's chapter commits do not name their change
request; the request names them, in its field `Commits`. The check accepts a commit that names an
existing request or report, or one that a request lists. It does not check that the trace is true:
a commit can name `CR-0022` and do something else. That is what the review is for. A tool that
checks the trace exists and a person who checks it is right are better than either alone.

## Identity, signatures and who may push

The rule **identity** found three commits, all merges, authored under a personal address. They were
made on the hosting service's web page, which used the address from the account's settings, not the
no-reply one. The pre-commit hook could not see them, since the service does not run your hooks, and
no check looked at authors. The owner chose to leave them in the history. MiniDAQ's pull requests
have been merged locally since, with the no-reply identity, and the policy now fails such a merge in
CI.

The author field is text. `git -c user.name=... -c user.email=... commit` writes whatever it is
given, and so does a script, a bot or an assistant. To make authorship more than a claim, sign the
commit. Git signs commits and tags with GPG, X.509 certificates or, since version 2.34, SSH keys
(`gpg.format = ssh`, a key in `user.signingkey`, `commit.gpgSign = true`). `git log
--show-signature` or `git verify-commit` checks a signature against trusted keys
(`gpg.ssh.allowedSignersFile` for SSH). A signature proves that someone holding the key made the
commit, not that they reviewed it. It is worth as much as the team's key management: who has keys,
how they are revoked when someone leaves, where the list of allowed signers lives.

The hosting service adds controls a repository alone cannot have:

- **protected branches**, on which nobody pushes directly;
- **required reviews** before a merge, with approvals dismissed when new commits arrive;
- **required status checks**, CI green on the merged result;
- **code owners** who must approve changes to their paths (the requirements, the risk file, the
  sorter);
- a rule that commits on the branch be signed.

They are a service's settings, outside the repository's change control. A team records them in its
development plan and checks them at each release (assumption: confirm with team which of them your
repository uses, and who can change them).

MiniDAQ, a teaching project with one maintainer, uses none of them, and its threat model says so.
Chapter 36 reviews its gap "The build runs the repository's code" (version 11). The commit policy
now checks what each commit says, but not who pushed it; protected branches and verified signatures
would make an unreviewed change harder to land. A scanner's repository is part of its supply chain,
and IEC 81001-5-1 asks for the development environment's security to be managed. These settings are
where that starts.

Figure [](#fig-ch36-identity) puts the three layers in order.

```{.figure #fig-ch36-identity src="book/figures/tikz/ch36/identity.tex" caption="Who made a commit, in three layers. The name in it is a claim; a signature binds it to a key; the server's rules decide what reaches main." alt="Four boxes in a row joined by arrows: author and committer, whatever user.name and user.email say, noted as a claim, not a proof; a signature by SSH or GPG that binds the commit to a key, verified against the person's registered key; the server's push rules, protected main and required review and CI, the control that actually holds; and main, the record, where no-reply addresses keep emails private." width="100%"}
```

## Review in the workflow

Chapter 21 teaches how to review a change. In a Git workflow the review usually happens on a **pull
request**: a branch, a description, a discussion, approvals and CI on the merged result. That is a
good place to review and a poor place to keep the record. The discussion lives in the hosting
service's database, not in the repository. It moves when the team changes services and is gone when
the service deletes the project; the squash merge in the day in the life kept nothing of it.

So the review's outcome goes where the history goes:

- The review trailer in each commit says the checklist was applied.
- The change request records the decision and lists the commits.
- A finding the change does not fix becomes a numbered problem report.
- A merge commit says what it merged (`Merge the Part VIII review (PR #6, branch ...)`), so the pull
  request can still be found.
- A pull request template (`.github/pull_request_template.md` on GitHub) asks for the change
  request, the items and classes touched, and the checklist, while the author still knows.

After each Part's release, an independent reviewer read the whole Part and opened a pull request
with fixes, which were reviewed again before the merge. Those reviews found defects the author's own
checks had passed: a sorter partition that dropped a class of singles from an accounting test,
and an acceptance rule that matched a commit by a single character. Records: MDQ-PR-059,
MDQ-PR-060. Each became a problem report and a commit that names it, recorded in the
repository, not on a web page. Chapter 51 covers giving and receiving a review as colleagues.

## Releases from the history

Chapter 20 teaches the release procedure: release checks on a clean checkout of one commit, a
release record with that commit's full name, then an annotated tag such as `book-v0.8.0`. Three
details make the tag trustworthy as a record:

- **The tag is made after CI is green on the commit.** Tags are never moved: a moved tag means two
  releases with one name, and `git fetch` does not update a tag a clone already has unless forced.
- **A tag is itself a reviewed change.** A workflow (`.github/workflows/tags.yml`) creates MiniDAQ's
  tags from a list in the repository (`.github/tags.txt`). Adding a line is a commit like any other,
  and the workflow, not a person's machine, makes the tag. A team can allow only that workflow to
  create release tags.
- **The tag can be checked against the record.** `git rev-parse book-v0.8.0^{commit}` must print the
  name the release record gives. Chapter 33's acceptance tool refuses evidence from release checks
  that ran on another commit.

`git describe` names any commit relative to the nearest tag:
`git describe --match 'book-v*' 34cf130` prints `book-v0.8.0-7-g34cf130`, 7 commits after the tag.
MiniDAQ takes its version from the file `VERSION` instead, so that a build from a source archive
without `.git` still knows it. A product that also embeds the commit's name in its binaries can say
exactly what a running program was built from.

Figure [](#fig-ch36-releases) draws the releases from the CHANGELOG itself.

```{.figure #fig-ch36-releases src="book/figures/plots/ch36/releases.py" caption="The project's releases, read from its CHANGELOG: when each was made and how long its entry is. Releases came fast and their entries shrank as the work moved from building to fixing." alt="A stem plot with release dates on the horizontal axis from 24 October and the number of non-blank lines in each CHANGELOG entry on the vertical axis. 0.1.0 has 105 lines, 0.2.0 113, 0.3.0 127, 0.4.0 152, then 0.5.0 79, 0.6.0 82, 0.7.0 62, 0.8.0 65, 0.9.0 58 and 1.0.0 34, with the major release in the Part color." width="90%" inputs="CHANGELOG.md"}
```

::: box-mistakes
- **Rewriting a published history** with rebase, amend or a filter: every commit name a record
  cites stops resolving. Revert instead; rewrite only with a change request.
- **Squashing or rebasing after records cite the branch's commits.** Decide how branches are
  integrated before anyone writes a commit name down.
- **Trusting a clean merge.** Run CI on the merged result and review the result of a long branch.
- **A record line that is not a trailer.** Ask Git (`git interpret-trailers --parse`) what it sees.
- **Merging on the hosting service's web page** in a public repository without checking which
  address it will use.
- **A gate on the whole old history.** It fails forever and gets ignored; start the policy at a
  named commit and keep the measurement of what came before.
- **A file as the unit of control.** It fires on evidence updates and wording; control what the
  procedure controls.
- **A shallow clone in CI** for a check of history: it passes on an empty range. Fail instead.
- **Taking the author field as proof of authorship.** It is text; signatures and the service's
  rules are what make it more.
- **Moving a tag.** A release has one name and the name has one commit.
:::

## What this leaves out

Large files and Git LFS, submodules, monorepositories, partial clones, server-side review systems
such as Gerrit, and signing release artifacts with Sigstore are left out. So are electronic records
rules such as the FDA's 21 CFR Part 11, which can apply to records kept in these systems
(assumption: confirm with team which records your quality system treats as electronic records).
S. Chacon and B. Straub's *Pro Git* covers the Git side.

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

- A commit's name stands for its whole snapshot and every earlier commit. It proves which content,
  not who, when, or whether anyone reviewed it.
- Records point into the history, so a published history is not rewritten: revert, and treat a
  necessary rewrite as a change with its own request.
- Trunk-based development with release branches and `cherry-pick -x`, written in the development
  plan.
- Merge, rebase and squash leave different records; choose before anyone cites a commit. A clean
  merge is unreviewed code, so CI runs on the merged result.
- Trailers are the last paragraph by Git's rule; ask Git what it parses.
- The commit policy starts after a named commit, runs in a hook and in CI, and fails on a shallow
  clone.
- Control what the procedure controls: requirements, hazards and items, not files.
- An author is a claim; signatures and the service's protected branches, reviews and checks make it
  more.
- Review on a pull request; record the outcome in the repository.

## Further reading {.unnumbered}

- S. Chacon and B. Straub, *Pro Git*, 2nd edition, Apress, 2014, <https://git-scm.com/book>:
  chapter 10 on Git's internals (objects, trees, commits), chapter 5 on workflows.
- The Git documentation, <https://git-scm.com/docs>: `git-interpret-trailers`, `git-merge-file`,
  `git-cherry-pick`, `git-verify-commit`, `gitformat-signature`, and the hash function transition
  plan.
- M. Stevens, E. Bursztein, P. Karpman, A. Albertini and Y. Markov, "The first collision for full
  SHA-1", CRYPTO 2017.
- T. Pope, "A Note About Git Commit Messages", 2008, on the short subject and the wrapped body.
