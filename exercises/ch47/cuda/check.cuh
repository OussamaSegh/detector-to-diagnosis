// SPDX-License-Identifier: MIT
// Chapter 47: the error check every CUDA call needs. A CUDA call returns an error code; a kernel
// launch returns nothing, and its errors appear at cudaGetLastError (the launch) and at the next
// synchronization (the execution).
#pragma once

#include <cstdio>
#include <cstdlib>

#include <cuda_runtime.h>

// [snippet:check]
#define CHECK(call)                                                      \
  do {                                                                   \
    const cudaError_t err_ = (call);                                     \
    if (err_ != cudaSuccess) {                                           \
      std::fprintf(stderr, "%s:%d: %s: %s\n", __FILE__, __LINE__, #call, \
                   cudaGetErrorString(err_));                            \
      std::exit(EXIT_FAILURE);                                           \
    }                                                                    \
  } while (0)
// [/snippet:check]
