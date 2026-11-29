#!/bin/sh
# SPDX-License-Identifier: MIT
# Checks the companion zip as a reader uses it (roadmap 3.0.0, "The deliverable"; CI job
# `companion`): unpacks it into an empty directory, configures the debug preset, builds, runs
# every test that is not a starter, a system test or a test of the repository's history, then
# builds a sample of the starters and checks that each fails at least one of its tests, as the
# book says, and that none hangs.
#
#   tools/companion_check.sh ZIP WORK_DIR
#
# WORK_DIR is emptied first. Exit status 0 if every step passes.
set -eu

if [ "$#" -ne 2 ]; then
  echo "usage: $0 ZIP WORK_DIR" >&2
  exit 2
fi
zip=$(realpath "$1")
work=$2
# One starter of each kind: C++ of Parts 0, I and II, Python of Parts III and VI, and one whose
# tests make a git repository of their own (Chapter 36), which must work with no clone around.
starters="f1/e1_raii_file ch01/e1_strong_types ch03/e1_spsc_ring ch10/e2_multiples_policies
ch16/e2_window_change ch27/e2_randoms ch36/e1_trailers"

rm -rf "$work"
mkdir -p "$work"
work=$(realpath "$work")
unzip -q "$zip" -d "$work"
top="$work/$(basename "$zip" .zip)"
cd "$top"
echo "companion: unpacked $(basename "$zip") into $top"
for absent in .git book measurements; do
  # measurements/ may hold the files tools/companion/include.txt keeps; never a .git or book/.
  if [ "$absent" != measurements ] && [ -e "$absent" ]; then
    echo "companion: $absent is in the zip" >&2
    exit 1
  fi
done
test -f COMPANION.md

cmake --preset debug
cmake --build --preset debug
ctest --preset debug -LE '^(starter|system|repository)$' --output-on-failure --no-tests=error

cmake -S . -B build/starters -G Ninja -DCMAKE_BUILD_TYPE=Release -DMINIDAQ_BUILD_STARTERS=ON \
  -DMINIDAQ_BUILD_EXERCISES=OFF -DMINIDAQ_BUILD_BENCHMARKS=OFF
targets=""
regex=""
for s in $starters; do
  ch=${s%%/*}
  name=${s#*/}
  if grep -q "minidaq_exercise($name" "exercises/$ch/CMakeLists.txt"; then
    targets="$targets ${ch}_${name}_starter"
  fi
  regex="${regex:+$regex|}$s"
done
# shellcheck disable=SC2086 # one target per word
[ -z "$targets" ] || cmake --build build/starters --target $targets
log="$work/starters.txt"
ctest --test-dir build/starters -L starter -R "^($regex)/starter/" --timeout 60 > "$log" 2>&1 || true
status=0
for s in $starters; do
  listed=$(ctest --test-dir build/starters -L starter -R "^$s/starter/" -N | grep -c "Test *#" || true)
  # ctest lists a failed test as "  N - name (Failed)", followed by its labels.
  failed=$(grep -E "^[[:space:]]*[0-9]+ - $s/starter/[^ ]* \((Failed|SEGFAULT|Subprocess aborted|Exception|Child aborted)\)" \
    "$log" | wc -l)
  hung=$(grep -cE "^[[:space:]]*[0-9]+ - $s/starter/[^ ]* \(Timeout\)" "$log" || true)
  if [ "$listed" -eq 0 ]; then
    echo "companion: starter $s has no tests"
    status=1
  elif [ "$hung" -ne 0 ]; then
    echo "companion: starter $s hangs ($hung of $listed tests timed out)"
    status=1
  elif [ "$failed" -eq 0 ]; then
    echo "companion: starter $s passes every test"
    status=1
  else
    echo "companion: starter $s fails $failed of its $listed tests, as it should"
  fi
done
[ "$status" -eq 0 ] || cat "$log"
exit "$status"
