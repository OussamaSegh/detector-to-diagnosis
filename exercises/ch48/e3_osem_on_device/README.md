# Exercise 48.3 (M): OSEM with the image on the device

**Goal.** Port OSEM so that the measured sinogram is copied to the device once, the image is
made there, stays there for every iteration, and is copied back once, and count what that saves.

**Time.** 60 minutes.

**What to write** (`osem.py`): `osem(device, sino, n_pixels, subsets, iterations)` with
`tests/device.py`'s `Device`, whose arrays the host cannot read: upload the sinogram once, make
the image and a sinogram of ones on the device (`Device.full`), compute each subset's
sensitivity and every update on the device (`forward`, `back`, `rows`, `ratio`, `update`), and
download the image at the end.

**Starter.** `starter/osem.py` projects on the device and does the rest on the host, so every
subset copies the image in and the projections out.

**Acceptance** (`tests/test_osem.py`): the image is the host's OSEM to 10^-12; the bytes copied to
the device are the sinogram's and the bytes copied back the image's; they do not grow with the
number of iterations.

**Then, by hand** (`NOTES.md`): how many bytes does the starter copy for MiniDAQ's sinogram (192
views of 227 bins, single precision) and image (128 x 128), 4 iterations of 8 subsets? What
remains on the host in the product (`recon::GpuProjector`), and what would it take to move it?
