// SPDX-License-Identifier: MIT
// Exercise 47.2 in CUDA: the tiled convolution of ../e2_tiled_convolution/solution, with the
// weights in constant memory. Build and run: nvcc -std=c++20 -O2 convolve.cu -o convolve
#include <cstdio>
#include <random>
#include <vector>

#include "check.cuh"

constexpr int kRadius = 4;
constexpr int kBlock = 128;

__constant__ float c_weights[(2 * kRadius) + 1];

__global__ void convolve(const float* x, int n, float* y) {
  __shared__ float tile[kBlock + (2 * kRadius)];
  const int first = (static_cast<int>(blockIdx.x) * kBlock) - kRadius;
  for (int k = static_cast<int>(threadIdx.x); k < kBlock + (2 * kRadius); k += kBlock) {
    const int i = first + k;
    tile[k] = (i >= 0 && i < n) ? x[i] : 0.0F;
  }
  __syncthreads();
  const int i = (static_cast<int>(blockIdx.x) * kBlock) + static_cast<int>(threadIdx.x);
  if (i < n) {
    float sum = 0.0F;
    for (int j = 0; j <= 2 * kRadius; ++j) {
      sum += c_weights[j] * tile[static_cast<int>(threadIdx.x) + j];
    }
    y[i] = sum;
  }
}

int main() {
  const int n = 1 << 22;
  const float w[(2 * kRadius) + 1] = {0.02F, 0.05F, 0.1F, 0.15F, 0.36F, 0.15F, 0.1F, 0.05F, 0.02F};
  std::vector<float> x(static_cast<std::size_t>(n));
  std::mt19937 rng(2);
  std::uniform_real_distribution<float> u(0.0F, 100.0F);
  for (auto& v : x) {
    v = u(rng);
  }
  float* d_x = nullptr;
  float* d_y = nullptr;
  const std::size_t bytes = x.size() * sizeof(float);
  CHECK(cudaMalloc(&d_x, bytes));
  CHECK(cudaMalloc(&d_y, bytes));
  CHECK(cudaMemcpy(d_x, x.data(), bytes, cudaMemcpyHostToDevice));
  CHECK(cudaMemcpyToSymbol(c_weights, w, sizeof(w)));
  convolve<<<(n + kBlock - 1) / kBlock, kBlock>>>(d_x, n, d_y);
  CHECK(cudaGetLastError());
  std::vector<float> y(x.size());
  CHECK(cudaMemcpy(y.data(), d_y, bytes, cudaMemcpyDeviceToHost));  // waits for the kernel
  CHECK(cudaFree(d_x));
  CHECK(cudaFree(d_y));
  // The CPU in the same order. nvcc may contract a * b + c into one fma, which rounds once: the
  // bits can differ in the last place, so compare to a relative 1e-6.
  int bad = 0;
  for (int i = 0; i < n; ++i) {
    float sum = 0.0F;
    for (int j = -kRadius; j <= kRadius; ++j) {
      const int k = i + j;
      sum += w[j + kRadius] * ((k >= 0 && k < n) ? x[static_cast<std::size_t>(k)] : 0.0F);
    }
    const float d = y[static_cast<std::size_t>(i)] - sum;
    if ((d < 0 ? -d : d) > 1e-6F * (sum < 0 ? -sum : sum) + 1e-6F) {
      ++bad;
    }
  }
  std::printf("convolution of %d values: %d differ from the CPU\n", n, bad);
  return bad == 0 ? 0 : 1;
}
