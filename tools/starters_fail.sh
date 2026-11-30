#!/bin/sh
# SPDX-License-Identifier: MIT
# The release check "starters fail" (SDP section 6): every starter of the book's exercises fails at
# least one of its tests, and none hangs. A test is named <chapter>/<exercise>/starter/<case>.
# Usage: tools/starters_fail.sh BUILD_DIR OUT
# Writes ctest's summary, its failed and skipped tests and one "passes every test: <starter>" line
# for each starter without a failed case to OUT; the exit status is 0 only when every starter has a
# failed case and no test timed out.
# CTest 4 writes each test's labels after its status in the list of failed tests
# ("12 - ch01/e1/starter/A.B (Failed)   starter"); CTest 3 does not. Both are read (MDQ-PR-123: the
# pattern anchored at the status found no failed case under CTest 4, so every starter "passed").
set -eu
build=$1
out=$2
log=$(mktemp)
all=$(mktemp)
failing=$(mktemp)
trap 'rm -f "$log" "$all" "$failing"' EXIT
ctest --test-dir "$build" -L starter --timeout 60 >"$log" 2>&1 || true
# One line per listed test: "<name> (<status>)", the labels after the status dropped.
listed() {
  sed -n -E 's/^[[:space:]]*[0-9]+ - ([^[:space:]]+) \(([^)]+)\).*$/\1 (\2)/p' "$log"
}
{
  grep -E "tests passed|tests failed" "$log" || true
  listed
} >"$out"
ctest --test-dir "$build" -L starter -N | sed -n 's|.*Test *#[0-9]*: \(.*/starter\)/.*|\1|p' |
  sort -u >"$all"
listed | grep -vE "\((Skipped|Not Run|Timeout)\)$" |
  sed -n 's|^\(.*/starter\)/.* (.*)$|\1|p' | sort -u >"$failing"
comm -23 "$all" "$failing" | sed 's/^/passes every test: /' >>"$out"
[ -s "$all" ] && ! grep -qE "\(Timeout\)$|^passes every test" "$out"
