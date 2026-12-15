// StringId: 64-bit FNV-1a hash of a case-sensitive string, usable at compile
// time:
//
//   using namespace grim::literals;          // not needed inside namespace grim
//   constexpr grim::StringId kFireball = "fireball"_sid;
//   switch (id.value) { case "fireball"_sid.value: ... }
//
// Dev builds keep a name registry so ids can be printed: string_id() and
// string_id_register() record the text; string_id_name() looks it up
// ("<unregistered>" if unknown). Define GRIM_SHIPPING to compile the registry
// out. Registering two different strings with the same hash logs an error.
#pragma once

#include <string_view>

#include "engine/core/hash.h"
#include "engine/core/types.h"

#if !defined(GRIM_STRING_ID_NAMES)
#if defined(GRIM_SHIPPING)
#define GRIM_STRING_ID_NAMES 0
#else
#define GRIM_STRING_ID_NAMES 1
#endif
#endif

namespace grim {

struct StringId {
    u64 value = 0;

    constexpr bool is_valid() const { return value != 0; }
    constexpr explicit operator bool() const { return value != 0; }
    constexpr bool operator==(const StringId&) const = default;
    constexpr bool operator<(const StringId& other) const { return value < other.value; }
};

constexpr StringId make_string_id(std::string_view text) { return StringId{fnv1a64(text)}; }

// Runtime construction; also records the name in dev builds.
StringId string_id(std::string_view text);
void string_id_register(std::string_view text);
// Registered text for `id`, "" for the zero id, "<unregistered>" if unknown
// (always "<unregistered>" when the registry is compiled out).
const char* string_id_name(StringId id);

inline namespace literals {
constexpr StringId operator""_sid(const char* text, usize length) {
    return StringId{fnv1a64(std::string_view(text, length))};
}
}  // namespace literals

template <>
struct Hash<StringId> {
    constexpr u64 operator()(StringId id) const { return hash_mix64(id.value); }
};

}  // namespace grim
