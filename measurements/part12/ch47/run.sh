#!/usr/bin/env bash
# Chapter 47 measurements: builds counts.cpp against the starters and the solutions of Exercises
# 47.1, 47.2 and 47.4 and runs both, then the stream model of Exercise 47.3. Writes counts.txt next
# to this script. Run from anywhere: measurements/part12/ch47/run.sh
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
ex="$here/../../../exercises/ch47"
out="$(mktemp -d)"
{
  for v in starter solution; do
    inc=(-I"$ex/simt")
    src=()
    for e in e1_histogram e2_tiled_convolution e4_audit_reduction; do
      inc+=(-I"$ex/$e/$v")
      src+=("$ex/$e/$v"/*.cpp)
    done
    g++ -std=c++23 -O2 "${inc[@]}" "$here/counts.cpp" "${src[@]}" -pthread -o "$out/counts_$v"
    echo "== $v"
    "$out/counts_$v"
  done
  echo "== stream model (Exercise 47.3 solution): 4 ms in, 8 ms of kernels, 4 ms out"
  PYTHONPATH="$ex/e3_overlap/solution" python3 - <<'PY'
from overlap import makespan
for chunks, streams, engines, order in [(4, 1, 2, "depth"), (4, 4, 2, "depth"), (4, 2, 2, "depth"),
                                        (4, 4, 1, "depth"), (4, 4, 1, "breadth"),
                                        (16, 8, 2, "depth"), (64, 8, 2, "depth")]:
    t = makespan(chunks, 4.0, 8.0, 4.0, streams=streams, copy_engines=engines, order=order)
    print(f"{chunks} chunks, {streams} streams, {engines} copy engine(s), {order}: {t:.3f} ms")
PY
} > "$here/counts.txt"
rm -rf "$out"
