// Config strings: the server's precache-style index tables (Quake 3 style;
// PROJECT_PLAN 8.2 "gamestate: config strings"; docs/design/game.md 4).
//
// One flat table of short strings with fixed index ranges. Entities and
// events refer to assets by index (EntityState::model_id, GameEvent::id for
// sounds/fx), never by name. The server registers every name it can use at
// map load (map entities, the loadout, GameSystem::on_map_load), in a fixed
// order, so the indices are identical on every run of the same map with the
// same systems. Clients receive the whole table in the gamestate and changed
// strings afterwards (modified_serial()).
//
//   ConfigStrings cs;
//   u16 door_snd = cs.sound_index("world/door_move");    // find or add (1-based within the range)
//   cs.get(kCsSounds + door_snd)                          // "world/door_move"
//
// Index 0 of each range is reserved for "none" (model_id 0 = no model).
// Brush models are registered as "*N". Nothing allocates.
#pragma once

#include <string_view>

#include "engine/core/fixed_string.h"
#include "game/shared/game_types.h"

namespace game {

inline constexpr u32 kConfigStringLength = 96;  // including the terminator

inline constexpr u32 kCsMaxModels = 256;
inline constexpr u32 kCsMaxSounds = 256;
inline constexpr u32 kCsMaxFx = 128;
inline constexpr u32 kCsMaxLightStyles = 64;
inline constexpr u32 kCsMaxItems = 64;
inline constexpr u32 kCsMaxBuyMenu = 6;

enum ConfigStringIndex : u32 {
    kCsVersion = 0,      // "spellstrike sim <kGameSimVersion>"
    kCsMapName = 1,      // map name ("ashford_gb")
    kCsMapChecksum = 2,  // .gbsp source checksum, 16 hex digits
    kCsMode = 3,         // rules module ("sandbox")
    kCsMapTitle = 4,     // worldspawn "message"
    kCsSky = 5,          // info_map_params skyname
    kCsFog = 6,          // "r g b start end" from info_map_params
    kCsPalette = 7,      // info_map_params palette
    kCsRoundTime = 8,    // info_map_params roundtime
    kCsModeState = 9,    // game mode HUD state (Sunder: sunder_hud_encode)
    kCsBuyMenu = 10,     // 10..15: the mode's buy menu, "<category> <item id + 1> ..." (buy_menu.h)
    kCsModels = kCsBuyMenu + kCsMaxBuyMenu,
    kCsSounds = kCsModels + kCsMaxModels,
    kCsFx = kCsSounds + kCsMaxSounds,
    kCsLightStyles = kCsFx + kCsMaxFx,  // pattern per style 0..63 ("" = lightstyles.gdf default)
    // "name\team\bot" per player slot ("" = empty slot); Sunder appends the scoreboard:
    // "\kills\deaths\assists\gold\mvps\alive".
    kCsPlayers = kCsLightStyles + kCsMaxLightStyles,
    kCsItems = kCsPlayers + kMaxPlayers,  // item name per ItemTable id + 1
    // Archetypes (sv_archetypes.h; "" while they are off): two characters per player slot, the
    // archetype ('0' none, '1' + ArchetypeTable id) and the signature charges ('0'..'9').
    kCsArchetypes = kCsItems + kCsMaxItems,
    kCsCount = kCsArchetypes + 1,
};

class ConfigStrings {
public:
    ConfigStrings() { clear(); }

    // Empties every string and resets the serials.
    void clear();

    // Sets string `index` (truncated to kConfigStringLength - 1). Returns false
    // for an out-of-range index or a truncated value. Changing a string bumps
    // serial() and records it in modified_serial(index).
    bool set(u32 index, std::string_view text);
    std::string_view get(u32 index) const;

    // Precache-style lookups: find `name` in the range or add it to the first
    // free slot. Return the 1-based index within the range (add kCsModels etc.
    // for the table index), or 0 for an empty name or a full range (logged).
    u16 model_index(std::string_view name) { return find_or_add(kCsModels, kCsMaxModels, name); }
    u16 sound_index(std::string_view name) { return find_or_add(kCsSounds, kCsMaxSounds, name); }
    u16 fx_index(std::string_view name) { return find_or_add(kCsFx, kCsMaxFx, name); }
    // Lookups without adding (0 when missing).
    u16 find_model(std::string_view name) const { return find(kCsModels, kCsMaxModels, name); }
    u16 find_sound(std::string_view name) const { return find(kCsSounds, kCsMaxSounds, name); }
    u16 find_fx(std::string_view name) const { return find(kCsFx, kCsMaxFx, name); }
    std::string_view model_name(u32 id) const {
        return id && id < kCsMaxModels ? get(kCsModels + id) : std::string_view();
    }
    std::string_view sound_name(u32 id) const {
        return id && id < kCsMaxSounds ? get(kCsSounds + id) : std::string_view();
    }
    std::string_view fx_name(u32 id) const { return id && id < kCsMaxFx ? get(kCsFx + id) : std::string_view(); }

    // Global change counter (0 after clear) and the serial of the last change
    // of each string (0 = never set since clear).
    u32 serial() const { return serial_; }
    u32 modified_serial(u32 index) const { return index < kCsCount ? modified_[index] : 0; }

    // xxHash64 over every string (index + text): a version id of the table.
    u64 hash() const;

private:
    u16 find(u32 base, u32 count, std::string_view name) const;
    u16 find_or_add(u32 base, u32 count, std::string_view name);

    grim::FixedString<kConfigStringLength> strings_[kCsCount];
    u32 modified_[kCsCount];
    u32 serial_ = 0;
};

}  // namespace game
