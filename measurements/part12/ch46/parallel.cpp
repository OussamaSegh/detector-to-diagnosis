// SPDX-License-Identifier: MIT
// Chapter 46 measurements on the CPU: the machine's two roofs, false sharing, a parallel float
// sum, the schedules of an unbalanced loop, and the race of Exercise 46.4's starter. Built and
// run by run.sh (g++ -O2 -fopenmp); prints Markdown.
#include <omp.h>

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <numeric>
#include <random>
#include <span>
#include <thread>
#include <type_traits>
#include <vector>

#include "backproject.hpp"  // Exercise 46.4's starter: the agent's change
#include "geometry.hpp"
#include "harness.hpp"

namespace {

using Clock = std::chrono::steady_clock;

template <typename F>
double best_seconds(int runs, F f) {
  double best = 1e300;
  for (int r = 0; r < runs; ++r) {
    const auto t0 = Clock::now();
    f();
    best = std::min(best, std::chrono::duration<double>(Clock::now() - t0).count());
  }
  return best;
}

// 1. The memory roof: the STREAM triad a[i] = b[i] + s c[i], 24 bytes moved per element.
void triad() {
  const std::size_t n = std::size_t{1} << 25;  // 3 x 256 MiB, far beyond the caches
  std::vector<double> a(n, 0.0), b(n, 1.0), c(n, 2.0);
  std::printf("## 1. Memory bandwidth: the STREAM triad, 3 arrays of 2^25 doubles\n\n");
  std::printf("| Threads | GB/s (best of 5) |\n|---:|---:|\n");
  for (const int t : {1, 2, 4}) {
    const double s = best_seconds(5, [&] {
#pragma omp parallel for schedule(static) num_threads(t)
      for (std::size_t i = 0; i < n; ++i) a[i] = b[i] + (3.0 * c[i]);
    });
    std::printf("| %d | %.1f |\n", t, 24.0 * static_cast<double>(n) / s / 1e9);
  }
  std::printf("\n");
}

// 2. The arithmetic roof: 16 independent chains of a multiply and an add per thread, in double,
// as the projector is compiled (-O2, no -march: SSE2, two doubles per instruction, no FMA).
void peak() {
  std::printf(
      "## 2. Arithmetic: independent multiplies and adds in double (-O2: SSE2, no FMA)\n\n");
  std::printf("| Threads | GFLOP/s (best of 5) |\n|---:|---:|\n");
  const long iters = 25'000'000;
  for (const int t : {1, 4}) {
    std::vector<double> sink(256, 0.0);
    const double s = best_seconds(5, [&] {
#pragma omp parallel num_threads(t)
      {
        double x[16];
        for (int k = 0; k < 16; ++k) x[k] = k;
        for (long i = 0; i < iters; ++i) {
          for (double& v : x) v = (v * 0.999999) + 1e-7;
        }
        sink[static_cast<std::size_t>(omp_get_thread_num()) * 32] = std::accumulate(x, x + 16, 0.0);
      }
    });
    std::printf("| %d | %.2f |\n", t, 32.0 * static_cast<double>(iters) * t / s / 1e9);
  }
  std::printf("\n");
}

// 3. False sharing: each thread increments its own counter 10^8 times. volatile makes every
// increment a load and a store to memory, as a shared counter array in a loop would be.
struct Padded {
  alignas(64) volatile long v = 0;
};
void false_sharing() {
  const long count = 100'000'000;
  std::printf(
      "## 3. False sharing: 4 threads, each with its own counter, 10^8 increments each\n\n");
  std::printf("| Counters | Time (best of 3) |\n|---|---:|\n");
  alignas(64) volatile long adjacent[4] = {0, 0, 0, 0};
  Padded padded[4];
  const auto run = [&](auto bump) {
    return best_seconds(3, [&] {
      std::vector<std::jthread> pool;
      for (int t = 0; t < 4; ++t) {
        pool.emplace_back([&, t] {
          for (long i = 0; i < count; ++i) bump(t);
        });
      }
    });
  };
  std::printf("| adjacent, in one 64-byte line | %.3f s |\n",
              run([&](int t) { adjacent[t] = adjacent[t] + 1; }));
  std::printf("| one 64-byte line each | %.3f s |\n\n",
              run([&](int t) { padded[t].v = padded[t].v + 1; }));
}

// 4. A float sum on T threads, each summing a contiguous share, the shares then added in order.
void float_sum() {
  const std::size_t n = 10'000'000;
  std::vector<float> v(n);
  std::mt19937 rng(46);
  std::uniform_real_distribution<float> u(0.0F, 1.0F);
  for (auto& x : v) x = u(rng);
  double exact = 0.0;
  for (const float x : v) exact += static_cast<double>(x);
  std::printf("## 4. The sum of 10^7 uniform floats in float, on T threads\n\n");
  std::printf("Exact (double, serial): %.3f\n\n", exact);
  std::printf("| Threads | Sum | Relative error |\n|---:|---:|---:|\n");
  for (const unsigned t : {1U, 2U, 3U, 4U, 8U}) {
    std::vector<float> part(t, 0.0F);
    {
      std::vector<std::jthread> pool;
      for (unsigned k = 0; k < t; ++k) {
        pool.emplace_back([&, k] {
          float s = 0.0F;
          for (std::size_t i = n * k / t; i < n * (k + 1) / t; ++i) s += v[i];
          part[k] = s;
        });
      }
    }
    float total = 0.0F;
    for (const float p : part) total += p;
    std::printf("| %u | %.1f | %.1e |\n", t, static_cast<double>(total),
                std::abs(static_cast<double>(total) - exact) / exact);
  }
  std::printf("\n");
}

// 5. A loop whose iteration i costs i: the three schedules of OpenMP on 4 threads.
void schedules() {
  const int n = 4000;
  std::vector<double> out(n);
  const auto work = [](int i) {
    double x = 0.0;
    for (int k = 0; k < i * 200; ++k) x += std::sqrt(static_cast<double>(k));
    return x;
  };
  std::printf("## 5. An unbalanced loop (iteration i costs i) on 4 threads\n\n");
  std::printf("| Schedule | Time (best of 3) |\n|---|---:|\n");
  const double one = best_seconds(3, [&] {
    for (int i = 0; i < n; ++i) out[static_cast<std::size_t>(i)] = work(i);
  });
  std::printf("| one thread | %.3f s |\n", one);
  const double st = best_seconds(3, [&] {
#pragma omp parallel for schedule(static) num_threads(4)
    for (int i = 0; i < n; ++i) out[static_cast<std::size_t>(i)] = work(i);
  });
  std::printf("| static | %.3f s |\n", st);
  const double dy = best_seconds(3, [&] {
#pragma omp parallel for schedule(dynamic, 8) num_threads(4)
    for (int i = 0; i < n; ++i) out[static_cast<std::size_t>(i)] = work(i);
  });
  std::printf("| dynamic, 8 | %.3f s |\n", dy);
  const double gu = best_seconds(3, [&] {
#pragma omp parallel for schedule(guided) num_threads(4)
    for (int i = 0; i < n; ++i) out[static_cast<std::size_t>(i)] = work(i);
  });
  std::printf("| guided | %.3f s |\n\n", gu);
}

// 6. Exercise 46.4's starter, 1000 runs on 4 threads: how often a pixel loses an addition, and
// by how much, against the agent's tolerance of 1% of the largest pixel.
void race() {
  const ex::Geometry g;
  std::mt19937_64 rng(1);
  std::uniform_real_distribution<double> u(0.0, 1.0);
  std::vector<double> y(g.lines());
  for (auto& e : y) e = u(rng);
  std::vector<double> want(g.pixels(), 0.0);
  for (std::size_t l = 0; l < g.lines(); ++l) {
    ex::walk(g, l, [&](std::size_t p, double w) { want[p] += w * y[l]; });
  }
  const double top = *std::max_element(want.begin(), want.end());
  int runs_with_loss = 0;
  int runs_beyond_tolerance = 0;
  double worst = 0.0;
  std::size_t shared = 0;
  const int runs = 1000;
  for (int r = 0; r < runs; ++r) {
    ex::AuditedImage image(g.pixels());
    ex::backproject(g, y, image, 4);
    shared = image.shared_writes();
    double diff = 0.0;
    for (std::size_t p = 0; p < g.pixels(); ++p)
      diff = std::max(diff, std::abs(image[p] - want[p]));
    worst = std::max(worst, diff / top);
    runs_with_loss += diff > 1e-12 * top ? 1 : 0;
    runs_beyond_tolerance += diff > 0.01 * top ? 1 : 0;
  }
  std::printf("## 6. Exercise 46.4's starter on 4 threads, %d runs\n\n", runs);
  std::printf("| Quantity | Value |\n|---|---:|\n");
  std::printf("| pixels written by more than one thread (every run) | %zu of %zu |\n", shared,
              g.pixels());
  std::printf("| runs with a lost addition | %d |\n", runs_with_loss);
  std::printf("| runs beyond the agent's tolerance (1%% of the largest pixel) | %d |\n",
              runs_beyond_tolerance);
  std::printf("| largest difference, relative to the largest pixel | %.2e |\n\n", worst);
}

// 7. The same race in plain code: `image[p] += w y` on a std::vector<double> from 4 threads, at
// MiniDAQ's size (192 views of 227 lines, 128 x 128 pixels). This is a data race, undefined
// behavior, measured here on purpose; the harness of Exercise 46.4 widens the window between the
// load and the store, so it loses far more than plain code does.
void race_plain() {
  ex::Geometry g;
  g.views = 192;
  g.bins = 227;
  g.n = 128;
  g.bin_mm = 1.2;
  std::mt19937_64 rng(2);
  std::uniform_real_distribution<double> u(0.0, 1.0);
  std::vector<double> y(g.lines());
  for (auto& e : y) e = u(rng);
  std::vector<double> want(g.pixels(), 0.0);
  for (std::size_t l = 0; l < g.lines(); ++l) {
    ex::walk(g, l, [&](std::size_t p, double w) { want[p] += w * y[l]; });
  }
  const double top = *std::max_element(want.begin(), want.end());
  const int runs = 200;
  int with_loss = 0;
  int beyond = 0;
  double worst = 0.0;
  std::size_t worst_pixels = 0;
  for (int r = 0; r < runs; ++r) {
    std::vector<double> image(g.pixels(), 0.0);
    {
      std::vector<std::jthread> pool;
      for (unsigned t = 0; t < 4; ++t) {
        pool.emplace_back([&, t] {
          for (std::size_t l = g.lines() * t / 4; l < g.lines() * (t + 1) / 4; ++l) {
            ex::walk(g, l, [&](std::size_t p, double w) { image[p] += w * y[l]; });
          }
        });
      }
    }
    double diff = 0.0;
    std::size_t pixels = 0;
    for (std::size_t p = 0; p < g.pixels(); ++p) {
      const double d = std::abs(image[p] - want[p]);
      diff = std::max(diff, d);
      pixels += d > 1e-9 * top ? 1 : 0;
    }
    worst = std::max(worst, diff / top);
    worst_pixels = std::max(worst_pixels, pixels);
    with_loss += pixels > 0 ? 1 : 0;
    beyond += diff > 0.01 * top ? 1 : 0;
  }
  std::printf("## 7. The same race in plain code, at MiniDAQ's size, 4 threads, %d runs\n\n", runs);
  std::printf("| Quantity | Value |\n|---|---:|\n");
  std::printf("| runs with a lost addition | %d |\n", with_loss);
  std::printf("| most pixels changed in one run | %zu of %zu |\n", worst_pixels, g.pixels());
  std::printf("| runs beyond 1%% of the largest pixel | %d |\n", beyond);
  std::printf("| largest difference, relative to the largest pixel | %.2e |\n\n", worst);
}

}  // namespace

int main() {
  std::printf("# Chapter 46: parallel computing on the CPU\n\n");
  std::printf("Machine: %u CPUs; g++ -O2 -fopenmp; OpenMP %d.\n\n",
              std::thread::hardware_concurrency(), _OPENMP);
  triad();
  peak();
  false_sharing();
  float_sum();
  schedules();
  race();
  race_plain();
}
