// SPDX-License-Identifier: MIT
// The GPU projector's CUDA path (Chapter 48, CR-0040): built only with MINIDAQ_BUILD_CUDA. The
// kernels are the functions of recon/kernels.hpp, one thread per line (forward) or per pixel
// (back); this file owns the device memory, the launches and the error checks.
#include <cuda_runtime.h>

#include <cstddef>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../src/cuda_bridge.hpp"
#include "recon/kernels.hpp"

namespace recon::detail {
namespace {

// [snippet:check]
// Every CUDA call returns an error code, and a launch reports its errors later: each call goes
// through check(), which turns a failure into an exception that names the call.
void check(cudaError_t status, const char* call) {
  if (status != cudaSuccess) {
    throw std::runtime_error(std::string("CUDA: ") + call + ": " + cudaGetErrorName(status) + ": " +
                             cudaGetErrorString(status));
  }
}
#define RECON_CUDA_CHECK(call) check((call), #call)
// [/snippet:check]

// [snippet:buffer]
// Device memory owned like a std::vector: allocated in the constructor, freed in the destructor,
// moved and never copied.
template <typename T>
class DeviceBuffer {
 public:
  DeviceBuffer() = default;
  explicit DeviceBuffer(std::size_t count) : count_(count) {
    if (count_ != 0) {
      void* p = nullptr;
      RECON_CUDA_CHECK(cudaMalloc(&p, count_ * sizeof(T)));
      data_ = static_cast<T*>(p);
    }
  }
  static DeviceBuffer from(std::span<const T> host) {
    DeviceBuffer b(host.size());
    b.upload(host);
    return b;
  }
  ~DeviceBuffer() {
    if (data_ != nullptr) {
      cudaFree(data_);  // nothing to do with an error in a destructor
    }
  }
  DeviceBuffer(DeviceBuffer&& o) noexcept
      : data_(std::exchange(o.data_, nullptr)), count_(std::exchange(o.count_, 0)) {}
  DeviceBuffer& operator=(DeviceBuffer&& o) noexcept {
    if (this != &o) {
      if (data_ != nullptr) {
        cudaFree(data_);
      }
      data_ = std::exchange(o.data_, nullptr);
      count_ = std::exchange(o.count_, 0);
    }
    return *this;
  }
  DeviceBuffer(const DeviceBuffer&) = delete;
  DeviceBuffer& operator=(const DeviceBuffer&) = delete;

  void upload(std::span<const T> host) {
    if (host.size() != count_) {
      throw std::invalid_argument("DeviceBuffer::upload: size");
    }
    if (count_ != 0) {
      RECON_CUDA_CHECK(cudaMemcpy(data_, host.data(), count_ * sizeof(T), cudaMemcpyHostToDevice));
    }
  }
  void download(std::span<T> host) const {
    if (host.size() != count_) {
      throw std::invalid_argument("DeviceBuffer::download: size");
    }
    if (count_ != 0) {
      RECON_CUDA_CHECK(cudaMemcpy(host.data(), data_, count_ * sizeof(T), cudaMemcpyDeviceToHost));
    }
  }
  T* get() const noexcept { return data_; }
  std::size_t size() const noexcept { return count_; }

 private:
  T* data_ = nullptr;
  std::size_t count_ = 0;
};
// [/snippet:buffer]

// [snippet:kernels]
template <typename Real>
__global__ void forward_kernel(kernels::Lines<Real> g, const Real* image, const unsigned* selected,
                               std::size_t count, Real* out) {
  const std::size_t i = (static_cast<std::size_t>(blockIdx.x) * blockDim.x) + threadIdx.x;
  if (i >= count * g.bins) {
    return;  // the last block's spare threads
  }
  const std::size_t view = selected[i / g.bins];
  out[i] = kernels::forward_line(g, image, view, (view * g.bins) + (i % g.bins));
}

template <typename Real>
__global__ void back_kernel(kernels::Lines<Real> g, const Real* sino, const unsigned* selected,
                            std::size_t count, Real* image) {
  const std::size_t p = (static_cast<std::size_t>(blockIdx.x) * blockDim.x) + threadIdx.x;
  if (p >= g.n * g.n) {
    return;
  }
  image[p] = kernels::back_pixel(g, sino, selected, count, p);
}
// [/snippet:kernels]

constexpr unsigned kBlock = 128;

unsigned blocks_for(std::size_t threads) {
  return static_cast<unsigned>((threads + kBlock - 1) / kBlock);
}

template <typename T>
std::span<const T> view_of(const std::vector<T>& v) {
  return {v.data(), v.size()};
}

// The geometry, resident on the device for the projector's lifetime.
template <typename Real>
class Resident {
 public:
  explicit Resident(const HostGeometry<Real>& h)
      : s_(DeviceBuffer<Real>::from(view_of(h.s))),
        cos_(DeviceBuffer<Real>::from(view_of(h.cos_phi))),
        sin_(DeviceBuffer<Real>::from(view_of(h.sin_phi))),
        along_x_(DeviceBuffer<unsigned char>::from(view_of(h.along_x))),
        view_family_(DeviceBuffer<unsigned>::from(view_of(h.view_family))),
        family_begin_(DeviceBuffer<unsigned>::from(view_of(h.family_begin))),
        order_(DeviceBuffer<unsigned>::from(view_of(h.order))),
        lines_(h.lines(s_.get(), cos_.get(), sin_.get(), along_x_.get(), view_family_.get(),
                       family_begin_.get(), order_.get())) {}

  // [snippet:forward]
  void forward(std::span<const double> image, std::span<const std::size_t> selected,
               std::span<double> out) const {
    if (out.empty()) {
      return;  // no views: a grid of no blocks is an invalid launch
    }
    const std::vector<Real> x(image.begin(), image.end());
    const std::vector<unsigned> sel(selected.begin(), selected.end());
    const auto d_image = DeviceBuffer<Real>::from(view_of(x));
    const auto d_selected = DeviceBuffer<unsigned>::from(view_of(sel));
    DeviceBuffer<Real> d_out(out.size());
    forward_kernel<Real><<<blocks_for(out.size()), kBlock>>>(
        lines_, d_image.get(), d_selected.get(), sel.size(), d_out.get());
    RECON_CUDA_CHECK(cudaGetLastError());       // the launch itself
    RECON_CUDA_CHECK(cudaDeviceSynchronize());  // what the kernel did
    std::vector<Real> y(out.size());
    d_out.download({y.data(), y.size()});
    for (std::size_t i = 0; i < y.size(); ++i) {
      out[i] = static_cast<double>(y[i]);
    }
  }
  // [/snippet:forward]

  void back(std::span<const double> sino, std::span<const std::size_t> selected,
            std::span<double> image) const {
    const std::vector<Real> y(sino.begin(), sino.end());
    const std::vector<unsigned> sel(selected.begin(), selected.end());
    const auto d_sino = DeviceBuffer<Real>::from(view_of(y));
    const auto d_selected = DeviceBuffer<unsigned>::from(view_of(sel));
    DeviceBuffer<Real> d_image(image.size());
    back_kernel<Real><<<blocks_for(image.size()), kBlock>>>(lines_, d_sino.get(), d_selected.get(),
                                                            sel.size(), d_image.get());
    RECON_CUDA_CHECK(cudaGetLastError());
    RECON_CUDA_CHECK(cudaDeviceSynchronize());
    std::vector<Real> x(image.size());
    d_image.download({x.data(), x.size()});
    for (std::size_t i = 0; i < x.size(); ++i) {
      image[i] = static_cast<double>(x[i]);
    }
  }

 private:
  DeviceBuffer<Real> s_, cos_, sin_;
  DeviceBuffer<unsigned char> along_x_;
  DeviceBuffer<unsigned> view_family_, family_begin_, order_;
  kernels::Lines<Real> lines_;
};

}  // namespace

struct CudaProjector {
  std::variant<std::unique_ptr<Resident<float>>, std::unique_ptr<Resident<double>>> resident;
};

void CudaProjectorDelete::operator()(CudaProjector* p) const noexcept {
  std::default_delete<CudaProjector>{}(p);  // here, where CudaProjector is complete
}

bool cuda_present() noexcept {
  int count = 0;
  return cudaGetDeviceCount(&count) == cudaSuccess && count > 0;
}

std::string cuda_describe() {
  int count = 0;
  const cudaError_t status = cudaGetDeviceCount(&count);
  if (status != cudaSuccess) {
    return std::string("no CUDA device: ") + cudaGetErrorString(status);
  }
  if (count == 0) {
    return "no CUDA device";
  }
  cudaDeviceProp prop{};
  check(cudaGetDeviceProperties(&prop, 0), "cudaGetDeviceProperties");
  return std::string(prop.name) + ", compute capability " + std::to_string(prop.major) + "." +
         std::to_string(prop.minor);
}

CudaHandle cuda_make(AnyGeometry geometry) {
  auto p = CudaHandle(new CudaProjector{});
  if (const auto* const* f = std::get_if<const HostGeometry<float>*>(&geometry)) {
    p->resident = std::make_unique<Resident<float>>(**f);
  } else {
    p->resident =
        std::make_unique<Resident<double>>(*std::get<const HostGeometry<double>*>(geometry));
  }
  return p;
}

void cuda_forward(const CudaProjector& p, std::span<const double> image,
                  std::span<const std::size_t> selected, std::span<double> out) {
  std::visit([&](const auto& r) { r->forward(image, selected, out); }, p.resident);
}

void cuda_back(const CudaProjector& p, std::span<const double> sino,
               std::span<const std::size_t> selected, std::span<double> image) {
  std::visit([&](const auto& r) { r->back(sino, selected, image); }, p.resident);
}

}  // namespace recon::detail
