# Release 3.0.0 structural coverage review

The review that the development plan asks of a release (SDP section 6, structural coverage): every
branch and condition that the tests never took both ways on a line of a class B file changed since
release 2.3.0 (tag `book-v2.3.0`). The lines come from the `coverage` build of the release checks
(commit 48ee09d), `coverage/uncovered.txt`, restricted to the lines that
`git diff -U0 book-v2.3.0 48ee09d` adds or changes in class B source: 77 lines in 14 files. The
totals per software item are in `coverage.txt`. Line numbers are those of 48ee09d.

## Lines changed since 2.3.0

The release changed class B code in CR-0044 (control API 4.0, events, `minidaq_ctl wait` and
`events`), CR-0045 (list-mode MDQ-L2), CR-0046 (configuration schema 3.0, block ranges), CR-0047
(the loss of a readout node), CR-0048 (the data root) and the fixes of MDQ-PR-122 to MDQ-PR-130.

### Tests added

Each of these was a refusal, an exit status or a path a requirement names, with no test. The
tests were added after the checks, in the commit that records this review.

| Line | Untaken | Test added |
|---|---|---|
| `acquisition_config.cpp:43, 48, 59, 65, 67, 72` | `blocks` not an array, a block that is not a whole number or is negative, a range of one element, a range whose ends are both bad | `Config.MalformedBlocksAndNodesAreRefusedWhereTheyAre` (SRS-CFG-018): `blocks` 5, `"x"`, -1, 1.5, `[[0]]`, `[[72, 0]]` reported at the bad end and not as out of order |
| `acquisition_config.cpp:98, 114` | `nodes` an object; a node that is not an object | the same test: `nodes {}`, and `nodes [5]` with no "blocks is required" error |
| `acquisition_config.cpp:140, 144` | two unnamed nodes; two nodes on the same port of different addresses | the same test: unnamed nodes are not reported as duplicates (the name error says it), and port 5000 on 127.0.0.1 and 127.0.0.2 is not "the same address and port" |
| `acquisition_service.cpp:344, 346, 349` | an output directory replaced since `configure` by a link that stays inside the data root | `DataRoot.StartRefusesAnOutputDirectoryReplacedByALinkThatStaysInside` (SRS-SEC-010) |
| `data_root.cpp:33` | an empty path | `DataRoot.APathBelowTheRootIsAcceptedInItsCanonicalForm` now refuses `""` (SRS-SEC-010) |
| `acquisition_service.cpp:651, 659, 661, 671, 673, 674, 711, 717, 719` | a node lost before it delivered anything | `AcquisitionService.ANodeLostBeforeItDeliveredAnythingIsNamedWithNoTime` (SRS-CTL-045): the verdict, the audit trail and the event name the node with no time; no `node_lost` tag is written, because a tag needs a time. The verdict does not depend on the tag (`run_integrity.cpp`, `lost_nodes`). |
| `list_mode.cpp:106, 107` | a nonzero reserved word, word after the CRC or metadata padding in a file header | `ListMode.FileHeaderRejectsDamageAndUnknownVersions` (SRS-LMF-003): each is `bad_field` |
| `node_detector.cpp:46` | a merge handed out over several `read` calls | `MergedNodesDetector.ReadsEachNodeFromItsOwnPortAndDeclaresAStoppedNodeLost` reads 64 words at a time (SRS-RDO-016) |
| `node_detector.cpp:58, 66` | a node's time marker | `MergedNodesDetector.ATimeMarkerOfANodeReleasesTheOtherNodesEarlierSingles` (SRS-MRG-006, SRS-RDO-016) |
| `minidaq_ctl.cpp:326, 344, 354, 359, 361, 389, 400, 406` | `wait` and `events` when the subscription is refused, a fault arrives, events are lost or the server closes | `ClientAndServer.test_wait_and_events_exit_with_the_status_of_how_the_subscription_ended` (SRS-CTL-040, SRS-CTL-042), against a stand-in server: exit status 1, 1, 1 and 2 |

### Accepted

| Line | Untaken | Reason |
|---|---|---|
| `minidaq_ctl.cpp:108` | `call` without a list for early events | Every caller of 3.0.0 that subscribes passes one; the other commands receive no events, so the branch is the same path as before CR-0044. |
| `minidaq_ctl.cpp:120, 124, 128, 132` | TLS bytes pending; a deadline already past; `poll` failing, or interrupted | System-call outcomes and a TLS record boundary that the tests cannot cause on demand; the branches report the error (exit status 2), poll again, or read the pending bytes. |
| `minidaq_ctl.cpp:145` | an unparsable line | Defensive: a line that does not parse is discarded and refused as not an object, with exit status 2. |
| `minidaq_ctl.cpp:334, 335` | an early line that is not a later state event | MDQ-PR-122's test sends a later state event; an early event of another kind, or not later than the snapshot, is ignored. |
| `minidaq_ctl.cpp:320, 348, 369, 371, 380, 399, 404` | a connection that fails before the response of subscribe; `events` with no deadline; an invalid number of seconds for `events` | A connection that fails during `call` is reported with exit status 2, as for every command; `events` with no deadline runs until a signal; the number check is the same `parse_number` call as `wait`'s. |
| `minidaq_server.cpp:126` | `--data-root` without a value | The option parser's common branch: an option without its value falls to the usage text and a nonzero exit status, as every option does. |
| `minidaq_update.cpp:113` | `done` with no state in the store | Defensive: the program refuses (exit status 1) rather than read a state that is not there. |
| `acquisition_service.cpp:277` | a calibration signature path inside the data root that resolves | The tests of SRS-CAL-008 keep the table outside a data root or refuse it; resolving inside is the same `resolve` as every other path. |
| `acquisition_service.cpp:495, 535, 648, 680, 681, 700, 705, 713` | a fault with no pipeline; no detector; a node index beyond the configuration; a loss while not running; a loss with boards; fewer reports than nodes | Defensive: the service checks the nodes only while a run has a detector built from the configuration, which names every node. A loss with boards makes the same two calls as `stop()` with boards (`triggers_off_locked` and the drain deadline). |
| `control_server.cpp:37, 274` | a wake with no descriptor; events of a closing client | Defensive: the descriptor exists for the server's life; a closing client gets nothing more, by design. |
| `data_root.cpp:14, 25, 47` | a file-system error from `symlink_status`, `canonical` or `weakly_canonical` | Errors such as a permission refused on a parent directory; each is reported with its message and refused, which is the safe outcome. A missing root is tested. |
| `events.cpp:74` | a subscription that expired between the erase and the lock | A race of one instruction; skipping it is correct. |
| `listmode_sink.cpp:216, 331, 337, 599, 679` | an invalid tag; a second fault; a block number beyond the scanner; a block range in a record read back that is malformed | Defensive: the sink makes its own tags, keeps the first fault (tested), and reads a configuration already validated against schema 3.0. |
| `adapters.cpp:46` | a node of the simulated multi-node source that has delivered nothing | The adapter reports no time for it, as the merged UDP detector does; the service's handling of a report with no time is tested with a stub detector (`ANodeLostBeforeItDeliveredAnythingIsNamedWithNoTime`, above). |
| `node_detector.cpp:131` | a counter that is not the host's or the card's, summed | The test's stub nodes have host counters only; the sum is the plain `+=`. |
| `node_merge.cpp:52` | a block number beyond the map | Defensive: `block_of` of a valid crystal is always below the number of blocks. |
| `bundle.cpp:183` | `ferror` during the read of a bundle | An I/O error the tests cannot cause; the loop stops and the error is reported after it (line 190, "cannot read"). |

## Finding

Thirty-six of the 77 lines were refusals, exit statuses and paths a requirement names with no
test; tests were added after the checks, in the commit that records this review. They change
test code only: no shipped source changes, so the checks' results stand. The coverage build of
the tree with those tests (`coverage-after-review.txt`, all 625 tests passed) takes 33 of them
both ways in full. On the other three, `acquisition_service.cpp:344, 651, 674`, the condition the
new test is about is now taken both ways, and a defensive one is not: a data root with no output
directory, and a run without a configuration or a sink, which the service never has while a
node is checked. Those three and the other 41 lines are accepted above.

## Totals

At the checks (48ee09d): lines 11,537 of 12,585 (91.7%) and branches 5,103 of 6,133 (83.2%),
against 10,423 of 11,446 and 4,582 of 5,634 at 2.3.0. With the added tests: lines 11,573 (92.0%)
and branches 5,142 (83.8%). Two class B items had a lower branch coverage at the checks than at
2.3.0, which the plan allows with a reason: `service`, 85.8% against 87.1%, and `ctl`, 70.9%
against 77.3%. Both grew with CR-0044 and CR-0047 (`service` from 404 to 563 branches, `ctl` from
132 to 196); the new branches are the node loss and the event client above. With the added tests
`service` is at 87.9%, above 2.3.0, and `ctl` at 76.0%, still below: its untaken branches are the
system-call outcomes and the connection failures accepted above, which a test can cause only by
breaking the connection at a chosen byte.

## Addendum: the review of release 3.0.0 (2026-12-04)

The independent review after the release read the 41 accepted lines against the source of
48ee09d. Forty stand with their reasons. One does not:

- `acquisition_service.cpp:680, 681`, a node lost with boards (accepted above with the lines
  648 to 713, "a loss with boards makes the same two calls as `stop()` with boards"). The two
  calls are the same; what the reason leaves out is that this branch is the path of RC-59
  (H-18, SRS-CTL-045) on a scanner with boards, and that no test showed what follows the calls
  there: the pipeline reading on until the boards are drained, the sink closed only then, the
  fault after the record.
  `AcquisitionService.ANodeLostWithBoardsDrainsTheOtherNodesBoardsBeforeTheRunIsClosed`
  (SRS-CTL-045, SRS-HW-013) is added, with scripted boards. It passes on the released source and
  fails when the loss stops the pipeline at once with boards. Test code only (MDQ-PR-134).

Two remarks, with no change:

- `minidaq_ctl.cpp:334, 335`: an `events_lost` line that reaches `wait` before the response of
  its subscribe is ignored, where the same line after the response ends `wait` with status 1.
  It needs more events than a subscription's queue holds between the subscribe and its response,
  which MiniDAQ's server does not produce.
- A review of untaken branches line by line does not ask which of them a risk control's
  requirement runs through. That question found the line above, and it is the one to ask first.
