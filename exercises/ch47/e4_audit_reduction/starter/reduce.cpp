// SPDX-License-Identifier: MIT
// The agent's change (AGENT_CHANGE.md): a tree reduction in shared memory, with the last 32
// threads "unrolled, without barriers, since a warp runs in lockstep".
#include "reduce.hpp"

namespace ex {

simt::Report block_sums(simt::Global<const std::uint32_t> counts, simt::Global<std::uint64_t> sums,
                        unsigned threads) {
  const unsigned blocks = simt::blocks_for(counts.size(), threads);
  return simt::launch(blocks, threads, [=](simt::Thread& t) {
    const unsigned tid = t.thread_idx();
    auto s = t.shared<std::uint64_t>(t.block_dim());
    s.store(tid, counts.load(t.global_idx()));
    t.sync();
    for (unsigned k = t.block_dim() / 2; k > 32; k >>= 1) {
      if (tid < k) {
        s.store(tid, s.load(tid) + s.load(tid + k));
      }
      t.sync();
    }
    if (tid < 32) {
      // The last warp: its 32 threads execute each instruction together, so no barrier is needed.
      for (unsigned k = 32; k > 0; k >>= 1) {
        s.store(tid, s.load(tid) + s.load(tid + k));
      }
    }
    if (tid == 0) {
      sums.store(t.block_idx(), s.load(0));
    }
  });
}

}  // namespace ex
