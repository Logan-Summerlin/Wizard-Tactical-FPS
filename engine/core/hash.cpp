// Hashing (see hash.h). xxHash is linked privately into grim_core.
#include "engine/core/hash.h"

#include <cstring>
#include <new>

// XXH_STATIC_LINKING_ONLY exposes the state struct so it can live inline.
#define XXH_STATIC_LINKING_ONLY
#include "xxhash.h"

namespace grim {

static_assert(sizeof(XXH64_state_t) <= 128, "Hasher64 state buffer too small");
static_assert(alignof(XXH64_state_t) <= 16, "Hasher64 state alignment");

u64 hash_bytes(const void* data, usize size, u64 seed) { return XXH64(data, size, seed); }

u64 hash_string(std::string_view text, u64 seed) { return XXH64(text.data(), text.size(), seed); }

bool normalize_path(std::string_view in, char* out, usize cap) {
    if (!out || cap == 0) return false;
    out[0] = '\0';
    usize n = 0;
    usize i = 0;
    const usize size = in.size();
    while (i < size) {
        // Skip separators: leading ones, repeated ones ("//") and trailing ones.
        while (i < size && (in[i] == '/' || in[i] == '\\')) ++i;
        if (i >= size) break;
        // One segment.
        const usize start = i;
        while (i < size && in[i] != '/' && in[i] != '\\') ++i;
        const std::string_view segment = in.substr(start, i - start);
        if (segment == ".") continue;  // "./" anywhere: no-op segment
        if (segment == "..") {
            out[0] = '\0';
            return false;
        }
        const usize needed = segment.size() + (n > 0 ? 1 : 0);
        if (n + needed >= cap) {
            out[0] = '\0';
            return false;
        }
        if (n > 0) out[n++] = '/';
        for (char c : segment) {
            const unsigned char uc = static_cast<unsigned char>(c);
            if (uc < 0x20 || c == ':' || uc == 0x7F) {
                out[0] = '\0';
                return false;
            }
            out[n++] = (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
        }
    }
    out[n] = '\0';
    return n > 0;
}

u64 hash_path(std::string_view path) {
    char buffer[1024];
    if (!normalize_path(path, buffer, sizeof(buffer))) return 0;
    return XXH64(buffer, std::strlen(buffer), 0);
}

void Hasher64::reset(u64 seed) {
    XXH64_state_t* state = new (state_) XXH64_state_t;
    XXH64_reset(state, seed);
}

void Hasher64::update(const void* data, usize size) {
    XXH64_update(reinterpret_cast<XXH64_state_t*>(state_), data, size);
}

u64 Hasher64::digest() const { return XXH64_digest(reinterpret_cast<const XXH64_state_t*>(state_)); }

}  // namespace grim
