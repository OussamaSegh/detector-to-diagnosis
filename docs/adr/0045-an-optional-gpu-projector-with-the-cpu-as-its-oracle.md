# 0045. An optional GPU projector, whose kernels also run on the CPU as their own oracle

Date: 2026-11-28
Status: Accepted

## Context

Part XII of the Third Edition moves the reconstruction tool's projector to a GPU (CR-0040). Most
readers and every CI runner have no GPU, and the project's rule is that everyone can build and
test everything. A GPU result also differs from the CPU's in its last bits: single precision,
another order of summation, atomics whose order changes from run to run.

## Options

1. **A CUDA projector only.** The fastest code; untestable without a device, so CI would compile
   it and never run it.
2. **A CUDA projector, checked against `recon_cpp` on a machine with a GPU.** Tested where a GPU
   is; the kernels' logic is still untested in CI.
3. **Kernels written once for both paths (`recon/kernels.hpp`), run on the CPU in every build and
   on the device when CUDA is built and present, behind the interface of `JosephProjector`, an
   independent implementation that is the oracle of both.** A gather for the backprojection, so
   no two threads write one pixel and the result is the same bits in every run.

## Decision

Option 3 (`recon::GpuProjector`, module `recon_cuda`), with `MINIDAQ_BUILD_CUDA` and
`MINIDAQ_BUILD_OPENMP` off by default (SRS-REC-010 to SRS-REC-015). The device is chosen at run
time; `Device::cuda` without a device is refused. Workflow `cuda.yml` compiles the CUDA path
without a GPU (TL-60).

## Consequences

### Positive

- The kernels' arithmetic is tested in every build, on every runner, against an independent
  projector; the tolerances are requirements, not habits.
- The same bits in every run make a failure reproducible.

### Negative

- The device path itself runs only on a machine with a GPU; the book states that its numbers
  were not measured for this edition, and a reader with a GPU records them in
  `measurements/part12/`.
- A gather reads every line that crosses a pixel for each pixel, where a scatter with atomics
  writes each line once; the device path pays for its reproducibility.
