// SPDX-License-Identifier: MIT
#include "recon/gpu_projector.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <thread>
#include <variant>
#include <vector>

#include "cuda_bridge.hpp"
#include "gpu_geometry.hpp"
#include "recon/kernels.hpp"

namespace recon {

struct GpuProjector::Impl {
  std::size_t views = 0, bins = 0, n = 0;
  double pixel_mm = 0.0;
  Device device = Device::cpu;
  Precision precision = Precision::single;
  // One of the two, in the kernels' precision.
  std::unique_ptr<detail::HostGeometry<float>> single;
  std::unique_ptr<detail::HostGeometry<double>> dual;
  detail::CudaHandle cuda;
};

namespace {

void check_geometry(std::span<const double> s_mm, std::span<const double> phi, std::size_t views,
                    std::size_t bins, std::size_t n, double pixel_mm) {
  if (views == 0 || bins == 0 || s_mm.size() != views * bins || phi.size() != views * bins) {
    throw std::invalid_argument(
        "GpuProjector: s_mm and phi must each hold views x bins = " + std::to_string(views) +
        " x " + std::to_string(bins) + " values, got " + std::to_string(s_mm.size()) + " and " +
        std::to_string(phi.size()));
  }
  if (n == 0 || !(pixel_mm > 0.0) || !std::isfinite(pixel_mm)) {
    throw std::invalid_argument("GpuProjector: n must be positive and pixel_mm positive");
  }
  const auto finite = [](double v) { return std::isfinite(v); };
  if (!std::all_of(s_mm.begin(), s_mm.end(), finite) ||
      !std::all_of(phi.begin(), phi.end(), finite)) {
    throw std::invalid_argument("GpuProjector: s_mm and phi must be finite");
  }
  // The kernels index lines and families with 32-bit unsigned integers.
  if (views * bins > 0xFFFF'FFFFULL || n > 0xFFFF) {
    throw std::invalid_argument("GpuProjector: too many lines or pixels");
  }
}

// Runs body(i) for i in [0, count) on `threads` std::jthreads, in contiguous chunks.
template <typename Body>
void each(std::size_t count, unsigned threads, const Body& body) {
  const unsigned hw = std::max(1U, std::thread::hardware_concurrency());
  const auto t = static_cast<unsigned>(
      std::clamp<std::size_t>(threads == 0 ? hw : threads, 1, std::max<std::size_t>(count, 1)));
  if (t == 1) {
    for (std::size_t i = 0; i < count; ++i) {
      body(i);
    }
    return;
  }
  std::vector<std::jthread> pool;
  pool.reserve(t);
  for (unsigned k = 0; k < t; ++k) {
    pool.emplace_back([&body, count, k, t] {
      for (std::size_t i = count * k / t; i < count * (k + 1) / t; ++i) {
        body(i);
      }
    });
  }
}

// [snippet:cpu-path]
template <typename Real>
void cpu_forward(const detail::HostGeometry<Real>& h, std::span<const double> image,
                 std::span<const std::size_t> selected, std::span<double> out, unsigned threads) {
  const std::vector<Real> x(image.begin(), image.end());
  const kernels::Lines<Real> g = h.host();
  each(selected.size() * h.bins, threads, [&](std::size_t i) {
    const std::size_t view = selected[i / h.bins];
    out[i] = static_cast<double>(
        kernels::forward_line(g, x.data(), view, (view * h.bins) + (i % h.bins)));
  });
}

template <typename Real>
void cpu_back(const detail::HostGeometry<Real>& h, std::span<const double> sino,
              std::span<const std::size_t> selected, std::span<double> image, unsigned threads) {
  const std::vector<Real> y(sino.begin(), sino.end());
  const kernels::Lines<Real> g = h.host();
  each(h.n * h.n, threads, [&](std::size_t p) {
    image[p] =
        static_cast<double>(kernels::back_pixel(g, y.data(), selected.data(), selected.size(), p));
  });
}
// [/snippet:cpu-path]

}  // namespace

GpuProjector::GpuProjector(std::span<const double> s_mm, std::span<const double> phi,
                           std::size_t views, std::size_t bins, std::size_t n, double pixel_mm,
                           Device device, Precision precision) {
  check_geometry(s_mm, phi, views, bins, n, pixel_mm);
  // cppcheck-suppress knownConditionTrueFalse ; always true only in a build without CUDA
  if (device == Device::cuda && !cuda_available()) {
    throw std::runtime_error("GpuProjector: no CUDA device: " + cuda_status());
  }
  impl_ = std::make_unique<Impl>();
  impl_->views = views;
  impl_->bins = bins;
  impl_->n = n;
  impl_->pixel_mm = pixel_mm;
  impl_->device = device;
  impl_->precision = precision;
  if (precision == Precision::single) {
    impl_->single =
        std::make_unique<detail::HostGeometry<float>>(s_mm, phi, views, bins, n, pixel_mm);
  } else {
    impl_->dual =
        std::make_unique<detail::HostGeometry<double>>(s_mm, phi, views, bins, n, pixel_mm);
  }
  if (device == Device::cuda) {
    impl_->cuda = impl_->single ? detail::cuda_make(impl_->single.get())
                                : detail::cuda_make(impl_->dual.get());
  }
}

GpuProjector::~GpuProjector() = default;
GpuProjector::GpuProjector(GpuProjector&&) noexcept = default;
GpuProjector& GpuProjector::operator=(GpuProjector&&) noexcept = default;

std::size_t GpuProjector::views() const noexcept { return impl_->views; }
std::size_t GpuProjector::bins() const noexcept { return impl_->bins; }
std::size_t GpuProjector::n() const noexcept { return impl_->n; }
double GpuProjector::pixel_mm() const noexcept { return impl_->pixel_mm; }
Device GpuProjector::device() const noexcept { return impl_->device; }
Precision GpuProjector::precision() const noexcept { return impl_->precision; }

namespace {

void check_views(std::span<const std::size_t> selected, std::size_t views) {
  for (const std::size_t v : selected) {
    if (v >= views) {
      throw std::out_of_range("GpuProjector: view " + std::to_string(v) + " of " +
                              std::to_string(views));
    }
  }
}

}  // namespace

void GpuProjector::forward(std::span<const double> image, std::span<const std::size_t> selected,
                           std::span<double> out, unsigned threads) const {
  check_views(selected, impl_->views);
  if (image.size() != impl_->n * impl_->n || out.size() != selected.size() * impl_->bins) {
    throw std::invalid_argument(
        "GpuProjector::forward: the image must hold n x n values and the output views x bins");
  }
  if (impl_->device == Device::cuda) {
    detail::cuda_forward(*impl_->cuda, image, selected, out);
  } else if (impl_->single) {
    cpu_forward(*impl_->single, image, selected, out, threads);
  } else {
    cpu_forward(*impl_->dual, image, selected, out, threads);
  }
}

void GpuProjector::back(std::span<const double> sino, std::span<const std::size_t> selected,
                        std::span<double> image, unsigned threads) const {
  check_views(selected, impl_->views);
  if (image.size() != impl_->n * impl_->n || sino.size() != selected.size() * impl_->bins) {
    throw std::invalid_argument(
        "GpuProjector::back: the sinogram must hold views x bins values and the image n x n");
  }
  if (impl_->device == Device::cuda) {
    detail::cuda_back(*impl_->cuda, sino, selected, image);
  } else if (impl_->single) {
    cpu_back(*impl_->single, sino, selected, image, threads);
  } else {
    cpu_back(*impl_->dual, sino, selected, image, threads);
  }
}

bool GpuProjector::cuda_available() noexcept { return detail::cuda_present(); }
std::string GpuProjector::cuda_status() { return detail::cuda_describe(); }

#if !defined(RECON_CUDA)
// A build without CUDA (the default): the bridge says so, and is never asked for more.
namespace detail {
struct CudaProjector {};
void CudaProjectorDelete::operator()(CudaProjector* p) const noexcept {
  std::default_delete<CudaProjector>{}(p);  // here, where CudaProjector is complete
}
bool cuda_present() noexcept { return false; }
std::string cuda_describe() { return "built without CUDA (MINIDAQ_BUILD_CUDA is OFF)"; }
CudaHandle cuda_make(AnyGeometry /*geometry*/) {
  throw std::runtime_error("GpuProjector: built without CUDA");
}
void cuda_forward(const CudaProjector& /*p*/, std::span<const double> /*image*/,
                  std::span<const std::size_t> /*selected*/, std::span<double> /*out*/) {
  throw std::runtime_error("GpuProjector: built without CUDA");
}
void cuda_back(const CudaProjector& /*p*/, std::span<const double> /*sino*/,
               std::span<const std::size_t> /*selected*/, std::span<double> /*image*/) {
  throw std::runtime_error("GpuProjector: built without CUDA");
}
}  // namespace detail
#endif

}  // namespace recon
