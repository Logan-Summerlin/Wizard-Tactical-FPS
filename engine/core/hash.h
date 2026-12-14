// Hashing.
//
//   hash_bytes / hash_string  xxHash64 (seed 0 by default). Stable across
//                             platforms: used for pack TOCs and checksums.
//   hash_path                 xxHash64 of the normalised path (see
//                             normalize_path); equals hash_bytes(normalised).
//   fnv1a64                   constexpr FNV-1a for compile-time ids (StringId).
//   hash_mix64 / hash_combine integer finalisers for hash tables.
//   Hash<T>                   functor used by HashMap (integers, enums,
//                             pointers; StringId specialises it).
//   Hasher64                  streaming xxHash64.
#pragma once

#include <string_view>
#include <type_traits>

#include "engine/core/types.h"

namespace grim {

u64 hash_bytes(const void* data, usize size, u64 seed = 0);
u64 hash_string(std::string_view text, u64 seed = 0);

// Normalises `path` (see normalize_path) and hashes the result. Returns 0 for
// paths that normalize_path rejects or that exceed 1023 characters.
u64 hash_path(std::string_view path);

// Canonical virtual-filesystem path form:
//   * ASCII lower-case, '\' converted to '/';
//   * leading "./" and '/' removed, "//" collapsed, "/./" segments removed,
//     trailing '/' removed;
//   * rejected (returns false): ".." segments, ':' (drive letters/URLs),
//     control characters, empty results, or output longer than cap-1.
// `out` is always NUL-terminated when cap > 0.
bool normalize_path(std::string_view in, char* out, usize cap);

constexpr u64 kFnv1a64Offset = 0xcbf29ce484222325ull;
constexpr u64 kFnv1a64Prime = 0x100000001b3ull;

constexpr u64 fnv1a64(std::string_view text, u64 hash = kFnv1a64Offset) {
    for (char c : text) {
        hash ^= static_cast<u8>(c);
        hash *= kFnv1a64Prime;
    }
    return hash;
}

// 64-bit finaliser (good avalanche; bijective).
constexpr u64 hash_mix64(u64 x) {
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdull;
    x ^= x >> 33;
    x *= 0xc4ceb9fe1a85ec53ull;
    x ^= x >> 33;
    return x;
}

constexpr u64 hash_combine(u64 seed, u64 value) {
    return hash_mix64(seed ^ (value + 0x9e3779b97f4a7c15ull + (seed << 6) + (seed >> 2)));
}

// Hash functor for HashMap.
template <typename T, typename Enable = void>
struct Hash;

template <typename T>
struct Hash<T, std::enable_if_t<std::is_integral_v<T> || std::is_enum_v<T>>> {
    constexpr u64 operator()(T value) const { return hash_mix64(static_cast<u64>(value)); }
};

template <typename T>
struct Hash<T*> {
    u64 operator()(const T* value) const { return hash_mix64(reinterpret_cast<u64>(value)); }
};

// Streaming xxHash64 (state is kept opaque so xxhash.h stays private to core).
class Hasher64 {
public:
    explicit Hasher64(u64 seed = 0) { reset(seed); }
    void reset(u64 seed = 0);
    void update(const void* data, usize size);
    void update(std::string_view text) { update(text.data(), text.size()); }
    u64 digest() const;

private:
    alignas(16) unsigned char state_[128];
};

}  // namespace grim
