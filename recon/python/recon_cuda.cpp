// SPDX-License-Identifier: MIT
// Python bindings of the GPU projector (Chapter 48, CR-0040): the module recon_cuda. Its Projector
// has recon_cpp's interface (Chapter 29) plus the device, chosen at run time ("cpu", or "cuda" in
// a build with CUDA and a device), and the precision of the kernels ("single" or "double").
// Arrays are checked as recon_cpp checks them; the computation runs without the GIL.
#include <pybind11/numpy.h>
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "recon/gpu_projector.hpp"

namespace py = pybind11;

namespace {

using Array = py::array_t<double, py::array::c_style | py::array::forcecast>;

void require_shape(const Array& a, const char* what, std::size_t rows, std::size_t cols) {
  if (a.ndim() != 2 || static_cast<std::size_t>(a.shape(0)) != rows ||
      static_cast<std::size_t>(a.shape(1)) != cols) {
    std::string got;
    for (py::ssize_t d = 0; d < a.ndim(); ++d) {
      got += (d != 0 ? " x " : "") + std::to_string(a.shape(d));
    }
    throw py::value_error(std::string(what) + " must be " + std::to_string(rows) + " x " +
                          std::to_string(cols) + ", got " + (got.empty() ? "a scalar" : got));
  }
}

recon::Device device_of(const std::string& name) {
  if (name == "cpu") return recon::Device::cpu;
  if (name == "cuda") return recon::Device::cuda;
  throw py::value_error("device must be \"cpu\" or \"cuda\", got \"" + name + "\"");
}

recon::Precision precision_of(const std::string& name) {
  if (name == "single") return recon::Precision::single;
  if (name == "double") return recon::Precision::dual;
  throw py::value_error("precision must be \"single\" or \"double\", got \"" + name + "\"");
}

// Named apart from recon_cpp's Projector: pybind11 tells registered types apart by their
// type_info, and with some compilers two classes of anonymous namespaces in two modules compare
// equal, so the second module's import fails ("type is already registered").
class CudaModuleProjector {
 public:
  CudaModuleProjector(const Array& s_mm, const Array& phi, std::size_t n, double pixel_mm,
                      unsigned threads, const std::string& device, const std::string& precision)
      : p_(make(s_mm, phi, n, pixel_mm, device_of(device), precision_of(precision))),
        threads_(threads) {}

  py::array forward(const Array& image, const std::optional<std::vector<long long>>& views) const {
    require_shape(image, "image", p_.n(), p_.n());
    const auto vs = view_list(views);
    Array out({static_cast<py::ssize_t>(vs.size()), static_cast<py::ssize_t>(p_.bins())});
    auto* o = out.mutable_data();
    const auto size = static_cast<std::size_t>(out.size());
    {
      py::gil_scoped_release release;
      p_.forward({image.data(), static_cast<std::size_t>(image.size())}, vs, {o, size}, threads_);
    }
    return out;
  }

  py::array back(const Array& sino, const std::optional<std::vector<long long>>& views) const {
    const auto vs = view_list(views);
    require_shape(sino, "sinogram", vs.size(), p_.bins());
    const auto n = static_cast<py::ssize_t>(p_.n());
    Array out({n, n});
    auto* o = out.mutable_data();
    const auto size = static_cast<std::size_t>(out.size());
    {
      py::gil_scoped_release release;
      p_.back({sino.data(), static_cast<std::size_t>(sino.size())}, vs, {o, size}, threads_);
    }
    return out;
  }

  std::size_t n() const { return p_.n(); }
  double pixel_mm() const { return p_.pixel_mm(); }
  py::tuple shape() const { return py::make_tuple(p_.views(), p_.bins()); }
  std::string device() const { return p_.device() == recon::Device::cuda ? "cuda" : "cpu"; }
  std::string precision() const {
    return p_.precision() == recon::Precision::single ? "single" : "double";
  }

 private:
  std::vector<std::size_t> view_list(const std::optional<std::vector<long long>>& views) const {
    std::vector<std::size_t> out;
    if (!views) {
      for (std::size_t v = 0; v < p_.views(); ++v) out.push_back(v);
      return out;
    }
    for (const long long v : *views) {
      if (v < 0 || static_cast<std::size_t>(v) >= p_.views()) {
        throw py::index_error("view " + std::to_string(v) + " of " + std::to_string(p_.views()));
      }
      out.push_back(static_cast<std::size_t>(v));
    }
    return out;
  }

  static recon::GpuProjector make(const Array& s_mm, const Array& phi, std::size_t n,
                                  double pixel_mm, recon::Device device,
                                  recon::Precision precision) {
    if (s_mm.ndim() != 2) {
      throw py::value_error("s_mm must be views x bins");
    }
    const auto views = static_cast<std::size_t>(s_mm.shape(0));
    const auto bins = static_cast<std::size_t>(s_mm.shape(1));
    require_shape(phi, "phi", views, bins);
    return {{s_mm.data(), views * bins},
            {phi.data(), views * bins},
            views,
            bins,
            n,
            pixel_mm,
            device,
            precision};
  }

  recon::GpuProjector p_;
  unsigned threads_;
};

}  // namespace

PYBIND11_MODULE(recon_cuda, m) {
  m.doc() = "The GPU projector of tools/recon (Chapter 48): recon_cpp's interface, on a device.";
  py::class_<CudaModuleProjector>(m, "Projector")
      .def(py::init<const Array&, const Array&, std::size_t, double, unsigned, const std::string&,
                    const std::string&>(),
           py::arg("s_mm"), py::arg("phi"), py::arg("n") = 128, py::arg("pixel_mm") = 2.0,
           py::arg("threads") = 0, py::arg("device") = "cpu", py::arg("precision") = "single")
      .def("forward", &CudaModuleProjector::forward, py::arg("image"),
           py::arg("views") = py::none())
      .def("back", &CudaModuleProjector::back, py::arg("sino"), py::arg("views") = py::none())
      .def_property_readonly("n", &CudaModuleProjector::n)
      .def_property_readonly("pixel_mm", &CudaModuleProjector::pixel_mm)
      .def_property_readonly("shape", &CudaModuleProjector::shape)
      .def_property_readonly("device", &CudaModuleProjector::device)
      .def_property_readonly("precision", &CudaModuleProjector::precision);
  m.def("cuda_available", &recon::GpuProjector::cuda_available,
        "True when the module was built with CUDA and a device is present.");
  m.def("cuda_status", &recon::GpuProjector::cuda_status, "The CUDA device, or why there is none.");
  // std::invalid_argument, std::out_of_range and std::runtime_error become ValueError,
  // IndexError and RuntimeError.
}
