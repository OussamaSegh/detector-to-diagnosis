# MiniDAQ threat model

Version 23 (MiniDAQ 3.0.0). Status: approved as a correction after release 3.0.0, 2026-12-24, given by the coordinator under the software lead's standing delegation (2026-11-15 and 2026-11-23), in writing on 2026-12-24 at 00:25 UTC; written for CR-0057. Version 22 was approved for release 3.0.0, 2026-11-30, given by the coordinator under the software lead's standing delegation (2026-11-15 and 2026-11-23), in writing on 2026-11-30 at 07:00 UTC. Version 19 was approved for release 2.2.0, 2026-11-24, given by the author (software lead) in writing on 2026-11-24 at 08:25 UTC. Version 18 was approved for release 2.0.0, 2026-11-16, given by the coordinator under the software lead's standing delegation of 2026-11-15.

This document records the security analysis of MiniDAQ: what is worth protecting, who could
attack it and how, which threats the software counters and which it leaves to the site, and
how vulnerabilities in MiniDAQ and in its SOUP are found and handled after release. It follows
the activities that IEC 81001-5-1 and the FDA's premarket cybersecurity guidance expect of a
threat model and of vulnerability management, for a teaching project; it is not a document of
any manufacturer's quality management system and does not reproduce either text. In a real product,
the software's threat model is part of the scanner's security risk assessment, and the
environment of section 6 is the scanner's, not an acquisition PC's (assumption: confirm with
team how your scanner's security risk file is organized).

The machine-readable part is [threats.json](threats.json): the elements of the data flow
diagram and one entry per threat. The test `docs.threats` (`tools/check_threats.py`) checks
that every element is analyzed for every STRIDE category that applies to it, that every
mitigated threat names requirements that exist and are verified, and that the risk controls it
names exist in [hazards.json](../risk/hazards.json). It cannot tell whether a threat is missing:
that is the review of section 9.

## 1. Scope and assets

The scope is the software of the [intended-use statement](../intended-use.md): `minidaq_server`,
`minidaq_ctl` and the libraries they are built from, as installed on an acquisition PC that is
connected to the detector's readout boards. The PC's operating system, the detector firmware and
the reconstruction software are outside the scope; section 6 states what MiniDAQ assumes of
them.

| Asset | Why it matters | Property to protect |
|---|---|---|
| A scan in progress | Stopping it, or acquiring it with altered settings, means a repeated scan and its dose, or a quantitation error (hazard H-08). | Integrity of control, availability |
| The acquired data (list-mode files, run records) | Reconstruction and quantitation rely on it. | Integrity; confidentiality is low, since it carries no patient identity |
| The configuration | Decides how coincidences are formed. | Integrity |
| The calibration tables | Decide each crystal's energy and time, and so which events the windows keep (hazard H-11, Chapter 26). | Integrity |
| Tokens, the start-up token, the TLS private key | Whoever holds an operator token controls the acquisition. | Confidentiality, integrity |
| The signing keys (release 1.3.0): the server's run key, the calibration procedure's key, the QC key | Whoever holds one can sign a run, a table or a report that every reader then trusts (ADR 0034). | Confidentiality of the private keys; integrity of the public keys installed at the readers |
| The audit trail | Evidence of who did what, for an investigation. | Integrity, availability |
| Crash reports and the flight recorder's events | Evidence of what the server did before a failure, for an investigation (Chapter 21). | Integrity, availability; confidentiality is low, since they hold no token and no patient data |

MiniDAQ holds no patient identity or other personal health data (Chapter 12): the link between a
scan and a patient is made by the scanner's software. That keeps most confidentiality threats
small; it does not make the software's security unimportant, because the main risk is to the
scan, not to data.

## 2. Data flow diagram and trust boundaries

![MiniDAQ's data flow diagram](dataflow.svg)

The source is [dataflow.dot](dataflow.dot); its node names are the element ids of
`threats.json`, and `tools/check_threats.py` checks that the two agree. The trust boundaries:

- **Control port.** Everything that arrives on the control port is untrusted until the
  connection has authenticated. Before Chapter 17 any process that could reach the port could
  stop a scan; the requirements of section 5 move the boundary from "can connect" to "holds a
  token with the right role".
- **Detector link.** Readout packets are untrusted in form (they are decoded defensively, and
  fuzzed) but trusted in origin: the protocol has no authentication, and the link is assumed
  to be physically controlled (section 6).
- **The operator's account on the acquisition PC.** The server's files (configuration, tokens,
  key, data, audit trail) are protected by the operating system's file permissions. Whoever
  runs as the operator, or as root, is inside the boundary; MiniDAQ cannot defend against them
  and does not try.
- **Root on the acquisition PC, and the way software reaches it (Chapter 25).** The installed
  programs, the update state and the trusted public keys are writable by root only;
  `minidaq_update` runs as root, outside the slots it writes. A bundle crosses from the
  manufacturer to the PC on a download or a removable medium and is untrusted until its
  signature verifies; everything in it is trusted only through the signed manifest.

## 3. STRIDE analysis

Each element was analyzed for the STRIDE categories that apply to its kind: an external entity
for spoofing and repudiation, a process for all six, a data store for tampering, repudiation,
information disclosure and denial of service, and a data flow for tampering, information
disclosure and denial of service. The table summarizes `threats.json`, which has the full
statements and notes. A status is one of:

- **mitigated:** requirements of the SRS counter the threat, and their tests pass;
- **environment:** the threat is countered by the site, under an assumption of section 6;
- **accepted:** the residual risk is accepted, with the reason in the note;
- **not applicable:** the category has no meaning for this element, with the reason.

| Element | S | T | R | I | D | E |
|---|---|---|---|---|---|---|
| client (external) | T-01, T-02: mitigated | | T-03: mitigated | | | |
| detector (external) | T-04: environment | | T-05: n/a | | | |
| server (process) | T-06: mitigated | T-07, T-58: mitigated | T-08: mitigated | T-09: accepted | T-10, T-11: mitigated | T-12: mitigated |
| control (flow) | | T-13: mitigated | | T-14: mitigated | T-15: environment | |
| readout (flow) | | T-16: environment | | T-17: accepted | T-18: mitigated | |
| config (store) | | T-19: mitigated | T-20: mitigated | T-21: accepted | T-22: mitigated | |
| tokens (store) | | T-23: mitigated | T-24: n/a | T-25: mitigated | T-26: accepted | |
| listmode (store) | | T-27: mitigated | T-28: mitigated | T-29: environment | T-30: mitigated | |
| audit (store) | | T-31: environment | T-32: n/a | T-33: mitigated | T-34: accepted | |
| crashreport (store) | | T-35: environment | T-36: n/a | T-37: accepted | T-38: accepted | |
| release (external) | T-39: mitigated | | T-40: mitigated | | | |
| bundle (flow) | | T-41: mitigated | | T-42: n/a | T-43: accepted | |
| updater (process) | T-44: environment | T-45: mitigated | T-46: mitigated | T-47: n/a | T-48: mitigated | T-49: mitigated |
| slots (store) | | T-50: environment | T-51: mitigated | T-52: n/a | T-53: mitigated | |
| calibration (store) | | T-54: mitigated | T-55: mitigated | T-56: accepted | T-57: mitigated | |

Of the 58 entries, 34 are mitigated, 8 rely on the environment, 9 are accepted and 7 are not
applicable. Four of the mitigated entries are mitigated only in part, and their remainder is a
recorded gap of section 7: T-27 and T-54 (a CRC detects damage, not a deliberate change), T-06
(on loopback without TLS) and T-03 (a shared token names a group, not a person).

## 4. Attack tree: stop a running scan

The threat with the highest risk is H-08: someone who is not the operator stops a scan or
changes its settings. The tree lists the ways to reach that goal; an attacker needs one branch
(OR) or every child of a node (AND). The leaf says what blocks it.

```text
Stop or reconfigure a running scan                                OR
├── 1. Send stop or configure on the control API                  AND
│   ├── 1.1 Reach the control port                                OR
│   │   ├── 1.1.1 From a process on the acquisition PC
│   │   │         blocked by: nothing (loopback is always reachable)
│   │   └── 1.1.2 From the network
│   │             blocked by: TLS and tokens beyond loopback (SRS-SEC-005)
│   └── 1.2 Hold an operator token                                OR
│       ├── 1.2.1 Guess one
│       │         blocked by: 256 random bits (SRS-SEC-009); an unknown
│       │         token closes the connection (SRS-SEC-002)
│       ├── 1.2.2 Use an observer token
│       │         blocked by: error forbidden (SRS-SEC-003)
│       ├── 1.2.3 Read it on the network
│       │         blocked by: TLS 1.3 (SRS-SEC-006)
│       ├── 1.2.4 Pose as the server to collect it
│       │         blocked by: certificate check (SRS-SEC-007);
│       │         gap on loopback without TLS (T-06, section 7)
│       ├── 1.2.5 Read the start-up token or a client's token file
│       │         blocked by: mode 0600 in a 0700 directory (SRS-SEC-009);
│       │         open to the operator's account (section 6)
│       ├── 1.2.6 Add a token to the token file
│       │         blocked by: owner-only files (SRS-SEC-008);
│       │         open to the operator's account (section 6)
│       └── 1.2.7 Take it from the audit trail or a log
│                 blocked by: never recorded (SRS-SEC-002)
├── 2. Stop the server process
│         blocked by: the operator's account or root needed (section 6)
├── 3. Make the run fail                                          OR
│   ├── 3.1 Flood the detector port
│   │         detected: losses counted, run incomplete (SRS-RDO-011,
│   │         SRS-CTL-030); the link is closed (section 6)
│   └── 3.2 Fill the disk
│             detected: a write fault the operator sees (SRS-OUT-005);
│             not blocked where other users share the disk (section 7)
└── 4. Keep the operator from controlling the scan                OR
    ├── 4.1 Hold every client slot
    │         blocked by: the authentication deadline (SRS-SEC-004)
    └── 4.2 Flood the control port
              blocked by: the network's rate limit (section 6); the
              acquisition does not depend on the control thread
```

Every branch now ends in a requirement, in an assumption of section 6, or in a detection. Branch
1.1.1 together with 1.2.5 is the residual risk of H-08: an attacker who already runs as the
operator. Branch 3.2 is blocked by nothing: it is detected, and recorded as a gap. Branches
3 and 4 do not make a scan silently wrong; they make it fail visibly, which is the protection of
hazard H-01 against data loss, not a security control.

## 5. Security requirements

The threats that MiniDAQ mitigates itself led to the requirements SRS-SEC-001 to SRS-SEC-010
([SRS, section 2.13](../srs.md#213-security-sec)). They implement the risk controls RC-21 to RC-24
and RC-62 of hazard H-08, and their design is recorded in
[ADR 0014](../../adr/0014-control-api-authentication-and-tls.md). In short:

- **Authentication (SEC-001, SEC-002, SEC-008, SEC-009).** Bearer tokens of 256 random bits,
  sent in an `auth` command; the server keeps only their SHA-256 hashes and compares in
  constant time; an unknown token closes the connection.
- **Authorization (SEC-003).** Two roles. An observer may read the status; an operator may also
  configure, start, stop and reset. A command the server does not know needs the operator role,
  so a command added later is protected until someone decides otherwise.
- **Confidentiality and integrity on the network (SEC-006, SEC-007).** TLS 1.3 only; the client
  verifies the server's certificate and name before it sends a token.
- **Paths a client gives (SEC-010, CR-0048).** The output directory, the calibration table and
  the real-time profile of a `configure` must be below the server's data root (`--data-root`, or
  its working directory); `..` and links that leave it are refused (T-58). This is an invariant
  of the control protocol: **no file path from a client is used outside the data root.** CodeQL's
  `cpp/path-injection` query is filtered on it, because its alerts are the paths the operator
  gives on the server's command line; a change that adds a path to the protocol confines it, or
  removes the filter, and `DataRoot.EveryPathMemberOfTheConfigurationSchemaIsConfined` fails
  until it does.
- **Secure defaults (SEC-004, SEC-005).** No tokens means no start, unless authentication is
  turned off explicitly, which is allowed only on loopback; binding beyond loopback needs TLS
  and tokens; a connection that does not authenticate within 10 s is closed. The server makes a
  start-up operator token and writes it where `minidaq_ctl` of the same user finds it, so the
  secure default costs a local user nothing.

## 6. Environment assumptions and accompanying documentation

The risk control RC-25 of H-08 is this section. Its text is written for the accompanying
documentation (the instructions for use and the installation instructions) and is inspected
there before each release. The text below is the book's proposal (assumption: confirm with team
what your scanner's instructions for use say and who approves them).

> **Security of the acquisition PC.** MiniDAQ protects the control of the acquisition against
> other users and against the network. It cannot protect against anyone who uses the operator's
> account on the acquisition PC, or the administrator's account. The site shall:
>
> 1. restrict the operator's account on the acquisition PC to the people who operate the
>    scanner, and protect it with the site's access control;
> 2. not give other users of the PC access to the operator's files, in particular to the token
>    files, to the server's TLS private key and to the directory of the start-up token;
> 3. connect the detector's readout link only to the acquisition PC, point to point or on the
>    scanner's own network, and not to the site's network;
> 4. expose the control port only on the scanner's dedicated network, behind the site's
>    firewall, with TLS and tokens configured; never on a network that the public or the
>    hospital's guests can reach;
> 5. on a PC with more than one user account, configure TLS also on loopback, so that a client
>    sends its token only to the real server;
> 6. give each operator a personal token where the audit trail must identify people, and
>    revoke a token by removing its entry from the token file and restarting the server;
> 7. keep the software and its platform at the versions that the manufacturer releases, and
>    apply security updates that the manufacturer announces.
> 8. keep the acquired data on a file system that other users of the PC cannot fill, such as a
>    partition or a quota of its own.

Threats with the status "environment" in `threats.json` (T-04, T-15, T-16, T-29, T-31, T-35, T-44, T-50)
rely on one or more of these items; the effectiveness of RC-25 is the inspection that this text
is in the accompanying documentation of the release.

## 7. Residual gaps

These threats are not fully countered. They are recorded so that they are weighed, not
forgotten; each is a candidate for a later change request.

| Gap | Threats | Why it is open | Possible remedy |
|---|---|---|---|
| List-mode files are signed only where the site installs a key | T-27 | The CRC-32 of each block detects damage, not a deliberate change with a recomputed CRC. Since release 1.3.0 a server started with `--signing-key` signs each run's record, which holds every file's size and SHA-256 (ADR 0034); without the key, whoever can write the files runs as the operator (section 6) and nothing shows a change. The private key is readable by the server's account, so whoever controls that account can sign. | Install a signing key at every site, and the public keys wherever runs are read; hold the private key where the operator's account cannot read it, ideally in a hardware key store (assumption: confirm with team). |
| Calibration tables are signed only where the site installs keys | T-54 | The CRC-32 detects damage, not a deliberate change within the limits with a recomputed CRC; the photopeak monitor sees an energy change during a run, not a change of the time offsets within the limits. Since release 1.3.0 `tools/calib --sign` signs a table and a server started with `--calibration-keys` uses no other (ADR 0034); without the keys, whoever can write the tables runs as the operator (section 6). | Start the server with `--calibration-keys` at every site, with the procedure's key held by the calibration staff. |
| QC reports are signed only when asked | T-27 | The analysis package (Chapter 31) is a tool outside the scope of section 1. Its report records the SHA-256 of every input, which proves which bytes it read, not who wrote them or the report. Since release 1.3.0 `minidaq-qc --keys` refuses a run whose signature or files do not verify and `--sign` signs the report's files (ADR 0034); a report made without them, or edited after signing, is checked by nothing that runs on its own. | Run the QC with `--keys` and `--sign` in the site's procedure, and check the report's signatures before relying on it (assumption: confirm with team). |
| The build runs the repository's code | none (outside section 1) | CMake files, toolchain files, the pre-commit hook (Chapter 32) and the tools they call run with the developer's or the CI runner's rights. Whoever can change the repository can change what runs at configure, build or commit time; the third-party sources are pinned by hash and scanned (section 8), the repository's own are not. | Every change is reviewed under change control before it is merged, which covers the build files as it covers the code. Since Chapter 36 CI checks every commit against the commit policy (identity, the review trailer, the trace to a change request); the policy checks what a commit says, not who pushed it, and a commit's author is whatever its maker typed. Protected branches with required checks and reviews, and signed commits verified against the team's keys, would make an unreviewed change harder to land (assumption: confirm with team the repository's access rules). |
| The DICOM export is outside this model and sends in the clear | none (outside section 1) | The export of Chapter 35 (`tools/dicom`, `tools/pacs.py`) is a tool outside the scope of section 1, as the reconstruction is, and it is the one part of the book's software that carries patient identity: the order's name, ID and birth date go into every file of the outbox and onto the hospital's network. It sends over plain TCP, takes the archive's address and AE title as given (anyone who answers with the right AE title receives the images), and keeps the outbox in its user's files. Its reader of the archive's answers is strict and bounded (SRS-DCM-001, SRS-DCM-006), so a hostile archive can end an association, not take over the sender. | In a scanner, the export is part of the console's software and needs its own threat model: DICOM over TLS (part 15) with the archive's certificate verified, the archive's address configured by the site and checked with C-ECHO at installation, the outbox on storage only the scanner's service can read, and the department's rules for removable media (assumption: confirm with team). |
| An AI coding assistant works in the repository with the developer's rights | none (outside section 1) | MiniDAQ was written with an AI coding assistant (Chapter 37, TL-48). It reads the repository and whatever it is given or fetches (web pages, issue text, tool output), runs commands with the developer's rights after the developer allows them, and sends what it reads to its provider's service. Text it reads can carry instructions (prompt injection), and a change it proposes can do something other than what its description says. The repository holds synthetic data only, every change is reviewed and tested under the commit policy, and the assistant's commands need the developer's permission; the assistant does not run in the acquisition system. Reviewed for an agent with shell access at release 2.2.0 (CR-0036, ADR 0040): **permissions**: the repository's settings allow the build, the tests and the project's tools, deny forced pushes, downloads and installs, and its hooks refuse a write outside the checkout and a push to a branch other than the session's own and `main`; a command built at run time escapes the hooks, and an agent that is allowed to edit the settings can widen them, so the settings are a controlled document whose change a person reviews and the agent gate reports. **Secrets**: the agent reads what its user can read; the settings deny the environment files, the repository holds no credential (`docs.agent_files` and the pre-commit hook refuse keys, tokens and addresses), and the token that sets tags stays in the CI's secrets, never in the agent's context. **Network**: the agent's provider sees what it reads; the settings deny `curl` and `wget`, but the agent's own web tools, if enabled, fetch pages whose text is untrusted input. **What it installs**: package installs are denied, and a new dependency is a SOUP item and needs an approved change request (SDP, section 5); a package an agent suggests is checked as Exercise 37.4 shows. Reviewed again at release 3.0.0 (CR-0041, ADRs 0042 to 0044, Chapters 44 and 45): **tool server**: the run-records server is local, read-only by construction (ids are keys of an index, no write call, tested) and allowed by tool name; its results and every tool description are untrusted input, and only the project's own reviewed servers in `.mcp.json` are enabled. **Commands**: the commands that write records start only when a person runs them, and leave every judgment field to a person. **Claims**: an agent's account of its work is not evidence; the reviewer reads the gate's report, whose base is a commit (CR-0042), and the session's command log (Chapter 45). | Rules for the assistant in the development plan (section 4): the data that may enter its context, the commands it may run without asking, no credentials in its environment, its provider's terms on data retention reviewed, and its sessions on a machine without access to production systems (assumption: confirm with team the company's policy on AI tools). The agent's settings, hooks and files under document control and checked in CI (CR-0036); its changes judged by the agent gate (TL-51) before a person's review. |
| The audit trail is not tamper-evident | T-31 | It is appended and flushed per record, but its own user can rewrite it. | Forward records to a log server; or chain the records with a hash, so that a removed or changed record is detectable. |
| No rate limiting of authentication | T-15 | An attacker on the network can try tokens at the rate of new connections. With 256-bit tokens guessing is hopeless; the flood itself is the network's to stop. | A delay after a failed `auth` from the same address. |
| Port squatting on loopback without TLS | T-06 | Another local user who binds the port first receives the start-up token from `minidaq_ctl`. | TLS on loopback (section 6, item 5), or a Unix domain socket whose permissions do the authentication. |
| A disk shared with other users | T-30 | Another local user who fills the disk ends the run with a write fault: the scan fails visibly, but it fails. Section 6, item 8 asks the site to prevent it; nothing in MiniDAQ does. | A partition or quota of its own for the data (section 6, item 8), which the site provides; MiniDAQ could also refuse to start a run without enough free space. |
| Shared tokens | T-03 | The audit trail names the token, not the person, when people share one. | Personal tokens (section 6, item 6), or the site's identity system in front of the server. |

## 8. Vulnerability management

A vulnerability can be in MiniDAQ's own code or in its SOUP. The process:

1. **Know what is shipped.** The SBOM (`tools/make_sbom.py`, CycloneDX 1.5) lists every
   component of a release with its version and package URL, including the platform library
   OpenSSL, which the build takes from the target system (record in the
   [SOUP list](../soup-list.md)).
2. **Scan it.** The CI job `vulnerability-scan` matches the SBOM against public vulnerability
   databases with Grype (a pinned version) on every change to `main` and before each release.
   A scanner reports what the database says about a component's version; it does not know
   whether MiniDAQ uses the affected function. An empty scan is believed only because the same
   job scans a control copy of the SBOM with the original resolute OpenSSL package
   (3.5.5-1ubuntu3; the noble package 3.0.13-0ubuntu3 until CR-0043) and fails if that finds
   nothing.
   The tools that produce the evidence are not in the SBOM. The Python packages pinned in
   `analysis/requirements.lock` are checked by `tools/lock_audit.py` (TL-39) in the CI job
   `python`, which looks up each pinned version in the Python Package Index's vulnerability
   records and fails for an affected one (since release 0.7.0, MDQ-PR-051).
3. **Triage every finding.** Each finding gets a decision in
   [vulnerability-triage.json](vulnerability-triage.json), in the analysis states of CycloneDX's
   vulnerability exploitability exchange (VEX): `not_affected` with a justification (for
   example, the code is not used), `exploitable` with a plan, `in_triage`, or `resolved`. The
   tool `tools/vuln_triage.py` applies the decisions to a scan report and fails for a finding
   with no decision, or for an `exploitable` finding of high or critical severity without a
   fix date.
4. **Fix or justify.** An exploitable vulnerability is a problem report (MDQ-PR) evaluated like
   any other: for its hazards (Chapter 15), for an update of the SOUP through a change request
   (Chapter 16), and for a field action when the product is in use. A fix is verified by the
   regression test and by a scan that no longer reports it.
5. **Receive reports.** Anyone may report a vulnerability through the channel in `SECURITY.md`;
   the manufacturer acknowledges it, agrees a disclosure date with the reporter (coordinated
   disclosure), and publishes an advisory with the fixed version (assumption: confirm with team
   your company's process and contact for vulnerability reports).

The time limits for these steps belong to the manufacturer's procedure (assumption: confirm with
team). Regulators expect such a plan for post-market vulnerability management: the FDA requires
one, and an SBOM, for a "cyber device" (section 524B of the FD&C Act), and the EU's MDR expects
IT security across the life cycle (Annex I, sections 17.2 and 17.4; guidance in MDCG 2019-16).

## 9. Reviews

| Review | When | By |
|---|---|---|
| Threat model complete for the design | Every change that adds an element, a flow or an interface, in the change's review (change control checklist). | Developer and reviewer of the change |
| Threat model and gaps | Before each release, with the risk file. | Software lead, security expert (assumption: confirm with team who fills this role) |
| Triage of scan findings | When the scan reports a new finding; before each release. | Software lead |
| Penetration test | Before the first clinical release, by someone who did not write the software. | An independent tester |

## 10. Changes

| Version | Change |
|---|---|
| 1 | First version (Chapter 17): STRIDE analysis T-01 to T-34, attack tree for H-08, environment assumptions (RC-25), gaps, vulnerability management. |
| 2 | Chapter 21 (CR-0007), recorded at the release checks of 0.4.0 (MDQ-PR-031): the crash report as a data store (T-35 to T-38) and the diagnostics response in T-09. Also editorial: the scope names no manufacturer. |
| 3 | Chapter 25 (CR-0011): updates as elements of the diagram (release, bundle, updater, slots; T-39 to T-53); T-07 is mitigated by signed updates (RC-34) instead of being left to the platform. |
| 4 | Release 0.6.0: the calibration tables of Chapter 26 (CR-0012) as a data store (T-54 to T-57) and their gap in section 7; CR-0012 had not listed this document (code review checklist, item 5.5). |
| 5 | Chapter 31 (CR-0017): the analysis package reviewed against the diagram. It runs outside the scope of section 1 and adds no element, flow or interface to MiniDAQ: it reads the list-mode store, verifying every CRC, and writes reports that people read. The gap "QC reports are not signed" in section 7. |
| 6 | Chapter 32 (CR-0018): the installed CMake package, the wheel and the pre-commit hook reviewed against the diagram. They are build-time artifacts for tools and for developers' machines and add no element, flow or interface to the running MiniDAQ; the pinned third-party sources and their scan (section 8) are unchanged. The gap "The build runs the repository's code" in section 7. |
| 7 | Release 0.7.0, the review before the release with the risk file: Part VII added no element, flow or interface to the running MiniDAQ (versions 5 and 6), and none of the 57 threats is open; the gaps of section 7 stand. The SOUP review found two pinned tool packages with published vulnerabilities (MDQ-PR-051); section 8 now covers the tools' lock file, with the audit TL-39. |
| 8 | Chapter 33 (CR-0020): the end-to-end run, the acceptance evaluator and the requirements freeze reviewed against the diagram. They run the shipped programs on the loopback interface, as the system tests do, read the release checks' files and the regulatory documents, and add no element, flow or interface to the running MiniDAQ. `minidaq_sim --link` changes only the simulator. |
| 9 | Chapter 34 (CR-0021): the codebase survey reviewed against the diagram. It runs on a developer's checkout, reads tracked files and git's history, writes a report for people, and adds no element, flow or interface to the running MiniDAQ. The two prefixes removed from the item map matched no file. |
| 10 | Chapter 35 (CR-0022): the DICOM export reviewed against the diagram. It runs outside the scope of section 1, as the reconstruction does, and adds no element, flow or interface to the running MiniDAQ; but it carries patient identity to the hospital's network, so its threats are recorded as a gap in section 7 for the console that would ship it. |
| 11 | Chapter 36 (CR-0023): the commit policy, its check in CI and the commit-msg hook reviewed against the diagram. They are development-time tools and add no element, flow or interface to the running MiniDAQ. The gap "The build runs the repository's code" says what the policy checks and what it cannot: who pushed a commit. |
| 12 | Chapter 37 (CR-0024): AI-assisted development reviewed against the diagram. The assistant is a development tool and adds no element, flow or interface to the running MiniDAQ; its access to the repository, to the developer's commands and to its provider's service is recorded as a gap in section 7. |
| 13 | Approved by the software lead for release 1.1.0; the content is that of version 12 (MDQ-PR-066). |
| 14 | Release 1.3.0 (CR-0026): time markers and register map 1.2 reviewed against the diagram. They add no element or flow: the markers travel the readout flow and the new registers the hardware bus. T-16's note says what a forged marker can do. |
| 15 | Release 1.3.0 (CR-0027): signed run records, calibration tables and QC reports reviewed against the diagram. They add no element or flow; the keys are new assets of the acquisition PC (the private key) and of every reader (the public keys). T-27 and T-54 name the new requirements, and the three gaps of section 7 now say what remains when a site does not install the keys. |
| 16 | Approved for release 1.3.0, given by the coordinator under the software lead's standing delegation of 2026-11-15; the content is that of version 15. |
| 17 | Release 2.0.0, the review before the release with the risk file (section 9), of CR-0028 to CR-0033. CR-0028 (C++23) and CR-0033 (maintenance plan) add no element, flow or interface. CR-0029 removes the synthetic source and the simulated boards from the product build: a shipped server cannot be configured to acquire invented data (H-06, RC-52). CR-0030 changes the control protocol's messages, not its channel or its authentication; a request without an API version is refused. CR-0031 reads each board's clock status over the hardware bus and adds a status section and an audit event, no element or flow: a forged clock status can claim a lock that the time base monitor (RC-53) still checks against the data, or keep a run from starting, which is loud, not silent. CR-0032 is in the reconstruction tool, outside the scope of section 1. CAPA-0005 treats the files MiniDAQ wrote as untrusted input: T-53's note (a damaged state file stops the updater with a message) now also holds for a field of another type, which ended the updater with an exception before (MDQ-PR-074). None of the 57 threats is open; the gaps of section 7 stand. The SOUP review for 2.0 found that OpenSSL's own support for 3.0 has ended: its fixes reach MiniDAQ through the platform's security updates, which section 6, item 7 already asks the site to apply. |
| 18 | Approved for release 2.0.0, given by the coordinator under the software lead's standing delegation of 2026-11-15; the content is that of version 17. |
| 19 | Release 2.2.0 (CR-0036): the agent gate, the agent's files, its settings and its hooks reviewed against the diagram. They are development tools and add no element, flow or interface to the running MiniDAQ. The gap of the AI coding assistant records the review of an agent with shell access: its permissions, the secrets it can read, its network and what it installs. Approved for release 2.2.0 by the author (software lead), in writing on 2026-11-24. |
| 20 | Release 3.0.0 (CR-0041, CR-0042, Chapters 44 and 45): the run-records tool server, the commands and the evals reviewed against the diagram. They are development tools and add no element, flow or interface to the running MiniDAQ. The gap of the AI coding assistant records the review: the tool server's results and descriptions as untrusted input, commands started only by a person, and an agent's claims checked against its record. CR-0043 moves the platform to Ubuntu 26.04 and OpenSSL 3.5.5, with no new element, flow or interface: TLS and the update signatures use the same calls, the TLS tests pass against 3.5, and section 8's scan uses the 26.04 OpenSSL package as its control copy. |
| 21 | Release 3.0.0 (CR-0044): control API 4.0 sends events over the same authenticated connection; no new element or flow. T-09 (information disclosure by the server) now names the event stream, whose audit entries an observer can read, and T-11 (denial of service) a subscriber that never reads, which the bounded queue and `events_lost` counter (SRS-CTL-026). |
| 22 | Release 3.0.0 (CR-0048, MDQ-PR-118): T-58, a client's paths in `configure` confined to the server's data root (SRS-SEC-010, RC-62); the invariant behind CodeQL's path-injection filter (section 5). |
| 23 | Correction after release 3.0.0: the counts of section 3 include T-58, added in version 22 (CR-0057). |
