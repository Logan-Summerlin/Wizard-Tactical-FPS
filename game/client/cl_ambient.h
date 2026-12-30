// Looping sounds in the world: a voice that comes and goes with its radius, and the ambient_sound loops a mapper placed
// (content/defs/entities.gdf), which the client reads from the map. Only an ambient_sound with a targetname is sent by
// the server, because a trigger can switch it.
#pragma once

#include <string_view>

#include "engine/audio/audio.h"
#include "engine/core/fixed_string.h"

namespace game {

using grim::f32;
using grim::u32;
using grim::Vec3;

inline constexpr u32 kMaxAmbientLoops = 128;

// One loop. It takes a voice only while its source is in earshot, and takes a new one when a louder sound took its own.
class LoopVoice {
public:
    // Once per frame while the source sounds. `params` as for sound_play; position, volume and radius may change.
    void update(grim::SoundDefId def, const grim::PlayParams& params, Vec3 listener, f32 dt);
    void stop();
    bool playing() const { return voice_.valid(); }

private:
    grim::VoiceHandle voice_;
    f32 retry_ = 0.0f;  // seconds until a lost voice is asked for again
};

struct AmbientLoop {
    Vec3 origin;
    grim::FixedString<64> sound;
    f32 volume = 1.0f;
    f32 radius = 512.0f;
    f32 pitch = 1.0f;
    bool server_driven = false;  // it has a targetname: the server says when it sounds
};

// The looping ambient_sound entities of an entity lump that sound from the start or can be switched on.
u32 ambient_parse(std::string_view entities, AmbientLoop* out, u32 capacity);
grim::PlayParams ambient_params(const AmbientLoop& loop);

void ambient_load(std::string_view entities);
void ambient_clear();
// Plays the loops of the map that are the client's own.
void ambient_update(Vec3 listener, f32 dt);
// The mapper's settings of the server-driven loop at `origin`, nullptr when there is none.
const AmbientLoop* ambient_at(Vec3 origin);

}  // namespace game
