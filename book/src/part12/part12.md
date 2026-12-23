# Part XII: Parallel computing, GPUs and learned reconstruction {.part}

Part XII takes the reconstruction tool of Chapters 28, 29 and 39 from one core to many, and from the
CPU to a graphics processor. It never touches the acquisition product. The acquisition stays on the
CPU: its deadlines are microseconds, its losses are explained packet by packet, and a GPU adds a
driver, a second memory and a stack the team cannot validate. A reconstruction is the opposite case:
it needs throughput, runs after the data are safe on disk, and can be computed twice for comparison.

Everything here is optional (CR-0040). The default build and CI need no OpenMP, no CUDA, no GPU and
no PyTorch. Each GPU kernel has a CPU path that is its test oracle, and tests that need a device are
labeled `gpu` and report themselves skipped without one. No GPU was available to this book: the CUDA
code is compiled in CI and tested on the CPU and on an emulator, and the Part prints no GPU timing.

- **Chapter 46**: the projector on many CPU cores, the limits of speed-up, and the same bits on any
  number of threads.
- **Chapter 47**: CUDA from zero, and how to test a kernel without a GPU.
- **Chapter 48**: the reconstruction on the GPU, with an exact adjoint and requirements for "the same
  result".
- **Chapter 49**: deep learning from zero in numpy, how a denoiser is judged, and why it stays outside
  the product.
