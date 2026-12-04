# MDQ-PR-132: the rounding of the interpolation weights

`weights_rounding.cpp` runs the released kernel of the GPU projector
(`recon/include/recon/kernels.hpp`, release 3.0.0) in single and in double precision on the same
lines and prints the largest difference relative to the largest value, against SRS-REC-011's
2n × 2^−24^. `weights_rounding.txt` is its output for 64, 128 and 256 pixels of 2.0 and 1.7 mm
(GCC 13.3, `-O2 -ffp-contract=off`, x86-64, 2026-12-04).

Random images stay near a tenth of the tolerance. An image of zeros and ones built against one
line's rounded weights exceeds it at 1.7 mm for every size (1.08, 1.25 and 1.21 times), and
reaches three quarters of it at 2.0 mm: the number is not a worst case (CR-0054).

```sh
g++ -O2 -std=c++20 -ffp-contract=off -Irecon/include \
    measurements/mdq-pr-132/weights_rounding.cpp -o weights_rounding
for n in 64 128 256; do ./weights_rounding $n 2.0; ./weights_rounding $n 1.7; done
```
