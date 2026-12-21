// Footstep, jump and landing sounds by surface (see cl_footsteps.h).
#include "game/client/cl_footsteps.h"

#include "engine/audio/audio.h"
#include "engine/core/gdf.h"
#include "engine/core/log.h"
#include "engine/fs/fs.h"
#include "game/client/cl_local.h"

namespace game {
namespace {

constexpr const char* kSurfacesFile = "defs/surfaces.gdf";
constexpr const char* kHardLanding = "player/land_hard";
constexpr const char* kCloth[] = {"player/cloth1", "player/cloth2", "player/cloth3"};
// A hard landing layers the surface's own landing under land_hard at this volume.
constexpr f32 kHardSurfaceVolume = 0.7f;

struct FootstepState {
    SurfaceSounds table;
    bool loaded = false;
    u8 last_surface[kMaxEntities] = {};  // per entity: the surface of its last step or landing
};

FootstepState& fs_state() {
    static FootstepState s;
    return s;
}

const SurfaceSounds& surface_table() {
    FootstepState& s = fs_state();
    if (s.loaded) return s.table;
    s.loaded = true;
    if (grim::fs_initialized() && grim::fs_exists(kSurfacesFile)) {
        grim::Result<grim::Blob> text = grim::fs_read_text(kSurfacesFile, grim::MemTag::Temp);
        if (text && s.table.parse(text->text(), kSurfacesFile).ok() && s.table.count() > 0) return s.table;
        grim::log_warn("client: %s: unreadable; footsteps sound like stone everywhere", kSurfacesFile);
    }
    s.table.load_builtin();
    return s.table;
}

// A small hash of the event, so variants do not repeat in step with the tick.
u32 pick_of(const GameEvent& e) { return e.tick * 2654435761u + e.entity.index() * 40503u; }

void play(const StepSound& sound, grim::Vec3 position, u32 entity) {
    if (sound.name.empty() || !grim::audio_initialized()) return;
    const grim::SoundDefId def = grim::sound_def_find(sound.name);
    if (!def.valid()) return;
    grim::PlayParams p = grim::PlayParams::at(position);
    p.volume = sound.volume;
    p.pitch = sound.pitch;
    p.entity = entity;
    grim::sound_play(def, p);
}

void play_cloth(const GameEvent& e) {
    StepSound cloth;
    cloth.name = cloth_sound(pick_of(e) >> 3);
    play(cloth, e.position, e.entity.index());
}

}  // namespace

grim::Status SurfaceSounds::parse(std::string_view text, const char* source_name) {
    count_ = 0;
    grim::GdfDocument doc(grim::MemTag::Temp);
    GRIM_TRY(grim::gdf_parse(text, source_name, doc));
    for (const grim::GdfNode& n : doc.root().children()) {
        if (n.key != "surface") continue;
        if (count_ == kMaxSurfaceSoundTypes) break;
        SurfaceSound& s = surfaces_[count_++];
        s = SurfaceSound{};
        s.name.assign(n.value(0));
        if (const grim::GdfNode* steps = n.find("footsteps")) {
            for (const std::string_view name : steps->list) {
                if (s.footstep_count == kMaxFootstepVariants) break;
                s.footsteps[s.footstep_count++].assign(name);
            }
        }
        s.pitch = n.get_f32("footstep_pitch", 1.0f);
        s.volume = n.get_f32("footstep_volume", 1.0f);
        s.land.assign(n.get_str("land_sound"));
    }
    return grim::Status::success();
}

void SurfaceSounds::load_builtin() {
    count_ = 1;
    SurfaceSound& s = surfaces_[0];
    s = SurfaceSound{};
    s.name.assign("stone");
    const char* steps[] = {"player/footstep_stone1", "player/footstep_stone2", "player/footstep_stone3",
                           "player/footstep_stone4"};
    for (const char* step : steps) s.footsteps[s.footstep_count++].assign(step);
    s.land.assign("player/land");
}

const SurfaceSound* SurfaceSounds::get(u8 id) const {
    if (count_ == 0) return nullptr;
    return id >= 1 && id <= count_ ? &surfaces_[id - 1] : &surfaces_[0];
}

StepSound surface_footstep(const SurfaceSounds& table, u8 surface, u32 pick) {
    StepSound out;
    const SurfaceSound* s = table.get(surface);
    if (!s || s->footstep_count == 0) return out;
    out.name = s->footsteps[pick % s->footstep_count].view();
    out.volume = s->volume;
    out.pitch = s->pitch;
    return out;
}

StepSound surface_landing(const SurfaceSounds& table, u8 surface, bool hard, StepSound* extra) {
    StepSound out;
    const SurfaceSound* s = table.get(surface);
    if (s) out.name = s->land.view();
    *extra = StepSound{};
    if (hard) {
        extra->name = kHardLanding;
        if (out.name == kHardLanding) out.name = {};  // metal: land_hard is its landing already
        out.volume = kHardSurfaceVolume;
    }
    return out;
}

std::string_view cloth_sound(u32 pick) { return kCloth[pick % (sizeof(kCloth) / sizeof(kCloth[0]))]; }

void footsteps_event(const ClientFrame& frame, const GameEvent& e) {
    GRIM_UNUSED(frame);
    FootstepState& st = fs_state();
    const SurfaceSounds& table = surface_table();
    const u32 ent = e.entity.index();
    const bool tracked = ent < kMaxEntities;
    switch (e.type) {
        case GameEventType::Footstep: {
            const u8 surface = static_cast<u8>(e.id);
            if (tracked) st.last_surface[ent] = surface;
            if (e.iparam) play(surface_footstep(table, surface, pick_of(e)), e.position, ent);  // walking is silent
            break;
        }
        case GameEventType::Jump:
            play(surface_footstep(table, tracked ? st.last_surface[ent] : u8{0}, pick_of(e)), e.position, ent);
            play_cloth(e);
            break;
        case GameEventType::Land: {
            const u8 surface = static_cast<u8>(e.id);
            if (tracked) st.last_surface[ent] = surface;
            StepSound extra;
            play(surface_landing(table, surface, e.iparam != 0, &extra), e.position, ent);
            play(extra, e.position, ent);
            play_cloth(e);
            break;
        }
        default: break;
    }
}

void footsteps_reset() {
    FootstepState& s = fs_state();
    for (u8& surface : s.last_surface) surface = 0;
}

}  // namespace game
