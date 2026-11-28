#!/usr/bin/env bash
# Chapter 48 measurements. counts.txt: the emulator's view of Exercises 48.2 and 48.4, starter and
# solution, and the bytes Exercise 48.3's OSEMs copy. cpu_path.txt: the GPU projector's CPU path
# against recon_cpp, through the Python modules of a release build:
#   cmake --preset release && cmake --build --preset release --target recon_cpp recon_cuda
#   measurements/part12/ch48/run.sh
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
root="$here/../../.."
ex="$root/exercises"
out="$(mktemp -d)"
{
  for v in starter solution; do
    g++ -std=c++23 -O2 -I"$ex/ch47/simt" -I"$ex/ch48/common" -I"$ex/ch48/e4_audit_listmode/tests" \
        -I"$ex/ch48/e2_voxel_back/$v" -I"$ex/ch48/e4_audit_listmode/$v" "$here/counts.cpp" \
        "$ex/ch48/e2_voxel_back/$v/back.cpp" "$ex/ch48/e4_audit_listmode/$v/backproject.cpp" \
        -pthread -o "$out/counts_$v"
    echo "== $v"
    "$out/counts_$v"
  done
  echo "== OSEM's copies, 4 iterations of 8 subsets, single precision"
  python3 "$here/osem_bytes.py"
} > "$here/counts.txt"
[ "${SKIP_CPU_PATH:-}" ] || (cd "$root" && python3 "$here/cpu_path.py" build/release/recon > "$here/cpu_path.txt")
rm -rf "$out"
