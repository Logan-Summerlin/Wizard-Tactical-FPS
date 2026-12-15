// EntityList: parsed Quake-style entity text (the .gbsp Entities lump).
//
//   {
//   "classname" "info_player_warden"
//   "origin" "128 -64 40"
//   "angle" "90"
//   }
//
// parse() copies the text into one arena block (tagged, default MemTag::Map)
// and keeps string views into it, so lookups never allocate. Keys are matched
// case-sensitively (Quake convention). When a key repeats inside an entity
// the LAST value wins.
//
//   grim::EntityList ents;
//   GRIM_TRY(ents.parse(map.entities_text()));
//   ents.for_each_class("info_player_warden", [&](u32 i) { spawn(ents.value_vec3(i, "origin")); });
#pragma once

#include <string_view>
#include <type_traits>

#include "engine/core/math.h"
#include "engine/core/memory.h"
#include "engine/core/result.h"
#include "engine/core/types.h"

namespace grim {

class EntityList {
public:
    static constexpr u32 kMaxEntities = 16384;
    static constexpr u32 kMaxPairsPerEntity = 1024;
    static constexpr usize kMaxKeyLength = 255;
    static constexpr usize kMaxValueLength = 4095;

    EntityList() = default;
    EntityList(const EntityList&) = delete;
    EntityList& operator=(const EntityList&) = delete;
    EntityList(EntityList&& other) noexcept;
    EntityList& operator=(EntityList&& other) noexcept;
    ~EntityList() = default;

    // Parses `text`. On error the list is empty and the message names the
    // line ("entities:12: expected '{'").
    Status parse(std::string_view text, MemTag tag = MemTag::Map);
    void clear();

    u32 count() const { return entity_count_; }
    bool empty() const { return entity_count_ == 0; }

    // Key/value pairs of entity i, in file order.
    u32 pair_count(u32 entity) const;
    std::string_view key(u32 entity, u32 pair) const;
    std::string_view value_at(u32 entity, u32 pair) const;

    std::string_view classname(u32 entity) const { return value(entity, "classname"); }
    // Value of `key`, empty if missing (or entity out of range).
    std::string_view value(u32 entity, std::string_view key) const;
    bool has(u32 entity, std::string_view key) const;

    // Typed accessors: `fallback` when the key is missing or malformed.
    f32 value_f32(u32 entity, std::string_view key, f32 fallback = 0.0f) const;
    i32 value_i32(u32 entity, std::string_view key, i32 fallback = 0) const;
    // Three whitespace-separated numbers ("origin", "_color", "mangle").
    Vec3 value_vec3(u32 entity, std::string_view key, Vec3 fallback = Vec3()) const;
    bool try_value_vec3(u32 entity, std::string_view key, Vec3* out) const;
    // "angles" "pitch yaw roll" if present, else "angle" "yaw" as {0, yaw, 0}.
    // The Quake "angle" specials (-1 = up, -2 = down) are returned unchanged
    // as the yaw; callers that need them (movers) interpret them.
    Angles value_angles(u32 entity, Angles fallback = Angles()) const;
    Vec3 origin(u32 entity) const { return value_vec3(entity, "origin"); }

    // Index of the first entity with this classname, or -1.
    i32 find_first(std::string_view classname) const;
    // Calls fn(u32 index) for every entity of this class, in file order.
    template <typename Fn>
    void for_each_class(std::string_view classname, Fn&& fn) const {
        for (u32 i = 0; i < entity_count_; ++i) {
            if (this->classname(i) == classname) fn(i);
        }
    }
    // Brush model index from "model" "*N"; -1 when the key is missing or not
    // of that form ("*0" is the world and also returns 0).
    i32 model_index(u32 entity) const;

private:
    struct Pair {
        std::string_view key;
        std::string_view value;
    };
    struct Range {
        u32 first_pair;
        u32 pair_count;
    };
    Status parse_pass(std::string_view text, bool store, u32* entity_count, u32* pair_count);
    void move_from(EntityList& other);

    Arena arena_;
    Range* entities_ = nullptr;
    Pair* pairs_ = nullptr;
    u32 entity_count_ = 0;
    u32 pair_count_ = 0;
};

}  // namespace grim
