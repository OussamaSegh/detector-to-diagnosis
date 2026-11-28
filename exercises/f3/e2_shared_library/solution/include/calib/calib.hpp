// The public interface of libcalib: the only names a user of the library may call.
#pragma once

// With -fvisibility=hidden (the target's CXX_VISIBILITY_PRESET), only names marked
// CALIB_API are exported from the shared library.
#define CALIB_API __attribute__((visibility("default")))

// The energy in keV of an ADC reading of channel 0.
CALIB_API double calib_energy(int adc_counts);
