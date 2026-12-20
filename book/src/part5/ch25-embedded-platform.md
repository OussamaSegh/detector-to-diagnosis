# The embedded Linux platform: services, watchdogs and updates {#ch25}

::: box-why
A site lost Friday evening's acquisition. The process was alive, its port open, every command timing
out: the slow-control thread was blocked in a register read, holding the lock every status command
waits for. The site had been updated by copying programs from a USB stick, and a power cut
interrupted the copy. How the PC starts, restarts and updates is design. This chapter writes it
down: a checked platform definition, a systemd watchdog that sees inside the process, least
privilege, and a signed two-slot updater.
:::

**Before you start.** Chapter 4 (real-time profiles and their privileges), Chapter 7 (SBOM and
SOUP), Chapter 14 (maintenance and configuration management in IEC 62304), Chapter 17 (threat model,
TLS, tokens), Chapter 21 (crash reports) and Chapter 22 (device permissions). The units need a
machine with systemd; a container runs only the tests. Reading: about 3 hours. Exercises: 3 to 4
hours. Milestone: 5 hours. If time is short, do Exercises 25.1 and 25.3.

## The platform is part of the device

### What is below MiniDAQ

`ldd` on `minidaq_server` shows the C and C++ libraries and OpenSSL, not the kernel, its command
line (Chapter 4), its settings (Chapter 23), the device permissions (Chapter 22), systemd, or `tar`,
which the updater uses. All are SOUP (Chapters 7 and 14) the product SBOM cannot list, because the
build does not know them. Two PCs with the same MiniDAQ on different kernels are two systems for
verification. Figure [](#fig-ch25-stack) draws the two halves.

```{.figure #fig-ch25-stack src="book/figures/tikz/ch25/stack.tex" caption="What is below MiniDAQ. The product SBOM covers only the top layer; the platform definition names everything under it, and a test run verifies the whole stack it ran on." alt="Six stacked layers: MiniDAQ's three programs; the C and C++ libraries and OpenSSL; systemd and tar; the settings files for sysctl, udev, the user and the units; the kernel with its command line; the PC and boards. A bracket marks the top layer as the product SBOM, another the four below as the platform definition with its own SBOM." width="80%"}
```

### Two ways to a controlled platform

- **A distribution with pinned versions.** Start from a long-term release (MiniDAQ uses Ubuntu 26.04
  LTS), install exactly the verified versions, turn off automatic updates, and capture an image: its
  security team and backported fixes, with its size and rhythm.
- **An image built from source** with the Yocto Project or Buildroot: a small, fully known root file
  system with an SBOM from the build. You follow security fixes yourself, or buy that work.

Products with their own boards usually take the second road, PC-based systems the first. Record the
decision in an ADR, and make the result a definition you can check.

### The platform definition

`platform/platform.json` names the distribution, the kernel and its command line, every package
with its exact version, the kernel settings, the service user and the installed files:

```{.json include="platform/platform.json" from="\"id\":" to="\"sysctl\""}
```

The identifier `minidaq-platform-2` (since the move from Ubuntu 24.04 to 26.04, CR-0043) matters
as much as the versions: the updater refuses a bundle verified for another platform than
`/etc/minidaq/platform-id`. Any change to the definition needs a change request, a SOUP review
(Chapter 14) and a new identifier.

`tools/platform_check.py` collects the facts of a running system (`/etc/os-release`, `uname`,
`/proc/cmdline`, `dpkg-query`, `sysctl`, the installed files) and compares them with the
definition. The core of its `check` function, which goes on with the users, the installed files and
the platform identifier:

```{.python include="tools/platform_check.py" from="def expect(what, found, wanted):" to="expect(f\"sysctl {key}\""}
```

The installation qualification (IQ) records the facts and an empty list of findings
(SRS-PLT-009), so "which OpenSSL did site 14 run in March?" has an answer. The tool also writes the
platform's CycloneDX SBOM with `pkg:deb` package URLs, which match the distribution's advisories.

### Settings that were only in the book

Settings earlier chapters asked for are now files under `packaging/`, listed with their digests,
so the check finds a file edited on site:

| File | What it sets | Chapter |
|---|---|---|
| `sysctl/90-minidaq.conf` | `net.core.rmem_max = 4194304` | 23 |
| `udev/90-minidaq-feb.rules` | group `minidaq` may map the boards' UIO devices | 22 |
| `sysusers/minidaq.conf` | the system user and group `minidaq` | this one |
| `systemd/minidaq.service` | the service, its watchdog and its privileges | this one |
| `systemd/minidaq-rollback.service` | the return to the last confirmed version | this one |
| kernel command line | `isolcpus=1-3 nohz_full=1-3` | 4 |

## Running as a service

### What systemd does for a service

Under systemd a long-running program is a *service* described by a *unit file*: how to start it,
as which user, with which privileges, and what to do when it fails. Three properties matter most:

- **Readiness.** With `Type=notify`, the service counts as started only when it sends `READY=1`,
  so the server really accepts commands.
- **Restarts with a limit.** `Restart=on-failure` restarts it; `StartLimitBurst=` and
  `StartLimitIntervalSec=` stop after a number of failures, and `OnFailure=` starts another unit:
  the hook for an automatic rollback.
- **The watchdog.** With `WatchdogSec=`, the program must send `WATCHDOG=1` once per interval, or
  systemd kills it (`SIGABRT` by default) and the restart policy applies.

MiniDAQ's unit, `packaging/systemd/minidaq.service`, uses all three; its `[Service]` section begins:

```{.ini include="packaging/systemd/minidaq.service" from="[Service]" to="TimeoutStopSec="}
```

With `LoadCredential=`, the TLS key and token hashes of Chapter 17 stay root-only; systemd copies
them into a private directory passed as `%d`. A compromised server sees only its copy, nothing else
under `/etc/minidaq/tls/`.

### The notification protocol

The messages are datagrams on the Unix socket named in `NOTIFY_SOCKET`. systemd documents the
protocol as stable, so MiniDAQ implements it without libsystemd's `sd_notify()`, which keeps the
library off its SOUP list:

```{.cpp include="minidaq/src/control/service_manager.cpp" snippet="notify"}
```

An address starting with `@` is abstract: no file, and the length passed to `sendto` must count
exactly the name's bytes, not `sizeof(addr)`. A new socket per message leaves no descriptor for a
child to inherit. The interval arrives as `WATCHDOG_USEC`, possibly with `WATCHDOG_PID`:

```{.cpp include="minidaq/src/control/service_manager.cpp" snippet="environment"}
```

A value that does not parse stops the server from starting, so a mismatch is found at
installation (Exercise 25.1). `READY=1` is sent after the control API listens (SRS-PLT-001), 5 to
9 ms after start with one simulated board (`measurements/ch25/service_and_update.txt`). At shutdown
the server sends `STOPPING=1` with the signal that caused it.

## A watchdog that sees inside the process

### Why a timer is not enough

A timer thread that sends `WATCHDOG=1` catches only a dead process, which the restart policy
catches anyway. It misses the opening's failure: one thread blocked while the timer goes on.
MiniDAQ's ping means "every loop that matters has made progress recently".

### Heartbeats

Each such loop owns a heartbeat, a time stamp updated every pass. It must never block or take a
lock, so it is one atomic integer:

```{.cpp include="minidaq/include/minidaq/rt/health.hpp" snippet="heartbeat"}
```

Release and acquire suffice: nothing else is published through it. A health monitor knows how
long each heartbeat may be silent:

```{.cpp include="minidaq/include/minidaq/rt/health.hpp" snippet="monitor"}
```

Three loops beat:

- the acquisition service's monitor, every 20 ms by default, silent for at most 2 s;
- the control server's poll loop, at least every 100 ms, at most 5 s;
- with hardware, the slow control, every 100 ms by default, at most 3 s.

The limits are many periods long on purpose: killing a busy server during a scan does more harm
than the hang. The longest legitimate pause decides each limit (assumption: confirm with team,
against the slowest command and the slowest board operation).

### The watchdog thread

The thread pings at half the interval, only while no heartbeat is silent. When health changes it
sends a `STATUS=` line and an audit record, so the reason is on file before the kill:

```{.cpp include="minidaq/src/control/service_manager.cpp" snippet="run"}
```

The watchdog thread starts only after `READY=1`, or a ping could precede the readiness it vouches
for; the TSan build found that:

```{.cpp include="minidaq/apps/minidaq_server.cpp" snippet="watchdog"}
```

`FakeBoard`'s fault `hung_bus` reproduces the opening: the first register access blocks for a
minute. The server ran under a stand-in for systemd with `WatchdogSec=10s`:

| What happens | Seconds after the start |
|---|---:|
| `READY=1` and the first ping | 0.01 |
| slow control silent for its 3 s limit | 3 |
| the watchdog thread's next check: `STATUS=unhealthy: slow control never beat`, no ping | 5.01 |
| systemd's deadline: the last ping plus `WatchdogSec` | 10.01 |

A healthy server pinged every 5.00 s for 32 s. The bound is the interval plus the longest silence
limit: 15 s here. Where a restart ends the scan, 10 s is a reasonable start
(assumption: confirm with team). Figure [](#fig-ch25-watchdog) puts the measured times on one axis.

```{.figure #fig-ch25-watchdog src="book/figures/tikz/ch25/watchdog.tex" caption="The measured run with the hung_bus fault. The slow control never beats; the first check after its 3 s limit withholds the ping, and systemd acts 10 s after the last ping it received." alt="Time line from 0 to 16 seconds. The slow-control row is hung from the start. A dashed line at 3 s marks it unhealthy. The watchdog thread pings at 0.01 s, and at 5.01 s it sends an unhealthy status and no ping. A line at 10.01 s marks systemd acting. Arrows show WatchdogSec as 10 s and the worst case for any hang as 15 s." width="95%"}
```

### After the watchdog fires

Then Chapter 21's crash path runs: `SIGABRT`, a crash report showing the slow-control thread in
the register read, and a restart 2 s later. After the third failure within five minutes the unit
stays failed: endless restarts would hide the problem and fill the disk with core dumps.
Figure [](#fig-ch25-service) shows the whole life cycle.

```{.figure #fig-ch25-service src="book/figures/tikz/ch25/service.tex" caption="The service's life under systemd. READY=1 makes it active and the confirmation follows; a missed ping or a crash restarts it; the third failure in five minutes fails the unit and starts the rollback." alt="State diagram. Starting goes to active on READY=1, then to version confirmed by ExecStartPost. From active, no watchdog ping within 10 s or a crash leads to killed with a crash report, which restarts after 2 s. The third kill in five minutes leads to unit failed, OnFailure starts the rollback unit, which starts the good version, or exits with 3 and waits for a person." width="85%"}
```

A hung kernel needs the PC's hardware watchdog (`RuntimeWatchdogSec=` in `system.conf`), which
resets the machine; whether a reset suits a scan is a platform decision
(assumption: confirm with team).

## Least privilege for a service

### What the server needs

Chapter 4's real-time profile needs `SCHED_FIFO` and locked memory. Root gives them and every
other power: one parser bug and an attacker owns the PC (threat T-07). The server runs as user
`minidaq` with no capabilities; `LimitRTPRIO=80` and `LimitMEMLOCK=infinity` give what the profiles
need. The rest of the unit removes what the server does not use; after the user, the limits and the
directories, it reads:

```{.ini include="packaging/systemd/minidaq.service" from="ProtectSystem=strict" to="SystemCallErrorNumber="}
```

Read it in groups:

- The file system is read-only except the state and runtime directories (`ProtectSystem=strict`,
  `StateDirectory=`, `RuntimeDirectory=`), and `/home` is invisible.
- Devices are closed except the boards' UIO register windows.
- The kernel's tunables, modules, logs, clock and control groups are out of reach.
- Only IP, Unix sockets and netlink exist; `getifaddrs` uses netlink to find the readout interface
  (Chapter 23).
- No setuid program grants new privileges, and no memory is both writable and executable.
- System calls outside the systemd group `@system-service`, or inside `@privileged`, fail with
  `EPERM`.

`RestrictRealtime=yes` is left out, with a comment saying why: it would refuse `SCHED_FIFO`.

### Measuring the result

`systemd-analyze security` scores exposure from 0 to 10; `--offline=true` works on a build
machine. The test `packaging.units` checks the central directives and `systemd-analyze verify`:

| Unit | Exposure | Rating |
|---|---:|---|
| the same service without its hardening lines | 9.4 | UNSAFE |
| `minidaq.service` as shipped | 1.7 | OK |

A score is not a proof: does the filter refuse a call the server needs on a rare path? Under
`strace -f -c`, configure, start, wait and status made 45 different system calls, none refused, with
the synthetic source. UDP and list-mode add `recvmmsg`, `fsync` and the scheduling calls, all in
`@system-service`; system tests against the installed unit cover the rest.

## Updates that can be rolled back

### What can go wrong

Each way an update can fail must still leave a scanner that acquires:

| Failure | What must happen |
|---|---|
| The power fails halfway through | a version that was checked runs after the restart |
| The new version does not start | the old version runs again, without a person |
| The new version starts and has a defect | a person can return to the old version in seconds |
| The bundle was damaged in transit | it is refused before anything changes |
| The bundle was not made by the manufacturer | it is refused before anything changes |
| The bundle is for another platform | it is refused |
| The bundle is an older version | it is refused unless a person asks for a downgrade |
| Two updates run at once | the second one is refused |

Copying over the running version fails most of these. Package managers fail a power cut halfway
and a return without a person. MiniDAQ's updater handles MiniDAQ's files; the platform is updated
as an image (ADR 0020).

### A signed bundle

A bundle is the archive `minidaq-X.Y.Z.tar.gz`, the manifest `update.json` with the archive's size
and SHA-256, and the signature `update.json.sig`:

```{.cpp include="minidaq/include/minidaq/update/bundle.hpp" snippet="manifest"}
```

The archive is reproducible (Chapter 20): members sorted, owner 0, modes 0755 or 0644, times from
`SOURCE_DATE_EPOCH` (gzip header too), and a `MANIFEST.sha256` inside. The members, from the
`archive` function of `tools/make_update.py`:

```{.python include="tools/make_update.py" from="for rel in sorted(contents):" to="tar.addfile(info, io.BytesIO(contents[rel]))"}
```

The manifest is signed with Ed25519 (RFC 8032): 64-byte signatures, no hash or padding to choose,
in OpenSSL 3:

```{.python include="tools/make_update.py" snippet="sign"}
```

The updater verifies the signature before parsing a byte of the manifest, with each Ed25519 public
key in `/etc/minidaq/update-keys/`. `signing::verify`, in `minidaq/src/control/signing.cpp`, tries
the `.pem` files in order:

```{.cpp include="minidaq/src/control/signing.cpp" from="for (const auto& path : keys) {" to="=}"}
```

Then product, platform, version (Semantic Versioning, Exercise 25.2), size and digest are checked;
only then is anything written. Several keys allow rotation. The private key stays in a hardware
security module or on an offline machine (assumption: confirm with team how the key is held and who
may sign). Figure [](#fig-ch25-bundle) shows the order.

```{.figure #fig-ch25-bundle src="book/figures/tikz/ch25/bundle.tex" caption="The checks a bundle passes, in order. The signature is checked before any byte of the manifest is parsed, nothing is written before the archive's digest matches, and every refusal leaves the installed system as it was." alt="Five boxes in a row: the Ed25519 signature, product and platform id, a version newer than the confirmed one, archive size and SHA-256, then extraction checked against MANIFEST.sha256. Under each, a red arrow names what it refuses: an unknown key, another product or platform, an older version, damage in transit, and missing, extra or altered files." width="95%"}
```

### Two slots and a link

`/opt/minidaq` has two slots, `slots/a` and `slots/b`, and a link `current` to one of them, which
the unit starts. A state file records the confirmed slot and any trial:

```{.cpp include="minidaq/include/minidaq/update/slots.hpp" snippet="state"}
```

`rename(2)` replaces the link atomically: `current` always points to one slot or the other.

```{.cpp include="minidaq/src/update/slots.cpp" snippet="switch"}
```

The directory's `fsync` makes the switch survive a power cut.

### Install, confirm, roll back

An installation verifies the bundle, extracts into the idle slot, checks every file, records a trial
and switches. `SlotStore::install`, with the other commands, is in `minidaq/src/update/slots.cpp`;
its last two steps:

```{.cpp include="minidaq/src/update/slots.cpp" from="SlotState next = state_.value_or" to="step(\"switched\");"}
```

`confirm` makes the trial the good version in one write of the state file; `rollback` switches back
and forgets the trial:

```{.cpp include="minidaq/src/update/slots.cpp" from="SlotStore::rollback() {" to="=}"}
```

The unit does the rest. `ExecStartPost=+/usr/lib/minidaq/minidaq_update confirm` runs after
`READY=1`; a version that fails three times makes `OnFailure=` start `minidaq-rollback.service`. If
the failing version is the confirmed one, `rollback` exits with 3 (SRS-PLT-010) and waits for a
person. The updater lives outside the slots, so no update can break the way back. "Comes up" is a
weak "works"; confirming after a daily QC scan is open in ADR 0020.

Installing three programs (0.7 MB, 1.7 MB unpacked) took 46 to 62 ms, a rollback 5 ms and a
confirmation 4 ms. Figure [](#fig-ch25-measured) shows them next to the exposure score.

```{.figure #fig-ch25-measured src="book/figures/plots/ch25/measured.py" caption="Measured on the development machine. Left, the updater's commands, one run each; the second rollback has nothing to do and exits with 3. Right, the exposure score of the unit with and without its hardening lines." alt="Horizontal bars: install into an empty root 57 ms, install as a trial 46 ms, rollback 5 ms, a second rollback 2 ms with exit 3, install again 62 ms, confirm 4 ms. Vertical bars: exposure 9.4, rated UNSAFE, without hardening, and 1.7, rated OK, as shipped." width="100%" inputs="measurements/ch25/service_and_update.txt"}
```

### Surviving a power cut

The order of the writes is the design. After every write a checked version must start, and the
next start must know what was interrupted:

- **Install: verify, extract, check, record, switch.** A cut before the record leaves a slot that
  nothing points to. A cut between the record and the switch leaves a recorded trial that is not
  current; the next start discards it, and the old version runs.
- **Rollback: switch, then record.** A cut between leaves a trial that is not current, which the
  next start discards. The other order could leave the failed version running, unmarked.
- **Confirm: one atomic write** of the state file, written to a temporary name, synced and renamed.

`open()`, which every command runs first, does that repair. After it has locked the store, read
the state file and restored a missing link, it discards a trial that is not current:

```{.cpp include="minidaq/src/update/slots.cpp" from="if (s.state_->trial && s.current_ !=" to="=}"}
```

`Update.APowerCutAfterAnyStepLeavesAVersionThatRuns` throws after each step of an install and a
rollback, reopens the store, and checks that `current` names a slot whose files verify
(SRS-PLT-007). Exercise 25.3 finds the orders on a model of the disk. Figure [](#fig-ch25-slots)
collects them.

```{.figure #fig-ch25-slots src="book/figures/tikz/ch25/slots.tex" caption="Two slots and a link, and the order of the writes in each command. A power cut between any two steps leaves a state that the next start completes or discards, never a version that was not checked." alt="Top: /opt/minidaq with the link current pointing to slots/b, the trial 0.5.1, and a dashed line to slots/a, the confirmed 0.5.0; a state file records which is which. Bottom: install runs verify, extract, check, record trial, switch, with marks for a cut before and after the record; rollback runs switch, then record; confirm is one atomic write." width="70%"}
```

### Extracting without trusting the archive

An archive is instructions for `tar`: `..`, absolute paths, links, device files, setuid bits. The
updater refuses any member outside the slot, then runs `tar` through `posix_spawn` with an absolute
path, a clean environment and options that drop owners and permissions. The environment and the
spawn, from `run_tar`:

```{.cpp include="minidaq/src/update/slots.cpp" from="std::array<char, 9> lc_all" to="posix_spawn_file_actions_destroy"}
```

With only `LC_ALL=C`, no `PATH` or `LD_PRELOAD` reaches `tar`. Afterwards the slot is compared
with `MANIFEST.sha256`: nothing missing or extra, no special file, every digest equal (SRS-PLT-004,
Exercise 25.4).

### Image updates and their frameworks

Updating the platform is the same problem at scale: RAUC, SWUpdate and Mender install root file
systems into A/B partitions with bootloader fallback, OSTree switches versioned trees at boot, all
signing bundles and all platform SOUP, and secure boot moves the check into the hardware's root of
trust. The choice is the platform team's (assumption: confirm with team); MiniDAQ's updater only
touches `/opt/minidaq`. Figure [](#fig-ch25-images) shows both kinds of update.

```{.figure #fig-ch25-images src="book/figures/tikz/ch25/images.tex" caption="Updating the platform and updating MiniDAQ. A secure-boot chain verifies each stage before it runs the next; an image framework writes the root file system that is not running and the bootloader falls back if it fails. MiniDAQ's updater touches only its own two slots under /opt/minidaq. A generic drawing, not any framework's layout." alt="Left: four stacked boxes, firmware as the root of trust, bootloader, kernel and root file system, each verifying the next. Right: a disk with a boot partition holding the bootloader and its state, two root file systems, root A running and root B holding the update, with arrows from the boot partition: boot the update to root B and, dashed, fall back if it fails to root A. Below them, /opt/minidaq with MiniDAQ's own slots a and b. A note says an image framework such as RAUC, SWUpdate, Mender or OSTree writes root A or B, while MiniDAQ's updater writes only its slots." width="95%"}
```

::: box-regulated
- **The platform is SOUP.** The platform definition and its SBOM identify it; a platform change
  gets the same change control and SOUP review as a library upgrade (Chapter 14).
- **Installation is a verified activity.** An installation qualification records that the installed
  system matches its definition: the platform check's facts and findings, the unit files' digests,
  the user and its permissions. Many manufacturers run the system tests against the installed unit
  as part of it.
- **Updates are maintenance.** IEC 62304's software maintenance process covers how released changes
  reach installed devices, and ISO 13485 asks for control of servicing. The signed bundle, its SBOM,
  the platform it is for, the confirmation and the rollback history (`history.jsonl`) are the
  records.
- **Regulators expect updatability.** Section 524B of the US Federal Food, Drug, and Cosmetic Act
  requires manufacturers of cyber devices to provide postmarket updates and patches. The FDA's
  premarket cybersecurity guidance (editions in Chapter 17) expects the submission to describe how
  software is updated and how updates are authenticated. The EU MDR, Annex I section 17, requires
  software built to the state of the art, including information security. A device without an
  authenticated update path is hard to defend in either market; cite the current guidance text.
- **The signing key is part of the design.** Who holds it, how it is protected and how it is
  replaced belong in the security risk management file and the threat model (T-39 to T-53 in
  MiniDAQ's), not only in an operations note.
:::

::: box-mistakes
- **Leaving out a hardening directive without a comment.** The next engineer cannot tell an
  oversight from a decision.
- **Forgetting the directory's `fsync`.** A rename that is only in memory is lost at the power cut
  it was meant to survive.
:::

::: box-askteam
1. How is the acquisition PC's platform defined, who may change it, and how does an installed PC
   prove that it matches?
2. Which process is the scanner's software running as, with which privileges, and which of them does
   it need?
3. What supervises the acquisition software, how would it notice a hung thread, and what happens
   then?
4. How does a new version reach an installed scanner, who signs it, and how is the signing key
   protected?
5. What happens if the power fails during an update, and when did someone last test that?
6. How does a site return to the previous version, how long does it take, and who may do it?
7. How are the platform's security fixes evaluated and delivered, and how long do they take to reach
   a site?
:::

## Signing what the scanner produces

A run's list-mode files, run record, calibration table and QC report carry only a CRC-32, which
whoever can write the file can recompute (threats T-27 and T-54). MiniDAQ signs them with the
updater's Ed25519 code (CR-0027, ADR 0034).

Signing each list-mode file would leave the run record, whose counters say whether the run was
complete, unprotected; a keyed hash would give every verifier a key to forge with. So MiniDAQ signs
the **run record**. With `minidaq_server --signing-key`, the sink hashes each file as it writes, so
gigabytes are not read twice, and the record lists every file's size and SHA-256:

```{.cpp include="minidaq/src/control/listmode_sink.cpp" snippet="sign_record"}
```

The key file is readable only by the server's account. A service has nobody to type a passphrase,
so the server refuses an encrypted key instead of waiting at an unseen prompt (MDQ-PR-073).

The check follows the update's order: signature first, then every file's digest
(`minidaq_listmode verify-run --keys DIR RECORD`, and the analysis package before it reports).
`verify_signed_run`, in `minidaq/src/control/listmode_sink.cpp`, checks the signature on the
record's bytes before it parses them:

```{.cpp include="minidaq/src/control/listmode_sink.cpp" from="auto key = signing::verify(text, sig" to="=}"}
```

Only then does it read the list of files, check each entry's type, and hash each file to compare
its size and SHA-256 with the signed ones.

The tests are mostly about what must fail: a changed byte, a record changed by one space, a removed
file or signature, an unknown key (`Signing.ASignedRunVerifiesUntilAFileOrItsRecordChanges`). A
signature says who wrote the record, not that it is well formed: the first version threw on a signed
size that was a string or a file named `..` (MDQ-PR-071). Each test makes its own keys; a key that
has been in a repository is public.

`tools/calib --sign` signs a calibration table, and a server with `--calibration-keys` refuses an
unsigned one (SRS-CAL-008). The QC tool refuses a run it cannot verify (`minidaq-qc --keys`) and
signs its report (`--sign`). All of it is off until the site installs keys.

Two limits remain. The run key is readable by the server's account, so a signature shows that the
account wrote the run, not that nobody misused it (assumption: confirm with team how keys are
held). And a crash between record and signature leaves a run that does not verify: loud, but
someone must decide what to do with it.

## Exercises {.unnumbered}

**Exercise 25.1 (E): What systemd asks of a service.** *Goal:* read the watchdog settings from
`WATCHDOG_USEC` and `WATCHDOG_PID` with every rule of the protocol, and split a notification
datagram into its assignments. *Time:* 30 minutes. Files: `exercises/ch25/e1_watchdog_env/`.

**Exercise 25.2 (M): Which version is newer.** *Goal:* parse versions and compare their precedence
exactly as Semantic Versioning 2.0.0 defines it. *Time:* 45 minutes. Files:
`exercises/ch25/e2_semver/`.

**Exercise 25.3 (H): Survive a power cut at any step.** *Goal:* install, confirm and roll back on a
model of the disk so that a power failure after any write leaves a system that starts a checked
version, and repair what each cut leaves. *Time:* 90 minutes. Files: `exercises/ch25/e3_power_cut/`.

**Exercise 25.4 (M): Check an unpacked tree against its manifest.** *Goal:* compare a directory with
its `MANIFEST.sha256` in both directions, without following links, and refuse listed paths that
leave the tree. *Time:* 60 minutes. Files:
`exercises/ch25/e4_verify_tree/`.

## MiniDAQ milestone: a platform, a watchdog and signed updates {.unnumbered}

::: box-milestone
**Goal.** MiniDAQ runs on a defined platform as a hardened systemd service whose watchdog sees a
hung loop, and new versions arrive as signed bundles that install into a second slot as a trial,
roll back by themselves when they do not start, and survive a power cut at any step. **Start:** tag
`ch24`. **End:** tag `ch25`.
:::

1. Write change request CR-0011 and ADR 0020; add SRS-PLT-001 to SRS-PLT-011 (SRS version 14), risk
   controls RC-32 and RC-33 (H-05) and RC-34 (H-08), and the update elements and threats T-39 to
   T-53 to the threat model (version 3); update the architecture description (version 11), the SOUP
   list (version 8) and the tool list.
2. Add `rt::Heartbeat` and `rt::HealthMonitor`, beat in the acquisition service's monitor, the
   control server and the slow control, and give `FakeBoard` the fault `hung_bus`.
3. Add `control::ServiceManagerLink` and `control::Watchdog`, and in `minidaq_server` the watch
   list, the watchdog, `READY` after the control API listens and `STOPPING` at shutdown.
4. Add the item `update` (`bundle`, `slots`) and the program `minidaq_update`, the release tool
   `tools/make_update.py`, and their tests, including the power cut after every step.
5. Add `platform/platform.json`, `tools/platform_check.py`, the files under `packaging/` and their
   check `tools/check_units.py`, and the installation document `docs/platform/installation.md`.
6. Add the measurement `measurements/ch25/service_and_update.py` and Exercises 25.1 to 25.4.

**Definition of done.** `ci/run_all.sh` is green on all six presets and static analysis reports
nothing; the trace matrix shows SRS-PLT-001 to SRS-PLT-011 verified;
`systemd-analyze security --offline=true` rates the unit "OK"; the system-call filter refuses
nothing the measurement's run made; every starter of the chapter fails. Tag `ch25`.

## Summary {.unnumbered}

- The platform below MiniDAQ is SOUP. `platform/platform.json` defines it; `tools/platform_check.py`
  checks an installed system and writes its SBOM.
- Ping the watchdog only while every watched loop has beaten within its limit, so a hung register
  read is killed with a crash report.
- Run as an unprivileged user; resource limits give the real-time priorities. Hardening took the
  exposure from 9.4 to 1.7.
- Updates are signed bundles, verified before parsing, installed into the idle slot as a trial
  that a failed start rolls back.
- The order of the writes is the design; a test cuts the power after every step.

## Further reading {.unnumbered}

- The systemd manual pages `systemd.service(5)`, `systemd.exec(5)`, `systemd.unit(5)`,
  `systemd.kill(5)` and `sd_notify(3)`, at freedesktop.org: the reference for every directive and
  message used in this chapter, including the stable notification protocol and its standalone
  implementation.
- L. Poettering, the "systemd for Administrators" series of blog posts (0pointer.de), in particular
  the parts on watchdogs and on securing services: the reasoning behind the features, from their
  author.
- The Yocto Project documentation (docs.yoctoproject.org) and the Buildroot manual (buildroot.org):
  how an embedded Linux image is built from source, with its license and SBOM output.
- RAUC (rauc.io), SWUpdate (sbabic.github.io/swupdate), Mender (mender.io) and OSTree
  (ostreedev.github.io/ostree): open-source A/B and image update frameworks, each with its design
  documentation.

