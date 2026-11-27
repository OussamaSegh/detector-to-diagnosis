#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Chapter 46 measurements: the C++ projector's strong and weak scaling on 1 to 4 threads, with
its std::jthread chunks and with OpenMP (MINIDAQ_BUILD_OPENMP), through the module recon_cpp.

    measurements/part12/ch46/scaling.py build/release/recon build/omp-release/recon > scaling.txt

Each module directory is measured in a process of its own (both modules are named recon_cpp).
Geometry: MiniDAQ's 2D sinogram (192 views, 227 bins, lines at 156 mm), 128 x 128 pixels of 2 mm,
as Chapter 29 measured it. Times are the median of 7 runs.
"""
import hashlib
import json
import os
import pathlib
import platform
import statistics
import subprocess
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parents[3]


def median_time(f, runs=7):
    times = []
    for _ in range(runs):
        t = time.perf_counter()
        f()
        times.append(time.perf_counter() - t)
    return statistics.median(times)


def measure():
    """Runs in the child: prints one JSON object."""
    import numpy as np
    sys.path.insert(0, str(ROOT))
    from tools.recon import mlem, project, sinogram as sg

    cpp = project.load_cpp()
    h = sg.Header(path=None, radial_bins=227, views=192, slices=1, tof_bins=1, first_r=-113,
                  max_ring_difference=0, fov_radius_mm=120.0, files={})
    s, phi = project.bin_lines(h, radius_mm=156.0)
    rng = np.random.default_rng(46)
    x = rng.random((128, 128))
    y = rng.random(s.shape)
    out = {"backend": cpp.__doc__ or "", "strong": {}, "osem": {}, "weak": {}, "hash": {}}
    for t in (1, 2, 3, 4):
        p = project.CppProjector(s, phi, n=128, pixel_mm=2.0, threads=t)
        out["strong"][t] = (median_time(lambda: p.forward(x)), median_time(lambda: p.back(y)))
        out["hash"][t] = hashlib.sha256(p.back(y).tobytes()).hexdigest()[:16]
        ybar = p.forward(np.ones((128, 128))) * 50.0
        counts = rng.poisson(ybar).astype(float)
        mult = np.ones_like(counts)
        add = np.zeros_like(counts)
        out["osem"][t] = median_time(
            lambda: mlem.osem(counts, p, mult, add, iterations=4, n_subsets=8), runs=3)
        # Weak scaling: 48 views per thread, so each thread has the same work.
        v = 48 * t
        idx = np.linspace(0, 191, v).round().astype(int)
        pw = project.CppProjector(s[idx], phi[idx], n=128, pixel_mm=2.0, threads=t)
        yw = rng.random((v, 227))
        out["weak"][t] = median_time(lambda: (pw.forward(x), pw.back(yw)))
    print(json.dumps(out))


def child(module_dir):
    env = dict(os.environ, MINIDAQ_RECON_CPP=str(pathlib.Path(module_dir).resolve()))
    res = subprocess.run([sys.executable, __file__, "--child"], env=env, check=True,
                         capture_output=True, text=True)
    return json.loads(res.stdout)


def amdahl_serial_fraction(speedup, p):
    """The serial fraction f for which Amdahl's law, 1 / (f + (1 - f) / p), gives `speedup`."""
    return (p / speedup - 1.0) / (p - 1.0)


def main(dirs):
    import numpy as np
    print("# Chapter 46: the projector on 1 to 4 threads\n")
    print(f"Machine: {platform.machine()}, {os.cpu_count()} CPUs, Python "
          f"{platform.python_version()}, numpy {np.__version__}. Geometry: 192 views of 227 lines, "
          "128 x 128 pixels. Median of 7 runs (OSEM: of 3).\n")
    results = {d: child(d) for d in dirs}
    for d, r in results.items():
        label = "OpenMP" if "omp" in d else "std::jthread"
        print(f"## {label} ({d})\n")
        print("| Threads | Forward | Speed-up | Back | Speed-up | OSEM, 4 x 8 | Speed-up |"
              " Weak scaling, 48 views a thread |")
        print("|---:|---:|---:|---:|---:|---:|---:|---:|")
        f1, b1 = r["strong"]["1"]
        o1 = r["osem"]["1"]
        w1 = r["weak"]["1"]
        for t in ("1", "2", "3", "4"):
            f, b = r["strong"][t]
            o = r["osem"][t]
            w = r["weak"][t]
            print(f"| {t} | {f * 1e3:.1f} ms | {f1 / f:.2f} | {b * 1e3:.1f} ms | {b1 / b:.2f} | "
                  f"{o:.3f} s | {o1 / o:.2f} | {w * 1e3:.1f} ms ({w1 / w:.2f}) |")
        print()
        for name, (one, four) in (("forward", (f1, r["strong"]["4"][0])),
                                  ("back", (b1, r["strong"]["4"][1])), ("OSEM", (o1, r["osem"]["4"]))):
            print(f"- {name}: Amdahl's serial fraction from the speed-up on 4 threads: "
                  f"{amdahl_serial_fraction(one / four, 4):.3f}")
        print()
    print("## The same bits\n")
    print("SHA-256 (first 16 hex digits) of the backprojection of the same random sinogram:\n")
    print("| Threads | " + " | ".join(d for d in dirs) + " |")
    print("|---:|" + "---|" * len(dirs))
    for t in ("1", "2", "3", "4"):
        print(f"| {t} | " + " | ".join(f"`{results[d]['hash'][t]}`" for d in dirs) + " |")
    print()


if __name__ == "__main__":
    if sys.argv[1:] == ["--child"]:
        measure()
    else:
        main(sys.argv[1:])
