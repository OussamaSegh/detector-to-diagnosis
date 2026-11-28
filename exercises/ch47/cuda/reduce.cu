// SPDX-License-Identifier: MIT
// Exercise 47.4 in CUDA: the corrected block reduction of ../e4_audit_reduction/solution. Run it
// under compute-sanitizer to see what its checks report:
//   nvcc -std=c++20 -O2 -lineinfo reduce.cu -o reduce && compute-sanitizer --tool racecheck
//   ./reduce
#include <cstdint>
#include <cstdio>
#include <random>
#include <vector>

#include "check.cuh"

__global__ void block_sums(const std::uint32_t* counts, std::size_t n, unsigned long long* sums) {
  extern __shared__ unsigned long long s[];  // blockDim.x elements, sized at the launch
  const unsigned tid = threadIdx.x;
  const std::size_t i = (static_cast<std::size_t>(blockIdx.x) * blockDim.x) + tid;
  s[tid] = i < n ? counts[i] : 0ULL;
  __syncthreads();
  unsigned k = 1;
  while (k < blockDim.x) {
    k <<= 1;
  }
  for (k >>= 1; k > 0; k >>= 1) {
    if (tid < k && tid + k < blockDim.x) {
      s[tid] += s[tid + k];
    }
    __syncthreads();
  }
  if (tid == 0) {
    sums[blockIdx.x] = s[0];
  }
}

int main() {
  const std::size_t n = 1'000'003;
  const unsigned threads = 96;  // not a power of two, on purpose
  const auto blocks = static_cast<unsigned>((n + threads - 1) / threads);
  std::vector<std::uint32_t> counts(n);
  std::mt19937 rng(3);
  std::poisson_distribution<std::uint32_t> poisson(40.0);
  for (auto& c : counts) {
    c = poisson(rng);
  }
  std::uint32_t* d_counts = nullptr;
  unsigned long long* d_sums = nullptr;
  CHECK(cudaMalloc(&d_counts, n * sizeof(std::uint32_t)));
  CHECK(cudaMalloc(&d_sums, blocks * sizeof(unsigned long long)));
  CHECK(cudaMemcpy(d_counts, counts.data(), n * sizeof(std::uint32_t), cudaMemcpyHostToDevice));
  block_sums<<<blocks, threads, threads * sizeof(unsigned long long)>>>(d_counts, n, d_sums);
  CHECK(cudaGetLastError());
  std::vector<unsigned long long> sums(blocks);
  CHECK(
      cudaMemcpy(sums.data(), d_sums, blocks * sizeof(unsigned long long), cudaMemcpyDeviceToHost));
  CHECK(cudaFree(d_counts));
  CHECK(cudaFree(d_sums));
  std::size_t bad = 0;
  for (unsigned b = 0; b < blocks; ++b) {
    unsigned long long expected = 0;
    for (std::size_t j = static_cast<std::size_t>(b) * threads;
         j < n && j < static_cast<std::size_t>(b + 1) * threads; ++j) {
      expected += counts[j];
    }
    bad += sums[b] != expected ? 1 : 0;
  }
  std::printf("%u block sums: %zu differ from the CPU\n", blocks, bad);
  return bad == 0 ? 0 : 1;
}
