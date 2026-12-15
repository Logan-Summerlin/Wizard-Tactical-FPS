// Handle and HandleMap<T>: stable slots addressed by (index, generation).
//
// A Handle names a slot plus the generation the slot had when the object was
// added; removing the object bumps the generation, so stale handles fail
// get()/valid() instead of aliasing a new object. Generation 0 is never used,
// so a zero-initialised Handle is invalid.
//
// Generations wrap within 21 bits (1 .. 2^21-1) so that any handle with an
// index below 2048 round-trips through the compact 32-bit packing used by
// EntityHandle (PROJECT_PLAN 5.7: index:11, generation:21).
//
// Free slots are reused in FIFO order, which delays reuse of a just-freed
// slot (helps catch stale handles in logs and demos).
#pragma once

#include <new>
#include <type_traits>
#include <utility>

#include "engine/core/memory.h"
#include "engine/core/types.h"

namespace grim {

struct Handle {
    u32 index = 0;
    u32 generation = 0;  // 0 = invalid

    constexpr bool is_valid() const { return generation != 0; }
    constexpr explicit operator bool() const { return generation != 0; }
    constexpr bool operator==(const Handle&) const = default;
    static constexpr Handle invalid() { return Handle{}; }
};

inline constexpr u32 kHandle32IndexBits = 11;
inline constexpr u32 kHandle32GenerationBits = 21;
inline constexpr u32 kHandle32MaxIndex = (1u << kHandle32IndexBits) - 1u;
inline constexpr u32 kHandleGenerationMask = (1u << kHandle32GenerationBits) - 1u;

// index in bits 0..10, generation in bits 11..31. Requires index < 2048.
constexpr u32 pack_handle32(Handle handle) {
    return (handle.index & kHandle32MaxIndex) | ((handle.generation & kHandleGenerationMask) << kHandle32IndexBits);
}
constexpr Handle unpack_handle32(u32 packed) {
    return Handle{packed & kHandle32MaxIndex, packed >> kHandle32IndexBits};
}

template <typename T>
class HandleMap {
public:
    HandleMap() = default;
    ~HandleMap() { shutdown(); }
    HandleMap(const HandleMap&) = delete;
    HandleMap& operator=(const HandleMap&) = delete;

    bool init(u32 capacity, MemTag tag = MemTag::Core) {
        shutdown();
        if (capacity == 0) return false;
        slots_ = static_cast<Slot*>(
            mem_alloc(sizeof(Slot) * capacity, alignof(Slot) > kMemMinAlign ? alignof(Slot) : kMemMinAlign, tag));
        if (!slots_) return false;
        capacity_ = capacity;
        for (u32 i = 0; i < capacity; ++i) {
            slots_[i].generation = 1;
            slots_[i].live = false;
            slots_[i].next_free = (i + 1 < capacity) ? i + 1 : kNone;
        }
        free_head_ = 0;
        free_tail_ = capacity - 1;
        return true;
    }

    void shutdown() {
        if (!slots_) return;
        clear();
        mem_free(slots_);
        slots_ = nullptr;
        capacity_ = 0;
        free_head_ = free_tail_ = kNone;
    }

    // Returns an invalid handle when full.
    Handle add(const T& value) { return emplace(value); }
    Handle add(T&& value) { return emplace(std::move(value)); }

    template <typename... Args>
    Handle emplace(Args&&... args) {
        if (free_head_ == kNone) return Handle{};
        const u32 index = free_head_;
        Slot& slot = slots_[index];
        free_head_ = slot.next_free;
        if (free_head_ == kNone) free_tail_ = kNone;
        new (slot.storage) T(std::forward<Args>(args)...);
        slot.live = true;
        ++size_;
        return Handle{index, slot.generation};
    }

    bool valid(Handle handle) const {
        return handle.index < capacity_ && slots_[handle.index].live &&
               slots_[handle.index].generation == handle.generation && handle.generation != 0;
    }

    T* get(Handle handle) { return valid(handle) ? object(handle.index) : nullptr; }
    const T* get(Handle handle) const { return valid(handle) ? object(handle.index) : nullptr; }

    // Removes the object; returns false for stale/invalid handles.
    bool remove(Handle handle) {
        if (!valid(handle)) return false;
        release_slot(handle.index);
        return true;
    }

    // Handle of the live object in slot `index`, or an invalid handle.
    Handle handle_at(u32 index) const {
        if (index >= capacity_ || !slots_[index].live) return Handle{};
        return Handle{index, slots_[index].generation};
    }

    // fn(Handle, T&) for every live object in slot order; fn may remove the
    // object it is given.
    template <typename F>
    void for_each(F&& fn) {
        for (u32 i = 0; i < capacity_; ++i) {
            if (slots_[i].live) fn(Handle{i, slots_[i].generation}, *object(i));
        }
    }

    void clear() {
        for (u32 i = 0; i < capacity_; ++i) {
            if (slots_[i].live) release_slot(i);
        }
    }

    u32 size() const { return size_; }
    u32 capacity() const { return capacity_; }
    bool full() const { return free_head_ == kNone; }
    bool empty() const { return size_ == 0; }

private:
    static constexpr u32 kNone = 0xFFFFFFFFu;

    struct Slot {
        alignas(T) unsigned char storage[sizeof(T)];
        u32 generation;
        u32 next_free;
        bool live;
    };

    T* object(u32 index) { return reinterpret_cast<T*>(slots_[index].storage); }
    const T* object(u32 index) const { return reinterpret_cast<const T*>(slots_[index].storage); }

    void release_slot(u32 index) {
        Slot& slot = slots_[index];
        object(index)->~T();
        slot.live = false;
        slot.generation = (slot.generation + 1) & kHandleGenerationMask;
        if (slot.generation == 0) slot.generation = 1;
        slot.next_free = kNone;
        if (free_tail_ == kNone) {
            free_head_ = free_tail_ = index;
        } else {
            slots_[free_tail_].next_free = index;
            free_tail_ = index;
        }
        --size_;
    }

    Slot* slots_ = nullptr;
    u32 capacity_ = 0;
    u32 size_ = 0;
    u32 free_head_ = kNone;
    u32 free_tail_ = kNone;
};

}  // namespace grim
