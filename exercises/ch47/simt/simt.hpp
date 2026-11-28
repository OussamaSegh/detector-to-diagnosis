// SPDX-License-Identifier: MIT
// Chapter 47: a GPU's programming model on the CPU. Given, not to change.
//
// simt::launch runs a kernel as CUDA does: a grid of blocks, each a team of threads with an index,
// a barrier (sync, CUDA's __syncthreads) and shared memory of its own. A block's threads are real
// std::threads, so they interleave as a GPU's warps may, and nothing orders two of them but the
// barrier. The blocks run one after another, which CUDA allows: it promises no order between
// blocks, and a kernel that needs one is wrong on the GPU too.
//
// It also checks what NVIDIA's compute-sanitizer checks, for the memory it gives the kernel:
// - memcheck: an index outside a Global or Shared array is recorded, and the access does nothing
//   (a load gives 0), so a defect is reported instead of crashing the tests;
// - racecheck: two threads of a block that touch one element of shared memory between the same
//   two barriers, one of them with a plain write, are a hazard (atomics against atomics are not);
// - synccheck: threads of one block that passed the barrier different numbers of times. A thread
//   that returns leaves the barrier, so a kernel that syncs in a divergent branch ends instead of
//   hanging, and is reported.
// And it counts what a GPU's profiler would show: loads, stores and atomics on each Global array.
//
// What it cannot show is speed: it runs a thousand threads on a few cores. Use it to get a
// kernel right and to count its memory traffic; time it on a GPU (Chapter 48).
#pragma once

#include <atomic>
#include <barrier>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <mutex>
#include <span>
#include <stdexcept>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

namespace simt {

// What one launch found. ok() is what a test asks first.
struct Report {
  std::vector<std::string> memory_errors;  // memcheck
  std::vector<std::string> races;          // racecheck
  std::vector<std::string> sync_errors;    // synccheck
  std::vector<std::string> exceptions;     // a kernel that threw
  std::size_t shared_atomics = 0;
  std::size_t threads = 0;  // launched: grid x block
  bool ok() const {
    return memory_errors.empty() && races.empty() && sync_errors.empty() && exceptions.empty();
  }
};

namespace detail {

// Reports grow under a lock, and stop at a few hundred lines: one defect repeats in every thread.
struct Log {
  std::mutex m;
  Report report;
  void add(std::vector<std::string>& to, std::string what) {
    std::scoped_lock lock(m);
    if (to.size() < 256) {
      to.push_back(std::move(what));
    }
  }
};

inline thread_local Log* tl_log = nullptr;
inline thread_local unsigned tl_block = 0;
inline thread_local unsigned tl_thread = 0;

inline std::string where() {
  return "block " + std::to_string(tl_block) + " thread " + std::to_string(tl_thread);
}

}  // namespace detail

// [snippet:global]
// An array in the GPU's global memory: every thread of every block sees it. Accesses are counted;
// an index out of range is recorded and ignored. Values are read and written as relaxed atomics,
// so that a race between threads is a wrong result, as on the GPU, and not undefined behavior.
template <typename T>
class Global {
 public:
  explicit Global(std::span<T> data, std::string name = "global")
      : data_(data), name_(std::move(name)), counts_(std::make_shared<Counts>()) {}

  std::size_t size() const { return data_.size(); }
  std::remove_const_t<T> load(std::size_t i) const {
    ++counts_->loads;
    if (!inside(i, "load")) {
      return {};
    }
    if constexpr (std::is_const_v<T>) {
      return data_[i];
    } else {
      return std::atomic_ref<T>(data_[i]).load(std::memory_order_relaxed);
    }
  }
  void store(std::size_t i, T value) const
    requires(!std::is_const_v<T>)
  {
    ++counts_->stores;
    if (inside(i, "store")) {
      std::atomic_ref<T>(data_[i]).store(value, std::memory_order_relaxed);
    }
  }
  // CUDA's atomicAdd: the read, the addition and the write are one indivisible step.
  void atomic_add(std::size_t i, T value) const
    requires(!std::is_const_v<T>)
  {
    ++counts_->atomics;
    if (inside(i, "atomic_add")) {
      std::atomic_ref<T>(data_[i]).fetch_add(value, std::memory_order_relaxed);
    }
  }

  std::size_t loads() const { return counts_->loads; }
  std::size_t stores() const { return counts_->stores; }
  std::size_t atomics() const { return counts_->atomics; }
  // [/snippet:global]

 private:
  struct Counts {
    std::atomic<std::size_t> loads{0}, stores{0}, atomics{0};
  };
  bool inside(std::size_t i, const char* what) const {
    if (i < data_.size()) {
      return true;
    }
    if (detail::tl_log != nullptr) {
      detail::tl_log->add(detail::tl_log->report.memory_errors,
                          std::string(what) + " of " + name_ + "[" + std::to_string(i) +
                              "], size " + std::to_string(data_.size()) + ", by " +
                              detail::where());
    }
    return false;
  }
  std::span<T> data_;
  std::string name_;
  std::shared_ptr<Counts> counts_;  // shared by the copies a kernel's lambda captures
};

namespace detail {

// One block's shared memory and its racecheck. Every access takes the block's lock: the emulator
// serializes the accesses, not the threads' steps between them, so a read and a write of another
// thread can still interleave as on the GPU.
struct BlockState {
  struct Element {
    unsigned epoch = 0;
    int first = -1;     // the first thread that touched the element in this epoch
    bool many = false;  // touched by more than one thread in this epoch
    int writer = -1;    // a thread that wrote it with a plain store in this epoch
  };
  struct Array {
    std::vector<std::uint64_t> words;  // the storage, 8-byte aligned whatever T is
    std::vector<Element> track;
    std::size_t count = 0;
  };
  std::mutex m;
  std::vector<std::unique_ptr<Array>> arrays;
  Log* log = nullptr;
  unsigned block = 0;

  enum class Kind { read, write, atomic };
  // Records the access; returns false when the index is outside the array.
  bool access(Array& a, std::size_t i, unsigned thread, unsigned epoch, Kind kind) {
    if (i >= a.count) {
      log->add(log->report.memory_errors, "shared access [" + std::to_string(i) + "], size " +
                                              std::to_string(a.count) + ", by " + where());
      return false;
    }
    Element& e = a.track[i];
    if (e.epoch != epoch || e.first < 0) {
      e = Element{epoch, -1, false, -1};
    }
    const int t = static_cast<int>(thread);
    const bool others = e.many || (e.first >= 0 && e.first != t);
    const bool hazard = (kind == Kind::write && others) || (e.writer >= 0 && e.writer != t);
    if (hazard) {
      log->add(log->report.races,
               "shared [" + std::to_string(i) + "]: " + (kind == Kind::write ? "write" : "access") +
                   " by thread " + std::to_string(thread) + " after another thread, block " +
                   std::to_string(block) + ", between barriers " + std::to_string(epoch) + " and " +
                   std::to_string(epoch + 1));
    }
    if (e.first < 0) {
      e.first = t;
    } else if (e.first != t) {
      e.many = true;
    }
    if (kind == Kind::write) {
      e.writer = t;
    }
    return true;
  }
};

}  // namespace detail

// [snippet:shared]
// An array in one block's shared memory: every thread of the block sees the same one, other
// blocks have their own. It starts as zero bytes here; on a GPU it starts as garbage, so a kernel
// must write before it reads.
template <typename T>
class Shared {
 public:
  std::size_t size() const { return array_->count; }
  T load(std::size_t i) const {
    std::scoped_lock lock(state_->m);
    if (!state_->access(*array_, i, thread_, *epoch_, Kind::read)) {
      return T{};
    }
    return data()[i];
  }
  void store(std::size_t i, T value) const {
    std::scoped_lock lock(state_->m);
    if (state_->access(*array_, i, thread_, *epoch_, Kind::write)) {
      data()[i] = value;
    }
  }
  void atomic_add(std::size_t i, T value) const {
    std::scoped_lock lock(state_->m);
    ++state_->log->report.shared_atomics;
    if (state_->access(*array_, i, thread_, *epoch_, Kind::atomic)) {
      data()[i] += value;
    }
  }
  // [/snippet:shared]

 private:
  friend class Thread;
  using Kind = detail::BlockState::Kind;
  Shared(detail::BlockState* s, detail::BlockState::Array* a, unsigned t, const unsigned* e)
      : state_(s), array_(a), thread_(t), epoch_(e) {}
  T* data() const { return reinterpret_cast<T*>(array_->words.data()); }
  detail::BlockState* state_;
  detail::BlockState::Array* array_;
  unsigned thread_;
  const unsigned* epoch_;
};

// [snippet:thread]
// What a kernel sees of itself: CUDA's blockIdx.x, blockDim.x, threadIdx.x and gridDim.x, the
// barrier, and the block's shared arrays.
class Thread {
 public:
  unsigned block_idx() const { return block_; }
  unsigned block_dim() const { return block_dim_; }
  unsigned thread_idx() const { return thread_; }
  unsigned grid_dim() const { return grid_; }
  // The index of this thread in the grid, and the number of threads in it.
  std::size_t global_idx() const {
    return (static_cast<std::size_t>(block_) * block_dim_) + thread_;
  }
  std::size_t grid_size() const { return static_cast<std::size_t>(grid_) * block_dim_; }

  // __syncthreads(): no thread of the block goes on until every thread of it has arrived.
  void sync() {
    barrier_->arrive_and_wait();
    ++epoch_;
  }
  // The block's next shared array: the k-th call of every thread returns the same k-th array.
  template <typename T>
  Shared<T> shared(std::size_t count) {
    static_assert(std::is_trivially_copyable_v<T> && alignof(T) <= 8);
    std::scoped_lock lock(state_->m);
    if (next_ == state_->arrays.size()) {
      auto a = std::make_unique<detail::BlockState::Array>();
      a->words.assign(((count * sizeof(T)) + 7) / 8, 0);
      a->track.resize(count);
      a->count = count;
      state_->arrays.push_back(std::move(a));
    }
    return Shared<T>(state_, state_->arrays[next_++].get(), thread_, &epoch_);
  }
  // [/snippet:thread]

  Thread(unsigned block, unsigned block_dim, unsigned thread, unsigned grid,
         std::barrier<>* barrier, detail::BlockState* state)
      : block_(block),
        block_dim_(block_dim),
        thread_(thread),
        grid_(grid),
        barrier_(barrier),
        state_(state) {}
  unsigned epoch() const { return epoch_; }

 private:
  unsigned block_, block_dim_, thread_, grid_;
  std::barrier<>* barrier_;
  detail::BlockState* state_;
  unsigned epoch_ = 0;
  std::size_t next_ = 0;
};

inline constexpr unsigned kMaxBlock = 1024;  // CUDA's limit of threads per block

// [snippet:launch]
// kernel<<<grid, block>>>(...): runs kernel(Thread&) on grid blocks of block threads each, and
// returns what the checks found. Throws std::invalid_argument for an empty grid or a block of 0
// or more than 1024 threads, as the CUDA runtime refuses the launch.
template <typename Kernel>
Report launch(unsigned grid, unsigned block, Kernel kernel) {
  if (grid == 0 || block == 0 || block > kMaxBlock) {
    throw std::invalid_argument("simt::launch: grid " + std::to_string(grid) + " x block " +
                                std::to_string(block) + " is not a valid launch");
  }
  detail::Log log;
  log.report.threads = static_cast<std::size_t>(grid) * block;
  for (unsigned b = 0; b < grid; ++b) {
    detail::BlockState state;
    state.log = &log;
    state.block = b;
    std::barrier<> barrier(static_cast<std::ptrdiff_t>(block));
    std::vector<unsigned> syncs(block, 0);
    {
      std::vector<std::jthread> threads;
      threads.reserve(block);
      for (unsigned t = 0; t < block; ++t) {
        // threads: joined
        threads.emplace_back([&, t] {
          detail::tl_log = &log;
          detail::tl_block = b;
          detail::tl_thread = t;
          Thread self(b, block, t, grid, &barrier, &state);
          try {
            kernel(self);
          } catch (const std::exception& e) {
            log.add(log.report.exceptions, detail::where() + ": " + e.what());
          }
          syncs[t] = self.epoch();
          barrier.arrive_and_drop();  // a thread that ended no longer holds the others back
          detail::tl_log = nullptr;
        });
      }
    }
    for (unsigned t = 1; t < block; ++t) {
      if (syncs[t] != syncs[0]) {
        log.add(log.report.sync_errors, "block " + std::to_string(b) + ": thread 0 passed " +
                                            std::to_string(syncs[0]) + " barriers, thread " +
                                            std::to_string(t) + " " + std::to_string(syncs[t]));
        break;
      }
    }
  }
  return std::move(log.report);
}
// [/snippet:launch]

// The number of blocks of `block` threads that cover n elements: CUDA's (n + block - 1) / block.
inline unsigned blocks_for(std::size_t n, unsigned block) {
  return static_cast<unsigned>((n + block - 1) / block);
}

}  // namespace simt
