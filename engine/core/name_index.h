// Internal: fixed-capacity, case-insensitive name -> object index used by the
// cvar, command and alias registries. It is a plain aggregate of zeroed
// arrays, so namespace-scope instances are constant-initialised and usable
// from any static initialiser (registration of static Cvar/ConCommand
// objects). Open addressing with linear probing; removal uses backward-shift
// deletion, so no tombstones accumulate.
//
// T must provide `const char* name() const`.
#pragma once

#include <cstdint>
#include <string_view>

#include "engine/core/hash.h"
#include "engine/core/string_util.h"
#include "engine/core/types.h"

namespace grim::detail {

// Case-insensitive FNV-1a of a name.
constexpr u64 name_hash(std::string_view name) {
    u64 hash = kFnv1a64Offset;
    for (char c : name) {
        hash ^= static_cast<u8>(to_lower_ascii(c));
        hash *= kFnv1a64Prime;
    }
    return hash;
}

template <typename T, usize N>
struct NameIndex {
    static_assert((N & (N - 1)) == 0, "NameIndex capacity must be a power of two");
    static constexpr usize kMask = N - 1;

    T* slots[N];
    u64 hashes[N];
    usize count;

    T* find(std::string_view name, u64 hash) const {
        usize i = static_cast<usize>(hash) & kMask;
        for (usize probes = 0; probes < N; ++probes) {
            T* slot = slots[i];
            if (!slot) return nullptr;
            if (hashes[i] == hash && str_iequal(slot->name(), name)) return slot;
            i = (i + 1) & kMask;
        }
        return nullptr;
    }
    T* find(std::string_view name) const { return find(name, name_hash(name)); }

    // Returns false when full (one slot always stays free so probes end).
    bool insert(T* object, u64 hash) {
        if (count + 1 >= N) return false;
        usize i = static_cast<usize>(hash) & kMask;
        while (slots[i]) i = (i + 1) & kMask;
        slots[i] = object;
        hashes[i] = hash;
        ++count;
        return true;
    }

    bool remove(T* object, u64 hash) {
        usize i = static_cast<usize>(hash) & kMask;
        for (usize probes = 0;; ++probes) {
            if (probes >= N || !slots[i]) return false;
            if (slots[i] == object) break;
            i = (i + 1) & kMask;
        }
        slots[i] = nullptr;
        --count;
        // Backward-shift: pull later entries of the probe run into the hole
        // when the hole lies between their home slot and their position.
        usize j = i;
        for (;;) {
            j = (j + 1) & kMask;
            if (!slots[j]) break;
            const usize home = static_cast<usize>(hashes[j]) & kMask;
            const bool movable = (i <= j) ? (home <= i || home > j) : (home <= i && home > j);
            if (movable) {
                slots[i] = slots[j];
                hashes[i] = hashes[j];
                slots[j] = nullptr;
                i = j;
            }
        }
        return true;
    }
};

}  // namespace grim::detail
