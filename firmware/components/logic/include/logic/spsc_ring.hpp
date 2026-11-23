#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace logic {

// Fixed-size single-producer/single-consumer ring. push() is meant for an ISR:
// it never blocks, and when the ring is full it drops the new entry and counts
// it. push() is force-inlined and uses only plain atomic loads and stores (no
// read-modify-write), so an IRAM ISR that calls it stays entirely in IRAM.
// Exactly one context may push and exactly one may pop.
template <typename T, size_t N>
class SpscRing {
  static_assert(N >= 2 && (N & (N - 1)) == 0, "N must be a power of two");

 public:
  [[gnu::always_inline]] inline bool push(const T& v) {
    const uint32_t head = head_.load(std::memory_order_relaxed);
    const uint32_t tail = tail_.load(std::memory_order_acquire);
    if (head - tail >= N) {
      // Only the producer writes this counter, so load + store is enough.
      overflows_.store(overflows_.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
      return false;
    }
    buf_[head & kMask] = v;
    head_.store(head + 1, std::memory_order_release);
    return true;
  }

  bool pop(T& out) {
    const uint32_t tail = tail_.load(std::memory_order_relaxed);
    const uint32_t head = head_.load(std::memory_order_acquire);
    if (head == tail) return false;
    out = buf_[tail & kMask];
    tail_.store(tail + 1, std::memory_order_release);
    return true;
  }

  size_t size() const {
    return head_.load(std::memory_order_acquire) - tail_.load(std::memory_order_acquire);
  }
  uint32_t overflows() const { return overflows_.load(std::memory_order_relaxed); }

 private:
  static constexpr uint32_t kMask = static_cast<uint32_t>(N - 1);
  T buf_[N] = {};
  std::atomic<uint32_t> head_{0};  // written by the producer only
  std::atomic<uint32_t> tail_{0};  // written by the consumer only
  std::atomic<uint32_t> overflows_{0};
};

}  // namespace logic
