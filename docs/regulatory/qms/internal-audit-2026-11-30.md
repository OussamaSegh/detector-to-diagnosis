# Internal audit 2026-11-30: plan and practice before release 3.0.0

Version 1 (MiniDAQ 3.0.0-dev). Status: draft, for acceptance with the approvals of release 3.0.0.

| Field | Value |
|---|---|
| Scope | Design and development of MiniDAQ since release 2.3.0 (tag book-v2.3.0) up to the release candidate of 3.0.0: the changes of the release (CR-0040 to CR-0052), problem resolution (MDQ-PR-107 to MDQ-PR-122), CAPA-0008's effectiveness, the SOUP review, document control and approval, the CI of `main`, the work of the parallel workstreams and its merge, and the privacy rule on committed evidence |
| Criteria | The [SDP](../sdp.md) version 26 (section 8, item 9: an internal audit before each minor or major release; section 5: before and after a push), the [maintenance plan](../maintenance-plan.md) (section 6, trends), the [CAPA procedure](../capa/README.md), the [change control procedure](../changes/README.md), the [roadmap of 3.0.0](../../ROADMAP-3.0.0.md), the privacy rule of `CLAUDE.md`, and the clauses of ISO 13485:2016 that the [design file](design-file.md) maps |
| Method | Every commit since book-v2.3.0 against the commit policy (`tools/check_commits.py`); every controlled document against its version at release 2.3.0 (`tools/design_file.py --check --since book-v2.3.0`); every change request's status against the commits on `main`; every CAPA (`tools/check_capa.py`); `tools/pr_trends.py` for the window of 3.0.0; the failed CI runs of `main` since book-v2.3.0, read with the GitHub API; `tools/evidence_paths.py check`; the hand-backs of the workstreams and of the three reviews of the release candidate |
| Auditor | The assistant of the integration thread, which merged most of the window's changes, for the book's author: the limit on independence of the earlier audits applies, eased in this window by the three independent reviews of the release candidate. The software lead's acceptance of this audit is the review of it. |

It is held before the release checks of 3.0.0 that the release record cites, as SDP section 8,
item 9 asks.

## Findings

| ID | Requirement | What was found | Classification | Action |
|---|---|---|---|---|
| O-1 | SDP 5: every change reviewed, the review recorded in the commit | 103 commits since book-v2.3.0 before this audit's own: `tools/check_commits.py . book-v2.3.0..HEAD` reports 0 problems under commit policy 4. Every merge of a workstream names the agent-gate items left for a person and records their review. | Observation | None |
| O-2 | SDP 5, before and after a push; SDP 8: a green CI before a tag | `ci` failed on five commits of `main` in the window (a48f9f2, 9d26544, a91bf97, 53e9544, 1cf3e4c), each read before the next push and fixed in the next commit; `pages` failed on 58a3f75 and 077534e because it builds the 2.3.0 tag on the new platform (MDQ-PR-119, fixed); `perf` failed once on 58a3f75 against a base built for another instruction set (MDQ-PR-115). From 0413cb0 every workflow of `main` is green. Merges of the workstreams were tested by a CI run dispatched on the integration branch before `main` moved. | Observation | None |
| O-3 | ISO 13485 4.2.4: changes to documents identified | `tools/design_file.py . --check --since book-v2.3.0`: 20 clauses, 31 controlled documents, no controlled document changed without a new version. | Observation | None |
| O-4 | ISO 13485 4.2.4: documents approved before issue | Drafts at the audit: the SDP version 26, the SRS version 46, the SOUP list version 36, the architecture description version 33, the intended use version 5, the risk management plan version 4, the threat model, the system test plan, the agent workflow validation and the installation guide. Approvals are given by the coordinator under the software lead's standing delegation. | Observation | Their approval before the release checks |
| N-1 | Change control procedure: a change request records its implementation | Five change requests were still "approved", with no commit named, although their changes were on `main`: CR-0040 (Part XII, merged in ce9fd68) and CR-0044 to CR-0047 (Theme M, merged in d246ef9). The workstreams implemented them on their branches and the hand-backs said so, but the status was never written on a branch that reached `main`, and the merges did not check it. `docs.changes` cannot see it: an approved request without commits is a valid state. | Minor nonconformity | Corrected in 4cc22c8. No CAPA: one cause in one window, the merge of parallel workstreams, which ends with this release (3.0.0 is the last); before the release checks, every request named in the release's CHANGELOG is checked for its status |
| O-5 | Change requests: verification as planned | CR-0040 planned `ctest -L gpu` on a machine with a GPU; no GPU was available, and the GPU tests have never run on one (MDQ-PR-121, open). The CUDA path is compiled in CI, and its CPU twin and boundary tests run on every change. | Observation | The release record states the limitation; MDQ-PR-121 stays open |
| O-6 | CAPA procedure: effectiveness checked when due | CAPA-0008 is due at 3.0.0: the evidence of 2.3.0 and 3.0.0 committed with `docs.evidence_paths` passing and no hand edit for a path, and no problem report with the cause "evidence names a path of the machine". 2.3.0's evidence passed; `tools/evidence_paths.py check .` passes now; no report of the window has that cause (MDQ-PR-107 is counted under the CAPA, as its record says). | Observation | Judged in the release record of 3.0.0, which closes CAPA-0008 if its evidence holds |
| O-7 | SDP 7, maintenance plan 6: problem resolution and trends | `tools/pr_trends.py`: the window has 16 reports in 103 commits, 15.5 per 100 against an upper limit of 31.2, no signal. By cause: seven "tool", three "process", three "requirements", one "test". Four of the tool reports (MDQ-PR-113 to MDQ-PR-116) come from the planned move to Ubuntu 26.04 (CR-0043) and were found by CI before any release; MDQ-PR-111, MDQ-PR-118 and MDQ-PR-120 are requirements stated more loosely than verified or than safe, each found by a review and fixed under a change request. | Observation | None further: the requirements reports have three different subjects, each closed with a change request |
| O-8 | Problem resolution: open reports before a release | Open: MDQ-PR-096 (the soak's latency, closes on the release soak or with a decision), MDQ-PR-121 (O-5) and MDQ-PR-122 (a hot board not faulted within 60 s once under ThreadSanitizer, treated as safety relevant until its cause is known). | Observation | MDQ-PR-122 is investigated and resolved before the release checks: closed with the merge of its fix, the cause in the client (`minidaq_ctl` dropped events that came before the response of subscribe), not in the fault path, so not safety relevant; MDQ-PR-096 is judged on the release soak |
| O-9 | Risk management: the classification reviewed when hazards change | H-18 (CR-0047) is serious before the controls outside the software. CR-0050 made the risk file and `docs.risk` carry the severity after those controls and the items of each hazard; the review of the release candidate challenged the rationale, and CR-0051 rested it on the intended use, which now excludes quantitative decisions. Every item stays class B; the Opus review of 3.0.0 is asked to challenge it again. | Observation | None |
| O-10 | SDP 7.3, the SOUP list: known vulnerabilities assessed | The review for MiniDAQ 3.0 (SOUP list version 36) covers OpenSSL 3.5.5 with OpenSSL's own advisories (MDQ-PR-109) and the optional CUDA, OpenMP and PyTorch items (1d48d35). `docs.soup` requires the review before release 3.0.0 in the release commit (MDQ-PR-108). | Observation | The review before release, in the release commit |
| O-11 | Security: the threat model follows the interfaces | Control API 4.0 (CR-0044), the data root (CR-0048, T-58, RC-62) and the CodeQL filter of `cpp/path-injection`, whose invariant `DataRoot.EveryPathMemberOfTheConfigurationSchemaIsConfined` enforces. `docs.threats` passes; CodeQL is green on ec99930. | Observation | None |
| O-12 | Roadmap 2.3.0, Theme I (the audit of 2.3.0, O-10): photos under the photo policy | The author has not yet recorded reading the license pages of the book's two photos; the session's network does not reach them. 3.0.0 is the edition offered for sale. | Observation | The author reads the two pages before the release of 3.0.0 |
| O-13 | `CLAUDE.md`, privacy | `tools/evidence_paths.py check .` reports 0 problems; no workstream committed a personal name, an address other than a no-reply one, or a path of a machine. | Observation | None |

## Conclusion

One minor nonconformity, corrected with this audit: five change requests were implemented on
`main` without their status (N-1). MDQ-PR-122 was resolved before the release checks (O-8). CAPA-0008
is judged in the release record. The steps that rest on a person are the approval of the draft
documents (O-4), this audit's acceptance, and the author's reading of the two photos' license
pages (O-12).

## Document history

| Version | Change |
|---|---|
| 1 | First version, before the release checks of 3.0.0; accepted with the approvals of release 3.0.0. |
