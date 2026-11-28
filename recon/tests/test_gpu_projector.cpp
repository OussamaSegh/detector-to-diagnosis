// SPDX-License-Identifier: MIT
// Tests of the GPU projector's CPU path (Chapter 48): the kernels of recon/kernels.hpp, run on the
// CPU, against JosephProjector, in single and double precision. The same checks run on a device
// in test_gpu_device.cpp (label gpu), in a build with CUDA.
#include <gtest/gtest.h>

#include <cstddef>
#include <stdexcept>
#include <string>
#include <vector>

#include "gpu_test_support.hpp"
#include "recon/gpu_projector.hpp"

namespace {

using recon::Device;
using recon::Precision;

TEST(GpuProjectorOnTheCpu, ForwardIsTheCppProjectors) {
  // REQ (proposed): SRS-REC-021
  gpu_test::forward_is_josephs(Device::cpu, Precision::single);
  gpu_test::forward_is_josephs(Device::cpu, Precision::dual);
}

TEST(GpuProjectorOnTheCpu, BackIsTheCppProjectorsAndTheAdjoint) {
  // REQ (proposed): SRS-REC-022
  gpu_test::back_is_josephs_and_the_adjoint(Device::cpu, Precision::single);
  gpu_test::back_is_josephs_and_the_adjoint(Device::cpu, Precision::dual);
}

// [snippet:same-bits]
TEST(GpuProjectorOnTheCpu, TheSameBitsForEveryThreadCountAndRun) {
  // REQ (proposed): SRS-REC-023
  // The backprojection is a gather: one thread writes each pixel, and adds its lines in one
  // order, so neither the thread count nor the run can change a bit.
  const auto g = gpu_test::interleaved();
  const auto p = g.gpu(Device::cpu, Precision::single);
  const auto x = gpu_test::random_vector(g.n * g.n, 7);
  const auto y = gpu_test::random_vector(g.views * g.bins, 8);
  std::vector<double> f1(g.views * g.bins);
  std::vector<double> b1(g.n * g.n);
  p.forward(x, g.all(), f1, 1);
  p.back(y, g.all(), b1, 1);
  for (const unsigned t : {0U, 2U, 3U, 4U, 7U, 16U}) {
    for (int run = 0; run < 3; ++run) {
      std::vector<double> f(g.views * g.bins);
      std::vector<double> b(g.n * g.n);
      p.forward(x, g.all(), f, t);
      p.back(y, g.all(), b, t);
      ASSERT_EQ(f, f1) << t << " threads";
      ASSERT_EQ(b, b1) << t << " threads";
    }
  }
}
// [/snippet:same-bits]

TEST(GpuProjectorOnTheCpu, OneLineBackprojectsToTheCppProjectorsPixels) {
  // REQ (proposed): SRS-REC-022
  // The gather finds a line's two pixels at each step by comparing integer indices: one line at
  // a time, at the edges of the image (the first and last bins) and through it, it reaches the
  // pixels the oracle's scatter reaches, with its weights, and no others.
  const auto g = gpu_test::parallel_beam();
  const auto oracle = g.oracle();
  const auto p = g.gpu(Device::cpu, Precision::dual);
  for (const std::size_t view : {std::size_t{0}, std::size_t{13}, std::size_t{45}}) {
    for (const std::size_t bin : {std::size_t{0}, std::size_t{20}, std::size_t{40}, g.bins - 1}) {
      std::vector<double> y(g.views * g.bins, 0.0);
      y[(view * g.bins) + bin] = 1.0;
      std::vector<double> want(g.n * g.n);
      std::vector<double> got(g.n * g.n);
      oracle.back(y, g.all(), want);
      p.back(y, g.all(), got);
      for (std::size_t i = 0; i < got.size(); ++i) {
        ASSERT_NEAR(got[i], want[i], 1e-12) << view << ", " << bin << ", pixel " << i;
      }
    }
  }
}

TEST(GpuProjectorOnTheCpu, OsemGivesTheCppProjectorsImage) {
  // REQ (proposed): SRS-REC-024
  gpu_test::osem_is_josephs(Device::cpu, Precision::single);
}

TEST(GpuProjectorOnTheCpu, RefusesWhatDoesNotFitAndADeviceItDoesNotHave) {
  // REQ (proposed): SRS-REC-025
  const auto g = gpu_test::parallel_beam();
  using P = recon::GpuProjector;
  EXPECT_THROW(P(g.s, g.phi, g.views + 1, g.bins, g.n, 2.0), std::invalid_argument);
  EXPECT_THROW(P(g.s, g.phi, g.views, g.bins, 0, 2.0), std::invalid_argument);
  EXPECT_THROW(P(g.s, g.phi, g.views, g.bins, g.n, -1.0), std::invalid_argument);
  const auto p = g.gpu(Device::cpu, Precision::single);
  std::vector<double> image(g.n * g.n);
  std::vector<double> small(g.bins);
  const std::vector<std::size_t> bad{g.views};
  EXPECT_THROW(p.forward(image, bad, small), std::out_of_range);
  EXPECT_THROW(p.forward(image, g.all(), small), std::invalid_argument);
  EXPECT_THROW(p.back(small, g.all(), image), std::invalid_argument);
  const std::vector<std::size_t> none;
  std::vector<double> empty;
  p.forward(image, none, empty);  // no views: nothing to do
  p.back(empty, none, image);
  EXPECT_EQ(image, std::vector<double>(g.n * g.n, 0.0));
  if (!P::cuda_available()) {
    try {
      (void)g.gpu(Device::cuda, Precision::single);
      ADD_FAILURE() << "Device::cuda without a device";
    } catch (const std::runtime_error& e) {
      EXPECT_NE(std::string(e.what()).find("no CUDA device"), std::string::npos) << e.what();
    }
  }
  EXPECT_FALSE(P::cuda_status().empty());
}

}  // namespace
