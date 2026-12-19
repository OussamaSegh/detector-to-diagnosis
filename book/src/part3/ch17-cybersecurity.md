# Cybersecurity: IEC 81001-5-1 and the FDA {#ch17}

::: box-why
Until now, anyone who reached MiniDAQ's control port could stop a scan: hazard H-08, the risk
file's only unacceptable risk. A scanner is a networked hospital computer, and regulators treat its
security as part of its safety. This chapter covers threat modeling, security requirements,
authentication, TLS and secure defaults with OpenSSL, security testing, the SBOM, scanning and
disclosure. MiniDAQ's control API gets tokens, roles and TLS 1.3, and H-08 is closed.
:::

**A day in the life.** A hospital's network scan of a demo unit highlights port 7700: open, plain
text, no authentication. The security officer asks: who can connect, what can they do, where is
your SBOM, how do you report vulnerabilities? The first two answers are bad: anyone on the
acquisition PC, and everything. By week's end you have a threat model, a change request for tokens,
roles and TLS, and an SBOM that lists OpenSSL's exact package. The next scan finds a port that
answers only to a TLS 1.3 handshake.

**Before you start.** Chapter 6 (the control API and its protocol), Chapter 7 (fuzzing, static
analysis and the SBOM), Chapter 14 (software items and SOUP) and Chapter 15 (the risk file and
H-08). The code uses OpenSSL 3; you do not need to know it beforehand. The exercises are in Python
and C++. Reading: about 3 hours. Exercises: 7 to 9 hours. Milestone: 4 hours. If time is short, do
Exercises 17.1 to 17.3 and leave the extras.

## Security in the medical device life cycle

### The intuition

Safety asks what happens when software fails by accident; security, when someone makes it fail on
purpose. They meet at the same harm. H-08 is a security threat (an unauthorized party controls the
acquisition) with a safety harm (a scan stopped and repeated, with its dose).

Attackers differ from random faults in two ways. They choose the weakest point and come back, so
security assessment rates exploitability (the skill, access and time an attack needs), not failure
rates. And a library vulnerability found two years after release makes the fielded device less
safe than the one you verified. So security runs across the whole life cycle, and most of it is
after release.

### IEC 81001-5-1 and its neighbors

IEC 81001-5-1:2021, *Health software and health IT systems safety, effectiveness and security: Part
5-1: Security: Activities in the product life cycle*, is to security what IEC 62304 is to safety.
Derived from IEC 62443-4-1, the industrial secure development standard, it adds security
activities to each IEC 62304 process:

- **Planning.** The development plan names the security activities, the people and their training,
  and the security risk management process. Section 9 of MiniDAQ's threat model
  (`docs/regulatory/security/threat-model.md`) lists its reviews.
- **Requirements.** Security requirements, derived from a threat model and from the intended
  environment of use, are part of the software requirements. MiniDAQ's are SRS-SEC-001 to 009.
- **Architecture and design.** Defense in depth, documented trust boundaries, least privilege and
  secure defaults.
- **Implementation and verification.** Secure coding, static analysis, requirement tests,
  known-vulnerability tests, fuzzing, and independent penetration testing.
- **Release and maintenance.** Secure installation and use documentation, an SBOM, vulnerability
  monitoring of the software and its SOUP, and a process for vulnerability reports.

Its security risk management feeds ISO 14971. ANSI/AAMI SW96:2023, *Security risk management for
device manufacturers*, is the standard for that process, recognized in full by the FDA in 2023
(recognition number 13-131). AAMI TIR57:2016 explains the same link; AAMI TIR97:2019 continues it
after release. In MiniDAQ the threat model's mitigations are risk controls of H-08. IEC TR
60601-4-5:2021 grades the equipment's security capabilities in levels that let a hospital place
the device in its network zones. Figure [](#fig-ch17-lifecycle) shows where the activities attach.

```{.figure #fig-ch17-lifecycle src="book/figures/tikz/ch17/lifecycle.tex" caption="IEC 81001-5-1 adds security activities to each stage of the life cycle that IEC 62304 already defines; its security risk feeds the safety risk file." alt="A row of six life cycle stages (planning, requirements, design, code and test, release, maintenance), each with a box above it naming the security activities the standard adds, such as threat-model requirements, trust boundaries, fuzzing and pen tests, the SBOM, and vulnerability monitoring. A note says security risk feeds ISO 14971." width="100%"}
```

### The FDA and the EU

The FDA's guidance *Cybersecurity in Medical Devices: Quality Management System Considerations and
Content of Premarket Submissions* lists what a submission shows: a security risk management report
with the threat model, the security architecture with its views, an SBOM, the testing and its
results, known vulnerabilities with their assessment, and the post-release plan. Since March 2023,
section 524B of the FD&C Act makes part of this law for a "cyber device" (Chapter 13). Its
manufacturer must:

- submit a plan to monitor, identify and address vulnerabilities, including coordinated disclosure;
- have processes that reasonably assure cybersecurity, with updates and patches;
- provide an SBOM including commercial, open-source and off-the-shelf components.

A scanner whose acquisition PC is on the hospital network is very likely a cyber device
(assumption: confirm with team how your scanner has been classified).

In the EU, the MDR's Annex I asks for software developed "taking into account the principles of
development life cycle, risk management, including information security" (section 17.2), for
minimum IT security requirements, "including protection against unauthorised access" (section
17.4), and for protection "as far as possible, against unauthorised access that could hamper the
device from functioning as intended" (section 18.8). MDCG 2019-16 explains how notified bodies read
these, and expects the FDA's artifacts in other words.

Two newer EU laws come up, and neither replaces the MDR. The Cyber Resilience Act (Regulation (EU)
2024/2847) does not apply to MDR or IVDR products (Article 2(2)), but a tool the company sells
outside the device can fall under it. The NIS2 Directive (Directive (EU) 2022/2555) covers
organizations, not products: medium and large device manufacturers are in scope, so the company's
networks and incident reporting can be under national law though the device is not (assumption:
confirm with team how your company has assessed both).

Every authority asks for the same things: a threat model, security requirements traced to tests,
an SBOM, a vulnerability process, and site documentation. The rest of this chapter builds each for
MiniDAQ. The documents keep moving, so date every one you cite:

| Document | State at the time of writing |
|---|---|
| FDA cybersecurity guidance | Final September 2023; June 2025 revision added a section on cyber devices under 524B; February 2026 revision aligned it with the QMSR and changed "Quality System" to "Quality Management System" in its title. The revisions differ in more than the title: read the one you submit against. |
| IEC 81001-5-1 | Interpretation sheet December 2025; a second edition being drafted. FDA-recognized since December 2022 (recognition number 13-122). EN IEC 81001-5-1 not a harmonised standard under the MDR. |
| MDCG 2019-16 | First revision, July 2020. |
| Cyber Resilience Act | Reporting duties from 11 September 2026; main obligations from 11 December 2027. |

::: box-mistakes
- **Treating security as an IT topic.** The hospital's IT department secures its network; it cannot
  secure your control API. Device security requirements are design inputs, like its performance.
- **A second process.** A separate "security life cycle" next to IEC 62304, with its own documents
  and reviews, drifts away from the code within a release. Put the security activities into the
  plan, the SRS, the risk file and the change control you already have.
:::

## Threat modeling

### The intuition

A threat model answers four questions, as Adam Shostack put them: what are we working on, what can
go wrong, what are we going to do about it, and did we do a good enough job? The first needs a
picture of where data flows. The second needs a method, because "think like an attacker" yields
last week's attack. The third is requirements; the fourth, review and testing.

The picture is a data flow diagram (DFD) with four kinds of element: external entities (outside
your control), processes (your code), data stores and data flows. Trust boundaries mark where trust
changes: network to acquisition PC, one user's files to another's. Threats live mostly on the
boundaries, where untrusted input enters and trusted data leaves.

### MiniDAQ's data flow diagram

```{.dot include="docs/regulatory/security/dataflow.dot" caption="MiniDAQ's data flow diagram for the threat model. Dashed: the boundary of the operator's account on the acquisition PC." width="100%"}
```

MiniDAQ has two external entities (control clients and readout boards), one process
(`minidaq_server`), four data stores (configuration, tokens and keys, list-mode files and run
records, the audit trail) and two boundary-crossing flows: the control API on TCP and the readout
link on UDP.
The diagram is a Graphviz file, `docs/regulatory/security/dataflow.dot`,
whose node names are the threat list's element identifiers, so a check catches disagreement. Keep
it at this level: a DFD is about data and trust, not classes. One with only "client" and "server"
hides the stores where secrets live.

### STRIDE

STRIDE, from Loren Kohnfelder and Praerit Garg at Microsoft, is a mnemonic for six categories of
threat, each the violation of one security property:

| Category | Violates | Example for MiniDAQ |
|---|---|---|
| Spoofing | Authentication | A process connects to the control port and sends `stop` as if it were the console. |
| Tampering | Integrity | A machine on the network changes the coincidence window in a `configure` request. |
| Repudiation | Non-repudiation | An operator denies having stopped a scan, and nothing shows otherwise. |
| Information disclosure | Confidentiality | An eavesdropper reads a token and replays it. |
| Denial of service | Availability | Clients that connect and say nothing hold all eight client slots. |
| Elevation of privilege | Authorization | A dashboard's read-only token is used to stop a scan. |

Not every category applies to every kind of element. An external entity can be spoofed and can
repudiate; a process can suffer all six; a data store can be tampered with, disclosed or made
unavailable (and repudiated where it holds logs); a data flow can be tampered with, read or
interrupted.

STRIDE per element walks the diagram and asks, for each element and applicable category, whether
the threat exists and what follows. MiniDAQ's result is `docs/regulatory/security/threats.json`: 9
elements, 34 threats. Each has a status: mitigated (SRS requirements counter it, tests pass),
environment (the site counters it, under a stated assumption), accepted, or not applicable (each
with a reason). Of the 34, 20 are mitigated, 6 rely on the environment, 5 are accepted and 3 are not
applicable.

Like Chapter 15's risk file, the list is data a tool can check. `tools/check_threats.py`, run as
the test `docs.threats`, checks that every element is analyzed for every applicable category:

```{.python include="tools/check_threats.py" snippet="coverage"}
```

and that each status carries its evidence: verified requirements for a mitigated threat, the
risk control that instructs the site for an environment threat, a reason otherwise:

```{.python include="tools/check_threats.py" snippet="status"}
```

Whether a threat is missing, or a mitigation good enough, is for the review. Figure [](#fig-ch17-stride) draws the threat list at the end of the book. An
empty cell was analyzed and produced no threat; a crossed cell does not apply.

```{.figure #fig-ch17-stride src="book/figures/plots/ch17/stride.py" caption="STRIDE per element in the current threat model: one square per threat, colored by status. Crossed cells are categories that do not apply to the element's kind. The model has grown since this chapter; the counts are the current ones." alt="Grid with the six STRIDE letters across and fifteen elements down, from client and detector to updater and calibration store. Cells that do not apply are cross-hatched. Each applicable cell holds small squares for its threats, mostly green for mitigated, some blue for environment, orange for accepted, and gray for not applicable." width="80%" inputs="docs/regulatory/security/threats.json"}
```

### A worked example: the threats that changed the design

Most of the 34 confirm earlier work: the 64 KiB request limit against an endless request line
(T-11), the integrity verdict against a datagram flood (T-18), the effective configuration in every
file against tampering (T-19). A few changed this chapter's design:

- **T-01 and T-02, spoofing a client.** Any local process could send `stop`. This is H-08 itself,
  and the reason for tokens and roles.
- **T-06, spoofing the server.** A program that listens on the port before `minidaq_server`
  collects tokens. Over the network the client must verify the server before sending a secret. On
  loopback without TLS the threat remains on a multi-user PC, and the model says so.
- **T-10, denial of service by idle clients.** Eight client slots, and no reason to leave. An
  authentication deadline closes connections that do not authenticate in time.
- **T-25, disclosure of tokens.** Tokens on disk are readable only by their owner, the server stores
  none, and the audit trail never records one, not even a mistyped one.
- **T-12, elevation through a later command.** Whoever adds `calibrate` next year will not think
  about roles, so an unknown command needs the strictest role.

Three threats are mitigated only in part, and the remainder is recorded as a gap:

- list-mode files carry a CRC that detects damage, not a deliberate change with a recomputed CRC
  (T-27);
- the audit trail is appended and flushed but its own user can rewrite it (T-31);
- a shared token names a group, not a person (T-03).

A recorded gap is input to the next change request, and evidence that the residual risk was
considered.

### Attack trees

An attack tree starts from the attacker's goal. Each inner node is an OR (any child will do) or an
AND (all children needed); each leaf is a step, blocked or open. The tree for H-08's goal, stop or
reconfigure a running scan, is in section 4 of `docs/regulatory/security/threat-model.md`. Its first
branch: send `stop` on the control API. That needs reaching the port (locally or over the network)
and holding an operator token (guessed, an observer's, sniffed, gained by posing as the server, read
from a file, added, or taken from a log).

Written as data, each leaf naming what blocks it, a tree answers two questions exactly. Which
attacks remain with every control in place? Which single control, failing, would open one?
Exercise 17.4 writes that evaluator. On MiniDAQ's tree, with every control verified, one attack
remains: any PC user can fill the disk, and the run fails with a write fault. The scan is lost but
not silently wrong, as H-01 requires. The model records a gap with an environment measure (a
partition or quota for the data). The evaluator also shows seven of the tree's eight requirements
each open an attack alone if they fail: defense in depth, measured.

The MITRE and MDIC *Playbook for Threat Modeling Medical Devices* (2021) is the best next reading.

::: box-mistakes
- **Only the network.** First drafts model network attackers. For MiniDAQ, the local user, the
  token file in a backup and the filling disk changed the design.
- **Accepting elevation of privilege.** A threat that lets someone do what their role does not
  allow, marked "accepted", is a requirement that nobody wanted to write.
- **Modeling once.** The threat model is a design document: every change that adds an interface, a
  store or a flow updates it in the same change.
:::

## Security requirements and controls

### From threats to requirements

Each mitigated threat needs requirements that say what the software does, testably, without saying
how. MiniDAQ's are in a new section of the SRS:

| ID | In short | Threats |
|---|---|---|
| SRS-SEC-001 | Commands other than `hello` and `auth` need an authenticated connection. | T-01 |
| SRS-SEC-002 | An unknown token closes the connection and is recorded, without the token. | T-01, T-03, T-25, T-33 |
| SRS-SEC-003 | An observer may only read the status; refusals are recorded. | T-02, T-12 |
| SRS-SEC-004 | A connection that does not authenticate within 10 s is closed. | T-10 |
| SRS-SEC-005 | No start without tokens unless explicit; beyond loopback, TLS and tokens. | T-01, T-14 |
| SRS-SEC-006 | With TLS, only TLS 1.3, and no answer without a completed handshake. | T-13, T-14 |
| SRS-SEC-007 | The client verifies the server's certificate and name before it sends a token. | T-06, T-13 |
| SRS-SEC-008 | The token store keeps only hashes and refuses files that others can write. | T-23 |
| SRS-SEC-009 | The start-up token has 256 random bits and is readable only by its user. | T-25 |

They implement four new risk controls of H-08 (RC-21 to RC-24). The fifth, RC-25, is section 6
of the threat model, which tells the site what to protect. H-08's probability after control drops
from P4 to P2, and the hazard is closed: controlling a scan needs an operator token, reachable only
through the operator's own account. ADR 0014 (`docs/adr/0014-control-api-authentication-and-tls.md`)
compared four options: mutual TLS with client certificates, bearer tokens over TLS, a Unix domain
socket with kernel peer credentials, and SSH port forwarding. Tokens over TLS won: they work
remotely and locally, need no per-client certificate authority, and keep the secure configuration
where tests check it.

### Authentication: tokens stored as hashes

A bearer token is a random secret; whoever bears it is authenticated. MiniDAQ's are 32 bytes from
OpenSSL's `RAND_bytes`, written as `mdq_` and 64 hex digits. The prefix lets secret scanners
recognize a leak. The server never stores a token; its file
holds each token's name, role and SHA-256 hash:

```{.cpp include="minidaq/include/minidaq/control/access.hpp" snippet="tokens"}
```

So a copy of the token file in a backup lets nobody in. A fast hash suffices, since a 256-bit token
cannot be guessed; passwords, with far less entropy, need a slow one (Argon2, scrypt, bcrypt).

`std::string`'s `==` stops at the first differing byte, and a loop that returns at the first match
stops early. Both leak the secret through response time. The check hashes the presented token, so the attacker does not control the compared
bytes, then compares every entry with OpenSSL's constant-time `CRYPTO_memcmp`, without early
exit:

```{.cpp include="minidaq/src/control/access.cpp" snippet="check"}
```

The token file is loaded with `O_NOFOLLOW` and refused if it is a symbolic link, another user's,
or writable by others (SRS-SEC-008): whoever can write it can add an operator. A client
authenticates once per connection with `{"cmd": "auth", "token": ...}`, and the audit trail records
the token's name, never the token:

```{.cpp include="minidaq/src/control/control_protocol.cpp" snippet="auth"}
```

### Authorization: roles that fail closed

Two roles suffice: an observer reads the status; an operator may also configure, start, stop and
reset. The function mapping a command to its role is three lines, and the third matters:

```{.cpp include="minidaq/src/control/access.cpp" snippet="roles"}
```

An unknown command needs the operator role, so a forgotten `calibrate` stays protected until
someone decides otherwise. This is "fail closed"; Exercise 17.2 shows how easily access control
fails open. The check runs in the protocol layer
before any command, and keeps `handle_request` transport-independent, as ADR 0003 required: it sees
a `Session`, not a socket.

```{.cpp include="minidaq/src/control/control_protocol.cpp" snippet="authorize"}
```

### TLS 1.3 and certificate verification

A plain-text token belongs to anyone who captures packets. TLS 1.3 removed most of what TLS 1.2
let you get wrong: every cipher suite is authenticated encryption, and every full handshake uses an
ephemeral (EC)DHE exchange, giving forward secrecy. Only resumption with a pre-shared key and no new
key share would lose it, and MiniDAQ turns resumption off. So the only decision is to refuse older
versions:

```{.cpp include="minidaq/src/control/tls.cpp" snippet="context"}
```

Control connections are rare and long-lived, and resumption adds state and bugs. The SOUP review
found one such bug, CVE-2024-2511. Without tickets, a TLS 1.3 server keeps sessions in a
server-side cache, which affected versions let grow without bound. MiniDAQ sets
`SSL_OP_NO_TICKET`, so it is affected; it also turns the session cache off and requires a fixed
package.

Most TLS mistakes are in the client: one that does not verify the server gets encryption to
whoever answers. MiniDAQ's client loads its trusted CA certificates and sets the expected host name
or IP address. It sends the name in the handshake (SNI) only for a host name, since SNI may not
carry an IP address, and only then connects. `SSL_VERIFY_PEER` fails the handshake if the chain or
name does not match:

```{.cpp include="minidaq/src/control/tls.cpp" snippet="connect"}
```

For SRS-SEC-007, the token goes in the first request after the handshake, so a server that fails
verification never sees it. The server runs TLS on non-blocking sockets in its single `poll()` loop, so
a TLS read can need a socket write, and the reverse, during the handshake (see
`control_server.cpp`). The test `ControlServer.ServesOnlyTls13Clients` sends three requests in one
TLS record and offers a TLS 1.2 handshake. Figure [](#fig-ch17-auth) shows the sequence on the
wire.

```{.figure #fig-ch17-auth src="book/figures/tikz/ch17/auth.tex" caption="An authenticated control session. The client verifies the server before it sends the token; the server checks a hash in constant time and a role for every command." alt="Sequence diagram between a client and minidaq_server. A shaded TLS 1.3 handshake comes first, after which the client verifies the certificate chain and name. The client then sends auth with its token; the server hashes it, compares in constant time, audits the token's name and answers ok with role observer. A status request succeeds; a stop is refused because it needs the operator role." width="85%"}
```

### Secure defaults

A control the user must turn on will be off at some sites. MiniDAQ's server checks its own
configuration before it listens:

```{.cpp include="minidaq/src/control/control_server.cpp" snippet="secure_defaults"}
```

Without a token file it makes a start-up operator token with mode 0600 in a directory of mode
0700. It refuses a directory that is a link or another user's, as an attacker would prepare in
`/tmp`. The same user's `minidaq_ctl` finds it there, so earlier chapters' commands work without a
flag, for that user only:

```text
$ minidaq_server --port 7713
minidaq_server: control API on 127.0.0.1:7713 (plain TCP, token in
$XDG_RUNTIME_DIR/minidaq/minidaq-7713.token; state idle)
$ stat -c '%A %n' $XDG_RUNTIME_DIR/minidaq $XDG_RUNTIME_DIR/minidaq/*
drwx------ /run/user/1000/minidaq
-rw------- /run/user/1000/minidaq/minidaq-7713.token
$ minidaq_ctl --port 7713 status                  (no token option: the file above is used)
```

(`/run/user/1000` is the usual value of `$XDG_RUNTIME_DIR`.) When the server stops, it removes the
token file.


Authentication came with API 2.0. A client of an older major version is refused, since it would
otherwise seem to connect and then fail every command. The session below was recorded against
today's server, which speaks API 4.0, so the old client shown is a 2.x one (on purpose):

```{.text .old-interface}
-> {"api": "4.0", "id": 1, "cmd": "stop"}
<- {"api":"4.0","error":{"code":"unauthenticated","message":"authenticate first (\"auth\")"},
    "id":1,"ok":false,"state":"idle"}
-> {"api": "2.5", "id": 2, "cmd": "status"}
<- {"api":"4.0","error":{"code":"unsupported_api","message":"this server speaks API 4.0 and
    every request names it (\"api\"); see docs/migration-3.0.md"},"id":2,"ok":false,"state":"idle"}
-> {"api": "4.0", "id": 3, "cmd": "auth", "token": "mdq_0000...0000"}
<- {"api":"4.0","error":{"code":"unauthenticated","message":"unknown token; the connection is
    closed"},"id":3,"ok":false,"state":"idle"}
-> {"api": "4.0", "id": 4, "cmd": "stop"}
<- (connection closed)                                     (line breaks added, token shortened)
```

For a dashboard, `minidaq_ctl new-token dashboard observer` prints the token and the line for the
server's token file. A server started with it,
`minidaq_server --port 7712 --tokens tokens.json --audit audit.jsonl`, lets the dashboard read the status, refuses its `stop`, and audits the
refusal:

```text
$ minidaq_ctl --port 7712 --token-file dash.token stop
{ "api": "4.0", "error": { "code": "forbidden", "message": "\"stop\" needs the role operator" },
  "id": 1, "ok": false, "state": "idle" }                       (exit status 1; reformatted)
$ grep refused audit.jsonl
{"action":"stop","detail":"refused: role","ok":false,"time":"2026-10-25T12:06:43.736Z",
 "who":"dashboard@tcp:127.0.0.1:35866"}
```

Turning authentication off needs `--no-auth`, refused anywhere but loopback. Any address outside
`127.0.0.0/8` needs TLS and tokens. A connection not authenticated after 10 s is closed. Insecure
takes an explicit decision the server prints at start-up.

### Least privilege and updates

- **Least privilege.** The server runs as an ordinary user, limiting what an exploited memory error
  can do. Chapter 4's real-time settings need capabilities, not root; Chapter 25 configures them.
- **Signed updates.** Whoever can replace `minidaq_server` controls the scanner (T-07), so software
  arrives as signed packages (Chapters 25 and 32).

::: box-mistakes
- **A client that does not verify.** `SSL_VERIFY_NONE` "for now", or a verification callback that
  returns 1, gives encryption to an impostor. Test the failure: a server signed by another CA and a
  wrong host name must both be refused, before the token is sent.
- **Failing open on an error.** A token file that fails to load must stop the server, not fall back
  to "no authentication".
- **Forgetting the signal.** Writing to a closed connection raises `SIGPIPE`, which ends the
  process by default. MiniDAQ's first TLS test died silently this way. The server now blocks the
  signal in its thread, and the client ignores it. A client that kills the server by disconnecting
  is a denial of service.
:::

## Verifying security

### Tests that reproduce the attack

Beyond a test per requirement, the risk file asks whether each control is effective (Chapter 15).
For RC-21 and RC-22, a test reproduces H-08: an intruder connects during a scan and tries
everything short of an operator token, and the scan goes on:

```{.cpp include="minidaq/tests/unit/test_security.cpp" snippet="effectiveness"}
```

The attacks are the tree's branches as requests: no token, an old API version, an empty token, an
observer token with a `stop` smuggled after a newline, and the hash of the operator's token (in
case the server compared hashes with client input). For RC-23,
`ControlServer.TheTokenNeverCrossesTheNetworkInClear` puts an eavesdropping relay between client
and server; neither token nor commands may appear in what it saw. `hazards.json` names these tests
as effectiveness evidence, and `docs.risk` fails if they disappear.

### Fuzzing with a security property

Chapter 7's fuzzer checked that no input crashes the server or breaks framing. The attack that
matters, though, is a request that succeeds when it should not. The fuzzer now runs each input as a connection to a server with tokens, and aborts if a command
succeeds without its role:

```{.cpp include="fuzz/fuzz_protocol.cpp" snippet="property"}
```

Half the inputs go to a server whose only token is an observer's; the seeds include an
authenticated `configure` and an observer's `status`. The property turns a crash finder into a test
of authorization over inputs nobody would write by hand.

The crash check still earned its place, hours later. The next commit's CI job `fuzz-smoke` stopped
with `type must be string, but is number`. An `auth` request with a numeric token,
`{"cmd":"auth","token":5}`, made `req.value("token", std::string{})` throw: nlohmann's `value()`
returns the default for a missing key but throws for another type. Nothing caught it, and the
server ended: one line from anyone stops a scan, and the tokens cannot prevent it, because it
happens before them. The local 60-second run
had missed it; another 60 seconds on GitHub found it. MDQ-PR-013 records it, and the handler now
reads the token only when it is a string.

It was the second time: in Chapter 7 a number too large for a `double` ended the configuration
reader the same way (MDQ-PR-001). Two problems with one cause call for a CAPA (Chapter 16).
CAPA-0003 found that nothing tested the types of a request's fields. A fuzzer finds such inputs by
chance; a test can try them all on every change. SRS-CTL-034 requires an answer to
every JSON object whatever its fields' types. Its test sends each field with every JSON type, for
every command and kind of client: 2,904 requests. Each passes the version check unless `api` is the
field under test, so none stops at `unsupported_api` before its target field:

```{.cpp include="minidaq/tests/unit/test_control_protocol.cpp" snippet="type_confusion"}
```

Rule 3.5 of the coding standard now says how to read untrusted JSON. When a fuzzer finds a bug,
ask which test would have found it every time, and write that test too.

### Static analysis, review and penetration testing

Static analysis found one issue in the new code: OpenSSL's `SSL_set_tlsext_host_name` is a macro
with an old-style cast, which `-Werror` rejects, so the client calls `SSL_ctrl` with the same
arguments. A missing role check is the reviewer's to find, and the threat model gives the
questions: does this change add an element, flow or store, and which STRIDE categories does it
reach? Every such change updates the threat model in the same change.

An alert can point at the wrong lines and still lead to the right problem. On Ubuntu 26.04, CodeQL
reported six "uncontrolled data used in path expression" alerts on files the operator names on the
command line. Filtering the query needed an invariant: no file path from a client is used. Checking
it showed it false. `configure` carries the run's output
directory, calibration table and real-time profile, used as given. An operator token holder could
direct a run's data or inputs anywhere the server's user could reach (MDQ-PR-118, threat T-58).
CodeQL did not know the socket's JSON as a source, and the threat model listed commands but not
their argument members. CR-0048 gives the server a data root (`--data-root`, or its working
directory, `/var/lib/minidaq` under the unit):

- each client path is resolved against it;
- `..` is refused before the file system is asked anything;
- the canonical path, links followed, must stay below the root;
- the refusal repeats the path as given, not where a link points.

Only then did the filter go in, with its reason in `.github/codeql/codeql-config.yml`, and a test
that fails for any path member of the configuration schema the root does not confine. Check an
invariant, enforce it with a test, then filter.

Penetration testing is the last layer: people who did not write the software try to break it, with
the threat model in hand, and find what the authors' model missed. MiniDAQ has not been penetration
tested, and its model says so. The FDA expects such results, and one is planned before the first
clinical release (assumption: confirm with team who performs it for your
scanner).

::: box-mistakes
- **Testing the happy path of security.** "The operator can log in" is not a security test. The
  security test is that everyone else cannot, in every way the threat model lists.
- **Mocking the crypto in the security tests.** The tests of the controls must use the real TLS
  library and real certificates (MiniDAQ's tests make a throw-away CA with P-256 keys). A mock
  proves that the mock works.
:::

## The SBOM and vulnerability management

### What the SBOM must contain

Chapter 7 generated a CycloneDX SBOM from the pins in `cmake/Dependencies.cmake`. Which fields each
entry needs is set by dated documents; check which one your markets cite when you submit:

| Document | What each entry needs |
|---|---|
| NTIA minimum elements (2021) | Supplier, component name, version, other unique identifiers, dependency relationship, author of the SBOM data, timestamp. |
| CISA (with the NSA and partners), *2026 Minimum Elements for a Software Bill of Materials* (draft August 2025, final July 2026) | Adds, among others, each component's hash and license, the generating tool's name and version, and the generation context (before or after the build, for example). |
| FDA cybersecurity guidance | Adds each component's level of support and end-of-support date; known vulnerabilities and their assessment go in the submission, not necessarily the SBOM. |

OpenSSL is taken from the target system as a platform library:
`find_package(OpenSSL 3.0 REQUIRED)`, linked privately into `minidaq_control` only. A scanner
matches only what the SBOM identifies exactly, and "OpenSSL 3.5.5" is not exact: Ubuntu 26.04 ships
it with backported security fixes (Ubuntu 24.04 shipped OpenSSL 3.0.13 with dozens of them). Seeing
only the upstream version, a scanner reports every fixed vulnerability as open. So the SBOM records
the installed package, with the distribution in its package URL:

```{.python include="tools/make_sbom.py" snippet="platform"}
```

On the build machine, the entry reads:

```text
pkg:deb/ubuntu/libssl3t64@3.5.5-1ubuntu3.7?arch=amd64&upstream=openssl&distro=ubuntu-26.04
```

A scanner then uses the distribution's security data, which knows the package's fixes. Without a
package manager, the generator falls back to the upstream version with a CPE identifier.

### Scanning and triage

The CI job `vulnerability-scan` matches the SBOM against public databases with Grype, pinned to a
release, on every change to main. The database is downloaded each run, so a vulnerability published
tonight fails tomorrow's build until someone decides on it. A scanner does not know whether MiniDAQ
uses the affected function, so each finding gets a decision in
`docs/regulatory/security/vulnerability-triage.json`, in the analysis states of CycloneDX's
vulnerability exploitability exchange (VEX):

- `not_affected`, with a justification from a fixed list (code not present, not reachable, or
  needing a configuration MiniDAQ does not use);
- `exploitable`, with a response (update, workaround);
- `in_triage`, `resolved` or `false_positive`.

`tools/vuln_triage.py` applies the decisions to the scan and fails on cases that would hide a
problem:

```{.python include="tools/vuln_triage.py" snippet="rules"}
```

It fails on a finding without a decision, an exploitable high or critical finding without a fix
date or past it, and a high or critical finding left in triage. A decision no finding matches any
more is reported as stale. The tool also writes a CycloneDX VEX document, which tells a hospital
which vulnerabilities affect the device. MiniDAQ writes SBOM and VEX in CycloneDX 1.5, which its
vendored schema validates. At the time of writing the specification was at 1.7 (October 2025), and
1.6 was also published as Ecma standard ECMA-424. Moving versions changes a format hospitals read,
so it needs a change request.

Figure [](#fig-ch17-vuln) shows the whole job, including the control described next.

```{.figure #fig-ch17-vuln src="book/figures/tikz/ch17/vuln.tex" caption="Vulnerability management in CI. Every finding needs a recorded decision, and a negative control shows that the scanner can find something." alt="Flow from the SBOM to a Grype scan with a fresh database, then to vuln_triage.py, which also reads the recorded VEX decisions and either lets CI pass or fails, and writes a VEX document for hospitals. A negative control with an old OpenSSL version feeds the scanner and must be found." width="85%"}
```

The first GitHub run reported no vulnerabilities. That is the result you should distrust most: a
scanner that cannot match a component also reports nothing. So the job has a negative control. It scans
a copy of the SBOM with the release's original OpenSSL package, which later updates fixed
(`3.5.5-1ubuntu3` on Ubuntu 26.04; `3.0.13-0ubuntu3` on 24.04 up to MiniDAQ 2.3), and fails if
that finds nothing. A clean report then means "matched and fixed", not "never matched". Any check
that passes by finding nothing needs a control that shows it can fail.

The first SOUP review of OpenSSL read the package changelog by hand: 44 security updates between
`0ubuntu3.1` and `0ubuntu3.16`. Most concern features MiniDAQ never uses (DTLS, CMS, PKCS#12, CMP,
OCSP). A handful concern exactly what it uses: X.509 name checks in the client
(CVE-2024-6119), ASN.1 certificate parsing, and TLS 1.3 session handling with `SSL_OP_NO_TICKET`
(CVE-2024-2511, above). All are fixed in the installed package, so the review sets a platform
requirement: MiniDAQ 0.3 needs that package version or later. The SOUP list
(`docs/regulatory/soup-list.md`) records it, marking *verify* what could not be checked against
OpenSSL's own advisories from the build environment.

### Coordinated disclosure

Researchers, hospital security teams and customers find vulnerabilities too. Coordinated
vulnerability disclosure turns their report into a fix before an exploit: a published channel, an
acknowledgment, an assessment, a fix, an agreed disclosure date, and an advisory naming affected
and fixed versions. A researcher who cannot find whom to tell will publish instead. ISO/IEC 29147 covers disclosure, ISO/IEC 30111 internal
handling, and section 524B makes the process law for cyber devices. MiniDAQ's `SECURITY.md` says
where to report; section 8 of the threat model gives the steps. For a real device, contact,
response times and advisories are the manufacturer's (assumption: confirm with team your company's
process).

An incoming vulnerability is a problem report like any other (Chapters 15 and 16). The difference
is the clock: the disclosure date is fixed, and those who need the fix are in hospitals.

::: box-mistakes
- **Scanning without triage.** A red scan that everyone ignores, or a scanner with a suppression
  list that nobody reviews, is worse than no scan: it trains the team to ignore it. Every finding
  gets a decision with a reason, a date and a name.
- **"Not affected" without reading.** "We do not use that feature" is a claim to check in the code,
  not a reflex. For a critical finding, read the advisory's affected function and its fix.
:::

## The change: CR-0004

All of this went in through one change request, CR-0004
(`docs/regulatory/changes/CR-0004-control-api-security.md`). Its impact analysis summarizes what a
security change touches:

- **Requirements:** SRS-SEC-001 to 009; the control API's tests repeated, since they now
  authenticate first.
- **Software items:** a new item `access`, class B; `minidaq_ctl` reclassified from A to B.
- **Risk:** H-08 closed with RC-21 to RC-25.
- **SOUP:** OpenSSL, new, as a reviewed platform library.
- **Interfaces:** API 2.0, a breaking change, with the command `auth`, the error codes
  `unauthenticated` and `forbidden`, and token files.
- **Documents:** ADR 0014, the SRS, the architecture description, the SOUP list, the threat model,
  the known anomalies (MDQ-PR-008 closed).
- **Regulatory:** a change to security controls, whose significance regulatory affairs assesses.

The reclassification surprises people. In Chapter 14 the client was class A: the worst it could do
was send a wrong command the server would reject. Now a defect can hand its operator token to an
impostor. Holding a secret changes what its failure can cause, and so its class.

::: box-regulated
What the regulated setting adds to this chapter's examples:

- The threat model, security requirements and test results, the SBOM and the vulnerability
  assessment are parts of the premarket submission (FDA) and the technical documentation (EU MDR),
  written for a reviewer who has never seen the code.
- The security risk assessment uses exploitability, not failure rates, and feeds the safety risk
  file; a vulnerability that can lead to harm is evaluated as a hazard (Chapter 15), with the
  manufacturer's own scales (assumption: confirm with team which scale your scanner uses, for
  example CVSS with a medical device rubric).
- The hospital receives documentation for secure installation and operation, often in the MDS2
  form (*Manufacturer Disclosure Statement for Medical Device Security*), and the site's
  responsibilities are written there, not only in the threat model.
- After release, vulnerabilities in the device and its SOUP are monitored, triaged and fixed within
  times the manufacturer commits to, and a vulnerability with a risk to patients can lead to a field
  safety corrective action and a report to the authorities.
- Security testing includes an independent penetration test before release, and its findings are
  closed or justified in the release record.
:::

::: box-askteam
1. Is your scanner classified as a cyber device under section 524B, and which of its interfaces does
   the submission's threat model cover?
2. Where are the security risk assessment and the threat model kept, and how do they link to the ISO
   14971 risk file?
3. Which scale is used to rate exploitability, and who decides on a vulnerability's severity for the
   device?
4. Who runs the vulnerability monitoring of the SBOM after release, and how fast must a high finding
   be triaged and fixed?
5. Who performs the penetration tests, and when were the last results reviewed?
:::

## Exercises {.unnumbered}

**Exercise 17.1 (M): Threat model a status page before it is built.** *Goal:* the service team asks
for a read-only status page that the scanner room's display can show (`GET /status` over HTTPS);
model its threats with STRIDE before anyone writes it, and finish the checker that keeps such a
model honest. *Time:* 2 hours. The starter, the acceptance tests and the hints
are in `exercises/ch17/e1_threat_model/`.

**Exercise 17.2 (M): A token store that fails closed.** *Goal:* write the core of MiniDAQ's
authentication yourself, the role of each command and a store of token digests, without OpenSSL; the
TLS part is the chapter's worked example. *Time:* 90 minutes. The starter, the acceptance tests and
the hints are in `exercises/ch17/e2_token_roles/`.

**Exercise 17.3 (E): Triage a vulnerability scan.** *Goal:* the CI job reported six findings for
MiniDAQ's SBOM, with made-up identifiers; decide each one in VEX states, and finish the rules that
check decisions. *Time:* 1 hour. The starter, the acceptance tests and the hints are in
`exercises/ch17/e3_vuln_triage/`.

**Exercise 17.4 (M, extra): Compute what an attack tree says.** *Goal:* write the evaluator that
finds the minimal attacks left once a tree's leaves are marked, and the controls whose failure alone
opens an attack; check it against the threat model's tree, then draw your own for changing a scan's
data unnoticed. *Time:* 2 hours. The starter, the acceptance tests and the hints are in
`exercises/ch17/e4_attack_tree/`.

**Exercise 17.5 (H, extra): Secure defaults for IPv4 and IPv6.** *Goal:* write the start-up check of
SRS-SEC-005 for IPv4 and IPv6, where "loopback" has more spellings than `127.0.0.1`. *Time:* 2
hours. The starter, the acceptance tests and the hints are in `exercises/ch17/e5_secure_bind/`.

## MiniDAQ milestone: threat model, security requirements, authenticated control API {.unnumbered}

::: box-milestone
**Goal.** MiniDAQ has a threat model with a data flow diagram, a checked STRIDE analysis and an
attack tree; security requirements in the SRS, traced to tests; a control API that authenticates
with tokens, authorizes by role and offers TLS 1.3, with secure defaults; OpenSSL as reviewed SOUP
in the SBOM; a vulnerability scan in CI with recorded triage; and H-08 closed. **Start:** tag
`ch16`. **End:** tag `ch17`.
:::

1. Write `docs/regulatory/security/threat-model.md`, `threats.json` and `dataflow.dot`, and add
   `tools/check_threats.py` and the test `docs.threats`.
2. Add SRS-SEC-001 to 009 and the risk controls RC-21 to RC-25 of H-08; record CR-0004 and ADR 0014.
3. Implement `control/access` (tokens, roles, the start-up token) and `control/tls` (TLS 1.3 server
   and verifying client) on OpenSSL 3; add the `Session` to `handle_request`, the security checks
   and the authentication deadline to `ControlServer`, and the options to `minidaq_server` and
   `minidaq_ctl`, with API 2.0.
4. Write the security tests, with the effectiveness tests of RC-21 to RC-23, a throw-away CA for the
   TLS tests and the eavesdropping relay, and the fuzzer's authorization property.
5. Add OpenSSL to the SOUP list with its review, and as a platform component to the SBOM; add the CI
   job `vulnerability-scan`, `tools/vuln_triage.py` with its test, and `SECURITY.md`.
6. Reclassify `minidaq_ctl`, add the item `access`, update the architecture description and close
   MDQ-PR-008; add Exercises 17.1 to 17.5.

**Definition of done.** `ci/run_all.sh` is green on all six presets and static analysis reports
nothing; `docs.risk` shows no open hazard; `docs.threats` fails when you delete a threat that is the
only one of its category for an element; the server refuses to bind `0.0.0.0` without TLS and
tokens; a `stop` without an operator token never stops a running scan; the token never appears in
the relay's capture or the audit trail; the CI vulnerability scan runs and every finding has a
decision. Tag `ch17`.

## Summary {.unnumbered}

- An attack is one more cause in a hazard's sequence of events. IEC 81001-5-1 adds security
  activities to the IEC 62304 life cycle, and the FDA and the EU MDR expect a threat model,
  security requirements, testing, an SBOM and post-market vulnerability management.
- A threat model is a data flow diagram, a STRIDE analysis per element where every threat has a
  status with evidence, and attack trees; MiniDAQ's has 34 threats, a checker and recorded gaps.
- Tokens are random, stored as hashes and compared in constant time; roles fail closed; TLS 1.3
  with a verifying client protects them; H-08 is closed at S2/P2.
- Security tests reproduce the attack; the fuzzer checks an authorization property.
- The SBOM identifies what is installed exactly enough for a scanner, and every finding gets a VEX
  decision with a reason.

## Further reading {.unnumbered}

- IEC 81001-5-1:2021, *Health software and health IT systems safety, effectiveness and security:
  Part 5-1: Security: Activities in the product life cycle*.
- U.S. Food and Drug Administration, *Cybersecurity in Medical Devices: Quality Management System
  Considerations and Content of Premarket Submissions*, guidance, February 2026; it supersedes the
  versions of September 2023 and June 2025, titled *Quality System Considerations*.
- IEC 81001-5-1:2021/ISH1:2025, interpretation sheet 1 of IEC 81001-5-1, December 2025.
- U.S. Food and Drug Administration, Recognized Consensus Standards database, accessdata.fda.gov:
  IEC 81001-5-1, recognition number 13-122, entered 19 December 2022.

