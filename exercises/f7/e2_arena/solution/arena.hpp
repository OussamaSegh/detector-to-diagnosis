// Exercise F7.2, solution: an arena (a bump allocator) and the per-batch work that uses it.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <new>
#include <span>
#include <vector>

namespace ex {

// [snippet:arena]
// Hands out memory from one buffer by moving a pointer forward; frees everything at once with
// reset(). Allocation is an addition and a comparison; there is no per-allocation free.
class Arena {
 public:
  explicit Arena(std::span<std::byte> buffer) : buffer_{buffer} {}

  // Memory for n bytes aligned to align (a power of two), or nullptr when the buffer is full.
  [[nodiscard]] void* allocate(std::size_t n, std::size_t align) noexcept {
    const auto base = reinterpret_cast<std::uintptr_t>(buffer_.data());
    const std::uintptr_t at = (base + used_ + (align - 1)) & ~(std::uintptr_t{align} - 1);
    const std::size_t start = at - base;
    if (start > buffer_.size() || n > buffer_.size() - start) return nullptr;
    used_ = start + n;
    return buffer_.data() + start;
  }

  void reset() noexcept { used_ = 0; }
  [[nodiscard]] std::size_t used() const noexcept { return used_; }
  [[nodiscard]] std::size_t capacity() const noexcept { return buffer_.size(); }

 private:
  std::span<std::byte> buffer_;
  std::size_t used_ = 0;
};
// [/snippet:arena]

// [snippet:resource]
// The arena as a std::pmr resource, so that standard containers can use it. Full means
// std::bad_alloc: never a silent fall-back to the heap in the loop that must not allocate.
class ArenaResource final : public std::pmr::memory_resource {
 public:
  explicit ArenaResource(Arena& arena) : arena_{&arena} {}

 private:
  void* do_allocate(std::size_t n, std::size_t align) override {
    void* p = arena_->allocate(n, align);
    if (p == nullptr) throw std::bad_alloc{};
    return p;
  }
  void do_deallocate(void*, std::size_t, std::size_t) noexcept override {}  // reset() frees
  [[nodiscard]] bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override {
    return this == &other;
  }
  Arena* arena_;
};
// [/snippet:resource]

struct Single {
  std::int64_t t_ps = 0;
  std::uint16_t channel = 0;
};

struct Pair {
  std::uint32_t first = 0;  // indices into the batch
  std::uint32_t second = 0;
};

// [snippet:batch]
// Finds the pairs of neighbors within the window in one time-sorted batch and returns a checksum
// of them. The pairs live in the arena, which is reset for each batch, so after the first batch
// nothing here touches the heap.
class PairFinder {
 public:
  explicit PairFinder(std::size_t arena_bytes) : storage_(arena_bytes), arena_{storage_} {}

  std::uint64_t process(std::span<const Single> batch, std::int64_t window_ps) {
    arena_.reset();
    ArenaResource mr{arena_};
    std::pmr::vector<Pair> pairs{&mr};
    pairs.reserve(batch.size());  // one allocation, from the arena
    for (std::size_t i = 1; i < batch.size(); ++i) {
      if (batch[i].t_ps - batch[i - 1].t_ps <= window_ps)
        pairs.push_back({static_cast<std::uint32_t>(i - 1), static_cast<std::uint32_t>(i)});
    }
    std::uint64_t sum = 0;
    for (const auto& p : pairs) sum = sum * 31 + p.first * 7 + p.second;
    return sum;
  }

 private:
  std::vector<std::byte> storage_;  // allocated once, in the constructor
  Arena arena_;
};
// [/snippet:batch]

}  // namespace ex
