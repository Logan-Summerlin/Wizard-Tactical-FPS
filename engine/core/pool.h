// Pool<T>: fixed-capacity object pool (capacity chosen at init, one tracked
// allocation). Objects never move, so raw pointers stay valid until freed.
// alloc() returns nullptr when the pool is full: hard caps such as particles
// (4,096) or decals (256) are enforced by the caller deciding what to drop.
#pragma once

#include <bit>
#include <new>
#include <type_traits>
#include <utility>

#include "engine/core/memory.h"
#include "engine/core/types.h"

namespace grim {

template <typename T>
class Pool {
public:
    static constexpr u32 kInvalidIndex = 0xFFFFFFFFu;

    Pool() = default;
    ~Pool() { shutdown(); }
    Pool(const Pool&) = delete;
    Pool& operator=(const Pool&) = delete;

    // Reserves storage for `capacity` objects. Returns false on failure.
    bool init(u32 capacity, MemTag tag = MemTag::Core) {
        shutdown();
        if (capacity == 0) return false;
        const usize slots_bytes = align_up(sizeof(T) * capacity, 16);
        const usize next_bytes = align_up(sizeof(u32) * capacity, 16);
        const usize word_count = (capacity + 63) / 64;
        block_ = static_cast<u8*>(mem_alloc(slots_bytes + next_bytes + word_count * sizeof(u64),
                                            alignof(T) > kMemMinAlign ? alignof(T) : kMemMinAlign, tag));
        if (!block_) return false;
        slots_ = reinterpret_cast<T*>(block_);
        next_free_ = reinterpret_cast<u32*>(block_ + slots_bytes);
        live_ = reinterpret_cast<u64*>(block_ + slots_bytes + next_bytes);
        capacity_ = capacity;
        for (usize i = 0; i < word_count; ++i) live_[i] = 0;
        reset_free_list();
        return true;
    }

    // Destroys live objects and frees the storage.
    void shutdown() {
        if (!block_) return;
        clear();
        mem_free(block_);
        block_ = nullptr;
        slots_ = nullptr;
        next_free_ = nullptr;
        live_ = nullptr;
        capacity_ = 0;
    }

    // Constructs a T from args in a free slot; nullptr when full.
    template <typename... Args>
    T* alloc(Args&&... args) {
        if (free_head_ == kInvalidIndex) return nullptr;
        const u32 index = free_head_;
        free_head_ = next_free_[index];
        set_live(index, true);
        ++live_count_;
        return new (slots_ + index) T(std::forward<Args>(args)...);
    }

    void free(T* object) {
        if (!object) return;
        const u32 index = index_of(object);
        GRIM_ASSERTF(index != kInvalidIndex && is_live(index), "Pool::free of a pointer not owned by the pool");
        if (index == kInvalidIndex || !is_live(index)) return;
        object->~T();
        set_live(index, false);
        next_free_[index] = free_head_;
        free_head_ = index;
        --live_count_;
    }

    // Slot index of an object from this pool, or kInvalidIndex.
    u32 index_of(const T* object) const {
        if (!slots_ || object < slots_ || object >= slots_ + capacity_) return kInvalidIndex;
        return static_cast<u32>(object - slots_);
    }

    // Live object at `index`, or nullptr.
    T* at(u32 index) { return (index < capacity_ && is_live(index)) ? slots_ + index : nullptr; }
    const T* at(u32 index) const { return (index < capacity_ && is_live(index)) ? slots_ + index : nullptr; }

    bool is_live(u32 index) const { return index < capacity_ && (live_[index >> 6] >> (index & 63)) & 1u; }

    // Calls fn(T&) for every live object in slot order. fn may free the
    // object it is given.
    template <typename F>
    void for_each(F&& fn) {
        for (u32 w = 0; w < (capacity_ + 63) / 64; ++w) {
            u64 bits = live_[w];
            while (bits) {
                const u32 bit = static_cast<u32>(std::countr_zero(bits));
                bits &= bits - 1;
                fn(slots_[w * 64 + bit]);
            }
        }
    }

    // Destroys every live object.
    void clear() {
        if (!block_) return;
        if constexpr (!std::is_trivially_destructible_v<T>) {
            for_each([](T& object) { object.~T(); });
        }
        for (u32 w = 0; w < (capacity_ + 63) / 64; ++w) live_[w] = 0;
        live_count_ = 0;
        reset_free_list();
    }

    u32 capacity() const { return capacity_; }
    u32 live_count() const { return live_count_; }
    bool full() const { return free_head_ == kInvalidIndex; }
    bool empty() const { return live_count_ == 0; }

private:
    void set_live(u32 index, bool live) {
        const u64 bit = u64{1} << (index & 63);
        if (live) {
            live_[index >> 6] |= bit;
        } else {
            live_[index >> 6] &= ~bit;
        }
    }

    void reset_free_list() {
        // Hand out low indices first.
        for (u32 i = 0; i < capacity_; ++i) next_free_[i] = (i + 1 < capacity_) ? i + 1 : kInvalidIndex;
        free_head_ = capacity_ ? 0 : kInvalidIndex;
    }

    u8* block_ = nullptr;
    T* slots_ = nullptr;
    u32* next_free_ = nullptr;
    u64* live_ = nullptr;
    u32 capacity_ = 0;
    u32 live_count_ = 0;
    u32 free_head_ = kInvalidIndex;
};

}  // namespace grim
