// SPDX-License-Identifier: MIT
// What recon/src/gpu_projector.cpp asks of the CUDA path (Chapter 48). recon/cuda/gpu_projector.cu
// defines these functions in a build with MINIDAQ_BUILD_CUDA; without it, gpu_projector.cpp
// defines them as "not built". The bridge keeps every CUDA header and type out of the C++ files.
#pragma once

#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <variant>

#include "gpu_geometry.hpp"

namespace recon::detail {

// The device's copy of a geometry, in one precision, and the buffers of its arrays.
struct CudaProjector;
struct CudaProjectorDelete {
  void operator()(CudaProjector* p) const noexcept;
};
using CudaHandle = std::unique_ptr<CudaProjector, CudaProjectorDelete>;

using AnyGeometry = std::variant<const HostGeometry<float>*, const HostGeometry<double>*>;

bool cuda_present() noexcept;
std::string cuda_describe();
CudaHandle cuda_make(AnyGeometry geometry);
void cuda_forward(const CudaProjector& p, std::span<const double> image,
                  std::span<const std::size_t> selected, std::span<double> out);
void cuda_back(const CudaProjector& p, std::span<const double> sino,
               std::span<const std::size_t> selected, std::span<double> image);

}  // namespace recon::detail
