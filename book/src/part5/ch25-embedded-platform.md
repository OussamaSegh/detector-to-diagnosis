# The embedded Linux platform: services, watchdogs and updates {#ch25}

::: box-why
A scanner's acquisition PC boots unattended in a hospital and runs for months without anyone logging
in. It loses power when someone trips over a cable. A service engineer updates it with a laptop
between two patients. Everything below MiniDAQ (kernel, C library, OpenSSL, service manager) is
software of unknown provenance that your device file must identify. How it starts, what restarts it,
what it may touch and how a new version arrives is design that nobody has written down. This chapter
writes it down: a checked platform definition, a systemd service with a watchdog that sees inside
the process, least privilege, and a signed updater with two slots that survives a power cut at any
step.
:::

**A day in the life.** On Monday a site reports that the scanner "lost" Friday evening's
acquisition. The run record shows a start and nothing else. The server's process was still alive,
its port open, every command timing out, and the crash report empty. A thread dump shows the
slow-control thread blocked in a register read, holding the lock every status command waits for. You
also learn how the site was updated: an engineer copied new programs over the old ones from a USB
stick, a power cut interrupted the copy, and a second copy "made it work again".

**Before you start.** Chapter 4 (real-time profiles and their privileges), Chapter 7 (SBOM and
SOUP), Chapter 14 (maintenance and configuration management in IEC 62304), Chapter 17 (threat model,
TLS, tokens), Chapter 21 (crash reports) and Chapter 22 (device permissions). You need a Linux
machine with systemd for the commands in this chapter; a container without systemd runs the tests
but not the units. Reading: about 3 hours. Exercises: 3 to 4 hours. Milestone: 5 hours. If time is
short, do Exercises 25.1 and 25.3.

## The platform is part of the device

### What is below MiniDAQ

`ldd` on `minidaq_server` shows part of the answer: the C library, the C++ standard library and
OpenSSL's `libssl` and `libcrypto`. It does not show the kernel, its command line (the isolated CPUs
of Chapter 4), its settings (the socket buffer limit of Chapter 23), the device permissions of
Chapter 22, systemd, or `tar`, which the updater uses. Your device depends on each of these and did
not develop it. IEC 62304 calls them SOUP: identify each with its version, state the functional and
performance requirements it must meet and evaluate its published anomalies (Chapters 7 and 14). The
product SBOM of Chapter 7 does not list the platform, because the build does not know it.

So two PCs running the same MiniDAQ version on different C libraries or kernels are, for
verification, two different systems. Every test is evidence about the combination it ran on.

Figure [](#fig-ch25-stack) draws the two halves of that combination.

```{.figure #fig-ch25-stack src="book/figures/tikz/ch25/stack.tex" caption="What is below MiniDAQ. The product SBOM covers only the top layer; the platform definition names everything under it, and a test run verifies the whole stack it ran on." alt="Six stacked layers: MiniDAQ's three programs; the C and C++ libraries and OpenSSL; systemd and tar; the settings files for sysctl, udev, the user and the units; the kernel with its command line; the PC and boards. A bracket marks the top layer as the product SBOM, another the four below as the platform definition with its own SBOM." width="80%"}
```

### Two ways to a controlled platform

- **A general-purpose distribution with pinned versions.** Start from a long-term release (MiniDAQ
  uses Ubuntu 26.04 LTS), install exactly the package versions you verified, turn off automatic
  updates, and capture the result as an image that installation copies onto every PC. You get the
  distribution's security team and backported fixes. You inherit its size (hundreds of packages) and
  its release rhythm.
- **An image built from source** with a build system such as the Yocto Project or Buildroot. You
  choose every package, its version and its configuration, and the build produces a root file system
  that contains nothing else, often read-only. You get a small, fully known system and an SBOM
  from the build. You must follow security fixes yourself, or buy that work from a vendor.

Products with their own boards usually take the second road; PC-based systems often take the
first. Either way, record the decision in an ADR, and make the result a definition you can check.

### The platform definition

MiniDAQ's platform is a file in the repository, `platform/platform.json`, which names the base
distribution, the kernel series and its command line, every package MiniDAQ depends on with its
exact version, the kernel settings, the service's user and the files the image installs:

```{.json include="platform/platform.json" from="\"id\":" to="\"sysctl\""}
```

The identifier `minidaq-platform-2` matters as much as the versions. The move from Ubuntu 24.04
to 26.04 (CR-0043) gave the platform this second identifier. An update bundle names the platform it
was verified for, and the updater refuses it unless that matches `/etc/minidaq/platform-id`. Any
change to the definition is a platform change: a change request, the SOUP review of Chapter 14 for
each new version, and a new identifier.

The definition is only useful if something checks it. `tools/platform_check.py` collects the facts
of a running system (`/etc/os-release`, `uname`, `/proc/cmdline`, `dpkg-query`, `sysctl`, the
installed files) into a JSON file, and compares them with the definition:

```{.python include="tools/platform_check.py" snippet="check"}
```

Every difference is a finding that says what was expected. The installation qualification (IQ)
records the facts and the empty list of findings (SRS-PLT-009). The facts file is kept, so "which
OpenSSL did site 14 run in March?" has an answer. The tool also writes the platform's SBOM in
CycloneDX, with a `pkg:deb` package URL per package, so a vulnerability scanner can match the
distribution's advisories and their backported fixes.

### Settings that were only in the book

Earlier chapters asked for settings that nothing installed. Each is now a file under `packaging/`
that the image installs, listed in the definition with its digest, so the platform check finds a
file someone edited on site:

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

On almost every Linux distribution, PID 1 is systemd, and a long-running program is a *service*
described by a *unit file*. The unit says how to start the program, as which user, with which
privileges, when it counts as started and what to do when it fails. Three properties matter most
for a medical device:

- **Readiness.** With `Type=notify`, systemd considers the service started only when the program
  sends `READY=1`. Units ordered after it, and a person watching `systemctl status`, then know that
  the server really accepts commands, not only that its process exists.
- **Restarts with a limit.** `Restart=on-failure` starts the program again when it exits with an
  error or is killed by a signal. `StartLimitBurst=` and `StartLimitIntervalSec=` stop the restarts
  after a number of failures within an interval; the unit then enters the failed state, and
  `OnFailure=` starts another unit. That is the hook for an automatic rollback.
- **The watchdog.** With `WatchdogSec=`, the program must send `WATCHDOG=1` at least once per
  interval. If it does not, systemd kills it with the signal of `WatchdogSignal=`, `SIGABRT` by
  default, and the restart policy applies.

MiniDAQ's unit uses all three:

```{.ini include="packaging/systemd/minidaq.service" from="[Service]" to="ExecStartPost="}
```

With `LoadCredential=`, the TLS key and token hashes of Chapter 17 stay readable by root only.
systemd copies them, for this service only, into a private directory passed as `%d`. The server
never reads `/etc/minidaq/tls/server.key` itself, so a compromised server sees only its copy and
nothing else under `/etc/minidaq/tls/`.

### The notification protocol

The messages are datagrams on a Unix socket whose address systemd puts in the environment variable
`NOTIFY_SOCKET`.
libsystemd offers `sd_notify()`, but systemd documents the protocol as stable and shows how to
implement it without the library. MiniDAQ does that, which keeps libsystemd off its SOUP list:

```{.cpp include="minidaq/src/control/service_manager.cpp" snippet="notify"}
```

An address starting with `@` is in the abstract namespace: there is no file, and the length passed
to `sendto` must count exactly the name's bytes, so the code computes it instead of using
`sizeof(addr)`. Like `sd_notify()`, it opens a new socket per message: messages are rare, and no
descriptor stays open for a child to inherit.

The watchdog's interval also arrives in the environment, as `WATCHDOG_USEC`, and possibly with
`WATCHDOG_PID`, the process the watchdog is meant for:

```{.cpp include="minidaq/src/control/service_manager.cpp" snippet="environment"}
```

A value that does not parse stops the server from starting. A unit and a program that disagree
should be found at installation, not by running without a watchdog. Exercise 25.1 asks you to write
these rules yourself.

`READY=1` is sent after the control API listens, not when `main` starts (SRS-PLT-001). Measured on
the development machine, with one simulated board, it arrives 5 to 9 ms after the process starts
(`measurements/ch25/service_and_update.txt`). At shutdown the server sends `STOPPING=1` with the
signal that caused it, which shows up in `systemctl status` and the journal.

## A watchdog that sees inside the process

### Why a timer is not enough

The obvious watchdog feeder is a thread that sends `WATCHDOG=1` every few seconds. It catches a
dead process, which the restart policy catches anyway. It misses the opening's failure: one thread
blocked while the others, including the timer, go on. A watchdog is only as good as the evidence
behind each ping. MiniDAQ's ping means "every loop that matters has made progress recently".

### Heartbeats

Each loop that matters owns a heartbeat, a time stamp it updates on every pass. It must never block
or take a lock a hung thread could hold, so it is one atomic integer:

```{.cpp include="minidaq/include/minidaq/rt/health.hpp" snippet="heartbeat"}
```

The release store and the acquire load make the time stamp a value that the reader sees whole;
nothing else is published through it, so no stronger ordering is needed. A health monitor knows
which heartbeats to watch and how long each may be silent:

```{.cpp include="minidaq/include/minidaq/rt/health.hpp" snippet="monitor"}
```

Three loops beat:

- the acquisition service's monitor, every 20 ms by default, silent for at most 2 s;
- the control server's poll loop, at least every 100 ms, at most 5 s;
- with hardware, the slow control, every 100 ms by default, at most 3 s.

The limits are many periods long on purpose. A loop busy for a second is not hung, and killing a
busy server during a scan does more harm than the hang. The longest legitimate pause decides each
limit; MiniDAQ's values are book-level numbers (assumption: confirm with team, against the slowest
command and the slowest board operation).

### The watchdog thread

The thread pings at half the interval, as systemd recommends, and only while no heartbeat is silent.
When the health changes, it sends a `STATUS=` line and writes an audit record, so the reason is on
file before anything kills the process:

```{.cpp include="minidaq/src/control/service_manager.cpp" snippet="run"}
```

The server sends `READY=1` after its control API listens and only then starts the watchdog thread.
Otherwise the first ping could reach systemd before the readiness it vouches for; the TSan build
found that:

```{.cpp include="minidaq/apps/minidaq_server.cpp" snippet="watchdog"}
```

`FakeBoard` gained a fault that reproduces the opening's failure, `hung_bus`: the first register
access blocks for a minute. The measurement starts the server under a stand-in for systemd with
`WatchdogSec=10s` and that fault:

| What happens | Seconds after the start |
|---|---:|
| `READY=1` and the first ping | 0.01 |
| slow control silent for its 3 s limit | 3 |
| the watchdog thread's next check: `STATUS=unhealthy: slow control never beat`, no ping | 5.01 |
| systemd's deadline: the last ping plus `WatchdogSec` | 10.01 |

A healthy server sent a ping every 5.00 s for 32 s in the same measurement. The last ping comes at
most one silence limit after a hang begins, and systemd acts `WatchdogSec` later. So the bound is
the interval plus the longest silence limit: 15 s here. A shorter interval detects sooner but may
kill a server that was only slow. Where a restart ends the scan, 10 s is a reasonable start
(assumption: confirm with team).

Figure [](#fig-ch25-watchdog) puts the measured times on one axis.

```{.figure #fig-ch25-watchdog src="book/figures/tikz/ch25/watchdog.tex" caption="The measured run with the hung_bus fault. The slow control never beats; the first check after its 3 s limit withholds the ping, and systemd acts 10 s after the last ping it received." alt="Time line from 0 to 16 seconds. The slow-control row is hung from the start. A dashed line at 3 s marks it unhealthy. The watchdog thread pings at 0.01 s, and at 5.01 s it sends an unhealthy status and no ping. A line at 10.01 s marks systemd acting. Arrows show WatchdogSec as 10 s and the worst case for any hang as 15 s." width="95%"}
```

### After the watchdog fires

Then the crash path of Chapter 21 runs. systemd sends `SIGABRT`, and the handler writes a crash
report whose stacks show the slow-control thread in the register read. The kernel writes a core dump
if the site allows it, and `Restart=on-failure` starts the server 2 s later. If the board is still
hung, the watchdog fires again. After the third failure within five minutes the unit stays failed:
an endless restart loop would hide the problem and fill the disk with core dumps.

Figure [](#fig-ch25-service) puts readiness, restarts, the limit and the rollback in one picture.

```{.figure #fig-ch25-service src="book/figures/tikz/ch25/service.tex" caption="The service's life under systemd. READY=1 makes it active and the confirmation follows; a missed ping or a crash restarts it; the third failure in five minutes fails the unit and starts the rollback." alt="State diagram. Starting goes to active on READY=1, then to version confirmed by ExecStartPost. From active, no watchdog ping within 10 s or a crash leads to killed with a crash report, which restarts after 2 s. The third kill in five minutes leads to unit failed, OnFailure starts the rollback unit, which starts the good version, or exits with 3 and waits for a person." width="85%"}
```

The service watchdog cannot catch a hung systemd or kernel. For those, systemd can feed the PC's
hardware watchdog (`RuntimeWatchdogSec=` in `system.conf`), which resets the machine. Whether the
acquisition PC has one, and whether a reset is the right reaction during a scan, is a platform
decision (assumption: confirm with team).

## Least privilege for a service

### What the server needs

Chapter 4's real-time profile needs `SCHED_FIFO` priorities and locked memory. Running as root gives
them, and every other power too: one bug in the control API's parser and an attacker owns the PC
(threat T-07). Instead the server runs as the user `minidaq` with no capabilities. Resource limits
(`LimitRTPRIO=80`, `LimitMEMLOCK=infinity`) give exactly what the profiles need.

The rest of the unit removes what the server does not use:

```{.ini include="packaging/systemd/minidaq.service" from="User=minidaq" to="SystemCallErrorNumber="}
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

`RestrictRealtime=yes` is missing on purpose, and a comment says why: it would refuse the
`SCHED_FIFO` the profile needs. Every recommended directive the unit leaves out deserves such a
comment.

### Measuring the result

`systemd-analyze security` scores a unit's exposure from 0 (nothing exposed) to 10. With
`--offline=true` it reads the unit file, so it works on a build machine. On every build, the test
`packaging.units` checks that the unit keeps its central directives (no capabilities, no new
privileges, a read-only system) and that `systemd-analyze verify` accepts it:

| Unit | Exposure | Rating |
|---|---:|---|
| the same service without its hardening lines | 9.4 | UNSAFE |
| `minidaq.service` as shipped | 1.7 | OK |

A score is a summary, not a proof. The more useful question is whether the system-call filter
refuses something the server needs, which would show up months later as an `EPERM` in a rare path.
The measurement runs configure, start, wait and status under `strace -f -c`: 45 different system
calls, none refused. That covers the synthetic source only. UDP input and list-mode files add
`recvmmsg`, `fsync` and the real-time scheduling calls, all in `@system-service`. Running each
mode's system tests against the installed unit during installation qualification covers the rest.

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

Copying files over the running version fails most of these. Package managers handle several, but
not a power cut halfway (a half-installed package needs a person) or a return without a person, and
they trust whoever can publish to the PC's repository. MiniDAQ's updater handles MiniDAQ's own
files; the platform is updated as an image by its own process (ADR 0020).

### A signed bundle

A bundle is three files in a directory: the archive `minidaq-X.Y.Z.tar.gz`, the manifest
`update.json`, and its signature `update.json.sig`. The manifest names the archive with its size and
SHA-256 digest, and says what the bundle is:

```{.cpp include="minidaq/include/minidaq/update/bundle.hpp" snippet="manifest"}
```

The release side builds the archive reproducibly: members sorted, owner 0, modes 0755 or 0644,
times and gzip header from `SOURCE_DATE_EPOCH`, and a `MANIFEST.sha256` inside with every file's
digest. The same stage gives the same bytes, comparable with the SBOM and build record (Chapter 20).

```{.python include="tools/make_update.py" snippet="archive"}
```

The manifest is signed with Ed25519 (RFC 8032): 64-byte signatures, no choice of hash or padding,
and provided by OpenSSL 3, already in the platform:

```{.python include="tools/make_update.py" snippet="sign"}
```

On the acquisition PC, the updater verifies the signature before it parses a single byte of the
manifest, with each public key in `/etc/minidaq/update-keys/` in turn; only Ed25519 keys count:

```{.cpp include="minidaq/src/control/signing.cpp" snippet="verify"}
```

Then the manifest's product and platform are compared with the PC's, its version with the confirmed
one (Exercise 25.2 does this by the rules of Semantic Versioning), and the archive's size and digest
with the manifest's. Only then is anything written. Several keys are accepted, so a new key can be
installed before the old one retires. The private key stays with the release process, in a hardware
security module or on an offline machine (assumption: confirm with team how the key is held and who
may sign). Figure [](#fig-ch25-bundle) shows the order.

```{.figure #fig-ch25-bundle src="book/figures/tikz/ch25/bundle.tex" caption="The checks a bundle passes, in order. The signature is checked before any byte of the manifest is parsed, nothing is written before the archive's digest matches, and every refusal leaves the installed system as it was." alt="Five boxes in a row: the Ed25519 signature, product and platform id, a version newer than the confirmed one, archive size and SHA-256, then extraction checked against MANIFEST.sha256. Under each, a red arrow names what it refuses: an unknown key, another product or platform, an older version, damage in transit, and missing, extra or altered files." width="95%"}
```

### Two slots and a link

The installed system under `/opt/minidaq` has two directories for versions, `slots/a` and `slots/b`,
and a symbolic link `current` that points to one of them. The unit starts
`/opt/minidaq/current/bin/minidaq_server`. A state file records which slot holds the last confirmed
version and which, if any, holds a trial:

```{.cpp include="minidaq/include/minidaq/update/slots.hpp" snippet="state"}
```

Switching versions is replacing the link, and `rename(2)` replaces it atomically: at every instant,
`current` exists and points to one slot or the other.

```{.cpp include="minidaq/src/update/slots.cpp" snippet="switch"}
```

The `fsync` of the directory after the rename makes the switch survive a power cut; without it, the
rename may still be only in memory.

### Install, confirm, roll back

An installation extracts into the slot that does not run, checks every file, records the new version
as a trial and switches:

```{.cpp include="minidaq/src/update/slots.cpp" snippet="install"}
```

`confirm` makes the trial the good version; `rollback` switches back and forgets the trial:

```{.cpp include="minidaq/src/update/slots.cpp" snippet="confirm"}
```

The unit does the rest. `ExecStartPost=+/usr/lib/minidaq/minidaq_update confirm` runs once the
server has sent `READY=1`, so a version that comes up is confirmed. A version that does not come up
fails three times, the unit fails, and `OnFailure=` starts `minidaq-rollback.service`, which rolls
back and restarts the good version. If the failing version is already the confirmed one, `rollback`
exits with status 3 (SRS-PLT-010) and the system waits for a person instead of looping. The image
installs the updater outside the slots, so no update can break the way back.

"Comes up" is a weak definition of "works": a version that acquires wrong data is confirmed all the
same. A stricter confirmation, say after a daily quality-control scan, is open in ADR 0020.

Installing a bundle of the three programs (0.7 MB, 1.7 MB unpacked) took 46 to 62 ms, a rollback 5
ms and a confirmation 4 ms. What a site notices is the engineer's procedure around them.
Figure [](#fig-ch25-measured) shows these times next to the unit's exposure score.

```{.figure #fig-ch25-measured src="book/figures/plots/ch25/measured.py" caption="Measured on the development machine. Left, the updater's commands, one run each; the second rollback has nothing to do and exits with 3. Right, the exposure score of the unit with and without its hardening lines." alt="Horizontal bars: install into an empty root 57 ms, install as a trial 46 ms, rollback 5 ms, a second rollback 2 ms with exit 3, install again 62 ms, confirm 4 ms. Vertical bars: exposure 9.4, rated UNSAFE, without hardening, and 1.7, rated OK, as shipped." width="100%" inputs="measurements/ch25/service_and_update.txt"}
```

### Surviving a power cut

The order of the writes is the design. After every write the system must still start a checked
version, and the next start must know what an interrupted operation left behind:

- **Install: verify, extract, check, record, switch.** A cut before the record leaves a slot that
  nothing points to. A cut between the record and the switch leaves a recorded trial that is not
  current; the next start discards it, and the old version runs.
- **Rollback: switch, then record.** A cut between the two leaves a recorded trial that is not
  current, which the next start discards: the rollback completes itself. The other order could leave
  the failed version running with nothing saying it is a trial.
- **Confirm: one atomic write** of the state file, written to a temporary name, synced and renamed.

`open()`, which every command runs first, does that repair:

```{.cpp include="minidaq/src/update/slots.cpp" snippet="open"}
```

The unit test `Update.APowerCutAfterAnyStepLeavesAVersionThatRuns` gives the store a hook that
throws after a chosen step, simulating the power failure there. For every step of an install and a
rollback, it reopens the store and checks that `current` names a slot whose files verify
(SRS-PLT-007). Exercise 25.3 asks you to find the orders yourself on a small model of the disk.

Figure [](#fig-ch25-slots) collects the orders and what each cut leaves behind.

```{.figure #fig-ch25-slots src="book/figures/tikz/ch25/slots.tex" caption="Two slots and a link, and the order of the writes in each command. A power cut between any two steps leaves a state that the next start completes or discards, never a version that was not checked." alt="Top: /opt/minidaq with the link current pointing to slots/b, the trial 0.5.1, and a dashed line to slots/a, the confirmed 0.5.0; a state file records which is which. Bottom: install runs verify, extract, check, record trial, switch, with marks for a cut before and after the record; rollback runs switch, then record; confirm is one atomic write." width="70%"}
```

### Extracting without trusting the archive

An archive is a list of instructions for `tar`: names with `..`, absolute paths, links, device
files, setuid bits, owners. The updater first lists the members and refuses any name outside the
slot. Then it runs `tar` as a child process, through `posix_spawn`, with an absolute path, a clean
environment and options that drop owners and permissions:

```{.cpp include="minidaq/src/update/slots.cpp" snippet="spawn"}
```

With an environment of only `LC_ALL=C`, no `PATH`, `LD_PRELOAD` or locale of the caller reaches
`tar`, and its listing is in a known format. After extraction, the slot is compared with
`MANIFEST.sha256`: nothing missing, nothing extra, no link or special file, every digest equal
(SRS-PLT-004). Exercise 25.4 is that check.

### Image updates and their frameworks

Updating the platform (kernel, libraries, systemd) raises the same problems at a larger scale, and
open-source frameworks solve them. RAUC, SWUpdate and Mender install whole root file systems into
A/B partitions, and the bootloader falls back when the new one does not boot. OSTree keeps versioned
file-system trees and switches between them at boot. All sign their bundles, and all become SOUP of
the platform. A secure-boot chain (firmware verifies the bootloader, the bootloader the kernel, the
kernel the root file system) moves the signature check into the hardware's root of trust: the
strongest form and the most work. The choice is the platform team's (assumption: confirm with team).
MiniDAQ must not depend on it, so its updater only touches `/opt/minidaq`.

Figure [](#fig-ch25-images) puts the two kinds of update side by side.

```{.figure #fig-ch25-images src="book/figures/tikz/ch25/images.tex" caption="Updating the platform and updating MiniDAQ. A secure-boot chain verifies each stage before it runs the next; an image framework writes the root file system that is not running and the bootloader falls back if it fails. MiniDAQ's updater touches only its own two slots under /opt/minidaq. A generic drawing, not any framework's layout." alt="Left: four stacked boxes, firmware as the root of trust, bootloader, kernel and root file system, each verifying the next. Right: a disk with a boot partition holding the bootloader and its state, two root file systems, root A running and root B holding the update, with arrows from the boot partition: boot the update to root B and, dashed, fall back if it fails to root A. Below them, /opt/minidaq with MiniDAQ's own slots a and b. A note says an image framework such as RAUC, SWUpdate, Mender or OSTree writes root A or B, while MiniDAQ's updater writes only its slots." width="95%"}
```

::: box-regulated
- **The platform is SOUP.** IEC 62304 asks you to identify every SOUP item by name, manufacturer and
  version, and to evaluate its anomaly lists; the platform definition and its SBOM are that
  identification for everything below MiniDAQ. A platform change goes through the same change
  control and SOUP review as a library upgrade (Chapter 14).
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
- **Feeding the watchdog from a timer.** It proves that the timer runs. Ping only when the loops you
  depend on have beaten.
- **Silence limits as short as the loop's period.** A busy second kills a healthy server in the
  middle of a scan. Measure the longest legitimate pause first.
- **Restarting forever.** A fault that survives a restart will survive the next one. Limit the
  restarts and leave the unit failed for a person.
- **Running as root to get real-time priorities.** Resource limits give exactly the priorities and
  locked memory the profile needs, without capabilities.
- **Copying the new version over the running one.** A power cut leaves a mix, and there is no way
  back. Install beside it and switch atomically.
- **Switching before checking, or recording a rollback before switching.** Each order leaves a
  window in which the running version is not the one the state describes. Write the order down and
  cut the power after every step in a test.
- **Parsing before verifying.** Code that parses an unsigned manifest runs on attacker-controlled
  input. Verify the signature over the raw bytes first.
- **Trusting what the archive says about itself.** Refuse members outside the slot, drop owners and
  permissions, and compare the extracted tree with the signed list.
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

Other files' authors matter too. A run's list-mode files, its run record, its calibration table
and its QC report are read later by people who must trust them. Each carries only a CRC-32, which
detects damage, not a deliberate change: whoever can write the file can recompute the CRC (threat
model, T-27 and T-54). MiniDAQ signs them with the updater's Ed25519 code, shared by the update
tool, the server and `minidaq_listmode` (CR-0027, ADR 0034).

What to sign decides what a verifier can say. Signing each list-mode file would leave the run
record, whose counters say whether the run was complete, unprotected. A keyed hash would give every
verifier a key to forge with. MiniDAQ signs the **run record**. With `minidaq_server --signing-key`,
the sink hashes each file in its I/O thread as it writes, so gigabytes are not read twice, and the
record lists every file's size and SHA-256 before it is signed:

```{.cpp include="minidaq/src/control/listmode_sink.cpp" snippet="sign_record"}
```

The key file is not encrypted; only the server's account may read it. A server started by the
service manager has nobody to type a passphrase, so it refuses an encrypted key with the reason
instead of waiting at an unseen prompt (problem report MDQ-PR-073).

One signature vouches for the whole run. The check follows the update's order: the signature first,
then every file against its digest (`minidaq_listmode verify-run --keys DIR RECORD`, and the
analysis package before it reports):

```{.cpp include="minidaq/src/control/listmode_sink.cpp" snippet="verify_run"}
```

The tests are mostly about what must fail: a changed byte in a data file, a record changed by one
space, a removed file, a removed signature, a key the site never installed
(`Signing.ASignedRunVerifiesUntilAFileOrItsRecordChanges`). A signature says who wrote the record,
not that it is well formed. So a second test signs malformed records with a trusted key: a size that
is a string, a file named `..`. The first version read those fields unchecked and threw
(MDQ-PR-071); every field's type is now checked first. Each test makes its own keys. No private key
is in the repository, because a key that has been in one must be treated as public.

The procedure that makes a calibration table signs it (`tools/calib --sign`). A server started
with `--calibration-keys` checks the signature before parsing and refuses a table no trusted key
signed (SRS-CAL-008). The QC tool refuses a run it cannot verify (`minidaq-qc --keys`) and signs its
own report (`--sign`). All of it is off unless the site installs keys; a site that does not keeps
the gap it had, as the threat model says.

Two limits remain. The run key lies on the acquisition PC, readable by the server's account, so a
signature shows that the account wrote the run, not that nobody misused it. A hardware key store
raises the bar (assumption: confirm with team how keys are held). And a crash between the record and
its signature leaves a run that does not verify: a loud failure, but someone must decide what to do
with that run.

## Exercises {.unnumbered}

**Exercise 25.1 (E): What systemd asks of a service.** *Goal:* read the watchdog settings from
`WATCHDOG_USEC` and `WATCHDOG_PID` with every rule of the protocol, and split a notification
datagram into its assignments. *Time:* 30 minutes. The starter, the acceptance tests and the hints
are in `exercises/ch25/e1_watchdog_env/`.

**Exercise 25.2 (M): Which version is newer.** *Goal:* parse versions and compare their precedence
exactly as Semantic Versioning 2.0.0 defines it. *Time:* 45 minutes. The starter, the acceptance
tests and the hints are in `exercises/ch25/e2_semver/`.

**Exercise 25.3 (H): Survive a power cut at any step.** *Goal:* install, confirm and roll back on a
model of the disk so that a power failure after any write leaves a system that starts a checked
version, and repair what each cut leaves. *Time:* 90 minutes. The starter, the acceptance tests and
the hints are in `exercises/ch25/e3_power_cut/`.

**Exercise 25.4 (M): Check an unpacked tree against its manifest.** *Goal:* compare a directory with
its `MANIFEST.sha256` in both directions, without following links, and refuse listed paths that
leave the tree. *Time:* 60 minutes. The starter, the acceptance tests and the hints are in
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
nothing; the trace matrix shows SRS-PLT-001 to SRS-PLT-011 verified; `systemd-analyze security
--offline=true` rates the unit "OK"; the system-call filter refuses nothing the measurement's run
made; every starter of the chapter fails. Tag `ch25`.

## Summary {.unnumbered}

- The platform below MiniDAQ (kernel, C and C++ libraries, OpenSSL, systemd, `tar`, kernel settings)
  is SOUP and part of what you verify. `platform/platform.json` defines it with exact versions and
  an identifier; `tools/platform_check.py` checks an installed system against it and writes its
  SBOM.
- Settings that earlier chapters only described (socket buffers, isolated CPUs, device permissions,
  the service user) are now installed files, listed with their digests.
- The server runs as a `Type=notify` systemd service: `READY=1` once the control API listens,
  restarts on failure, three failures within five minutes and the unit fails and starts the rollback
  unit. The notification protocol takes a few system calls and no library.
- The watchdog pings at half `WatchdogSec` only while every watched loop has beaten within its limit
  (2 s, 3 s, 5 s). A hung register read was reported unhealthy after 5 s and would be killed 10 s
  after the last ping, with `SIGABRT` and a crash report that shows where it hung.
- The server runs as its own user without capabilities; resource limits give it the real-time
  priorities and locked memory it needs. The hardening lowers `systemd-analyze security`'s exposure
  from 9.4 to 1.7, and the system-call filter refused none of the 45 calls a run made.
- Updates are signed bundles: a reproducible archive, a manifest with its digest, an Ed25519
  signature verified before anything is parsed. They install into the slot that does not run, are
  checked file by file, run as a trial that `confirm` keeps and a failed start rolls back, and
  refuse other platforms and older versions.
- The order of the writes is the design: install records before it switches, rollback switches
  before it records, and `open()` repairs what any cut leaves; a test cuts the power after every
  step. Installing took 46 to 62 ms and a rollback 5 ms.
- Updates are maintenance in IEC 62304's sense and an explicit expectation of regulators; the
  signing key and its handling belong in the threat model and the security risk management file.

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

