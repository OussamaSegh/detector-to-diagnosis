# Exercise 47.2: notes

- Without the barrier a thread reads a neighbor's value before the thread that loads it has
  stored it: racecheck reports a read after another thread's plain write between the same
  barriers, and the result is wrong for the outputs that read the late values.
- The starter reads x 9 times per output: 36,844 reads for 4,096 outputs, counting the zeros
  outside x as no read. The tile reads each input once and the halo twice: 4,344, the bound of 4,096 + 32 x 8 = 4,352 less the 8 halo values outside x
  (`measurements/part12/ch47/counts.txt`), 8.5 times fewer.
- On a GPU with a large L1 and L2 cache, the starter's repeated reads of one neighbor hit the
  cache, and the saving in time is smaller than the saving in reads. A tile saves most when the
  data reused is larger than the cache, or reused many times, as in a 2-D convolution.
- The order of the 9 additions is fixed in both, so the bits agree with the CPU.
