// SPDX-License-Identifier: MIT
// Exercise 48.4: list-mode events with time of flight, and the CPU's backprojection of them.
// Given, not to change.
//
// An event is a line of response between two points of the detector ring and the position along
// it that its time of flight measured, as a signed distance from the line's midpoint toward the
// second point (Chapter 39). Its backprojection walks the line in steps of half a pixel, and adds
// to the nearest pixel of each step the step's length times a Gaussian of the step's distance from
// the measured position.
#pragma once

#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

#include "joseph.hpp"

namespace ex {

struct Event {
  float x0, y0, x1, y1;  // mm, on the ring
  float tof_mm;          // from the midpoint toward (x1, y1)
};

inline constexpr float kSigmaMm = 15.0F;  // the time of flight's resolution, as a distance

// The number of steps of an event's walk, and the step's point and weight: what the CPU and every
// kernel compute the same way.
struct Walk {
  float x0, y0, dx, dy, step, center;
  unsigned steps;
};
inline Walk walk(const Geometry& g, const Event& e) {
  const float lx = e.x1 - e.x0;
  const float ly = e.y1 - e.y0;
  const float length = std::sqrt((lx * lx) + (ly * ly));
  const float step = g.pixel / 2.0F;
  const auto steps = static_cast<unsigned>(length / step);
  return {e.x0, e.y0, lx / length * step, ly / length * step, step, (length / 2.0F) + e.tof_mm,
          steps};
}
inline float weight(const Walk& w, unsigned i) {
  const float d = ((static_cast<float>(i) + 0.5F) * w.step) - w.center;
  return w.step * std::exp(-0.5F * (d / kSigmaMm) * (d / kSigmaMm)) /
         (kSigmaMm * std::sqrt(2.0F * std::numbers::pi_v<float>));
}
// The nearest pixel's column (x) or row (y) of a coordinate, which may be outside the image.
inline long long nearest(const Geometry& g, float coordinate) {
  return static_cast<long long>(std::floor((coordinate / g.pixel) + g.half() + 0.5F));
}

// The oracle: every event in order, on one thread, in double.
inline std::vector<double> back_listmode_cpu(const Geometry& g, const std::vector<Event>& events) {
  std::vector<double> image(g.pixels(), 0.0);
  const auto n = static_cast<long long>(g.n);
  for (const auto& e : events) {
    const Walk w = walk(g, e);
    for (unsigned i = 0; i < w.steps; ++i) {
      const float x = w.x0 + ((static_cast<float>(i) + 0.5F) * w.dx);
      const float y = w.y0 + ((static_cast<float>(i) + 0.5F) * w.dy);
      const long long col = nearest(g, x);
      const long long row = nearest(g, y);
      if (col >= 0 && col < n && row >= 0 && row < n) {
        image[static_cast<std::size_t>((row * n) + col)] += static_cast<double>(weight(w, i));
      }
    }
  }
  return image;
}

}  // namespace ex
