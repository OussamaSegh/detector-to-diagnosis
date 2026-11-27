// SPDX-License-Identifier: MIT
// Exercise 46.1: the projector of tests/geometry.hpp, run on an OpenMP team.
#pragma once

#include <cstddef>
#include <span>

#include "geometry.hpp"

namespace ex {

// out[l] = the line integral of `image` along line l, for every line, on `threads` threads
// (0: as many as OpenMP chooses). One line is computed by one thread, so the result is the same
// bit for bit for every number of threads.
void forward(const Geometry& g, std::span<const double> image, std::span<double> out,
             unsigned threads);

// image = the backprojection of `sino`, the adjoint of forward(), on `threads` threads (at least
// 1). Chunk t of T is the lines [L t / T, L (t + 1) / T); each chunk is backprojected into an
// image of its own, and the images are added in chunk order: the result is that sum bit for bit,
// whatever team OpenMP gives, and whether or not the build has OpenMP at all.
void back(const Geometry& g, std::span<const double> sino, std::span<double> image,
          unsigned threads);

// The size of the team OpenMP starts for `threads` threads; 1 in a build without OpenMP.
unsigned team_size(unsigned threads);

}  // namespace ex
