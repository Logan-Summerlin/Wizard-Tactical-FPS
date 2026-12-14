// SpscQueue<T, Capacity>: bounded lock-free single-producer single-consumer
// FIFO used between the main thread (producer) and the audio thread
// (consumer). Never allocates, never blocks: push() returns false when full,
// pop() returns false when empty.
//
//   * Capacity must be a power of two. Indices are free-running u32 counters
//     (wrap-around safe because Capacity divides 2^32).
//   * The producer publishes an item with a release store of tail_; the
//     consumer acquires it. Each side caches the other side's index so the
//     common case touches only its own cache line.
//   * T must be trivially copyable (items are copied by assignment into a
//     fixed array).
//   * reset() is only valid while neither side is running (e.g. with the
//     audio device stopped).
#pragma once

#include <atomic>
#include <type_traits>

#include "engine/core/types.h"

namespace grim {

template <typename T, u32 Capacity>
class SpscQueue {
    static_assert(Capacity >= 2 && (Capacity & (Capacity - 1)) == 0, "Capacity must be a power of two");
    static_assert(std::is_trivially_copyable_v<T>, "SpscQueue items must be trivially copyable");

public:
    static constexpr u32 kCapacity = Capacity;

    SpscQueue() = default;
    SpscQueue(const SpscQueue&) = delete;
    SpscQueue& operator=(const SpscQueue&) = delete;
    ~SpscQueue() = default;

    // Producer side. False when the queue is full (the item is not queued).
    bool push(const T& item) {
        const u32 tail = tail_.load(std::memory_order_relaxed);
        if (tail - head_cache_ >= Capacity) {
            head_cache_ = head_.load(std::memory_order_acquire);
            if (tail - head_cache_ >= Capacity) return false;
        }
        items_[tail & (Capacity - 1)] = item;
        tail_.store(tail + 1, std::memory_order_release);
        return true;
    }

    // Consumer side. False when the queue is empty.
    bool pop(T* out) {
        const u32 head = head_.load(std::memory_order_relaxed);
        if (head == tail_cache_) {
            tail_cache_ = tail_.load(std::memory_order_acquire);
            if (head == tail_cache_) return false;
        }
        *out = items_[head & (Capacity - 1)];
        head_.store(head + 1, std::memory_order_release);
        return true;
    }

    // Approximate number of queued items (exact when called by either side
    // while the other side is idle).
    u32 size_approx() const {
        const u32 tail = tail_.load(std::memory_order_acquire);
        const u32 head = head_.load(std::memory_order_acquire);
        return tail - head;
    }
    // Free slots from the producer's point of view (may under-report).
    u32 free_approx() const { return Capacity - size_approx(); }

    // Drops every item. Only while neither side is active.
    void reset() {
        head_.store(0, std::memory_order_relaxed);
        tail_.store(0, std::memory_order_relaxed);
        head_cache_ = 0;
        tail_cache_ = 0;
    }

private:
    // Consumer-owned line.
    alignas(64) std::atomic<u32> head_{0};
    u32 tail_cache_ = 0;
    // Producer-owned line.
    alignas(64) std::atomic<u32> tail_{0};
    u32 head_cache_ = 0;
    alignas(64) T items_[Capacity];
};

}  // namespace grim
