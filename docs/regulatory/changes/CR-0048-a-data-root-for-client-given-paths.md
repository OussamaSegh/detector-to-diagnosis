# CR-0048: A data root that confines every file path a client gives

| Field | Value |
|---|---|
| Status | implemented |
| Requested | 2026-11-29, by the integration thread of release 3.0.0 |
| Source | problem report MDQ-PR-118 (found from CodeQL's six cpp/path-injection alerts on PR #35) |
| Decision | approved, 2026-11-29, by the coordinator under the software lead's standing delegation (2026-11-23), with the risk control numbered RC-62, the work based on main with schema 3.0, and the check-then-use race stated as residual risk |
| Commits | 2fe5b5b (code, tests, records and book), and the commit that names it here |

## Description

The control protocol's `configure` command carries three file paths that the server uses:
`output.directory`, into which the list-mode sink writes the run's files, and
`calibration.file` (with its signature, `<file>.sig`) and `rt_profile_file`, which the
acquisition service reads. Today they are used as given (MDQ-PR-118). The change gives the server
one directory, its **data root**, and confines all three to it:

1. **The option.** `minidaq_server --data-root DIR`. When it is absent the data root is the
   server's working directory at start-up, so the shipped unit (`WorkingDirectory=/var/lib/minidaq`)
   is confined without a change to it; the unit names the option anyway, so that it is visible
   in the installation record. The server refuses to start, with exit status 2, when the root
   does not exist, is not a directory or is a symbolic link; it opens the root once and keeps its
   canonical path.
2. **The rule.** A client-given path is resolved as follows, at `configure`:
   - a relative path is taken relative to the data root; an absolute path is accepted only when
     it names the root or something below it;
   - a path with a `..` component is refused, whatever it resolves to (lexically, before any
     file system access);
   - the path is then canonicalized (`std::filesystem::weakly_canonical`, which follows every
     symbolic link that exists), and refused when the result is not the root or below it; so is
     a calibration table whose `.sig` resolves outside;
   - the run uses the canonical path, so a link changed after `configure` does not move it.
   The output directory is resolved again when a run starts, because it may be created between
   the two (it is never created by the server).
3. **The error.** A refused path is a `config_error`, as any invalid configuration is now, whose
   message starts with the member (`/output/directory`, `/calibration/file`, `/rt_profile_file`),
   as the service's other refusals of a configuration do, and says `outside the data root` or
   names the `..` component; a changed output directory at `start` is a `config_error` too. The message repeats the path as
   the client gave it, never its canonical form, so that a refusal does not tell the client what
   a link points to. The refusal is recorded in the audit trail with the client (as every
   rejected `configure` is, SRS-CTL-032). No new error code, so no client changes.
4. **What it leaves alone.** The paths the operator gives on the server's command line
   (`--config`, `--hardware`, `--tokens`, `--tls-cert`, `--tls-key`, `--audit`, `--crash-report`,
   `--signing-key`, `--calibration-keys`) are not confined: the operator chooses them with the
   rights the server runs with. The configuration given with `--config` goes through the same
   `configure` as a client's and is confined like one, so a site that keeps its paths elsewhere
   sets `--data-root`. `minidaq_sim`, `minidaq_listmode` and the other tools read their
   own command line only and are not affected.
5. **CodeQL.** Once the rule is implemented, `.github/codeql/codeql-config.yml` excludes
   `cpp/path-injection`, and `codeql.yml` uses it with `config-file`. Its comment names the six
   alerted sources, all operator options, and points to the threat model's invariant: every file
   path a client gives is confined to the data root (SRS-SEC-010). A test enforces the invariant
   (Verification), and a change that adds a path to the protocol without confining it fails that
   test before it can rely on the filter.

The check is made at `configure` and at the start of a run, not at every `open`. The residual
window, a link replaced inside the root between the check and the use, needs write access to the
root, which is the server's own user (`/var/lib/minidaq`, `minidaq`, 0750): whoever has it can
already change the run's files. Kernel-enforced resolution (`openat2` with `RESOLVE_BENEATH`)
would close it and needs every file operation of the sink and the service to work relative to a
directory descriptor; it is the alternative recorded in the ADR, not this change.

## Reason

A client with the operator role can make the server write a run into any directory its user can
write and read any file its user can read as a calibration table or a profile (MDQ-PR-118). The
shipped unit limits the damage (`ProtectSystem=strict` leaves only `/var/lib/minidaq`, the
runtime directory and a private `/tmp` writable, `ProtectHome=yes`), but a site that runs the
server otherwise has no limit, and even under the unit a run can be written beside the audit trail
and the crash reports, or read from the service's credentials directory as a "calibration table"
whose parse error then describes it. The threat model names neither. Without the change the six
CodeQL alerts stay open on main, and a query filter would rest on an invariant that is false.

## Impact analysis

### Requirements

- **SRS-CFG-012**: unchanged. The draft changed it, but the configuration reader does not know
  the data root; the check is the service's, and SRS-SEC-010 states it.
- **SRS-SEC-010** (new, SRS version 45): "The acquisition service shall resolve every file path a
  client gives in `configure` (the output directory, the calibration table and its signature,
  the real-time profile) against the server's data root, `--data-root` or the working directory
  at start-up, and refuse with `config_error` a path that has a `..` component or that, with its
  symbolic links followed, is not the data root or below it." Item `service`. Verified by test.
- **SRS-CAL-001**, **SRS-CAL-008**, **SRS-OUT-003**: unchanged, re-verified (their tests use
  paths in a temporary directory, which becomes the tests' data root).

### Software items and safety class

`service` (the acquisition service and the new `control/data_root`: the resolver and its use at
`configure` and at the start of a run) and the server program (the option). The reader
(`config`) is unchanged. All class B, as before; no segregation
changes.

### Risk

H-08 (acquisition controlled by an unauthorized party) gains **RC-62**, protective: "A path a
client gives is confined to the data root (SRS-SEC-010)". It reduces no probability, because the
sequence still needs an operator token (RC-21); it removes the hazardous situation in which a
run's data is written where the site's archive does not look for it, or onto another file system
that fills. The risk estimate of H-08 is unchanged. A calibration table below the root is
writable by the server's own user, as one anywhere else the server could read was; its
integrity comes from its checks and, with `--calibration-keys`, its signature (T-54), not from
where it is. A new threat, **T-58** (server, T and I): "A
client with the operator role names, in `configure`, a directory or file outside the server's
data, so that the run is written or a file is read where the site does not expect", mitigated,
with RC-21 and SRS-SEC-010. The threat model's data-flow section states the invariant, and that a
change adding a path to the protocol must confine it or remove the CodeQL filter.

### SOUP

None.

### Interfaces and data formats

- Server command line: one new option, `--data-root DIR`; documented in the man page text of
  Chapter 17 and the installation guide.
- Control protocol: no new command, member or error code; a `configure` that 2.x accepted with an
  absolute path outside the root is now refused. This is a behavior change of API 4.0 (CR-0044)
  and goes into its release notes.
- Configuration schema: no member changes; the descriptions of `output.directory`,
  `calibration.file` and `rt_profile_file` say "relative to the server's data root, or an absolute
  path below it". CR-0045 (schema 3.0, the topology) moves sections and is being written by
  workstream X: the three members keep their meaning wherever 3.0 puts them, and the wording is
  agreed with that workstream before either is merged.
- `docs/migration-3.0.md`: a configuration whose paths are outside `/var/lib/minidaq` either
  moves the files below it or the site sets `--data-root` in the unit; `tools/migrate_config.py`
  warns about an absolute path outside a root given with `--data-root` (a warning, not a change).

### Documents

SRS (SRS-CFG-012, SRS-SEC-010), the risk file (H-08, RC-62), `threats.json` and the threat model
(T-58, the invariant, a new version), the installation guide (the option and the layout table),
`packaging/systemd/minidaq.service` (the option), the trace matrix, `docs/migration-3.0.md`, the
known-anomalies list (MDQ-PR-118 closes), `codeql.yml` and its new configuration, and the book:
Chapter 17 (the threat it missed and how it was found, as an example of a scan that pointed at
the wrong lines and the right problem) and Chapter 26 (its calibration listing names a table
below the root). The system tests' harness gives each server its test directory as the data
root.

### Regulatory

No change of intended use. It adds a security control to a class B item and changes no
safety-relevant function's behavior for a configuration whose paths are below the root. Not a
significant change for the notified body; recorded in the cybersecurity documentation of the
release (threat model, SBOM unchanged).

## Verification

- `minidaq/tests/unit/test_data_root.cpp`, each with `// REQ: SRS-SEC-010`:
  - `DataRoot.APathBelowTheRootIsAcceptedInItsCanonicalForm`: relative, absolute inside, `.`, and
    a directory not made yet;
  - `DataRoot.APathOutsideTheRootIsRefused`: absolute paths outside, and a sibling whose name
    starts with the root's;
  - `DataRoot.ADotDotComponentIsRefusedEvenWhereItWouldStayInside`;
  - `DataRoot.ALinkThatLeavesTheRootIsRefusedWithoutSayingWhereItPoints`, and a link that stays
    inside is followed;
  - `DataRoot.TheRootItselfMustBeADirectoryAndNotALink`;
  - `DataRoot.ConfigureRefusesEachClientPathOutsideTheRootAndAuditsIt`: each of the three
    members, a `config_error` whose message starts with the member, the state stays idle, and
    the audit trail has the refusal;
  - `DataRoot.ASignatureBesideATableInsideThatLinksOutsideIsRefused`: the `.sig` is not read;
  - `DataRoot.StartRefusesAnOutputDirectoryReplacedByALinkSinceConfigure`;
  - `DataRoot.EveryPathMemberOfTheConfigurationSchemaIsConfined`: the invariant's check, which
    finds `/rt_profile_file`, `/output/directory` and `/calibration/file` in schema 3.0.
- System tests: `Startup.test_a_client_cannot_direct_a_run_outside_the_data_root` (an absolute
  directory outside, `..` and a link, then a run into a relative directory below the root) and
  `--data-root` missing or a file in
  `test_each_start_up_file_that_cannot_be_used_stops_the_server_with_its_reason`. The harness
  gives each server its test directory as the root.
- `tools/test_migrate_config.py`: `--data-root` names what a server with that root refuses.
- `ctest -L unit` with GCC 15 and Clang 21 and `ctest -L system`, on `ubuntu:26.04`;
  `tools/static_analysis.sh`; the CodeQL job with the filter, on the pull request.
- The trace matrix, the layer map, the software items, `check_changes.py`, `anomalies.py`
  (MDQ-PR-118 closed with this request).

## Decision

Approved on 2026-11-29 by the coordinator, under the software lead's standing delegation of
2026-11-23 ("I am the customer, you are the planner and builder, you approve and decide"), on
the integration thread's recommendation, with three conditions: the risk control is RC-62
(RC-57 to RC-61 were taken by workstream X's requests), the work is based on main with schema 3.0,
and the remaining check-then-use race is stated as residual risk (Description, last paragraph;
T-58's note).
