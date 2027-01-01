// Presentation of the game client (see cl_local.h): camera, character models, brush movers, projectile and loop
// effects, the viewmodel, and the sounds, effects and HUD feedback of game events. Nothing here allocates after
// view_init.
#include <cmath>

#include "engine/anim/anim.h"
#include "engine/audio/audio.h"
#include "engine/core/cvar.h"
#include "engine/core/log.h"
#include "engine/core/profile.h"
#include "engine/core/string_util.h"
#include "engine/core/time.h"
#include "engine/fs/fs.h"
#include "engine/render/fx.h"
#include "engine/render/lights.h"
#include "engine/render/model.h"
#include "engine/render/render.h"
#include "engine/render/scene.h"
#include "engine/render/view.h"
#include "engine/render/world.h"
#include "game/client/cl_ambient.h"
#include "game/client/cl_character.h"
#include "game/client/cl_footsteps.h"
#include "game/client/cl_freecam.h"
#include "game/client/cl_input.h"
#include "game/client/cl_local.h"
#include "game/client/cl_map_fx.h"
#include "game/client/cl_roster.h"
#include "game/client/cl_team_colors.h"
#include "game/client/cl_viewed.h"
#include "game/client/cl_viewmodel_anim.h"
#include "game/client/cl_viewmodel_motion.h"
#include "game/client/cl_voice.h"
#include "game/client_net/cl_own_shots.h"
#include "game/server/minion_defs.h"
#include "game/server/sv_minions.h"
#include "game/shared/effect_events.h"
#include "game/shared/spell_cast.h"

namespace game {
namespace {

using grim::Angles;
using grim::Vec3;

grim::Cvar fov_desired("fov_desired", "90", grim::CVAR_ARCHIVE, "Horizontal field of view at 4:3 (Hor+)", 60.0f,
                       110.0f);
grim::Cvar r_drawviewmodel("r_drawviewmodel", "1", grim::CVAR_ARCHIVE, "Draws the first-person model", 0.0f, 1.0f);
grim::Cvar cl_righthand("cl_righthand", "1", grim::CVAR_ARCHIVE, "1 right-handed viewmodel, 0 left-handed", 0.0f, 1.0f);
grim::Cvar cl_bob("cl_bob", "0.6", grim::CVAR_ARCHIVE, "Viewmodel bob while running (0 = off)", 0.0f, 2.0f);
grim::Cvar cl_viewmodel_sway("cl_viewmodel_sway", "1", grim::CVAR_ARCHIVE,
                             "How far the held item trails a turn, leans into a strafe and dips on a landing (0 = off)",
                             0.0f, 2.0f);
grim::Cvar cl_drawothers("cl_drawothers", "1", grim::CVAR_CHEAT, "Draws other characters (developer)", 0.0f, 1.0f);

constexpr const char* kFallbackViewmodel = "viewmodels/v_hex_wand";
constexpr u32 kMaxViewmodels = 32;  // more than the items of items.gdf: every name is cached
constexpr u32 kMaxSummonedModels = 16;
constexpr u32 kNamedModels = 6;  // models the server names: the barriers (Arcane, Ice Wall, Bulwark), the minions
// Brush models whose visibility the client tracks (indices beyond are always shown).
constexpr u32 kMaxTrackedBrushModels = 4096;
constexpr u32 kMaxShownEntities = kOwnShotEntityBase + kMaxOwnShots;  // the server's and the own projectiles
// Units ahead of the focus at which the own first-person beam starts, and the scale of its width and jitter: seen along
// the view from the focus, a full-width beam would cover the screen; a thin one leaves the focus on screen and runs to
// the crosshair.
constexpr f32 kOwnBeamLead = 1.5f;
constexpr f32 kOwnBeamScale = 0.3f;
// Opacity of the viewed player's own stream, which the caster sees along its axis.
constexpr f32 kOwnStreamAlpha = 0.24f;
// A field's effect is authored for a field of this radius and drawn at the field's own (scale =
// radius / this), so one effect marks the edge of fields of several sizes (fx.gdf).
constexpr f32 kFieldFxRadius = 100.0f;
// An item wall's rise and fall effects are spawned at this many points along its length.
constexpr u32 kWallFxPoints = 4;

// What a running channel draws and plays: its effect along the view and its loop.
struct ChannelPresentation {
    grim::FxHandle fx;
    LoopVoice loop;
    u16 item = 0;  // the item (id + 1) whose channel it shows
};

struct EntityPresentation {
    u32 handle = 0;  // EntityState::handle seen last (a new handle = a new entity)
    u64 seen_frame = 0;
    // Projectiles.
    grim::FxHandle fx;
    u16 fx_seq = 0;  // the anim_seq its fx was spawned for (a proximity glyph changes it when armed)
    // Dropped seed / planted Rift / zoom glint effects (Sunder).
    grim::FxHandle mode_fx;
    u8 mode_fx_kind = 0;
    u32 next_pulse_tick = 0;
    // The loop the server says it sounds with.
    LoopVoice loop;
    u16 loop_sound = 0;
    // Characters: a running channel.
    ChannelPresentation channel;
    // Barriers: 0 not seen yet, 1 standing (or rising), 2 going down; the base seen last frame.
    u8 barrier_phase = 0;
    Vec3 barrier_base;
    // Brush movers: the transform applied last (only changes are pushed, so
    // a static brush entity never overrides model_offset).
    bool brush_applied = false;
    Vec3 brush_origin;
    f32 brush_yaw = 0.0f;
};

struct ViewmodelCache {
    grim::FixedString<64> name;
    grim::ModelHandle handle;
};

struct ViewState {
    EntityPresentation ents[kMaxShownEntities];
    // Brush models the client has hidden in the world renderer. Kept per model, not per entity presentation: a hidden
    // func_wall that leaves the PVS drops its presentation, and must still be shown again when it comes back.
    u64 brush_hidden[kMaxTrackedBrushModels / 64] = {};
    u64 frame = 0;
    // Character models (cl_roster.h): the roster of each team, the training dummy and the model drawn for one that is
    // missing. Loaded together when the first character is drawn.
    grim::ModelHandle roster[kTeamCount][kRosterPerTeam];
    grim::ModelHandle dummy_model;
    grim::ModelHandle plain_model;
    bool characters_loaded = false;
    // Models by config string model id (barriers, minions), looked up once.
    grim::ModelHandle named[kNamedModels];
    u16 named_id[kNamedModels] = {};
    grim::ModelHandle summoned[kMaxSummonedModels];  // see load_summoned_models
    u32 summoned_count = 0;
    grim::ModelHandle ghost;  // the Wizard's Barrier ghost (by its signature's model name)
    bool ghost_looked_up = false;
    ViewmodelCache viewmodels[kMaxViewmodels];
    u32 viewmodel_count = 0;
    // Viewmodel animation (cl_viewmodel_anim.h).
    grim::ModelHandle vm_model;
    u32 vm_entity = 0;        // whose item it is: ViewedCharacter::entity
    ViewmodelClips vm_clips;  // of vm_model
    ViewmodelAnim vm_anim;
    grim::Pose vm_pose;     // the pose drawn last: where a clip that interrupts another starts from
    grim::Pose vm_offset;   // that pose relative to the new clip's first frame (fades out)
    u32 vm_fades_seen = 0;  // ViewmodelAnim::fades when vm_offset was captured
    bool vm_pose_valid = false;
    bool inspect_was_down = false;
    ViewmodelMotion vm_motion;
    u32 projectile_fx_pending[kMaxShownEntities / 32 + 1] =
        {};  // projectile entities whose flight fx came from an event
    grim::FxId projectile_fx_id[kMaxShownEntities] = {};
    f32 frame_seconds = 0.0f;
    grim::AudioListener listener;     // of the frame drawn last
    f32 fog_cover = 0.0f;             // 0..1: how deep the camera is inside an unparted fog field this frame
    ChannelPresentation own_channel;  // the viewed player's channel (drawn from the viewmodel's focus)
    Vec3 vm_focus;                    // the viewmodel's focus_tip in the main view (vm_focus_valid)
    bool vm_focus_valid = false;
    bool initialized = false;
};

ViewState& vw() {
    static ViewState s;
    return s;
}

bool model_usable(grim::ModelHandle h) { return grim::model_data(h) && !grim::model_is_placeholder(h); }

// Loads every character model at once (the first character drawn pays for all of them, so a
// player who comes into view later costs no load).
void load_characters() {
    ViewState& s = vw();
    s.characters_loaded = true;
    s.plain_model = grim::model_get(kPlainCharacterModel);
    for (u32 t = 0; t < kTeamCount; ++t) {
        if (t == kTeamNone) continue;
        for (u32 i = 0; i < kRosterPerTeam; ++i) {
            s.roster[t][i] = grim::model_get(roster_model_at(static_cast<u8>(t), i));
        }
    }
}

// The model of a file name such as "models/props/barrier" (none when the file is missing).
grim::ModelHandle load_model_file(std::string_view name) {
    if (name.empty()) return {};
    char path[96];
    const std::string_view rel = grim::str_starts_with(name, "models/") ? name.substr(7) : name;
    grim::str_format(path, sizeof(path), "models/%.*s.gmdl", static_cast<int>(rel.size()), rel.data());
    return grim::fs_exists(path) ? grim::model_get(rel) : grim::ModelHandle{};
}

// A model the server names by its config string id: loaded the first time it is drawn.
grim::ModelHandle named_model(const ConfigStrings* strings, u16 model_id) {
    ViewState& s = vw();
    if (!model_id || !strings) return {};
    for (u32 i = 0; i < kNamedModels; ++i) {
        if (s.named_id[i] == model_id) return s.named[i];
        if (s.named_id[i] != 0) continue;
        s.named_id[i] = model_id;
        s.named[i] = load_model_file(strings->model_name(model_id));
        return s.named[i];
    }
    return {};
}

// The models a spell can put into the world. The server names one when it first appears; held here, it is in memory then.
void load_summoned_models(const ItemTable& items) {
    ViewState& s = vw();
    const auto keep = [&s](std::string_view name) {
        if (s.summoned_count == kMaxSummonedModels) return;
        const grim::ModelHandle h = load_model_file(name);
        if (h.valid()) s.summoned[s.summoned_count++] = h;
    };
    for (u32 i = 0; i < items.count(); ++i) {
        const ItemSpellDef* def = cl_spells(items).item(i);
        if (!def) continue;
        for (const CastDef& cast : def->cast) keep(cast.barrier.model.view());
    }
    const MinionTable& minions = sv_minion_defs();
    for (u32 i = 0; i < minions.count(); ++i) keep(minions.at(i).model.view());
}

// The model of the Barrier's ghost: only the Wizard has one.
grim::ModelHandle ghost_model(const SignatureDef& sig) {
    ViewState& s = vw();
    if (!s.ghost_looked_up) {
        s.ghost_looked_up = true;
        s.ghost = load_model_file(sig.model.view());
    }
    return s.ghost;
}

grim::ModelHandle dummy_model() {
    ViewState& s = vw();
    if (!s.dummy_model.valid()) s.dummy_model = grim::model_get(kDummyModel);
    return s.dummy_model;
}

// The model of a player (one of the team's characters, by the slot), a dummy or a minion. All share the blockout's
// skeleton, animation clips and hit boxes.
grim::ModelHandle character_model(const ClientFrame& f, const EntityState& es) {
    ViewState& s = vw();
    if (!s.characters_loaded) load_characters();
    grim::ModelHandle own;
    if (es.type == static_cast<u8>(EntityType::Minion)) {
        own = named_model(f.cs, es.model_id);
    } else if (es.type == static_cast<u8>(EntityType::Dummy)) {
        own = dummy_model();
    } else if (es.team < kTeamCount && es.number > 0) {
        const RosterPick pick = roster_pick(es.team, es.number - 1u);
        own = s.roster[pick.team][pick.index];
    }
    return model_usable(own) ? own : s.plain_model;
}

// Viewmodel of an item: the item's own model, else the fallback.
grim::ModelHandle viewmodel_for(std::string_view name) {
    ViewState& s = vw();
    if (name.empty()) name = kFallbackViewmodel;
    if (grim::str_starts_with(name, "models/")) name.remove_prefix(7);
    for (u32 i = 0; i < s.viewmodel_count; ++i) {
        if (s.viewmodels[i].name.view() == name) return s.viewmodels[i].handle;
    }
    // Check the file first so a missing model is reported once here (the
    // substitution is cached below), not by model_get on every call.
    char path[96];
    grim::str_format(path, sizeof(path), "models/%.*s.gmdl", static_cast<int>(name.size()), name.data());
    grim::ModelHandle h = grim::fs_exists(path) ? grim::model_get(name) : grim::ModelHandle();
    if (!h.valid() || grim::model_is_placeholder(h)) {
        if (h.valid()) grim::model_release(h);
        h = name == kFallbackViewmodel ? grim::ModelHandle() : viewmodel_for(kFallbackViewmodel);
        if (h.valid() && s.viewmodel_count < kMaxViewmodels) {
            // Cache the substitution under the item's name too (one model_get and one warning per model).
            for (u32 i = 0; i < s.viewmodel_count; ++i) {
                if (s.viewmodels[i].handle == h) {
                    grim::log_warn("viewmodel: %s is missing or not loadable; drawing %s in its place", path,
                                   kFallbackViewmodel);
                    s.viewmodels[s.viewmodel_count].name.assign(name);
                    s.viewmodels[s.viewmodel_count].handle = h;
                    ++s.viewmodel_count;
                    return h;
                }
            }
        }
        return h;
    }
    if (s.viewmodel_count < kMaxViewmodels) {
        s.viewmodels[s.viewmodel_count].name.assign(name);
        s.viewmodels[s.viewmodel_count].handle = h;
        ++s.viewmodel_count;
    }
    return h;
}

grim::Vec4 team_color(u8 team) { return grim::Vec4(team_mask_color(team), 1.0f); }

void play_sound_name(std::string_view name, Vec3 position, f32 volume, u32 entity) {
    if (name.empty() || !grim::audio_initialized()) return;
    const grim::SoundDefId def = grim::sound_def_find(name);
    if (!def.valid()) return;
    grim::PlayParams p = grim::PlayParams::at(position);
    p.volume = volume > 0.0f ? volume : 1.0f;
    p.entity = entity;
    grim::sound_play(def, p);
}

void play_sound_ui(std::string_view name) {
    if (!grim::audio_initialized()) return;
    const grim::SoundDefId def = grim::sound_def_find(name);
    if (def.valid()) grim::sound_play(def, grim::PlayParams::ui());
}

grim::FxHandle spawn_fx(const ClientFrame& f, u32 fx_id, Vec3 origin, Vec3 normal, Vec3 direction, f32 scale,
                        i32 owner) {
    if (!f.cs) return {};
    const std::string_view name = f.cs->fx_name(fx_id);
    if (name.empty()) return {};
    grim::FxSpawnParams p;
    p.origin = origin;
    p.normal = grim::length_sq(normal) > 1e-6f ? grim::normalize(normal) : Vec3(0.0f, 0.0f, 1.0f);
    p.direction = grim::length_sq(direction) > 1e-6f ? grim::normalize(direction) : Vec3(1.0f, 0.0f, 0.0f);
    p.scale = scale > 0.0f ? scale : 1.0f;
    p.owner_key = owner;
    return grim::fx_spawn(name, p);
}

Vec3 unpack_rgb8(i32 rgb) {
    const u32 v = static_cast<u32>(rgb);
    return Vec3(static_cast<f32>((v >> 16) & 0xFFu) / 255.0f, static_cast<f32>((v >> 8) & 0xFFu) / 255.0f,
                static_cast<f32>(v & 0xFFu) / 255.0f);
}

// Where a cast's flash light stands: `ahead` units from `from` along `dir`, but 4 units short of
// a wall in between, so the flash of a caster who faces a wall stays on the caster's side of it.
Vec3 flash_origin(Vec3 from, Vec3 dir, f32 ahead) {
    const grim::SceneTrace tr = grim::render_scene_trace(from, from + dir * ahead);
    if (!tr.hit) return from + dir * ahead;
    return from + dir * grim::max(ahead * tr.fraction - 4.0f, 0.0f);
}

void flash_light(Vec3 origin, i32 rgb, f32 radius) {
    if (!(radius > 0.0f) || rgb == 0) return;
    grim::DynamicLight l;
    l.origin = origin;
    l.radius = radius;
    l.color = unpack_rgb8(rgb) * 1.5f;
    grim::render_add_dlight(l);
}

std::string_view item_name(const ClientFrame& f, u32 item_plus_one) {
    if (!item_plus_one) return "world";
    if (f.items && item_plus_one - 1u < f.items->count()) return f.items->at(item_plus_one - 1u).display_name.view();
    if (f.cs) return f.cs->get(kCsItems + item_plus_one);
    return "?";
}

std::string_view entity_name(const ClientFrame& f, u32 entity_index) {
    if (entity_index >= 1 && entity_index <= kMaxPlayers && f.cs) {
        const std::string_view n = cl_player_name(*f.cs, entity_index - 1);
        if (!n.empty()) return n;
    }
    for (const EntityState& es : f.entities) {
        if (es.number == entity_index && es.type == static_cast<u8>(EntityType::Minion)) return "Skeleton";
    }
    return entity_index == 0 ? "the world" : "dummy";
}

bool is_own(const ClientFrame& f, EntityHandle h) { return f.own_entity != 0 && h.index() == f.own_entity; }

// Starts a clip of the held item's model (`real_seconds` > 0 stretches it to that length).
void viewmodel_play(ViewmodelClip clip, f32 real_seconds = 0.0f) {
    ViewState& s = vw();
    if (grim::model_data(s.vm_model)) viewmodel_anim_play(s.vm_anim, s.vm_clips, clip, real_seconds);
}

// The entity whose hands the first-person view shows: the own player or the spectated teammate.
bool is_viewed(const ClientFrame& f, EntityHandle h) {
    if (!f.first_person) return false;
    return f.spectated ? h.index() == f.spectated : is_own(f, h);
}

void spell_event(const ClientFrame& f, const GameEvent& e) {
    ViewState& s = vw();
    const u32 kind = e.flags & kSpellEvKindMask;
    const i32 owner = static_cast<i32>(e.entity.index());
    switch (kind) {
        case kSpellEvCast:
            spawn_fx(f, e.id, e.position, e.normal, e.normal, 1.0f, owner);
            flash_light(flash_origin(e.position, e.normal, 24.0f), e.iparam, e.fparam);
            if (is_viewed(f, e.entity)) {
                viewmodel_play((e.flags & kSpellEvAltFlag) ? ViewmodelClip::CastAlt : ViewmodelClip::Cast);
            }
            break;
        case kSpellEvTracer: {
            if (!f.cs) break;
            const std::string_view name = f.cs->fx_name(e.id);
            if (name.empty()) break;
            grim::FxSpawnParams p;
            p.origin = e.position;
            p.end = e.normal;  // the tracer's END POINT travels in `normal`
            p.has_end = true;
            p.direction = grim::length_sq(e.normal - e.position) > 1e-6f ? grim::normalize(e.normal - e.position)
                                                                         : Vec3(1.0f, 0.0f, 0.0f);
            p.owner_key = owner;
            grim::fx_spawn(name, p);
            break;
        }
        case kSpellEvProjectile: {
            const u32 proj = e.other.index();
            if (proj < kMaxEntities) {
                s.projectile_fx_id[proj] = static_cast<grim::FxId>(e.id);
                s.projectile_fx_pending[proj / 32] |= 1u << (proj % 32);
            }
            break;
        }
        case kSpellEvExplosion:
            spawn_fx(f, e.id, e.position, e.normal, e.normal, 1.0f, owner);
            flash_light(e.position + e.normal * 8.0f, e.iparam, e.fparam2);
            break;
        case kSpellEvFizzle: {
            const u32 proj = e.other.index();
            if (proj < kMaxEntities && s.ents[proj].fx.valid()) {
                grim::fx_stop(s.ents[proj].fx, false);
                s.ents[proj].fx = {};
            }
            break;
        }
        case kSpellEvDryFire:
            if (is_own(f, e.entity)) play_sound_ui("spells/dryfire");
            break;
        case kSpellEvRechargeStart:
            // iparam: the recharge's length in ticks (an archetype can shorten it). Fuel (an item
            // with a channel) refills without a clip.
            if (is_viewed(f, e.entity) && !channel_cast_of(spell_def_of(f, viewed_character(f).item))) {
                viewmodel_play(ViewmodelClip::Recharge, static_cast<f32>(e.iparam) / static_cast<f32>(grim::kTickRate));
            }
            break;
        case kSpellEvSignature:
            if (is_own(f, e.entity) && e.iparam == kSignatureEvRefused) play_sound_ui("spells/dryfire");
            hud_archetype_event(f, e);
            break;
        case kSpellEvStatus: hud_archetype_event(f, e); break;
        case kSpellEvChannelStart:
            // One cast clip per channel: the viewmodel holds its pose while the channel lasts.
            spawn_fx(f, e.id, e.position, e.normal, e.normal, 1.0f, owner);
            if (is_viewed(f, e.entity)) {
                viewmodel_play((e.flags & kSpellEvAltFlag) ? ViewmodelClip::CastAlt : ViewmodelClip::Cast);
            }
            break;
        default: break;
    }
}

u8 entity_team(const ClientFrame& f, u32 entity_index) {
    if (entity_index >= 1 && entity_index <= kMaxPlayers && f.cs) return cl_player_team(*f.cs, entity_index - 1);
    return kTeamNone;
}

KillFeedEntry kill_entry(const ClientFrame& f, const GameEvent& e) {
    KillFeedEntry k;
    k.killer = entity_name(f, e.other.index());
    k.victim = entity_name(f, e.entity.index());
    k.weapon = item_name(f, e.id);
    k.killer_team = entity_team(f, e.other.index());
    k.victim_team = entity_team(f, e.entity.index());
    if (e.id && f.items && e.id - 1u < f.items->count()) k.weapon_slot = f.items->at(e.id - 1u).slot;
    k.headshot = e.iparam == static_cast<i32>(kHitHead);
    return k;
}

// Sounds and lights of the Sunder events (the HUD shows the messages).
void mode_event_sound(const ClientFrame& f, const GameEvent& e) {
    const bool own = is_own(f, e.entity);
    switch (static_cast<ModeEventKind>(e.flags)) {
        case ModeEventKind::RoundStart: play_sound_ui("ui/round_start"); break;
        case ModeEventKind::Planted: play_sound_ui("objective/planted"); break;
        case ModeEventKind::Sealed: play_sound_ui("objective/sealed"); break;
        case ModeEventKind::Erupted: {
            grim::FxSpawnParams p;
            p.origin = e.position;
            grim::fx_spawn("rift_eruption", p);
            play_sound_name("objective/erupt", e.position, 1.0f, 0);
            break;
        }
        case ModeEventKind::RoundEnd: {
            const bool won = f.has_player && f.player.team == static_cast<u8>(e.id);
            if (f.has_player && f.player.team != kTeamNone) play_sound_ui(won ? "ui/round_win" : "ui/round_lose");
            break;
        }
        case ModeEventKind::SeedTaken:
            if (own) play_sound_ui("objective/seed_pickup");
            break;
        case ModeEventKind::Bought:
        case ModeEventKind::Sold:
            if (own) play_sound_ui("ui/buy");
            break;
        case ModeEventKind::BuyRefused:
            if (own) play_sound_ui("spells/dryfire");
            break;
        default: break;
    }
}

void event(const ClientFrame& f, const GameEvent& e) {
    const u32 ent = e.entity.index();
    character_event(f, e);
    voice_event(f, e);
    switch (e.type) {
        case GameEventType::Sound:
            if (f.cs) play_sound_name(f.cs->sound_name(e.id), e.position, e.fparam, ent);
            break;
        case GameEventType::Fx:
            spawn_fx(f, e.id, e.position, e.normal, e.normal, e.fparam, static_cast<i32>(ent));
            break;
        case GameEventType::Impact:
            spawn_fx(f, e.id, e.position, e.normal, -e.normal, 1.0f, static_cast<i32>(e.other.index()));
            break;
        case GameEventType::DamageTaken: {
            const i32 flags = e.iparam >> 8;
            if (is_own(f, e.entity)) {
                hud_damage_taken(e.fparam, e.normal, (flags & kDmgEvWardHit) != 0, (flags & kDmgEvWardBroke) != 0);
                if (flags & kDmgEvWardBroke) play_sound_ui("ui/ward_break");
                if (!voice_replaces_hurt()) play_sound_name("player/hurt", e.position, 1.0f, ent);
            } else if (is_own(f, e.other)) {
                const bool head = (flags & kDmgEvHeadshot) != 0;
                const bool killed = (flags & kDmgEvKilled) != 0;
                hud_hit_confirmed(head, killed);
                play_sound_ui(killed ? "ui/kill_confirm" : (head ? "ui/headshot" : "ui/hitmarker"));
            }
            break;
        }
        case GameEventType::Kill: hud_kill_message(kill_entry(f, e)); break;
        case GameEventType::ItemPickup:
        case GameEventType::ItemDrop: play_sound_name("world/item_pickup", e.position, 1.0f, ent); break;
        case GameEventType::Mode:
            mode_event_sound(f, e);
            hud_sunder_event(f, e);
            break;
        case GameEventType::Footstep:
        case GameEventType::Jump:
        case GameEventType::Land: footsteps_event(f, e); break;
        case GameEventType::MoverStart:
        case GameEventType::MoverStop:
            if (f.cs) play_sound_name(f.cs->sound_name(e.id), e.position, 1.0f, ent);
            break;
        case GameEventType::Water:
            if (e.iparam == kWaterEnter || e.iparam == kWaterLeave) {
                play_sound_name("world/water_splash", e.position, 1.0f, ent);
            }
            break;
        case GameEventType::Message:
            if (f.cs && is_own(f, e.other)) hud_center_message(f.cs->get(e.id), 3.0f);
            break;
        case GameEventType::Spell: spell_event(f, e); break;
        default: break;
    }
}

// Draws a player, a dummy or a minion. Animation, pose and the held item: cl_character.cpp.
void draw_character(const ClientFrame& f, const EntityState& es, f32 dt, grim::Vec4 color, u32 flags = 0) {
    CharacterLook l;
    l.model = character_model(f, es);
    l.team_color = color;
    l.rim_color = team_rim_color(es.type == static_cast<u8>(EntityType::Minion) ? u8{kTeamNone} : es.team);
    l.flags = flags;
    character_draw(f, es, dt, l);
}

// The undead tint of minions (Death school, sickly green; distinct from both team colours).
constexpr grim::Vec4 kUndeadTint(0.45f, 0.9f, 0.3f, 1.0f);
// The colour a Hex Mark gives its target for the marking team (Death school green, seen through walls).
constexpr grim::Vec4 kMarkedTint(0.55f, 1.0f, 0.35f, 1.0f);

// How opaque a standing barrier is drawn: the Wizard's Arcane Barrier a little translucent, an item's Frost wall (the
// Ice Wall) pale and see-through, any other item's (the Bulwark's stone) solid.
f32 barrier_alpha(const ClientFrame& f, const EntityState& es) {
    if (!es.held_item) return 0.8f;
    const ItemSpellDef* def = spell_def_of(f, es.held_item);
    return def && def->school == SpellSchool::Frost ? 0.55f : 1.0f;
}

// The effect of an item wall rising or going down, by its school (ice or stone), spawned at kWallFxPoints points along
// the wall's base (a wall stands along a world axis). A wall already standing when it comes into view shows no rise.
void barrier_phase_fx(EntityPresentation& p, const ClientFrame& f, const EntityState& es) {
    // The base, once the wall has bounds and its interpolated origin has settled (a new entity's
    // first frames can still lerp from elsewhere): it never moves sideways.
    const Vec3 base = es.origin + Vec3(0.0f, 0.0f, static_cast<f32>(es.mins[2]));
    const bool settled = es.maxs[2] > 0 && grim::length2d(base - p.barrier_base) < 0.5f;
    p.barrier_base = base;
    if (!settled) return;
    const u8 phase = (es.effect_bits & kEfDead) ? 2 : 1;
    if (p.barrier_phase == phase) return;
    const bool seen = p.barrier_phase != 0;
    p.barrier_phase = phase;
    const bool rising = es.mins[2] > 0;  // the part of the model still below the floor
    const ItemSpellDef* def = spell_def_of(f, es.held_item);
    if (!def || (phase == 1 && !rising) || (phase == 2 && !seen)) return;
    const bool ice = def->school == SpellSchool::Frost;
    const char* name =
        phase == 1 ? (ice ? "ice_wall_rise" : "stone_wall_rise") : (ice ? "ice_wall_break" : "stone_wall_break");
    const bool along_x = es.maxs[0] >= es.maxs[1];
    const Vec3 axis = along_x ? Vec3(1.0f, 0.0f, 0.0f) : Vec3(0.0f, 1.0f, 0.0f);
    const f32 half = static_cast<f32>(along_x ? es.maxs[0] : es.maxs[1]);
    grim::FxSpawnParams fp;
    fp.direction = axis;
    fp.owner_key = static_cast<i32>(es.number);
    for (u32 i = 0; i < kWallFxPoints; ++i) {
        const f32 t = (static_cast<f32>(i) + 0.5f) / static_cast<f32>(kWallFxPoints) * 2.0f - 1.0f;
        fp.origin = base + axis * (t * half);
        grim::fx_spawn(name, fp);
    }
}

// A barrier: its model at the entity origin (the base sinks below the floor while it rises and
// when it goes down), fullbright; a hit flashes it, a dissolving one fades.
void draw_barrier(EntityPresentation& p, const ClientFrame& f, const EntityState& es) {
    if (es.held_item) barrier_phase_fx(p, f, es);
    const grim::ModelHandle model = named_model(f.cs, static_cast<u16>(es.model_id));
    if (!model.valid()) return;
    grim::ModelInstance inst;
    inst.model = model;
    inst.transform = grim::model_transform(es.origin, Angles(0.0f, es.angles[1], 0.0f));
    inst.flags = grim::MODEL_FULLBRIGHT | grim::MODEL_NO_SHADOW;
    const f32 alpha = barrier_alpha(f, es);
    inst.alpha = (es.effect_bits & kEfDead) ? alpha * 0.55f : alpha;
    if (es.effect_bits & kEfHurt) inst.alpha = 1.0f;  // a hit flashes it
    grim::render_add_model(inst);
}

// While the own Wizard holds the signature key: a faint ghost of the Barrier where it would stand
// (the server decides; characters in the way still refuse it).
void draw_barrier_ghost(const ClientFrame& f, const grim::RenderView& view) {
    if (!f.cs || !f.collision || !f.has_player || !f.player.alive || f.spectated || !cl_button_down(kClSpell)) return;
    u8 archetype = 0;
    u8 charges = 0;
    if (!cl_archetype_state(*f.cs, f.player.slot, &archetype, &charges) || charges == 0) return;
    const ArchetypeTable& t = cl_archetypes();
    const SignatureDef* sig = archetype ? t.signature_of(static_cast<i32>(archetype - 1u)) : nullptr;
    if (!sig || sig->delivery != SignatureDelivery::Barrier) return;
    BarrierPlacement place;
    if (!barrier_placement(*f.collision, *sig, 0.7f, view.origin, grim::angles_forward(view.angles), &place)) return;
    const grim::ModelHandle model = ghost_model(*sig);
    if (!model.valid()) return;
    grim::ModelInstance inst;
    inst.model = model;
    inst.transform = grim::model_transform(place.base, Angles(0.0f, place.yaw, 0.0f));
    inst.flags = grim::MODEL_FULLBRIGHT | grim::MODEL_NO_SHADOW;
    inst.alpha = 0.3f;
    grim::render_add_model(inst);
}

void update_brush(EntityPresentation& p, const EntityState& es) {
    if (es.brush_model <= 0) return;
    const u32 model = static_cast<u32>(es.brush_model);
    const bool hidden = (es.effect_bits & kEfHidden) != 0;
    if (model < kMaxTrackedBrushModels) {
        // Push only changes, so a shown brush entity never overrides model_offset ... hide.
        ViewState& s = vw();
        u64& word = s.brush_hidden[model / 64];
        const u64 bit = u64{1} << (model % 64);
        if (hidden != ((word & bit) != 0)) {
            grim::world_set_model_visible(model, !hidden);
            word = hidden ? (word | bit) : (word & ~bit);
        }
    }
    const bool moved = es.type == static_cast<u8>(EntityType::Mover);
    if (!moved) {
        p.brush_applied = true;
        return;
    }
    if (!p.brush_applied || es.origin != p.brush_origin || es.angles[1] != p.brush_yaw) {
        // Push only changes, and never the compiled position of a mover that has not moved
        // yet (model_offset of the render tests stays in effect).
        if (p.brush_applied || grim::length_sq(es.origin) > 0.0f || es.angles[1] != 0.0f) {
            grim::world_set_model_transform(model, es.origin, es.angles[1]);
        }
        p.brush_origin = es.origin;
        p.brush_yaw = es.angles[1];
    }
    p.brush_applied = true;
}

void update_projectile(EntityPresentation& p, const ClientFrame& f, const EntityState& es) {
    ViewState& s = vw();
    const u32 n = es.number;
    const bool pending = (s.projectile_fx_pending[n / 32] >> (n % 32)) & 1u;
    // A new look on the entity (an armed glyph): the old fx goes.
    if (p.fx.valid() && !pending && p.fx_seq != 0 && es.anim_seq != p.fx_seq) {
        grim::fx_stop(p.fx, false);
        p.fx = {};
    }
    if (!p.fx.valid() || !grim::fx_alive(p.fx)) {
        // The flight fx comes from the cast event, or from the entity (anim_seq) when joined mid-flight.
        const grim::FxId id = pending ? s.projectile_fx_id[n] : static_cast<grim::FxId>(es.anim_seq);
        std::string_view name = f.cs ? f.cs->fx_name(id) : std::string_view();
        if (name.empty()) name = "fireball";
        grim::FxSpawnParams fp;
        fp.origin = es.origin;
        fp.direction = grim::length_sq(es.velocity) > 1e-6f ? grim::normalize(es.velocity) : Vec3(1.0f, 0.0f, 0.0f);
        fp.velocity = es.velocity;
        fp.owner_key = static_cast<i32>(n);
        p.fx = grim::fx_spawn(name, fp);
        p.fx_seq = es.anim_seq;
        s.projectile_fx_pending[n / 32] &= ~(1u << (n % 32));
    }
    if (p.fx.valid()) {
        const Vec3 dir = grim::length_sq(es.velocity) > 1e-6f ? grim::normalize(es.velocity) : Vec3(1.0f, 0.0f, 0.0f);
        grim::fx_set_motion(p.fx, es.origin, dir, es.velocity);
    }
}

// An area field (fog, a fire pool): its look (anim_seq = fx id), drawn at the field's radius, while it lasts. A parted
// fog cloud stops emitting and thins out; it fills in again when it closes.
void update_field(EntityPresentation& p, const ClientFrame& f, const EntityState& es, Vec3 eye) {
    constexpr f32 kFogEdge = 32.0f;  // the cover ramps up over this depth inside the cloud
    const bool parted = (es.effect_bits & kEfFieldParted) != 0;
    if (parted) {
        if (p.fx.valid()) grim::fx_stop(p.fx, false);
        p.fx = {};
        return;
    }
    if (es.effect_bits & kEfFieldFog) {
        const f32 depth = static_cast<f32>(es.maxs[0]) - grim::length(eye - es.origin);
        vw().fog_cover = grim::max(vw().fog_cover, grim::clamp(depth / kFogEdge, 0.0f, 1.0f));
    }
    if (p.fx.valid() && grim::fx_alive(p.fx)) return;
    const std::string_view name = f.cs ? f.cs->fx_name(es.anim_seq) : std::string_view();
    if (name.empty()) return;
    grim::FxSpawnParams fp;
    fp.origin = es.origin;
    fp.direction = Vec3(0.0f, 0.0f, 1.0f);
    fp.normal = Vec3(0.0f, 0.0f, 1.0f);
    fp.scale = es.maxs[0] > 0 ? static_cast<f32>(es.maxs[0]) / kFieldFxRadius : 1.0f;
    fp.owner_key = static_cast<i32>(es.number);
    p.fx = grim::fx_spawn(name, fp);
}

void update_loop_sound(EntityPresentation& p, const ClientFrame& f, const EntityState& es, Vec3 listener, f32 dt) {
    const u16 want = (es.effect_bits & kEfStartOff) ? static_cast<u16>(0) : es.loop_sound;
    if (want != p.loop_sound) p.loop.stop();
    p.loop_sound = want;
    if (!want || !f.cs) return;
    // An ambient_sound sounds as the mapper set it, another entity as its sound is defined.
    const AmbientLoop* ambient = es.type == static_cast<u8>(EntityType::Sound) ? ambient_at(es.origin) : nullptr;
    p.loop.update(grim::sound_def_find(f.cs->sound_name(want)),
                  ambient ? ambient_params(*ambient) : grim::PlayParams::at(es.origin), listener, dt);
}
// One looping effect per entity for the Sunder visuals (kind 0 = none).
enum ModeFxKind : u8 { kModeFxNone = 0, kModeFxSeed, kModeFxRift, kModeFxGlint };

void set_mode_fx(EntityPresentation& p, u8 kind, Vec3 origin) {
    if (p.mode_fx_kind != kind || (kind && !grim::fx_alive(p.mode_fx))) {
        if (p.mode_fx.valid()) grim::fx_stop(p.mode_fx, false);
        p.mode_fx = {};
        p.mode_fx_kind = kind;
        static constexpr const char* kNames[] = {"", "rift_seed_glow", "rift_planted", "zoom_glint"};
        if (kind) {
            grim::FxSpawnParams fp;
            fp.origin = origin;
            p.mode_fx = grim::fx_spawn(kNames[kind], fp);
        }
    }
    if (p.mode_fx.valid()) grim::fx_set_motion(p.mode_fx, origin, Vec3(0.0f, 0.0f, 1.0f), Vec3());
}

bool is_seed_item(const ClientFrame& f, u16 item_plus_one) {
    return item_plus_one && f.items && item_plus_one - 1u < f.items->count() &&
           f.items->at(item_plus_one - 1u).slot == ItemSlot::Objective;
}

// A dropped item: its model lying on the ground (the viewmodel art until world models exist).
void draw_dropped_item(EntityPresentation& p, const ClientFrame& f, const EntityState& es) {
    if (is_seed_item(f, es.held_item)) {
        set_mode_fx(p, kModeFxSeed, es.origin + Vec3(0.0f, 0.0f, 6.0f));
        return;
    }
    const grim::ModelHandle h = item_model(f, es.held_item);
    if (!h.valid()) return;
    grim::ModelInstance inst;
    inst.model = h;
    inst.transform = grim::model_transform(es.origin + Vec3(0.0f, 0.0f, 2.0f), Angles(0.0f, es.angles[1], 0.0f));
    inst.flags = grim::MODEL_LIGHT_ORIGIN;
    inst.light_origin = es.origin + Vec3(0.0f, 0.0f, 16.0f);
    grim::render_add_model(inst);
}

// The planted Rift: glow, a light and a pulse that quicken toward the eruption.
void draw_rift(EntityPresentation& p, const ClientFrame& f, const EntityState& es) {
    set_mode_fx(p, kModeFxRift, es.origin + Vec3(0.0f, 0.0f, 12.0f));
    SunderHud hud;
    u32 left = 40 * grim::kTickRate;
    if (cl_frame_sunder_hud(f, &hud) && hud.rift_end_tick > f.server_tick) left = hud.rift_end_tick - f.server_tick;
    // 1 pulse per second, 4 per second in the last 10 s, 8 in the last 3 s.
    const u32 interval = left > 10 * grim::kTickRate
                             ? grim::kTickRate
                             : (left > 3 * grim::kTickRate ? grim::kTickRate / 4 : grim::kTickRate / 8);
    if (f.server_tick >= p.next_pulse_tick || p.next_pulse_tick > f.server_tick + grim::kTickRate) {
        p.next_pulse_tick = f.server_tick + interval;
        play_sound_name("objective/rift_pulse", es.origin, 1.0f, es.number);
        flash_light(es.origin + Vec3(0.0f, 0.0f, 24.0f), 0xC060FF, 260.0f);
    }
}

void stop_channel(ChannelPresentation& c) {
    if (c.fx.valid()) grim::fx_stop(c.fx, false);
    c.loop.stop();
    c = ChannelPresentation{};
}

// A running channel of `item` (id + 1) cast from `from` (the focus) with the caster's eye and view direction: its
// effect follows the view (a beam to the first solid point the view meets: the client traces its own collision), its
// loop plays at the focus. nullptr `cd`: no channel.
void update_channel(ChannelPresentation& c, const ClientFrame& f, const CastDef* cd, u16 item, Vec3 from, Vec3 eye,
                    Vec3 dir, u32 owner, bool own) {
    if (!cd) {
        if (c.item) stop_channel(c);
        return;
    }
    if (c.item != item) stop_channel(c);
    c.item = item;
    Vec3 end = eye + dir * cd->range;
    if (cd->delivery == CastDelivery::Beam && f.collision) {
        const grim::TraceResult tr = f.collision->trace(eye, end, Vec3(), Vec3(), grim::gbsp::kMaskShot);
        end = tr.end_pos;
    }
    if (!c.fx.valid() || !grim::fx_alive(c.fx)) {
        grim::FxSpawnParams p;
        p.origin = from;
        p.direction = dir;
        p.end = end;
        p.has_end = true;
        p.owner_key = static_cast<i32>(owner);
        if (own && cd->delivery == CastDelivery::Stream) {
            // Seen along the view, every flame of the jet stacks over the crosshair: the caster's own
            // is drawn fainter, so the target stays visible through it.
            p.alpha = kOwnStreamAlpha;
            p.flags = grim::FX_SPAWN_OWNER;
        }
        if (own && cd->delivery == CastDelivery::Beam) p.scale = kOwnBeamScale;
        c.fx = cd->channel_fx.name.empty() ? grim::FxHandle() : grim::fx_spawn(cd->channel_fx.name.view(), p);
    } else {
        grim::fx_set_motion(c.fx, from, dir, Vec3());
        grim::fx_set_endpoints(c.fx, from, end);
    }
    if (cd->loop_sound.name.empty()) return;
    grim::PlayParams pp = grim::PlayParams::at(from);
    pp.entity = owner;
    c.loop.update(grim::sound_def_find(cd->loop_sound.name.view()), pp, vw().listener.position, vw().frame_seconds);
}

// Another character's channel (kEfSpellChanneling): drawn from a point in front of its eye.
void update_character_channel(EntityPresentation& p, const ClientFrame& f, const EntityState& es) {
    const bool on = (es.effect_bits & kEfSpellChanneling) && !(es.effect_bits & kEfDead);
    const CastDef* cd = on ? channel_cast_of(spell_def_of(f, es.held_item)) : nullptr;
    const Vec3 eye = es.origin + Vec3(0.0f, 0.0f, es.duck_frac > 127 ? kEyeOffsetDuck : kEyeOffsetStand);
    Vec3 fwd, right, up;
    grim::angle_vectors(Angles(es.angles[0], es.angles[1], 0.0f), &fwd, &right, &up);
    update_channel(p.channel, f, cd, es.held_item, eye + fwd * 20.0f + right * 8.0f - up * 12.0f, eye, fwd, es.number,
                   false);
}

// The viewed character's channel, from the viewmodel's focus.
void update_viewed_channel(const ClientFrame& f, const ViewedCharacter& viewed, const grim::RenderView& view) {
    ViewState& s = vw();
    const CastDef* cd = viewed.channel;
    Vec3 fwd, right, up;
    grim::angle_vectors(view.angles, &fwd, &right, &up);
    Vec3 from = s.vm_focus_valid ? s.vm_focus : view.origin + fwd * 20.0f + right * 6.0f - up * 8.0f;
    // Seen along the view, a beam's first units would cover the screen: it starts a little ahead.
    if (cd && cd->delivery == CastDelivery::Beam) from += fwd * kOwnBeamLead;
    update_channel(s.own_channel, f, cd, viewed.item, from, view.origin, fwd, viewed.entity, true);
}

void drop_presentation(EntityPresentation& p) {
    character_forget(static_cast<u32>(&p - vw().ents));
    stop_channel(p.channel);
    if (p.mode_fx.valid()) grim::fx_stop(p.mode_fx, false);
    if (p.fx.valid()) grim::fx_stop(p.fx, false);
    p.loop.stop();
    p = EntityPresentation{};
}

// The clips of a first-person model by role.
ViewmodelClips viewmodel_clips_of(const grim::Model& m) {
    ViewmodelClips c;
    for (u32 i = 0; i < kViewmodelClipCount; ++i) {
        c.index[i] = m.find_anim(viewmodel_clip_name(static_cast<ViewmodelClip>(i)));
        if (c.index[i] >= 0) c.seconds[i] = m.anim_duration(static_cast<u32>(c.index[i]));
    }
    return c;
}

// The pose of the playing clip in `pose`. A clip that has just interrupted another keeps, fading
// out, the difference between the pose drawn last and its own first frame.
void viewmodel_pose(ViewState& s, const grim::Model& m, grim::Pose& pose) {
    grim::pose_set_bind(m, pose);
    const i32 clip = viewmodel_anim_clip_index(s.vm_anim, s.vm_clips);
    if (clip < 0) return;
    const u32 c = static_cast<u32>(clip);
    if (s.vm_anim.fades != s.vm_fades_seen) {
        s.vm_fades_seen = s.vm_anim.fades;
        grim::sample_anim(m, c, 0.0f, false, pose);
        s.vm_offset.bone_count = s.vm_pose_valid ? pose.bone_count : 0;
        for (u32 b = 0; b < s.vm_offset.bone_count; ++b) {
            s.vm_offset.translation[b] = s.vm_pose.translation[b] - pose.translation[b];
            s.vm_offset.rotation[b] = s.vm_pose.rotation[b] * grim::conjugate(pose.rotation[b]);
        }
    }
    grim::sample_anim(m, c, s.vm_anim.time, viewmodel_anim_loops(s.vm_anim), pose);
    const f32 weight = viewmodel_anim_fade_weight(s.vm_anim);
    if (weight > 0.0f && s.vm_offset.bone_count == pose.bone_count) {
        for (u32 b = 0; b < pose.bone_count; ++b) {
            pose.translation[b] += s.vm_offset.translation[b] * weight;
            pose.rotation[b] = grim::nlerp(grim::Quat::identity(), s.vm_offset.rotation[b], weight) * pose.rotation[b];
        }
    }
    s.vm_pose = pose;
    s.vm_pose_valid = true;
}

// The model of the viewed character's item; a newly held one, and the item of a character the view
// has just changed to, starts its draw clip.
grim::ModelHandle held_viewmodel(const ClientFrame& f, const ViewedCharacter& viewed) {
    ViewState& s = vw();
    std::string_view name;
    if (viewed.item && f.items && viewed.item - 1u < f.items->count()) {
        name = f.items->at(viewed.item - 1u).viewmodel.view();
    }
    const grim::ModelHandle h = viewmodel_for(name);
    if (h == s.vm_model && viewed.entity == s.vm_entity) return h;
    const grim::Model* m = grim::model_data(h);
    s.vm_model = h;
    s.vm_entity = viewed.entity;
    s.vm_clips = m ? viewmodel_clips_of(*m) : ViewmodelClips{};
    s.vm_anim = ViewmodelAnim{};
    s.vm_fades_seen = 0;
    s.vm_pose_valid = false;
    s.vm_motion.started = false;
    viewmodel_play(ViewmodelClip::Draw);
    return h;
}

void draw_viewmodel(const ClientFrame& f, const ViewedCharacter& viewed, const grim::RenderView& view, f32 dt) {
    ViewState& s = vw();
    const bool inspect_down = cl_button_down(kClInspect);
    const bool inspect = inspect_down && !s.inspect_was_down && !f.spectated;
    s.inspect_was_down = inspect_down;
    // Nobody's hands: the next life, or the next teammate, draws the item again.
    if (f.first_person && !viewed.entity) s.vm_model = {};
    s.vm_focus_valid = false;
    if (!viewed.entity || !r_drawviewmodel.b()) return;
    const grim::ModelHandle h = held_viewmodel(f, viewed);
    const grim::Model* m = grim::model_data(h);
    if (!m) return;
    ViewmodelFrame step;
    step.dt = dt;
    step.recharge_seconds = viewed.recharge_seconds;
    step.recharge_due = viewed.recharge_due;
    step.inspect = inspect;
    step.channeling = viewed.channel != nullptr;  // holds the cast pose
    viewmodel_anim_advance(s.vm_anim, s.vm_clips, step);
    ViewmodelMotionFrame moved;
    moved.dt = dt;
    moved.view = view.angles;
    moved.velocity = viewed.velocity;
    moved.on_ground = viewed.on_ground;
    moved.bob = cl_bob.f();
    moved.sway = cl_viewmodel_sway.f();
    const ViewmodelOffset offset = viewmodel_motion_advance(s.vm_motion, moved);
    grim::ModelInstance inst;
    inst.model = h;
    inst.transform = grim::model_transform(view.origin, view.angles) * grim::model_transform(offset.move, offset.turn);
    inst.flags = grim::MODEL_VIEWMODEL | (cl_righthand.b() ? 0u : static_cast<u32>(grim::MODEL_MIRROR));
    static grim::Pose pose;
    static grim::Mat4 model_space[grim::kMaxBones];
    static grim::SkinMatrix skin[grim::kMaxBones];
    if (m->skinned()) {
        const u32 bones = m->bone_count();
        viewmodel_pose(s, *m, pose);
        grim::compute_model_space(*m, pose, std::span<grim::Mat4>(model_space, bones));
        grim::compute_skin_matrices(*m, std::span<const grim::Mat4>(model_space, bones),
                                    std::span<grim::SkinMatrix>(skin, bones));
        inst.skin = skin;
        inst.skin_count = bones;
        // Where a channel leaves the focus: the focus_tip attachment, mapped into the main view.
        const i32 tip = m->find_attachment("focus_tip");
        if (tip >= 0) {
            const Vec3 local =
                grim::attachment_transform(*m, std::span<const grim::Mat4>(model_space, bones), static_cast<u32>(tip))
                    .translation_part();
            grim::Mat4 t = inst.transform;
            if (!cl_righthand.b()) t = t * grim::Mat4::scale(Vec3(1.0f, -1.0f, 1.0f));
            s.vm_focus = grim::model_viewmodel_to_world(view, grim::transform_point(t, local), grim::viewmodel_fov.f());
            s.vm_focus_valid = true;
        }
    }
    grim::render_add_model(inst);
}

}  // namespace

void view_init() {
    ViewState& s = vw();
    s.initialized = true;
}

void view_shutdown() {
    ViewState& s = vw();
    view_reset();
    for (u32 i = 0; i < s.viewmodel_count; ++i) {
        // Several names may share one handle (fallbacks): release each distinct handle once.
        bool first = true;
        for (u32 j = 0; j < i; ++j) first = first && !(s.viewmodels[j].handle == s.viewmodels[i].handle);
        if (first && s.viewmodels[i].handle.valid()) grim::model_release(s.viewmodels[i].handle);
    }
    s.viewmodel_count = 0;
    const auto release = [](grim::ModelHandle& h) {
        if (h.valid()) grim::model_release(h);
        h = {};
    };
    for (auto& team : s.roster) {
        for (grim::ModelHandle& c : team) release(c);
    }
    release(s.dummy_model);
    release(s.plain_model);
    s.characters_loaded = false;
    character_shutdown();
    voice_shutdown();
    for (u32 i = 0; i < s.summoned_count; ++i) release(s.summoned[i]);
    s.summoned_count = 0;
    release(s.ghost);
    s.ghost_looked_up = false;
    s.vm_model = {};
    s.initialized = false;
}

void view_preload(const ItemTable& items, std::string_view map_entities) {
    ViewState& s = vw();
    if (!s.characters_loaded) load_characters();
    if (map_entities.find("\"info_target_dummy\"") != std::string_view::npos) dummy_model();
    character_preload(items);
    viewmodel_for({});
    for (u32 i = 0; i < items.count(); ++i) viewmodel_for(items.at(i).viewmodel.view());
    const ArchetypeTable& t = cl_archetypes();
    for (u32 i = 0; i < t.count(); ++i) {
        const SignatureDef* sig = t.signature_of(static_cast<i32>(i));
        if (sig && sig->delivery == SignatureDelivery::Barrier) ghost_model(*sig);
    }
    if (s.summoned_count == 0) load_summoned_models(items);
    grim::log_debug("client: models of the map are loaded");
}

void view_reset() {
    ViewState& s = vw();
    for (EntityPresentation& p : s.ents) {
        if (p.fx.valid() || p.loop_sound || p.mode_fx.valid() || p.channel.item) drop_presentation(p);
        p = EntityPresentation{};
    }
    stop_channel(s.own_channel);
    for (u32& w : s.projectile_fx_pending) w = 0;
    for (u64& w : s.brush_hidden) w = 0;  // a newly bound map shows every brush model
    // Their ids belong to the config strings of the world before.
    for (u32 i = 0; i < kNamedModels; ++i) {
        if (s.named[i].valid()) grim::model_release(s.named[i]);
        s.named[i] = {};
        s.named_id[i] = 0;
    }
    s.listener = grim::AudioListener();
    character_reset();
    footsteps_reset();
    voice_reset();
    s.vm_model = {};
    s.vm_anim = ViewmodelAnim{};
    s.vm_pose_valid = false;
}

grim::RenderView view_compute(const ClientFrame& frame, bool free_camera, i32 width, i32 height) {
    grim::RenderView view;
    if (free_camera || !frame.has_player) {
        view.origin = freecam_origin();
        view.angles = freecam_angles();
    } else if (frame.spectated) {
        view.origin = frame.spectate_origin;
        view.angles = frame.spectate_angles;
    } else {
        view.origin = frame.player_origin + Vec3(0.0f, 0.0f, frame.view_height);
        const PlayerState& p = frame.player;
        view.angles = Angles(grim::clamp(frame.view_angles.pitch + p.punch_angles[0], -89.0f, 89.0f),
                             frame.view_angles.yaw + p.punch_angles[1], p.punch_angles[2]);
        if (!p.alive) view.angles.roll = 40.0f;  // dead: the camera rolls over
    }
    const f32 aspect = height > 0 ? static_cast<f32>(width) / static_cast<f32>(height) : 16.0f / 9.0f;
    view.fov_x_deg = grim::render_fov_x(fov_desired.f(), aspect);
    // Zoom.
    const PlayerState& ps = frame.player;
    if (!free_camera && frame.has_player && !frame.spectated && ps.alive && ps.spell.zoom > 0 && frame.items &&
        ps.held_index < ps.inventory_count && ps.held_index < kMaxInventory) {
        const SpellTable& spells = cl_spells(*frame.items);
        const ItemSpellDef* def = spells.item(static_cast<u32>(ps.inventory[ps.held_index] - 1u));
        const f32 factor = def ? spell_zoom_factor(*def, ps.spell.zoom) : 1.0f;
        if (factor > 1.0f) {
            const f32 half = grim::deg_to_rad(view.fov_x_deg * 0.5f);
            view.fov_x_deg = grim::rad_to_deg(2.0f * std::atan(std::tan(half) / factor));
        }
    }
    return view;
}

f32 view_fog_cover() { return vw().fog_cover; }
grim::AudioListener view_listener() { return vw().listener; }

void view_play_events(const ClientFrame& frame, const grim::RenderView& view) {
    GRIM_UNUSED(view);
    for (const GameEvent& e : frame.events) event(frame, e);
}

void view_draw_scene(const ClientFrame& frame, const grim::RenderView& view, f32 dt) {
    GRIM_PROFILE_SCOPE("draw scene");
    ViewState& s = vw();
    ++s.frame;
    s.frame_seconds = dt;
    s.listener = grim::audio_listener_from_angles(view.origin, view.angles);
    s.fog_cover = 0.0f;
    for (const EntityState& es : frame.entities) {
        if (es.number >= kMaxShownEntities) continue;
        EntityPresentation& p = s.ents[es.number];
        if (p.handle != es.handle) {
            drop_presentation(p);
            p.handle = es.handle;
        }
        p.seen_frame = s.frame;
        const EntityType type = static_cast<EntityType>(es.type);
        switch (type) {
            case EntityType::Player:
            case EntityType::Dummy: {
                const bool shown = es.number != frame.own_entity && es.number != frame.spectated && cl_drawothers.b() &&
                                   !(es.effect_bits & kEfHidden);
                // A Hex Mark of our team: the target is drawn in the curse's colour through walls.
                const u8 own_team = frame.has_player ? frame.player.team : static_cast<u8>(kTeamNone);
                const bool marked = (es.mode_bits & mode_bit_marked_by(own_team)) != 0 && !(es.effect_bits & kEfDead);
                if (shown) {
                    draw_character(frame, es, dt, marked ? kMarkedTint : team_color(es.team),
                                   marked ? grim::MODEL_DEPTH_HACK | grim::MODEL_FULLBRIGHT : 0u);
                }
                // The glint of a zoomed long-range focus, seen by everyone else.
                const bool glint = shown && (es.mode_bits & kMbZoomGlint) && !(es.effect_bits & kEfDead);
                set_mode_fx(p, glint ? kModeFxGlint : kModeFxNone,
                            es.origin + Vec3(0.0f, 0.0f, es.duck_frac > 127 ? kEyeOffsetDuck : kEyeOffsetStand));
                if (es.number != frame.own_entity && es.number != frame.spectated)
                    update_character_channel(p, frame, es);
                break;
            }
            case EntityType::Minion:
                if (cl_drawothers.b()) draw_character(frame, es, dt, kUndeadTint);
                break;
            case EntityType::Barrier: draw_barrier(p, frame, es); break;
            case EntityType::DroppedItem: draw_dropped_item(p, frame, es); break;
            case EntityType::RiftSeed: draw_rift(p, frame, es); break;
            case EntityType::Projectile: update_projectile(p, frame, es); break;
            case EntityType::AreaField: update_field(p, frame, es, view.origin); break;
            case EntityType::Mover:
            case EntityType::Brush: update_brush(p, es); break;
            default: break;
        }
        if (es.loop_sound || p.loop_sound) update_loop_sound(p, frame, es, view.origin, dt);
    }
    // The own player is not in the entity list when it comes from a NetClient: in the free camera
    // (spectating yourself) draw it from the player state.
    if (!frame.first_person && frame.has_player && frame.own_entity < kMaxEntities) {
        EntityState me;
        me.number = static_cast<u16>(frame.own_entity);
        me.type = static_cast<u8>(EntityType::Player);
        me.team = frame.player.team;
        me.origin = frame.player_origin;
        me.velocity = frame.player_velocity;
        me.angles[0] = frame.view_angles.pitch;
        me.angles[1] = frame.view_angles.yaw;
        const PlayerState& ps = frame.player;
        if (ps.held_index < ps.inventory_count && ps.held_index < kMaxInventory)
            me.held_item = ps.inventory[ps.held_index];
        if (ps.spell.recharge_end_tick > frame.player_tick) me.effect_bits |= kEfSpellRecharging;
        me.mins[2] = static_cast<i16>(pmove_hull_mins(frame.player.pm).z);
        me.duck_frac = static_cast<u8>(grim::clamp(frame.player.pm.duck_amount, 0.0f, 1.0f) * 255.0f);
        if (frame.player.pm.ground_model != -1) me.effect_bits |= kEfOnGround;
        if (!frame.player.alive) me.effect_bits |= kEfDead;
        draw_character(frame, me, dt, team_color(me.team));
        s.ents[frame.own_entity].seen_frame = s.frame;
    }
    // Entities that left the frame.
    for (EntityPresentation& p : s.ents) {
        if (p.seen_frame != s.frame &&
            (p.handle != 0 || p.fx.valid() || p.loop_sound || p.mode_fx.valid() || p.channel.item)) {
            drop_presentation(p);
        }
    }
    voice_frame(frame, dt);
    draw_barrier_ghost(frame, view);
    const ViewedCharacter viewed = viewed_character(frame);
    draw_viewmodel(frame, viewed, view, dt);
    update_viewed_channel(frame, viewed, view);
    freecam_add_lights();
    map_fx_draw(dt);
    grim::fx_update(dt, view);
    ambient_update(view.origin, dt);
}

}  // namespace game
