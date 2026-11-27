#!/bin/sh
# Chapter 44: what the run-records tool server answers on this repository's own records.
# Usage: measurements/ch44/measure.sh   (from the repository's root; writes run-records.txt)
set -e
out=measurements/ch44/run-records.txt
server="python3 -B tools/run_records_server.py ."
{
  echo "# The run-records tool server on this repository, commit $(git rev-parse --short HEAD)"
  echo "## list_runs: the number of run records and their releases"
  $server --call list_runs | python3 -c 'import json,sys; d=json.load(sys.stdin); rel=[r["release"] for r in d["runs"]]; print("runs", d["count"]); print("in a release folder", sum(1 for r in rel if r)); print("releases", " ".join(sorted({r for r in rel if r}, key=lambda v: tuple(map(int, v.split("."))))))'
  echo "## run_integrity: the recorded verdict against the one recomputed from the counters"
  for id in $($server --call list_runs | python3 -c 'import json,sys; print(" ".join(r["id"] for r in json.load(sys.stdin)["runs"]))'); do
    $server --call run_integrity "{\"id\": \"$id\"}" | python3 -c 'import json,sys; d=json.load(sys.stdin); print(d["id"], "complete" if d["recorded"]["complete"] else "incomplete", "agree" if d["agree"] else "DISAGREE")'
  done
  echo "## runs_affected_by MDQ-PR-064"
  $server --call runs_affected_by '{"id": "MDQ-PR-064"}' | python3 -c 'import json,sys; d=json.load(sys.stdin); print("affects", " ".join(d["affects"])); print("runs", d["count"]); [print(" ", r["id"]) for r in d["runs"]]; print("release unknown", len(d["release_unknown"]))'
} > "$out"
echo "wrote $out"
