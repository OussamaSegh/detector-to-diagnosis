#!/usr/bin/env bash
# Exercise F3.1, solution: the run with the most dropped blocks.
# Usage: most_drops.sh DIR
# Reads every *.summary file under DIR (a line "dropped: N" in each) and prints
# "<file name> <N>" for the file with the largest N; ties go to the first name in sort order.
# Exit status 2 on a usage error, 1 if DIR holds no summary.
# [snippet:script]
set -euo pipefail

if [[ $# -ne 1 || ! -d "$1" ]]; then
  echo "usage: $(basename "$0") DIR" >&2
  exit 2
fi

best_name=""
best_n=-1
# find -print0 and read -d '' keep names with spaces (or newlines) in one piece; sort -z gives
# a fixed order, so a tie always goes to the same file.
while IFS= read -r -d '' f; do
  n="$(sed -n 's/^dropped:[[:space:]]*\([0-9][0-9]*\)[[:space:]]*$/\1/p' "$f" | head -n 1)"
  [[ -n "$n" ]] || continue  # a summary without the line is skipped, not counted as 0
  if (( n > best_n )); then
    best_n=$n
    best_name="$(basename "$f")"
  fi
done < <(find "$1" -type f -name '*.summary' -print0 | sort -z)

if [[ -z "$best_name" ]]; then
  echo "no run summary in $1" >&2
  exit 1
fi
printf '%s %s\n' "$best_name" "$best_n"
# [/snippet:script]
