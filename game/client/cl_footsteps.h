// Footstep, jump and landing sounds by the surface under the character (docs/design/client.md
// 4.4): the `footsteps`, `footstep_pitch`, `footstep_volume` and `land_sound` keys of
// content/defs/surfaces.gdf, by surface id (1-based file order, as game/shared/surfaces.h
// numbers them; the Footstep and Land events carry the id). A Jump event carries none: the
// character's last footstep or landing surface is used (the push-off is a step on the floor she
// stood on). Walking is silent (the Footstep event's audible flag); jumps and landings of
// nearby characters add a quiet cloth rustle (player/cloth1..3).
//
// Load-time parse (allocates through the GDF parser); the lookups allocate nothing.
#pragma once

#include <string_view>

#include "engine/core/fixed_string.h"
#include "engine/core/result.h"
#include "engine/core/types.h"

namespace game {

using grim::f32;
using grim::u32;
using grim::u8;

struct ClientFrame;
struct GameEvent;

inline constexpr u32 kMaxSurfaceSoundTypes = 32;  // as kMaxSurfaceTypes (game/shared/surfaces.h)
inline constexpr u32 kMaxFootstepVariants = 8;

struct SurfaceSound {
    grim::FixedString<32> name;  // "stone"
    grim::FixedString<64> footsteps[kMaxFootstepVariants];
    u32 footstep_count = 0;
    f32 pitch = 1.0f;
    f32 volume = 1.0f;
    grim::FixedString<64> land;  // "" none
};

class SurfaceSounds {
public:
    // Parses surfaces.gdf (`surface <name> { ... }` in file order). Fails only when the text
    // does not parse; a surface with more variants than kMaxFootstepVariants keeps the first.
    grim::Status parse(std::string_view text, const char* source_name);
    // Stone only (no content): the steps the client played before surfaces.
    void load_builtin();
    u32 count() const { return count_; }
    // The surface of 1-based `id`; the first surface (stone) for 0 or an unknown id; nullptr
    // when the table is empty.
    const SurfaceSound* get(u8 id) const;

private:
    SurfaceSound surfaces_[kMaxSurfaceSoundTypes];
    u32 count_ = 0;
};

// One sound to play.
struct StepSound {
    std::string_view name;  // "" = nothing
    f32 volume = 1.0f;
    f32 pitch = 1.0f;
};
// The footstep of `surface` (variant `pick` modulo the surface's count).
StepSound surface_footstep(const SurfaceSounds& table, u8 surface, u32 pick);
// The landing of `surface`: its land_sound, and for a hard landing (`hard`) player/land_hard as
// well (returned in `extra`, "" otherwise).
StepSound surface_landing(const SurfaceSounds& table, u8 surface, bool hard, StepSound* extra);
// The cloth rustle of a jump or landing (variant `pick` modulo three).
std::string_view cloth_sound(u32 pick);

// Plays the Footstep, Jump and Land events of the frame (cl_view.cpp calls it for those).
void footsteps_event(const ClientFrame& frame, const GameEvent& e);
// Forgets the characters' last surfaces (map change).
void footsteps_reset();

}  // namespace game
