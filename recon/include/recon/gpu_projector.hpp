// SPDX-License-Identifier: MIT
// The GPU projector (Chapter 48, CR-0040): the kernels of recon/kernels.hpp behind the interface
// of JosephProjector, run on the CPU or, in a build with CUDA (MINIDAQ_BUILD_CUDA) and a device, on
// the GPU. The device is chosen at run time. The CPU path runs the same kernel code, so ctest
// checks the kernels without a GPU, and JosephProjector, an independent implementation, is the
// oracle of both paths (SRS-REC-021 to SRS-REC-025, proposed).
//
// Unlike JosephProjector, the backprojection is a gather (one pixel at a time), not a scatter, so
// no two threads write one pixel: its result is the same bits for every number of threads and in
// every run, on the CPU. It computes in single precision by default, as a GPU would.
#pragma once

#include <cstddef>
#include <memory>
#include <span>
#include <string>

namespace recon {

enum class Device { cpu, cuda };
enum class Precision { single, dual };  // float or double inside the kernels

// [snippet:api]
class GpuProjector {
 public:
  // As JosephProjector's constructor (no time of flight), with the device and the precision.
  // Throws std::invalid_argument as it does, and std::runtime_error for Device::cuda when
  // cuda_available() is false.
  GpuProjector(std::span<const double> s_mm, std::span<const double> phi, std::size_t views,
               std::size_t bins, std::size_t n, double pixel_mm, Device device = Device::cpu,
               Precision precision = Precision::single);
  ~GpuProjector();
  GpuProjector(GpuProjector&&) noexcept;
  GpuProjector& operator=(GpuProjector&&) noexcept;
  GpuProjector(const GpuProjector&) = delete;
  GpuProjector& operator=(const GpuProjector&) = delete;

  std::size_t views() const noexcept;
  std::size_t bins() const noexcept;
  std::size_t n() const noexcept;
  double pixel_mm() const noexcept;
  Device device() const noexcept;
  Precision precision() const noexcept;

  // As JosephProjector::forward and back. threads applies to the CPU path (0: the hardware's
  // concurrency); each line, and each pixel, is computed by one thread, so the result does not
  // depend on it. The arrays are converted to the kernels' precision and back.
  void forward(std::span<const double> image, std::span<const std::size_t> selected,
               std::span<double> out, unsigned threads = 0) const;
  void back(std::span<const double> sino, std::span<const std::size_t> selected,
            std::span<double> image, unsigned threads = 0) const;

  // True when the library was built with CUDA and the CUDA runtime finds a device.
  static bool cuda_available() noexcept;
  // "cpu", or the CUDA device's name and compute capability; why CUDA is unavailable otherwise.
  static std::string cuda_status();
  // [/snippet:api]

  struct Impl;

 private:
  std::unique_ptr<Impl> impl_;
};

}  // namespace recon
