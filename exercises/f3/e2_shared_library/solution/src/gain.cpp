#include "gain.hpp"

// keV per ADC count, per channel (one channel here).
double gain_for(int channel) { return channel == 0 ? 0.25 : 0.0; }
