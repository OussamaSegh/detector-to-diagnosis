// SPDX-License-Identifier: MIT
// The GPU projector's checks on a CUDA device (Chapter 48, label gpu): built only with
// MINIDAQ_BUILD_CUDA. Without a device each test reports itself skipped, so that a build with the
// toolkit and no GPU (CI's compile-only job) runs them and sees them skip.
#include <gtest/gtest.h>

#include "gpu_test_support.hpp"
#include "recon/gpu_projector.hpp"

namespace {

using recon::Device;
using recon::Precision;

#define REQUIRE_DEVICE()                                                      \
  if (!recon::GpuProjector::cuda_available()) {                               \
    GTEST_SKIP() << "no CUDA device: " << recon::GpuProjector::cuda_status(); \
  }

TEST(GpuProjectorOnTheDevice, ForwardIsTheCppProjectors) {
  // REQ (proposed): SRS-REC-021
  REQUIRE_DEVICE();
  RecordProperty("device", recon::GpuProjector::cuda_status());
  gpu_test::forward_is_josephs(Device::cuda, Precision::single);
  gpu_test::forward_is_josephs(Device::cuda, Precision::dual);
}

TEST(GpuProjectorOnTheDevice, BackIsTheCppProjectorsAndTheAdjoint) {
  // REQ (proposed): SRS-REC-022
  REQUIRE_DEVICE();
  gpu_test::back_is_josephs_and_the_adjoint(Device::cuda, Precision::single);
  gpu_test::back_is_josephs_and_the_adjoint(Device::cuda, Precision::dual);
}

TEST(GpuProjectorOnTheDevice, OsemGivesTheCppProjectorsImage) {
  // REQ (proposed): SRS-REC-024
  REQUIRE_DEVICE();
  gpu_test::osem_is_josephs(Device::cuda, Precision::single);
}

}  // namespace
