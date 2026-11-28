# Exercise 48.3: notes

- For MiniDAQ's size in single precision, 4 iterations of 8 subsets, the starter copies the image
  in, the projection out, the ratio in, the correction out, a subset of ones in and the
  sensitivity out for every subset: 261,984 bytes a subset, 8,383,488 in all. Kept on the device,
  OSEM copies the sinogram in (174,336 bytes) and the image out (65,536): 239,872 bytes, 35 times
  fewer, and the same for any number of iterations (`measurements/part12/ch48/osem.txt`).
- The sensitivities `A^T 1` of the subsets do not change between iterations: they are computed
  once, on the device, and kept.
- In the product, `recon::GpuProjector` keeps the geometry on the device and copies the image in
  and the projection out at every call: it has `JosephProjector`'s interface, so that the Python
  OSEM of Chapter 28 can use either projector, and it is the projector, not the reconstruction,
  that Chapter 48 moves. Keeping the image on the device means an OSEM written against device
  arrays, as here: a later change, with its own requirement.
