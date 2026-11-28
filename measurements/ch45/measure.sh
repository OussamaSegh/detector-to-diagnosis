#!/bin/sh
# Chapter 45: the evidence the agent workflow keeps about itself, measured on this repository.
# Usage: measurements/ch45/measure.sh   (from the repository's root; writes gate-matrix.txt
# and provenance.txt)
set -e
python3 -B measurements/ch45/gate_matrix.py >/dev/null
out=measurements/ch45/provenance.txt
{
  echo "# Provenance of this repository's history, commit $(git rev-parse --short HEAD)"
  echo "## tools/ai_provenance.py: the summary"
  python3 -B tools/ai_provenance.py . | grep -v '^  '
  echo "## The Gate: trailers as recorded (commit, verdict, base)"
  git log --format='%h%x09%(trailers:key=Gate,valueonly,separator=%x20)' | awk -F'\t' '$2 != ""' |
    sed -E 's/^([0-9a-f]+)\t(PASS|FAIL), .* since (.*)$/\1 \2 \3/'
  echo "## Bases given as a name, not a commit (resolved when read, not when judged)"
  git log --format='%(trailers:key=Gate,valueonly)' | sed -n 's/.*since //p' | grep -v '^[0-9a-f]*$' |
    sort | uniq -c
} > "$out"
echo "wrote $out"
