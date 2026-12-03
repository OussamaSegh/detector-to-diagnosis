# Part XII: Parallel computing, GPUs and learned reconstruction {.part}

Part XII (four chapters) takes the reconstruction tool of Chapters 28, 29 and 39 from one core to
many, and from the CPU to a graphics processor. Every chapter works on the tool, never on the
acquisition product. The acquisition stays on the CPU, and the reason is worth stating once. Its
deadlines are counted in microseconds and its losses must be explained one packet at a time
(Chapters 4, 10 and 13); a GPU adds a driver, a second memory, a queue of work in which the order of
operations is the device's, and a software stack whose validation the team does not control. A team
that moves part of a product to a GPU weighs that against what it gains, and writes the decision
down as an architecture decision. A reconstruction is the opposite case: it is throughput, not
latency, it runs after the data are safe on disk, and the same image can be computed twice, once on
each processor, and compared.

Everything in this Part is optional (change request CR-0040). The default build, the book and the
continuous integration need no OpenMP, no CUDA toolkit, no GPU and no PyTorch. Each GPU kernel has a
CPU path that computes the same thing and serves as the oracle of its tests; the GPU code is
compiled in CI without a GPU so that it cannot rot; tests that need a device carry the CTest label
`gpu` and report themselves skipped without one. A reader without an NVIDIA GPU, on Apple silicon
for example, does every exercise on its CPU path and runs the CUDA parts on a rented cloud GPU or a
notebook service that offers one.

One limit of this edition is stated here and not only where it applies. No GPU was available to
the project: the CUDA code of Chapters 47 and 48 is compiled in CI and tested against its CPU twin
and on an emulator of the GPU's execution model, but it has not been run on a device, and the Part
prints no GPU timing. What the chapters teach is how such code is specified, tested and reviewed;
measure the speed on your own device, with the scripts under `measurements/part12/`.

- **Chapter 46** makes the projector parallel on the CPU, with the standard library's threads and
  with OpenMP, and asks how much faster it can get: Amdahl's and Gustafson's laws, the roofline
  model, and the question a regulated tool must answer first, whether the same input gives the same
  bits on any number of threads.
- **Chapter 47** teaches GPU programming from zero with CUDA: what the hardware is, the programming
  model, memory, streams, and how to test a kernel when the machine that runs the tests has no GPU.
- **Chapter 48** moves the reconstruction to the GPU: a ray-driven forward projector and a
  voxel-driven backprojector that is its exact adjoint, OSEM with the image kept on the device, and
  the optional projector `recon_cuda`, behind the interface of `recon_cpp`.
- **Chapter 49** introduces deep learning from zero, in numpy: a network that denoises a low-count
  image, how it is judged, how it can hide or invent a lesion, and why it stays a research tool
  outside MiniDAQ's product.
