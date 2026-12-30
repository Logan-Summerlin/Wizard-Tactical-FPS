// Looping sounds and the ambient_sound entities of the bound map (see cl_ambient.h).
#include "game/client/cl_ambient.h"

#include "engine/bsp/entity_list.h"
#include "engine/core/log.h"

namespace game {

namespace {

constexpr f32 kRetrySeconds = 0.25f;  // a voice that was taken or refused is asked for again this often
constexpr f32 kStopBeyond = 1.05f;    // ... and given back this far out, so it does not flicker at the edge
constexpr u32 kFlagStartSilent = 1u;  // ambient_sound "Start silent"
constexpr u32 kFlagPlayOnce = 2u;     // ambient_sound "Play once": a Sound event of the server
constexpr f32 kSameOriginSq = 1.0f;   // an entity's origin is quantised on the network

struct AmbientState {
    AmbientLoop loops[kMaxAmbientLoops];
    LoopVoice voices[kMaxAmbientLoops];
    grim::SoundDefId defs[kMaxAmbientLoops];
    u32 count = 0;
};

AmbientState& state() {
    static AmbientState s;
    return s;
}

}  // namespace

void LoopVoice::update(grim::SoundDefId def, const grim::PlayParams& params, Vec3 listener, f32 dt) {
    if (!grim::audio_initialized() || !def.valid()) return;
    const f32 radius = params.radius >= 0.0f ? params.radius : grim::sound_def_get(def)->audible;
    const f32 reach = playing() ? radius * kStopBeyond : radius;
    const bool local = !params.positional || radius <= 0.0f;
    if (!local && grim::length_sq(params.position - listener) > reach * reach) {
        stop();
        return;
    }
    if (voice_.valid() && grim::sound_is_playing(voice_)) {
        if (params.positional) grim::sound_set_position(voice_, params.position);
        return;
    }
    voice_ = {};
    retry_ -= dt;
    if (retry_ > 0.0f) return;
    retry_ = kRetrySeconds;
    grim::PlayParams p = params;
    p.loop = true;
    voice_ = grim::sound_play(def, p);
}

void LoopVoice::stop() {
    if (voice_.valid()) grim::sound_stop(voice_);
    voice_ = {};
    retry_ = 0.0f;
}

u32 ambient_parse(std::string_view entities, AmbientLoop* out, u32 capacity) {
    grim::EntityList ents;
    if (!ents.parse(entities, grim::MemTag::Temp)) return 0;  // the world load has reported it
    u32 count = 0;
    u32 dropped = 0;
    for (u32 i = 0; i < ents.count(); ++i) {
        if (ents.classname(i) != "ambient_sound") continue;
        const u32 flags = static_cast<u32>(ents.value_i32(i, "spawnflags"));
        const bool named = !ents.value(i, "targetname").empty();
        if ((flags & kFlagPlayOnce) || ((flags & kFlagStartSilent) && !named)) continue;
        if (count == capacity) {
            ++dropped;
            continue;
        }
        AmbientLoop& a = out[count++];
        a = AmbientLoop{};
        a.origin = ents.origin(i);
        a.sound.assign(ents.value(i, "noise"));
        a.volume = grim::clamp(ents.value_f32(i, "volume", 1.0f), 0.0f, 1.0f);
        a.radius = grim::max(ents.value_f32(i, "radius", 512.0f), 1.0f);
        a.pitch = grim::clamp(ents.value_f32(i, "pitch", 100.0f) / 100.0f, grim::kAudioMinPitch, grim::kAudioMaxPitch);
        a.server_driven = named;
    }
    if (dropped > 0) grim::log_warn("client: %u ambient sound(s) over the limit of %u", dropped, capacity);
    return count;
}

grim::PlayParams ambient_params(const AmbientLoop& loop) {
    grim::PlayParams p = grim::PlayParams::at(loop.origin);
    p.volume = loop.volume;
    p.radius = loop.radius;
    p.pitch = loop.pitch;
    return p;
}

void ambient_load(std::string_view entities) {
    ambient_clear();
    AmbientState& s = state();
    s.count = ambient_parse(entities, s.loops, kMaxAmbientLoops);
    for (u32 i = 0; i < s.count; ++i) s.defs[i] = grim::sound_def_find(s.loops[i].sound.view());
}

void ambient_clear() {
    AmbientState& s = state();
    for (u32 i = 0; i < s.count; ++i) s.voices[i].stop();
    s.count = 0;
}

void ambient_update(Vec3 listener, f32 dt) {
    AmbientState& s = state();
    for (u32 i = 0; i < s.count; ++i) {
        if (!s.loops[i].server_driven) s.voices[i].update(s.defs[i], ambient_params(s.loops[i]), listener, dt);
    }
}

const AmbientLoop* ambient_at(Vec3 origin) {
    const AmbientState& s = state();
    for (u32 i = 0; i < s.count; ++i) {
        if (s.loops[i].server_driven && grim::length_sq(s.loops[i].origin - origin) < kSameOriginSq) return &s.loops[i];
    }
    return nullptr;
}

}  // namespace game
