// SPDX-License-Identifier: MIT
// Exercise 48.4: the list-mode backprojection with time of flight, one thread per event.
#pragma once

#include "listmode.hpp"
#include "simt.hpp"

namespace ex {

// Adds the backprojection of every event to `image` (zeroed by the caller), in blocks of
// `threads` threads.
simt::Report back_listmode(const Geometry& g, simt::Global<const Event> events,
                           simt::Global<float> image, unsigned threads);

}  // namespace ex
