# Maintenance and post-market {#ch40}

::: box-why
The day a release ships, the software stops being one thing. Main goes on, and every release a
site still runs is installed somewhere, with its own defects and its own SOUP. A defect found on
main becomes a question about all of them: which releases have it, which sites must be told, and
what a fix may change for a site that wants nothing else. This chapter writes MiniDAQ's maintenance
plan and makes its records answer those questions.
:::

**A day in the life.** A service engineer calls from a hospital whose scanner runs MiniDAQ 1.3.0.
After IT hardened the acquisition PC, the server no longer starts; the log shows it waiting at a
terminal nobody sees. Is this known? Does 1.3 get a fix, or must the site move to 2.0 and migrate
its configuration? Are the other three sites on 1.3 at risk? The developer finds MDQ-PR-073, fixed
on main two weeks ago. It does not say which releases have it, and nobody has decided whether 1.3
still gets fixes. The answer takes an afternoon of git history and a meeting.

**Before you start.** Chapter 13 (the regulatory landscape and post-market surveillance), Chapter 14
(IEC 62304, the problem reports and the SOUP list), Chapter 16 (ISO 13485, CAPA and internal
audits), Chapter 21 (root cause analysis) and Chapter 36 (git and the team workflow). Reading: about
3 hours. Exercises: 7 hours. Milestone: 3 hours. If time is short, do Exercise 40.3.

## A release is a promise

Before a release, a defect belongs to the code. After it, the defect also belongs to every
installed copy of every release that contains it. Those copies are not under your control. A site
runs the version it validated and changes it when its procedures allow, perhaps once a year. Three
things follow.

- **Every question has a version.** "Is it fixed?" means "is it fixed in the release this site
  runs, or in one it can move to?" That needs a record of which releases have the defect and which
  have the fix.
- **A fix has a cost for the site.** A new release means validating again, migrating
  configurations when an interface changed, and retraining when behavior changed. A fix inside a
  release full of features is a fix sites will not install.
- **Time keeps moving underneath.** The compiler, the operating system and every SOUP item are
  maintained by others, on their own schedule. A release secure on its ship day is not secure two
  years later unless its SOUP still receives fixes.

The standards organize this into two loops that meet in the software team:

- **Maintenance** is the software life cycle after release. IEC 62304 clause 6.1 asks for a
  *software maintenance plan*: how feedback is received, documented and evaluated, when feedback
  is a problem, how problem resolution (clause 9) is used, how modifications are made, and how SOUP
  is managed. Clause 6.2 analyzes a problem or modification for its effect on safety. Clause 6.3
  implements it with the same development process as before release.
- **Post-market surveillance** is the manufacturer's watch over the device in use. ISO 13485 asks
  for feedback (8.2.1), complaint handling (8.2.2), reporting to regulators (8.2.3), analysis of
  data (8.4) and corrective and preventive action (8.5). ISO 14971 clause 10 keeps the risk file
  current with post-production information. The EU and US regulations add their own obligations,
  listed in the table below (assumption: confirm with team which regulations apply to your product
  and who in the company owns each).

| Regulation | What it adds |
|---|---|
| EU MDR, Articles 83 to 86 | A post-market surveillance plan and periodic reports |
| EU MDR, Articles 87 to 92 | Vigilance |
| US 21 CFR 803 | Reports of adverse events |
| US 21 CFR 806 | Reports of corrections and removals |
| US Quality Management System Regulation, since February 2026 | Incorporates ISO 13485 |

The software team does not decide whether a problem is reportable or whether installed scanners
need a field action; the quality system does. The software team must give that decision what it
needs, quickly and correctly: what the problem does, whether it can lead to harm, which releases
have it, and what a fix would involve. Each answer is a record that either exists before the call
or is reconstructed under pressure.

MiniDAQ's development plan said four lines about maintenance. Thirteen releases later, CR-0033
and ADR 0039 add a maintenance plan with checked records behind it.

## The maintenance plan

`docs/regulatory/maintenance-plan.md` is a controlled document, version 1. It is short, because
most of what it needs is the existing development process. A change after release is a change
request, with requirements, tests and release checks like any other (SDP sections 3 to 8). The plan
adds only what exists after a release:

- **Feedback** (section 1). The sources, each becoming a problem report: complaints and service
  calls, the server's diagnostics (flight recorder, crash report, `tools/postmortem.sh` of Chapter
  21), run records marked incomplete without a reason, SOUP advisories and the vulnerability scan,
  reviews, audits and readers.
- **Evaluation** (section 2). Relevance to safety, affected releases, effect on the risk file, and
  the decision, in that order, before anything changes. A safety-relevant problem goes to the
  quality system the same day.
- **Supported releases** (section 3). A minor line is supported for 24 months from its `.0`
  release (assumption: confirm with team; a manufacturer sets this from its service commitments and
  the device's declared lifetime). A safety-relevant problem is then fixed in a patch of that line,
  and its SOUP stays under review.
- **Kinds of release** (section 4). What a patch, minor and major release may contain, and how a
  fix reaches a maintenance branch.
- **SOUP over the years** (section 5). Each item's end of support, and a plan for one that ends
  within the support period.
- **Trends** (section 6). The reports analyzed together at every minor release, with rules for when
  a pattern becomes a CAPA.
- **Retirement** (section 7). What is kept when support ends: the archive, and readers for every
  data format the release wrote.

SDP section 10 now points to it, and the design file lists it as evidence for feedback (ISO 13485
clause 8.2.1). The rest of this chapter is what each section requires of the records and tools.

## From a field report to a decision

A field report arrives as a symptom in the reporter's words: "the server does not start after the
IT update". The first job is a problem report that a developer can reproduce and an evaluator can
judge. Since Chapter 14, MiniDAQ's reports record how a problem was found, its item, its
description and its safety evaluation. Since Chapter 21, a closed one also records its root cause,
its category and why it escaped. Evaluation then answers four questions, in order.

**Is it relevant to safety, and why?** Against the risk file's hazards, not against intuition.
MDQ-PR-073's evaluation reads: "It happens at start-up, before the control API listens: the server
does not start, or names a wrong reason. No run is affected and nothing is signed with a wrong
key." The reasoning names the property that makes it harmless: it fails before anything starts. A
reviewer can check that, and a later change that breaks the property also breaks the argument.

**Which releases have it?** That needs the history (next section).

**Does the risk file change?** A new sequence of events, or a probability higher than assumed,
changes the risk file, with the fix's change request. A problem that reveals an unlisted hazard is
the most valuable feedback a product gets, and the most easily lost when the fix is quick.

**What is decided?** Fix it, in which kind of release; or release with it as a known anomaly, with
the decision and reason in the report. MDQ-PR-006, a port fault noticed up to 20 ms late, has been
open since Chapter 6 on purpose. Its decision was made for 0.3.0 and again for 1.3.0, weighing the
fix's cost. An open report with a recorded decision is not a failure of the process; one without
is.

The first three answers are the software team's; the quality system takes it from there. It
decides whether a problem is a complaint, whether and how fast it must be reported, and whether
installed devices must be corrected. Its deadlines are measured in days (assumption: confirm with
team how your company's complaint handling reaches the software team, and how fast).

### Which releases have it

"Which releases have the defect?" is a question about two commits: the one that introduced it and
the one that fixed it. A release has the defect when its tag contains the first and not the second.

Git answers "which tags contain this commit?" directly:

```text
git tag --contains 0891ec8          # every tag whose history holds the commit
git merge-base --is-ancestor 0891ec8 book-v1.3.0 && echo "1.3.0 has it"
```

Three details make it harder than it looks, and Exercise 40.3 works through each.

- **Finding the introducing commit.** The fix is known; what it fixes often is not. `git blame` on
  the fixed lines gives a candidate, not an answer: the defect may lie in what a commit did not do.
  MDQ-PR-073's key loader passed no callback, and the line that needed one was written in 1.3.0.
  `git bisect` with a reproducing test is reliable, when the test runs on old commits.
- **Merges.** A defect from a feature branch reaches main through the merge's second parent. A
  walk along first parents only, as `git log --first-parent` shows, never sees it.
- **Cherry-picks.** A fix copied to a maintenance branch is a new commit with a new id, so the
  question must also look for copies. `git cherry-pick -x` writes "(cherry picked from commit
  ...)" into the copy's message, the only link between the two. The maintenance plan therefore
  requires `-x`.

MiniDAQ's problem reports now record the answer in a field `affects`: the released versions that
contain the defect, or an empty list if it never reached a release. It is required from MDQ-PR-065,
the first report after 1.0.0, and for every open report. `tools/anomalies.py` checks it against
the releases in `CHANGELOG.md`, so a version never released cannot appear (SRS-MNT-001):

```{.python include="tools/anomalies.py" snippet="affects"}
```

The eleven values needed were found with `git merge-base --is-ancestor` between commits and tags.
Some are expected: MDQ-PR-070, the decoder slowdown caught by 1.3.0's release checks, has `[]`,
because the checks stopped the release until it was fixed. Some are not. MDQ-PR-072, a crash at
start-up when a board's bus cannot be opened, was found while building the product preset for
2.0.0-dev. Its `affects` runs from 0.5.0 to 1.3.0: nine releases had it, and none of their tests
opened a missing device. Each release's known anomalies now show the releases sharing each open
report, such as "0.1.0 to 1.3.0 (13 releases)" for MDQ-PR-006. A site reads that to decide whether
a known anomaly is news.

Back to the service engineer: the report now answers that MDQ-PR-073 affects 1.3.0 only. Whether
1.3 gets a fix, and in what, is the next section's subject.

## Patch, minor and major

The version number is a promise about what an upgrade costs a site. MiniDAQ follows the usual
meaning of the three numbers (Semantic Versioning states it precisely), and the maintenance plan
turns it into rules about content:

| Kind | May contain | May not contain |
|---|---|---|
| Patch (X.Y.Z+1) | Fixes of problem reports; a SOUP update within its version line for a security or anomaly fix; documentation corrections | A new or changed requirement other than one the fix needs; a change of a data format, the control API or the configuration schema; a new SOUP item; a new feature |
| Minor (X.Y+1.0) | Compatible additions: requirements, fields, commands | Anything that makes an existing client, configuration or file fail |
| Major (X+1.0.0) | Breaking changes, each with a migration path, named in the release notes | A breaking change without a migration path |

What a change does decides its kind, not why it was made. A fix that needs a new run-record field
is a minor release, even though a problem report caused it; a fix that renames a field is major.
Exercise 40.1 writes the rule, and its tests are mostly fixes that look like patches and are not.

MiniDAQ 2.0.0 was major because of two changes, both named in its release notes. CR-0029 removed
the simulator from the product build. CR-0030 renamed fields of the control API (version 3.0) and
the configuration schema (version 2.0). Each has a migration path: `docs/migration-2.0.md` lists
every renamed field, and `tools/migrate_config.py` (TL-49) converts a 1.x configuration and reports
what it changed. A site moving from 1.3 to 2.0 must migrate configurations, update control API
clients, and validate the new release. MiniDAQ 3.0.0 is major for the same reason: control API
4.0, configuration schema 3.0 and the list-mode format MDQ-L2 (Chapters 41 to 43), with
`docs/migration-3.0.md`. That is a reasonable price for new features and an unreasonable one for a
single fix. Supported release lines exist for that reason.

### Maintenance branches

A patch to a line that is no longer newest cannot come from main, which holds everything a patch
may not contain. The maintenance plan's answer is the usual one (Figure [](#fig-ch40-branches)):

- A maintenance branch, `release/X.Y`, starts at the tag of `X.Y.0` when the first patch is needed.
- A fix is made on main first, through the normal process, so the next release does not lose it.
  It is then cherry-picked to each supported branch with `git cherry-pick -x`, and the branch's
  full release checks run on the result.
- A fix that does not cherry-pick cleanly is rewritten for the branch and reviewed as a new change.
  The change request lists every branch the fix reached.
- Each patch release has its own release record, known anomalies and tag, like any other.

```{.figure #fig-ch40-branches src="book/figures/tikz/ch40/branches.tex" caption="A maintenance branch. The defect x came in before 1.3.0; the fix f is made on main and copied to release/1.3 with git cherry-pick -x, which names f in the copy's message. 1.3.0 is affected; 1.3.1 and 2.0.0 are not." alt="Diagram of two branch lines. The main line runs left to right with commits; the second is highlighted as x, the defect; a tag 1.3.0 follows; later a highlighted commit f, the fix; then a tag 2.0.0. A branch named release/1.3 leaves main at the 1.3.0 tag, runs parallel below, and has a highlighted commit fed by a dashed arrow from f, labeled cherry-pick -x: a new commit naming f in its message; a tag 1.3.1 follows on the branch. A note below says affected: 1.3.0 (has x, not f); not affected: 1.3.1 (has a copy of f), 2.0.0 (has f)." width="95%"}
```

Every supported line multiplies the cost of every fix: a cherry-pick, a review when it does not
apply cleanly, and a full release cycle. That cost is what the support period buys. Three lines at
once is common; ten is not sustainable. The period is a business decision with a safety argument
in it, recorded as an assumption until someone owns it.

MiniDAQ has never made a patch release. Would MDQ-PR-073 get one? Line 1.3 is supported until
2028-11-15. But the problem is not relevant to safety, and the plan promises patches only for
problems that are. Other fixes ship with the next release the line's sites take. So the engineer's
answer is: no 1.3.1, a documented workaround, and the fix in 2.0.0. The workaround stores the key
unencrypted, protected by its file's permissions, as the server now suggests. That changes the
threat model, so it goes to the site with a condition. The site confirms that only the service's
user and the administrators can read the file, and the security risk assessment (Chapter 17)
records the change. A different evaluation would give a different answer, which is why the
evaluation is recorded first.

## SOUP over the years

Chapter 14 made the SOUP list review each item's known anomalies before every minor release. That
answers "is the version we ship known to be defective?" It does not answer "will its supplier still
fix it next year?" For a product used for ten years, that matters more.

MiniDAQ's own list had a case to find. Every shipped server linked the platform's OpenSSL 3.0.13
from Ubuntu 24.04. The OpenSSL project supported 3.0, a long-term support release, until
2026-09-07. The SOUP reviews of 1.2, 1.3 and 2.0 kept reading the project's advisories as the
source of fixes, two months after the project stopped making them. No check failed, because nothing
asked.

MiniDAQ was not shipping unsupported software. Ubuntu 24.04 is a long-term support distribution:
Canonical backports security fixes to its `openssl` package until 2029, and longer with Expanded
Security Maintenance. MiniDAQ's OpenSSL supplier is the distribution, and its date is the one that
matters. But that was a decision, and it was recorded nowhere. (MiniDAQ 3.0 then moved to Ubuntu
26.04 and OpenSSL 3.5, which its project supports until 2030: CR-0043.)

The SOUP list now records, for each shipped item, a row `Support ends`: a date, or "no announced
end" with the date it was checked. An item whose support ends within the support period, measured
from its last review, also needs a row `End-of-support plan`. `tools/check_soup.py` checks both
(SRS-MNT-002):

```{.python include="tools/check_soup.py" snippet="support"}
```

OpenSSL's plan, decided with CR-0033, said three things; MiniDAQ 3.0 carried out the last two with
CR-0043:

1. Fixes came through the distribution's backports, so the known-anomaly review read Ubuntu's
   security notices for `openssl` first and the project's advisories as information.
2. The move to OpenSSL 3.5, the project's current long-term support release (supported until
   2030-04-08), was to come with the next platform definition on the next Ubuntu LTS, as a SOUP
   change with its own change request.
3. That change request was to check every OpenSSL call MiniDAQ makes against 3.5. CR-0043 did so
   for its 72 functions.

nlohmann/json has no announced end. Its project maintains the latest release only, and a fix
arrives as a new release that MiniDAQ adopts by change request, as CR-0002 did for 3.12.0
(assumption: confirm with team which support contract the product's platform includes; that
decides the OpenSSL date).

Three patterns cover most SOUP over a long life, and each has a cost:

- **Upgrade within the supported versions.** Cheapest per step, but the steps never stop, and
  each is a change with its verification.
- **Rely on a long-term maintainer:** a distribution, a support contract, or a vendor's long-term
  branch. The question moves to the maintainer's dates and a contract someone must keep paying.
- **Freeze and own it.** Keep the version and fix what matters yourself. Sometimes the only option
  deep in a validated system, it makes you that SOUP's supplier.

None is free, and the worst choice is not choosing. The check raises the question at every review,
while there is still time to plan.

## Reading the problem reports together

A quality system also asks what the reports say together. Does one kind of defect keep escaping,
or one part keep failing? Do the checks find problems before or after release? ISO 13485 calls
this analysis of data (clause 8.4), and CAPAs should come from it, not from the last memorable
incident.

MiniDAQ has 73 problem reports, 54 with a root cause analysis. `tools/pr_trends.py` (TL-50) reads
them together (SRS-MNT-003). The first question is the hardest: which release does a report belong
to? A date is not enough. Several releases were made on the same day (1.2.0 and 1.3.0 on
2026-11-15), so a problem found by 1.3.0's checks was found on 1.2.0's release day. The tool uses
the record's history instead: a report counts in the first release whose tag contains the commit
that added it to `problem-reports.json`.

The second question is each window's size. Ten problems in a release of 60 commits differ from ten
in one of 10. The tool takes the commits between two release tags as the window's exposure, gives
reports per 100 commits, and draws a u-chart, the control chart for event counts per unit of
varying size:

```{.python include="tools/pr_trends.py" snippet="u-chart"}
```

The limit is wider for a small window, where a few reports make a large rate by chance. Figure
[](#fig-ch40-uchart) shows MiniDAQ's windows.

```{.figure #fig-ch40-uchart src="book/figures/plots/ch40/uchart.py" caption="MiniDAQ's problem reports per 100 commits in each release window, with the mean and the u-chart's upper control limit for the window's size. Two windows are above their limits: 0.3.0, when the reports file was created and the problems found before it were recorded at once, and 0.4.0, when Part IV's new checks started finding problems." alt="Bar chart of reports per 100 commits for the release windows 0.1.0 to 1.3.0 and 2.0-dev, with the number of reports on each bar. 0.1.0 and 0.2.0 have none. 0.3.0 has 14 reports, about 67 per 100 commits, and 0.4.0 has 20, about 36; both bars are in the alarm color and above a dashed step line, the upper limit, which varies between about 34 and 60. The other windows are between 3 and 29 per 100 commits, under their limits; a dotted line marks the mean, 17.6." width="100%" inputs="measurements/ch40/trends.txt"}
```

Two windows are above their limits, and neither says that the product got worse.

**0.3.0** is an artifact of recording. The problem reports file was created in Chapter 14, during
0.3.0's development. The nine problems found before it, in Chapters 6 to 12, were recorded then,
beside the five Part III found. The windows of 0.1.0 and 0.2.0 are empty because there was no
file, not because there were no problems. A trend tool counts records, and a change in record
keeping looks exactly like a change in what is recorded.

**0.4.0** is a change in the checks. Part IV added property-based tests, a coverage review of each
software item, system tests through the real server, and release checks as one script (Chapters 18
to 21). Twenty problems were recorded, seven by the release checks and seven by CI. New checks find
old defects: a rate that rises when the checks improve is the checks working. A control chart's
signal is a reason to look for the cause, and here the cause is known and good.

The other tables of `measurements/ch40/trends.txt` say more about the process than the code. Their
classes are `tools/pr_trends.py`'s, not Chapter 37's keyword rules, so the two tables do not match
class for class. Of the 73 reports:

- 24 were found by the release checks, 18 by CI, 10 by reviews and audits, 9 by tests, 9 during
  development (in a chapter's design or code, by none of these) and 3 by measurements.
- By root cause, process (16) and test (13) outnumber code (12) and tool (12). Most problems were
  in how the work was checked, not in what it did.
- Nine of the eleven reports with `affects` reached at least one release. The seven closed ones
  name in their escape fields the check that would have caught each. The other two, MDQ-PR-006 and
  MDQ-PR-064, are open known anomalies with recorded decisions.

The release checks, run a dozen times, found a third of everything. The long, slow checks before a
release find what the per-commit checks do not: the soak, the regression gate, the stress run under
ThreadSanitizer and the coverage review.

The plan's section 6 turns this into decisions at each minor release. Each of these is evaluated
for a CAPA, and the evaluation recorded in the internal audit:

- a window above its limit;
- a root cause category with three or more reports in one window;
- a problem that reached a release by the same escape as an earlier one.

The u-chart does not decide; it makes sure the question is asked.

The measure has two limits. Commits are a rough exposure: one commit can hold a chapter and
another a typo, and MiniDAQ's history was rewritten once, compressing its first windows. And the
"found by" classification uses rules on the report's text. The tool therefore lists them, in order,
where they can be read and argued with:

```{.python include="tools/pr_trends.py" snippet="found-by"}
```

## MiniDAQ from 1.0 to 2.0

MiniDAQ's own history since 1.0.0 is short, and it holds most of this chapter.

**Release 1.0.0** (2026-11-08) shipped with a recorded deviation. The soak's latency criterion,
ACC-04, failed in 2 of 180 intervals. MDQ-PR-064 stayed open, with a decision to find the cause
with a finer measure before judging the limit again. A known anomaly with a decision is a
legitimate state of a release; the record makes it legitimate.

**The independent review of 1.0.0** found two process problems in releases already made.
CAPA-0002's effectiveness check, due at 0.4.0, had never been made, yet the release records of
0.9.0 and 1.0.0 said "No CAPA is open" (MDQ-PR-065). And fifteen controlled documents were
released with the status "draft for review" (MDQ-PR-066). Their fixes were checks:
`tools/check_capa.py` fails on an overdue effectiveness check, and the design file check fails on a
draft document in a release. Their `affects` fields name the releases with wrong records, which is
all a fix of a record can do for a release already made.

**Release 1.3.0** (2026-11-15) added time markers and signed run records. Its release checks found
the decoder 16% slower than in 1.2.0 and stopped the release until it was fixed (MDQ-PR-070,
`affects: []`). Its coverage review found that `verify-run` threw on a signed record with a field
of the wrong type (MDQ-PR-071). The review after the release found that the server waited for a
passphrase on a terminal when its key was encrypted (MDQ-PR-073). Both affect 1.3.0.

**2.0.0-dev** made the breaking changes once, with migration paths, and found MDQ-PR-072 on the
way, a crash nine releases old.

One part of the 2.0 roadmap did not happen. It set an errata window of four to six weeks after
1.0.0, for user reports to go into 1.0.x patch releases. It was dropped, because no user had a way
to report anything: there was no errata page and no issue template yet. Every problem report since
1.0.0 came from reviews, audits and the project's own checks. That is the post-market lesson in its
smallest form: surveillance needs a channel. A quiet field is not a safe field until someone has
made it possible to speak.

## Telemetry and service logs

What the software leaves behind after a failure is the evidence maintenance starts from, and it
is designed before release. MiniDAQ leaves four kinds, each from an earlier chapter:

- **The run record**, with its integrity verdict, time base verdict and signature: what was
  acquired, how, and whether it is complete (Chapters 15, 25 and 38).
- **The audit trail** of commands and state changes, with who and when (Chapter 7).
- **The flight recorder and crash report**: the last events, the version and build ID, and a
  stack, written on failure (Chapter 21, ADR 0016). `tools/postmortem.sh` gathers them into one
  file a service engineer can send.
- **The status** from the control API, including every port's counters and each board's clock
  (Chapters 9, 22 and 38).

MiniDAQ does not send any of it anywhere by itself. A product that reports usage or failures from
installed devices ("telemetry") needs several things, each a project of its own:

- a channel through the hospital's network;
- a legal basis for every field it sends;
- a guarantee that no patient data leaves;
- security for the channel itself (Chapter 17);
- a team that reads what arrives.

Many manufacturers do it, and it is a decision of the product, not of the acquisition software
(assumption: confirm with team whether the product collects data from installed devices, and how it
reaches the software team). Whatever the channel, Chapter 21's rule holds: a log nobody designed
for a question will not answer it.

::: box-mistakes
- **Fixing main and calling it done.** Sites run releases. A fix is done when every supported line
  that needs it has it, or the decision not to is recorded.
- **"Which releases have it?" answered by dates.** Same-day releases, branches and cherry-picks
  make dates wrong. Use the tags that contain the introducing commit and not the fix or a copy.
- **A cherry-pick without `-x`.** The copy is a stranger to its original, and "does this branch
  have the fix?" has no answer in the history.
- **A patch release with a feature in it.** A site that wanted only the fix must validate the
  feature, and may install neither.
- **Following first parents only.** A defect from a merged branch is invisible there.
- **Reviewing a SOUP item's anomalies and not its end of support.** Fine today says nothing about
  who fixes it tomorrow.
- **Reading a trend without its exposure.** Twice the reports in a window twice as long is no
  change.
- **Taking a control chart's signal as a verdict.** A new check or way of recording raises the
  count; the signal says look, not blame.
- **Letting the software team decide vigilance.** Reportability is the quality system's decision;
  give it the facts the same day.
- **Assuming a quiet field is a safe one.** No reports from sites can mean no way to report.
:::

## What this leaves out

The quality system's side is left out: complaint procedures, MDR surveillance plans and periodic
safety update reports, vigilance deadlines, field safety actions and recalls. So are post-market
cybersecurity, installed-base management, support contracts, post-market clinical follow-up,
methods beyond the u-chart, and retiring a product line. ISO/TR 24971 (clause 10), the MDR, the
FDA's regulations and guidance, and Montgomery's book in the further reading cover each.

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

- After a release, every defect is a question about each installed release: which have it, which
  will carry the fix, and what the fix costs a site.
- IEC 62304 clause 6 asks for a maintenance plan. Most of it is the development process; the rest
  is feedback, evaluation, supported releases, kinds of release, SOUP and trends.
- The software team evaluates safety, affected releases and the risk file; the quality system
  decides complaints, vigilance and field actions.
- A release has a defect when its tag contains the introducing commit and neither the fix nor a
  cherry-pick of it. MiniDAQ records this as `affects`, checked by `docs.anomalies`.
- Patch releases carry fixes, minor releases compatible additions, major releases breaking changes
  with a migration path. Maintenance branches receive fixes cherry-picked from main.
- Each shipped SOUP item records when its support ends. OpenSSL 3.0 left its project's support on
  2026-09-07, and MiniDAQ relied on the distribution's backports until the move to 3.5.
- `tools/pr_trends.py` places each report in its release window by its record's history. Its
  u-chart shows two signals, both from changes in the checks and the records.
- Release checks found a third of MiniDAQ's 73 problems; process and test causes outnumber code.
- Surveillance needs a channel: the errata window was dropped because nobody could report.

## Further reading {.unnumbered}

- IEC 62304:2006+A1:2015, clause 6 (software maintenance process) and clause 9 (software problem
  resolution process).
- ISO 13485:2016, clauses 8.2.1 (feedback), 8.2.2 (complaint handling), 8.2.3 (reporting to
  regulatory authorities), 8.4 (analysis of data) and 8.5 (improvement).
- ISO 14971:2019, clause 10 (production and post-production activities), and ISO/TR 24971:2020,
  its guidance.
- Regulation (EU) 2017/745 (the Medical Device Regulation), Articles 83 to 92 and Annex III:
  post-market surveillance and vigilance.

