# Notes on the solution

**The heap.** One entry per stream that still has singles: its next time, the stream's index and
the position. Each single costs one `pop` and at most one `push`, each O(log k), so the merge is
O(n log k) against the starter's O(n k). For 4 streams the difference is small; for 64 detector
modules it is the difference between 6 and 64 comparisons a single.

**The tie rule.** The tuple compares the time, then the stream, then the position, so equal times
come out in stream order and the result does not depend on which node's packet arrived first. A
reconstruction that must be reproducible bit for bit needs exactly that.

**The property test.** A model that is obviously right (concatenate, stable sort) checked against
the fast code on many random inputs, with the seed in the failure message so a failure can be
replayed. The random inputs include empty streams and equal times on purpose: that is where the
starter is wrong.

**Alternatives.** A tournament (loser) tree does about half the comparisons of a binary heap for
large k; `std::ranges::merge` merges two streams and a balanced tree of two-way merges also gives
O(n log k), with more copying.
