# Maintenance and post-market {#ch40}

::: box-why
The day a release ships, the software stops being one thing: main goes on, and every release a
site runs has its own defects and SOUP. A defect found on main becomes a question about all of them:
which releases have it, which sites must be told, and what a fix may change for a site that wants
nothing else. This chapter writes MiniDAQ's maintenance plan and makes its records answer those
questions.
:::

**A day in the life.** A service engineer calls: after IT hardened a hospital's acquisition PC,
MiniDAQ 1.3.0 no longer starts, waiting at a terminal nobody sees. Is this known? Does 1.3 get a
fix, or must the site move to 2.0? Are the other three sites on 1.3 at risk? The developer finds
MDQ-PR-073, fixed on main two weeks ago. It does not say which releases have it, and nobody has
decided whether 1.3 still gets fixes. The answer takes an afternoon of git history and a meeting.

**Before you start.** Chapter 13 (the regulatory landscape and post-market surveillance), Chapter 14
(IEC 62304, the problem reports and the SOUP list), Chapter 16 (ISO 13485, CAPA and internal
audits), Chapter 21 (root cause analysis) and Chapter 36 (git and the team workflow). Reading: about
3 hours. Exercises: 7 hours. Milestone: 3 hours. If time is short, do Exercise 40.3.

## A release is a promise

After a release, a defect belongs to every installed copy that contains it, and a site changes
its version when its procedures allow, perhaps once a year. So every question has a version: "is it
fixed?" means "in the release this site runs, or one it can move to?" A fix costs the site
validation, migration and retraining, so a fix inside a release full of features is one sites will
not install. And the SOUP underneath keeps moving: a release secure on its ship day is not secure
two years later unless its SOUP still receives fixes.

The standards organize this into two loops:

- **Maintenance.** IEC 62304 clause 6.1 asks for a *software maintenance plan*: how feedback is
  received and evaluated, how problem resolution (clause 9) is used, how modifications are made,
  and how SOUP is managed. Clause 6.2 analyzes each change for its effect on safety; clause 6.3
  makes it with the development process.
- **Post-market surveillance.** ISO 13485 asks for feedback (8.2.1), complaint handling (8.2.2),
  reporting to regulators (8.2.3), analysis of data (8.4) and CAPA (8.5); ISO 14971 clause 10 keeps
  the risk file current (Chapter 13). The EU and US regulations add the obligations below
  (assumption: confirm with team which regulations apply to your product and who in the company
  owns each).

| Regulation | What it adds |
|---|---|
| EU MDR, Articles 83 to 86 | A post-market surveillance plan and periodic reports |
| EU MDR, Articles 87 to 92 | Vigilance |
| US 21 CFR 803 | Reports of adverse events |
| US 21 CFR 806 | Reports of corrections and removals |
| US Quality Management System Regulation, since February 2026 | Incorporates ISO 13485 |

The quality system, not the software team, decides whether a problem is reportable or needs a
field action. The software team gives it what it needs, quickly: what the problem does, whether it
can lead to harm, which releases have it, and what a fix involves. Each answer is a record that
exists before the call or is reconstructed under pressure. MiniDAQ's development plan said four
lines about maintenance; thirteen releases later, CR-0033 and ADR 0039 add a plan with checked
records behind it.

## The maintenance plan

`docs/regulatory/maintenance-plan.md`, version 1, is short, because a change after release follows
the existing development process (SDP sections 3 to 8). It adds only what exists after a release:

- **Feedback** (section 1). Complaints, service calls, the server's diagnostics
  (`tools/postmortem.sh`, Chapter 21), unexplained incomplete runs, SOUP advisories, reviews and
  readers each become a problem report.
- **Evaluation** (section 2). Relevance to safety, affected releases, effect on the risk file, then
  the decision. A safety-relevant problem goes to the quality system the same day.
- **Supported releases** (section 3). A minor line is supported for 24 months from its `.0`
  release (assumption: confirm with team; a manufacturer sets this from its service commitments and
  the device's declared lifetime). A safety-relevant problem is then fixed in a patch of that line,
  and its SOUP stays under review.
- **Kinds of release** (section 4), **SOUP over the years** (section 5) and **Trends**
  (section 6), each a section of this chapter.
- **Retirement** (section 7). The archive, and readers for every data format the release wrote.

SDP section 10 points to it, and the design file lists it as evidence for ISO 13485 clause 8.2.1.

## From a field report to a decision

A field report arrives as a symptom: "the server does not start after the IT update". It becomes a
problem report (Chapters 14 and 21), and evaluation answers four questions in order.

**Is it relevant to safety, and why?** Against the risk file's hazards. MDQ-PR-073's evaluation
reads: "It happens at start-up, before the control API listens: the server does not start, or names
a wrong reason. No run is affected and nothing is signed with a wrong key." It names the property
that makes it harmless, which a reviewer can check and a later change can break.

**Which releases have it?** That needs the history (next section).

**Does the risk file change?** A new sequence of events or a higher probability changes it. A
problem that reveals an unlisted hazard is the most valuable feedback a product gets, and the most
easily lost when the fix is quick.

**What is decided?** Fix it, in which kind of release, or keep it as a known anomaly with a reason.
MDQ-PR-006, a port fault noticed up to 20 ms late, has been open since Chapter 6 on purpose, decided
for 0.3.0 and again for 1.3.0. An open report without a recorded decision is the failure.

The quality system's deadlines after that are measured in days (assumption: confirm with team how
your company's complaint handling reaches the software team, and how fast).

### Which releases have it

"Which releases have the defect?" is a question about two commits: the one that introduced it and
the one that fixed it. A release has the defect when its tag contains the first and not the second.

Git answers directly:

```text
git tag --contains 0891ec8          # every tag whose history holds the commit
git merge-base --is-ancestor 0891ec8 book-v1.3.0 && echo "1.3.0 has it"
```

Three details make it harder, and Exercise 40.3 works through each:

- **Finding the introducing commit.** `git blame` gives a candidate, not an answer: the defect may
  lie in what a commit did not do. `git bisect` with a reproducing test is reliable (Chapter 21).
- **Merges.** A defect from a feature branch is invisible to `git log --first-parent`.
- **Cherry-picks.** A copied fix is a new commit; only `git cherry-pick -x` links it to the
  original (Chapter 36), so the plan requires `-x`.

MiniDAQ's problem reports now record the answer in a field `affects`, the released versions that
contain the defect, required from MDQ-PR-065, the first report after 1.0.0, and for every open
report. `tools/anomalies.py` checks it against the releases in `CHANGELOG.md` (SRS-MNT-001):

```{.python include="tools/anomalies.py" snippet="affects"}
```

The eleven values needed came from `git merge-base --is-ancestor`. MDQ-PR-070, the decoder
slowdown 1.3.0's release checks caught, has `[]`. MDQ-PR-072, a crash at start-up when a board's bus
cannot be opened, found in 2.0.0-dev, affects 0.5.0 to 1.3.0: nine releases, and none of their tests
opened a missing device. Each release's known anomalies now show the releases sharing each open
report, such as "0.1.0 to 1.3.0 (13 releases)" for MDQ-PR-006. And MDQ-PR-073 affects 1.3.0 only.

## Patch, minor and major

The version number is a promise about what an upgrade costs a site. The plan turns Semantic
Versioning into rules about content:

| Kind | May contain | May not contain |
|---|---|---|
| Patch (X.Y.Z+1) | Fixes of problem reports; a SOUP update within its version line for a security or anomaly fix; documentation corrections | A new or changed requirement other than one the fix needs; a change of a data format, the control API or the configuration schema; a new SOUP item; a new feature |
| Minor (X.Y+1.0) | Compatible additions: requirements, fields, commands | Anything that makes an existing client, configuration or file fail |
| Major (X+1.0.0) | Breaking changes, each with a migration path, named in the release notes | A breaking change without a migration path |

What a change does decides its kind, not why it was made: a fix that needs a new run-record field
is a minor release, and one that renames a field is major (Exercise 40.1).

MiniDAQ 2.0.0 was major because CR-0029 removed the simulator from the product build and CR-0030
renamed fields of the control API (version 3.0) and the configuration schema (version 2.0).
`docs/migration-2.0.md` lists every renamed field, and `tools/migrate_config.py` (TL-49) converts a
1.x configuration. MiniDAQ 3.0.0 is major for the same reason: control API 4.0, configuration schema
3.0 and MDQ-L2 (Chapters 41 to 43), with `docs/migration-3.0.md`. That is a reasonable price for new
features and an unreasonable one for a single fix, which is why supported release lines exist.

### Maintenance branches

A patch to an older line cannot come from main. The plan uses Chapter 36's release branches
(Figure [](#fig-ch40-branches)): `release/X.Y` starts at the `X.Y.0` tag when the first patch is
needed; the fix is made on main first and cherry-picked with `-x`; the branch runs its full release
checks; a fix that does not apply cleanly is rewritten and reviewed as a new change; and the change
request lists every branch the fix reached.

```{.figure #fig-ch40-branches src="book/figures/tikz/ch40/branches.tex" caption="A maintenance branch. The defect x came in before 1.3.0; the fix f is made on main and copied to release/1.3 with git cherry-pick -x, which names f in the copy's message. 1.3.0 is affected; 1.3.1 and 2.0.0 are not." alt="Diagram of two branch lines. The main line runs left to right with commits; the second is highlighted as x, the defect; a tag 1.3.0 follows; later a highlighted commit f, the fix; then a tag 2.0.0. A branch named release/1.3 leaves main at the 1.3.0 tag, runs parallel below, and has a highlighted commit fed by a dashed arrow from f, labeled cherry-pick -x: a new commit naming f in its message; a tag 1.3.1 follows on the branch. A note below says affected: 1.3.0 (has x, not f); not affected: 1.3.1 (has a copy of f), 2.0.0 (has f)." width="95%"}
```

Every supported line multiplies the cost of every fix. Three lines at once is common; ten is not
sustainable. The period is a business decision with a safety argument in it.

Would MDQ-PR-073 get a patch? Line 1.3 is supported until 2028-11-15, but the plan promises patches
only for safety-relevant problems. So the engineer's answer is: no 1.3.1, a documented workaround,
and the fix in 2.0.0. The workaround stores the key unencrypted, protected by its file's
permissions, which changes the threat model: the site confirms who can read the file, and the
security risk assessment (Chapter 17) records it. A different evaluation would give a different
answer, which is why the evaluation is recorded first.

## SOUP over the years

Chapter 14's SOUP review asks whether the version we ship is known to be defective, not whether
its supplier will still fix it next year. For a product used for ten years, the second matters more.

Every shipped server linked OpenSSL 3.0.13 from Ubuntu 24.04. The OpenSSL project supported 3.0
until 2026-09-07, and the SOUP reviews of 1.2, 1.3 and 2.0 kept reading its advisories two months
after it stopped making fixes. No check failed, because nothing asked. MiniDAQ was not shipping
unsupported software: Canonical backports fixes to Ubuntu 24.04's `openssl` until 2029, longer with
Expanded Security Maintenance. But the distribution as supplier was a decision recorded nowhere.
(MiniDAQ 3.0 then moved to Ubuntu 26.04 and OpenSSL 3.5, supported until 2030: CR-0043.)

The SOUP list now records for each shipped item `Support ends`, a date or "no announced end" with
the date checked, and an `End-of-support plan` when support ends within the support period.
`tools/check_soup.py` checks both (SRS-MNT-002):

```{.python include="tools/check_soup.py" snippet="support"}
```

OpenSSL's plan, decided with CR-0033, read Ubuntu's security notices first, and moved to OpenSSL
3.5, a long-term support release (supported until 2030-04-08), with the next Ubuntu LTS,
checking every call against it. CR-0043 did so for MiniDAQ's 72 functions. nlohmann/json has no announced end: its project maintains the
latest release only, adopted by change request, as CR-0002 did for 3.12.0 (assumption: confirm with
team which support contract the product's platform includes; that decides the OpenSSL date).

Three patterns cover most SOUP over a long life, and each has a cost. Upgrading within supported
versions never stops. Relying on a long-term maintainer moves the question to a contract someone
must keep paying. Freezing a version makes you its supplier. The worst choice is not choosing, and
the check raises the question at every review.

## Reading the problem reports together

ISO 13485's analysis of data (clause 8.4) asks what the reports say together, so that CAPAs come
from patterns, not from the last memorable incident. MiniDAQ has 73 problem reports, 54 with a root
cause analysis, and `tools/pr_trends.py` (TL-50) reads them together (SRS-MNT-003).

Which release does a report belong to? Not by date: 1.2.0 and 1.3.0 were both made on 2026-11-15. A
report counts in the first release whose tag contains the commit that added it to
`problem-reports.json`. Each window's exposure is its commits, so the tool gives reports per 100
commits on a u-chart, the control chart for counts per unit of varying size:

```{.python include="tools/pr_trends.py" snippet="u-chart"}
```

The limit is wider for a small window, where a few reports make a large rate by chance. Figure
[](#fig-ch40-uchart) shows MiniDAQ's windows.

```{.figure #fig-ch40-uchart src="book/figures/plots/ch40/uchart.py" caption="MiniDAQ's problem reports per 100 commits in each release window, with the mean and the u-chart's upper control limit for the window's size. Two windows are above their limits: 0.3.0, when the reports file was created and the problems found before it were recorded at once, and 0.4.0, when Part IV's new checks started finding problems." alt="Bar chart of reports per 100 commits for the release windows 0.1.0 to 1.3.0 and 2.0-dev, with the number of reports on each bar. 0.1.0 and 0.2.0 have none. 0.3.0 has 14 reports, about 67 per 100 commits, and 0.4.0 has 20, about 36; both bars are in the alarm color and above a dashed step line, the upper limit, which varies between about 34 and 60. The other windows are between 3 and 29 per 100 commits, under their limits; a dotted line marks the mean, 17.6." width="100%" inputs="measurements/ch40/trends.txt"}
```

Two windows are above their limits, and neither says that the product got worse.

**0.3.0** is an artifact of recording. The problem reports file was created in Chapter 14, and the
nine earlier problems were recorded then, beside the five Part III found. A change in record keeping
looks exactly like a change in what is recorded.

**0.4.0** is a change in the checks: Part IV's new tests and release checks (Chapters 18 to 21)
recorded twenty problems, seven by the release checks and seven by CI. A rate that rises when the
checks improve is the checks working.

The other tables of `measurements/ch40/trends.txt` (whose classes differ from Chapter 37's keyword
rules) say more about the process than the code. Of the 73 reports:

- 24 were found by the release checks, 18 by CI, 10 by reviews and audits, 9 by tests, 9 during
  development (in a chapter's design or code, by none of these) and 3 by measurements.
- By root cause, process (16) and test (13) outnumber code (12) and tool (12). Most problems were
  in how the work was checked, not in what it did.
- Nine of the eleven reports with `affects` reached at least one release. The seven closed ones
  name in their escape fields the check that would have caught each. The other two, MDQ-PR-006 and
  MDQ-PR-064, are open known anomalies with recorded decisions.

The release checks, run a dozen times, found a third of everything: the soak, the regression gate
and the stress runs find what per-commit checks do not.

At each minor release, the plan's section 6 evaluates for a CAPA a window above its limit, a root
cause category with three or more reports in one window, and a problem that escaped the same way as
an earlier one. The u-chart does not decide; it makes sure the question is asked.

Commits are a rough exposure, and the "found by" classification uses rules on the report's text, so
the tool lists them where they can be read and argued with:

```{.python include="tools/pr_trends.py" snippet="found-by"}
```

## MiniDAQ from 1.0 to 2.0

**Release 1.0.0** (2026-11-08) shipped with ACC-04 failed in 2 of 180 intervals, a recorded
deviation, and MDQ-PR-064 open with a decision. A known anomaly with a decision is a legitimate state
of a release.

**The independent review of 1.0.0** found that CAPA-0002's effectiveness check, due at 0.4.0, had
never been made, while the release records of 0.9.0 and 1.0.0 said "No CAPA is open" (MDQ-PR-065), and that fifteen
controlled documents were released as "draft for review" (MDQ-PR-066). Their fixes were checks
(`tools/check_capa.py` and the design file check), and their `affects` fields name the releases with
wrong records.

**Release 1.3.0** (2026-11-15): its release checks found the decoder 16% slower and stopped the
release (MDQ-PR-070, `affects: []`). Its coverage review found MDQ-PR-071, and the review after the
release MDQ-PR-073; both affect 1.3.0. **2.0.0-dev** made the breaking changes once and found
MDQ-PR-072, nine releases old.

The 2.0 roadmap's errata window of four to six weeks after 1.0.0 was dropped, because no user had a
way to report anything: no errata page, no issue template. Every report since came from reviews,
audits and the project's own checks. Surveillance needs a channel; a quiet field is not a safe field
until someone has made it possible to speak.

## Telemetry and service logs

What the software leaves behind after a failure is designed before release. MiniDAQ leaves the run
record with its verdicts and signature (Chapters 15, 25 and 38), the audit trail (Chapter 7), the
flight recorder and crash report that `tools/postmortem.sh` gathers (Chapter 21, ADR 0016), and the
control API's status (Chapters 9, 22 and 38).

MiniDAQ sends none of it anywhere. Telemetry from installed devices needs a channel through the
hospital's network, a legal basis for every field, no patient data, security (Chapter 17) and a team
that reads it: a decision of the product, not the acquisition software (assumption: confirm with
team whether the product collects data from installed devices, and how it reaches the software
team). A log nobody designed for a question will not answer it.

::: box-mistakes
- **Fixing main and calling it done.** A fix is done when every supported line that needs it has
  it, or the decision not to is recorded.
- **Deleting the build environment of a supported release.** A patch must be built the way the
  release was; keep its toolchain and container image for the support period.
:::

## What this leaves out

The quality system's side is left out: complaint procedures, periodic safety update reports,
vigilance, field actions and recalls, and so are installed-base management and methods beyond the
u-chart. ISO/TR 24971, the MDR, the FDA's guidance and Montgomery's book cover each.

::: box-regulated
- **Maintenance.** IEC 62304 clause 6.1: the maintenance plan; 6.2.1: feedback documented and
  evaluated, with its relevance to safety; 6.2.2 to 6.2.5: the problem reports, the analysis of a
  modification and its approval through CR-0033's process; 6.3: modifications made with the
  development process (SDP sections 3 to 8). Clause 9: problem resolution, where `affects` belongs.
- **SOUP.** IEC 62304 clauses 6.1 and 7.1.3: SOUP evaluated after release; the SOUP list's `Support
  ends` and `End-of-support plan`, checked by `docs.soup`.
- **Feedback and data analysis.** ISO 13485 clauses 8.2.1 (feedback), 8.4 (analysis of data),
  8.5.2 and 8.5.3 (CAPA): `tools/pr_trends.py` at each minor release, read by the internal audit
  (SDP section 8, item 9).
- **Risk.** ISO 14971 clause 10: post-production information reviewed against the risk file; the
  evaluation of each problem report against the hazards.
- **Requirements and tools.** SRS-MNT-001 to SRS-MNT-003 (SRS version 36), verified by
  `tools.maintenance`; TL-50 in the tool list.
- **Records of this chapter.** CR-0033, ADR 0039, the maintenance plan (version 1), SDP version 18,
  SOUP list version 29, the problem reports' `affects`, `measurements/ch40/trends.txt`.
:::

::: box-askteam
1. Is there a software maintenance plan, and who owns it? How long is each release line
   supported, and who decided?
2. How does a complaint about the scanner reach the software team, and how fast? Who decides
   whether it is reportable?
3. How do we find which installed releases have a defect? Is `affects` (or its equivalent) a field
   of our problem reports?
4. What may a patch release contain? Do we keep maintenance branches, and how does a fix reach
   them?
5. Which of our SOUP items reach the end of their supplier's support within the support period,
   and what is the response for each?
6. Which platform support contract does the product rely on (distribution, ESM, vendor), and who
   pays for it?
7. How are problem reports analyzed for trends, by whom, and what has the analysis led to?
8. What evidence do our devices leave for service, and does any of it leave the hospital?
:::

## Exercises {.unnumbered}

**Exercise 40.1 (E): The kind of release a change needs.** *Goal:* decide whether a change may ship
in a patch, needs a minor or needs a major release, by the maintenance plan's rules, and give the
next version. *Time:* 1 hour. The starter, the acceptance tests and the hints are in
`exercises/ch40/e1_kind_of_release/`.

**Exercise 40.2 (M): The support matrix.** *Goal:* the release lines supported on a given day, the
newest release of a line, and the SOUP items that need an end-of-support plan. *Time:* 2 hours. The
starter, the acceptance tests and the hints are in `exercises/ch40/e2_support_matrix/`.

**Exercise 40.3 (H): Which releases contain a defect.** *Goal:* from a commit history, the release
tags, the introducing commit and the fix, the released versions that contain the defect. *Time:* 3
hours. The starter, the acceptance tests and the hints are in
`exercises/ch40/e3_affected_releases/`.

**Exercise 40.4 (M): Is the version we ship affected?** *Goal:* decide whether an installed package
is affected by an advisory: OpenSSL's versions with their letters, package versions compared as dpkg
compares them, and the distribution's advisory deciding when it has spoken. *Time:* 1 hour. The
starter, the acceptance tests and the hints are in `exercises/ch40/e4_affected_version/`.

**Exercise 40.5 (A): Audit an agent's reader of an update store's state.** *Goal:* an agent finished
the reader of state.json, which tells a scanner's updater which slot holds the good release and
which is on trial; its six tests pass, and it says every malformed file gives `Damaged`. Years after
the release a field engineer may have edited the file by hand: decide what the updater does with
every file it could find. *Time:* 45 minutes. The starter, the acceptance tests and the hints are in
`exercises/ch40/audit-update-state/`.

## MiniDAQ milestone: a maintained product {.unnumbered}

::: box-milestone
**Goal.** MiniDAQ has a software maintenance plan; every problem report since 1.0.0 says which
releases it affects; every shipped SOUP item says when its support ends; and the problem reports
are analyzed for trends at each minor release.
**Start:** tag `ch39`. **End:** tag `ch40`.
:::

1. Write change request CR-0033 and ADR 0039; add SRS-MNT-001 to SRS-MNT-003 (SRS version 36).
2. Write `docs/regulatory/maintenance-plan.md`; point SDP section 10 to it (version 18); add it to
   the design file's controlled documents and to clause 8.2.1's evidence.
3. Add `affects` to `tools/anomalies.py` and fill it in for every report that needs it, from the
   history; regenerate the known anomalies.
4. Add `Support ends` and `End-of-support plan` to `tools/check_soup.py` and to the SOUP list
   (version 29).
5. Add `tools/pr_trends.py`, its tests (`tools.maintenance`) and TL-50; write
   `measurements/ch40/trends.txt`.
6. Add Exercises 40.1 to 40.4.

**Definition of done.** `tools.maintenance` passes; `docs.anomalies`, `docs.soup`, `docs.srs`,
`docs.trace`, `docs.baseline`, `docs.design_file`, `docs.changes` and `docs.tools` pass; every
starter of the chapter fails. Tag `ch40`.

## Summary {.unnumbered}

- After a release, every defect is a question about each installed release; the software team
  evaluates safety and affected releases, the quality system decides vigilance.
- A release has a defect when its tag contains the introducing commit and neither the fix nor a
  cherry-pick of it; MiniDAQ records this as `affects`.
- What a change does decides patch, minor or major; maintenance branches receive fixes from main.
- Each shipped SOUP item records when its support ends, and who fixes it after.
- A u-chart of reports per commit makes sure the trend question is asked; surveillance needs a
  channel.

## Further reading {.unnumbered}

- IEC 62304:2006+A1:2015, clause 6 (software maintenance process) and clause 9 (software problem
  resolution process).
- ISO 13485:2016, clauses 8.2.1 (feedback), 8.2.2 (complaint handling), 8.2.3 (reporting to
  regulatory authorities), 8.4 (analysis of data) and 8.5 (improvement).
- ISO 14971:2019, clause 10 (production and post-production activities), and ISO/TR 24971:2020,
  its guidance.
- Regulation (EU) 2017/745 (the Medical Device Regulation), Articles 83 to 92 and Annex III:
  post-market surveillance and vigilance.

