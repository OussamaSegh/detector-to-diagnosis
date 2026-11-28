#include "calib/calib.hpp"

#include "gain.hpp"

double calib_energy(int adc_counts) { return gain_for(0) * adc_counts + 1.5; }
