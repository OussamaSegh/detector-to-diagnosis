#include <cstdio>
#include <cstdlib>

#include "calib/calib.hpp"

int main(int argc, char** argv) {
  const int adc = argc > 1 ? std::atoi(argv[1]) : 2038;
  std::printf("%.1f keV\n", calib_energy(adc));
}
