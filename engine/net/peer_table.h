// Internal: fixed-capacity table of connections addressed by PeerId.
//
// A PeerId packs the slot index (low 12 bits, stored + 1 so that 0 stays
// invalid) and a per-slot generation (high 20 bits, never 0). Lookups are O(1)
// and a stale id (a connection that was closed and its slot reused) never
// matches. Storage is reserved once in init(); add/remove never allocate.
#pragma once

#include <utility>

#include "engine/core/array.h"
#include "engine/net/net_types.h"

namespace grim::net_detail {

inline constexpr u32 kPeerIndexBits = 12;
inline constexpr u32 kPeerIndexMask = (1u << kPeerIndexBits) - 1u;
inline constexpr u32 kPeerGenerationMask = (1u << (32 - kPeerIndexBits)) - 1u;

template <typename T>
class PeerTable {
public:
    PeerTable() : slots_(MemTag::Network) {}

    // (Re)creates the table with `capacity` slots (1..kNetMaxPeers). Existing
    // entries are dropped; generations keep counting so old ids stay invalid.
    void init(u32 capacity) {
        if (capacity < 1) capacity = 1;
        if (capacity > kNetMaxPeers) capacity = kNetMaxPeers;
        if (slots_.size() < capacity) slots_.resize(capacity);
        for (Slot& s : slots_) {
            s.used = false;
            s.value = T{};
        }
        capacity_ = capacity;
        count_ = 0;
    }

    void clear() { init(capacity_ ? capacity_ : 1); }

    u32 capacity() const { return capacity_; }
    u32 count() const { return count_; }
    bool full() const { return count_ >= capacity_; }

    // Allocates a slot; returns kInvalidPeerId when full. *out (optional)
    // receives the value-initialised entry.
    PeerId add(T** out = nullptr) {
        for (u32 i = 0; i < capacity_; ++i) {
            Slot& s = slots_[i];
            if (s.used) continue;
            s.generation = (s.generation + 1u) & kPeerGenerationMask;
            if (s.generation == 0) s.generation = 1;
            s.used = true;
            s.value = T{};
            ++count_;
            if (out) *out = &s.value;
            return make_id(i, s.generation);
        }
        return kInvalidPeerId;
    }

    T* find(PeerId id) {
        Slot* s = slot(id);
        return s ? &s->value : nullptr;
    }
    const T* find(PeerId id) const {
        const Slot* s = const_cast<PeerTable*>(this)->slot(id);
        return s ? &s->value : nullptr;
    }

    bool remove(PeerId id) {
        Slot* s = slot(id);
        if (!s) return false;
        s->used = false;
        s->value = T{};
        --count_;
        return true;
    }

    // fn(PeerId, T&) for every live entry (entries may be removed inside fn).
    template <typename F>
    void for_each(F&& fn) {
        for (u32 i = 0; i < capacity_; ++i) {
            Slot& s = slots_[i];
            if (s.used) fn(make_id(i, s.generation), s.value);
        }
    }
    template <typename F>
    void for_each(F&& fn) const {
        for (u32 i = 0; i < capacity_; ++i) {
            const Slot& s = slots_[i];
            if (s.used) fn(make_id(i, s.generation), s.value);
        }
    }

    static PeerId make_id(u32 index, u32 generation) {
        return ((generation & kPeerGenerationMask) << kPeerIndexBits) | ((index + 1u) & kPeerIndexMask);
    }

private:
    struct Slot {
        T value{};
        u32 generation = 0;
        bool used = false;
    };

    Slot* slot(PeerId id) {
        const u32 index_plus_one = id & kPeerIndexMask;
        if (index_plus_one == 0 || index_plus_one > capacity_) return nullptr;
        Slot& s = slots_[index_plus_one - 1u];
        if (!s.used || s.generation != (id >> kPeerIndexBits)) return nullptr;
        return &s;
    }

    Array<Slot> slots_;
    u32 capacity_ = 0;
    u32 count_ = 0;
};

}  // namespace grim::net_detail
