// SPDX-License-Identifier: MIT
// Exercise 47.1 in CUDA, for a reader with a GPU: the kernel of ../e1_histogram/solution, line for
// line. Build and run: nvcc -std=c++20 -O2 histogram.cu -o histogram && ./histogram
#include <cstdint>
#include <cstdio>
#include <random>
#include <vector>

#include "check.cuh"

constexpr unsigned kBins = 64;
constexpr unsigned kShift = 6;

// [snippet:kernel]
__global__ void histogram(const std::uint16_t* energies, std::size_t n, unsigned* bins) {
  __shared__ unsigned local[kBins];
  for (unsigned b = threadIdx.x; b < kBins; b += blockDim.x) {
    local[b] = 0;
  }
  __syncthreads();
  const std::size_t stride = static_cast<std::size_t>(gridDim.x) * blockDim.x;
  for (std::size_t i = (static_cast<std::size_t>(blockIdx.x) * blockDim.x) + threadIdx.x; i < n;
       i += stride) {
    // An energy above 12 bits would index past the shared histogram: the last bin counts it.
    const unsigned b = energies[i] >> kShift;
    atomicAdd(&local[b < kBins ? b : kBins - 1], 1U);
  }
  __syncthreads();
  for (unsigned b = threadIdx.x; b < kBins; b += blockDim.x) {
    if (local[b] != 0) {
      atomicAdd(&bins[b], local[b]);
    }
  }
}
// [/snippet:kernel]

int main() {
  const std::size_t n = 1U << 24;
  std::vector<std::uint16_t> energies(n);
  std::mt19937 rng(1);
  for (auto& e : energies) {
    e = static_cast<std::uint16_t>(rng() & 0xFFFU);
  }
  // [snippet:host]
  std::uint16_t* d_energies = nullptr;
  unsigned* d_bins = nullptr;
  CHECK(cudaMalloc(&d_energies, n * sizeof(std::uint16_t)));
  CHECK(cudaMalloc(&d_bins, kBins * sizeof(unsigned)));
  CHECK(cudaMemcpy(d_energies, energies.data(), n * sizeof(std::uint16_t), cudaMemcpyHostToDevice));
  CHECK(cudaMemset(d_bins, 0, kBins * sizeof(unsigned)));
  histogram<<<256, 256>>>(d_energies, n, d_bins);
  CHECK(cudaGetLastError());       // the launch
  CHECK(cudaDeviceSynchronize());  // the execution
  std::vector<unsigned> bins(kBins);
  CHECK(cudaMemcpy(bins.data(), d_bins, kBins * sizeof(unsigned), cudaMemcpyDeviceToHost));
  CHECK(cudaFree(d_bins));
  CHECK(cudaFree(d_energies));
  // [/snippet:host]
  std::vector<unsigned> expected(kBins, 0);
  for (auto e : energies) {
    ++expected[e >> kShift];
  }
  const bool same = bins == expected;
  std::printf("histogram of %zu energies: %s\n", n, same ? "same as the CPU" : "DIFFERENT");
  return same ? 0 : 1;
}
