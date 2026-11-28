# Exercise 46.2: notes

The starter fails two tests: its result changes with the thread count (the shares, and so the
order of the additions, change with it), and it loses every 1 added to 1e16. It passes the exact
values (every partial sum is exact in binary) and the empty input.

Design choices:

- The order of the additions belongs to the data, not to the threads: blocks of a fixed size,
  each summed left to right, and the block sums added in block order. Threads only decide who
  computes which block, which cannot change a bit.
- Neumaier's summation, inside the blocks and across them, keeps the low-order bits that each
  addition loses, so 1e16 + 1 + ... + 1 - 1e16 is 1000. It costs about four times the additions
  of a plain loop, which the measured memory bandwidth hides for large arrays.
- The block size is part of the result: change it and the bits change (once). Record it next to
  the requirement that asks for the same bits.
- An empty input has no block: the result is 0, without a thread.
