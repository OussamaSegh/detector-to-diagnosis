#!/usr/bin/env bash
# Chapter 46 measurements: builds parallel.cpp and runs it, then the projector's scaling through
# the recon_cpp module of a release build with and without OpenMP. Writes parallel.txt and
# scaling.txt next to this script. Run from the repository's root, on an idle machine:
#   cmake --preset release && cmake --build --preset release --target recon_cpp
#   cmake -S . -B build/omp-release -G Ninja -DCMAKE_BUILD_TYPE=Release \
#     "-DCMAKE_CXX_FLAGS_RELEASE=-O2 -DNDEBUG" -DMINIDAQ_BUILD_OPENMP=ON \
#     -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/gcc.cmake && \
#     cmake --build build/omp-release --target recon_cpp
#   measurements/part12/ch46/run.sh
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
ex="$here/../../../exercises/ch46/e4_audit_race"
out="$(mktemp -d)"
g++ -std=c++23 -O2 -fopenmp -I"$ex/starter" -I"$ex/tests" "$here/parallel.cpp" \
    "$ex/starter/backproject.cpp" -o "$out/parallel"
"$out/parallel" > "$here/parallel.txt"
python3 "$here/scaling.py" build/release/recon build/omp-release/recon > "$here/scaling.txt"
rm -rf "$out"
