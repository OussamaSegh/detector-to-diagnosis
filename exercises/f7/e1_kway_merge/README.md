# Exercise F7.1 (E): The k-way merge, with a heap and a property test

**Goal.** Each readout node delivers its singles sorted by time; the sorter needs one stream. The
starter compares the front of every stream for each single, which is O(n k), and it stops as soon
as any stream runs out. Rewrite `merge_streams` with a binary heap (`std::priority_queue`) that
holds one entry per stream, and keep equal times in stream order.

**Time.** 45 minutes.

**Acceptance tests** (`tests/test_kway_merge.cpp`): three streams merge in order; the merge goes
on after a stream ends; equal times keep the stream order, then the order within a stream; no
streams and empty streams give nothing; and 300 random inputs agree with a model (concatenate,
then `std::stable_sort`).

**Hint.** `std::priority_queue` puts the *largest* element on top; `std::greater<>` makes it a
min-heap. A `std::tuple` of time, stream and position compares in that order, which gives the
tie rule for free.
