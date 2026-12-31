// Third-person characters: animation input from state and events, the layered pose with the aim
// bend, and the held item (see cl_character.h).
#include "game/client/cl_character.h"

#include "engine/audio/audio.h"
#include "engine/core/log.h"
#include "engine/core/profile.h"
#include "engine/core/string_util.h"
#include "engine/fs/fs.h"
#include "engine/render/render.h"
#include "game/client/cl_held.h"
#include "game/shared/effect_events.h"

namespace game {
namespace {

using grim::Vec3;

constexpr const char* kHeldFile = "defs/held.gdf";
constexpr u32 kMaxCharacterModels = 16;  // the roster, the team models and the blockout

// What one character's presentation remembers between frames.
struct CharacterView {
    CharacterAnim anim;
    CharClip pending_cast = CharClip::Count;  // a cast event since the last draw
    bool pending_flinch = false;
    bool pending_jump = false;
    bool has_death_dir = false;
    Vec3 death_dir;               // the killing hit's direction
    f32 recharge_seconds = 0.0f;  // the last RechargeStart event's length
    u16 recharge_item = 0;        // the item (id + 1) that recharge was for
};

// Per model: the clips by role, the upper-body mask, the bones the aim bends, the focus point.
struct ModelRig {
    grim::ModelHandle model;
    CharacterClips clips;
    grim::BoneMask upper;
    i32 bend_bones[3] = {-1, -1, -1};  // spine, chest, neck
    grim::BoneMask bend_masks[3];
    i32 pelvis = -1;
    grim::BoneMask body;  // the pelvis and all below it: every bone but the root
    i32 focus = -1;       // attachment index
};

struct CharacterState {
    CharacterView views[kMaxEntities];
    ModelRig rigs[kMaxCharacterModels];
    u32 rig_count = 0;
    HeldTable held;
    bool held_loaded = false;
    grim::u64 held_reported[4] = {};
    grim::ModelHandle items[kMaxItemDefs];  // world models by item
    bool items_loaded = false;
};

CharacterState& cs_state() {
    static CharacterState s;
    return s;
}

const HeldTable& held_table() {
    CharacterState& s = cs_state();
    if (s.held_loaded) return s.held;
    s.held_loaded = true;
    if (grim::fs_initialized() && grim::fs_exists(kHeldFile)) {
        grim::Result<grim::Blob> text = grim::fs_read_text(kHeldFile, grim::MemTag::Temp);
        if (text && s.held.parse(text->text(), kHeldFile).ok()) return s.held;
    }
    grim::log_warn("client: %s is missing or unreadable; every item is held by its slot's default", kHeldFile);
    return s.held;
}

// The focus class of item `item_plus_one` (0: nothing held).
FocusClass focus_of(const ClientFrame& f, u32 item_plus_one) {
    if (!item_plus_one || !f.items || item_plus_one - 1u >= f.items->count()) return FocusClass::None;
    return held_focus_of(held_table(), f.items->at(item_plus_one - 1u), cs_state().held_reported);
}

const ModelRig* rig_of(grim::ModelHandle h, const grim::Model& m) {
    CharacterState& s = cs_state();
    for (u32 i = 0; i < s.rig_count; ++i) {
        if (s.rigs[i].model == h) return &s.rigs[i];
    }
    if (s.rig_count == kMaxCharacterModels) return nullptr;
    ModelRig& r = s.rigs[s.rig_count++];
    r = ModelRig{};
    r.model = h;
    r.clips = character_clips_of(m);
    r.upper = grim::bone_mask_subtree(m, "spine");
    const char* bend[3] = {"spine", "chest", "neck"};
    for (u32 b = 0; b < 3; ++b) {
        r.bend_bones[b] = m.find_bone(bend[b]);
        if (r.bend_bones[b] >= 0) r.bend_masks[b] = grim::bone_mask_subtree(m, static_cast<u32>(r.bend_bones[b]));
    }
    r.pelvis = m.find_bone("pelvis");
    if (r.pelvis >= 0) r.body = grim::bone_mask_subtree(m, static_cast<u32>(r.pelvis));
    r.focus = m.find_attachment("focus");
    return &r;
}

// Loads the world models of all items at once (the first character drawn pays for all, so a player who draws another
// item costs no load).
void load_item_models(const ItemTable& items) {
    CharacterState& s = cs_state();
    s.items_loaded = true;
    for (u32 i = 0; i < items.count(); ++i) {
        const ItemDef& item = items.at(i);
        if (!focus_in_hand(held_focus_of(held_table(), item, s.held_reported))) continue;
        const grim::FixedString<64> name = item_world_model(item.name.view());
        char path[96];
        grim::str_format(path, sizeof(path), "models/%s.gmdl", name.c_str());
        if (grim::fs_exists(path)) {
            s.items[i] = grim::model_get(name.view());
        } else {
            grim::log_warn("client: %s is missing; nobody is seen holding a %s", path, item.name.c_str());
        }
    }
}

// The recharge's length: the event's, else the item's resource.
f32 recharge_seconds(const ClientFrame& f, const CharacterView& v, u16 item_plus_one) {
    if (v.recharge_item == item_plus_one && v.recharge_seconds > 0.0f) return v.recharge_seconds;
    if (!item_plus_one || !f.items) return 0.0f;
    const ItemSpellDef* def = cl_spells(*f.items).item(item_plus_one - 1u);
    return def ? def->resource.recharge_time : 0.0f;
}

RoundOutcome round_outcome(const ClientFrame& f, u8 team) {
    SunderHud hud;
    if (!cl_frame_sunder_hud(f, &hud) || hud.phase != MatchPhase::RoundEnd || hud.winner == kTeamNone) {
        return RoundOutcome::None;
    }
    return hud.winner == team ? RoundOutcome::Won : RoundOutcome::Lost;
}

CharacterInput input_of(const ClientFrame& f, const EntityState& es, CharacterView& v, FocusClass focus, f32 dt) {
    CharacterInput in;
    in.dt = dt;
    in.seed = es.number;
    in.alive = !(es.effect_bits & kEfDead);
    // Only players replicate the ground bit (dummies and minions always stand).
    const bool player = es.type == static_cast<u8>(EntityType::Player);
    in.on_ground = !player || (es.effect_bits & (kEfOnGround | kEfOnLadder | kEfInWater)) != 0;
    in.crouched = es.duck_frac > 127;
    in.velocity = es.velocity;
    in.yaw = es.angles[1];
    const bool channelling = (es.mode_bits & kMbChannelling) != 0;  // plant or Seal (Sunder)
    in.planting = channelling && es.team == kTeamCovenant;
    in.sealing = channelling && es.team == kTeamWardens;
    in.channeling = (es.effect_bits & kEfSpellChanneling) != 0;  // a held stream or arc
    in.channel_clip = focus_channel_clip(focus);
    in.recharging = (es.effect_bits & kEfSpellRecharging) != 0;
    in.recharge_seconds = recharge_seconds(f, v, es.held_item);
    in.windup = es.type == static_cast<u8>(EntityType::Minion) && es.anim_cycle == 255;
    in.round = player ? round_outcome(f, es.team) : RoundOutcome::None;
    in.death_clip = v.has_death_dir ? character_death_clip(v.death_dir, es.angles[1]) : CharClip::Death;
    in.cast = v.pending_cast;
    in.flinch = v.pending_flinch;
    in.jumped = v.pending_jump;
    v.pending_cast = CharClip::Count;
    v.pending_flinch = false;
    v.pending_jump = false;
    return in;
}

// Turns the bones of `mask` by `degrees` about `axis` through bone `pivot`.
void turn_bones(std::span<grim::Mat4> bones, const grim::BoneMask& mask, i32 pivot, Vec3 axis, f32 degrees) {
    const Vec3 at = bones[static_cast<u32>(pivot)].col(3).xyz();
    const grim::Mat4 turn = grim::Mat4::translation(at) * grim::Mat4::rotation(axis, grim::deg_to_rad(degrees)) *
                            grim::Mat4::translation(-at);
    for (u32 i = 0; i < bones.size(); ++i) {
        if (mask.test(i)) bones[i] = turn * bones[i];
    }
}

// Turns hips and legs to the way she really goes; spine and chest turn back, so that the arms keep their aim.
void apply_leg_yaw(const ModelRig& rig, f32 yaw, std::span<grim::Mat4> bones) {
    if (yaw == 0.0f || rig.pelvis < 0 || rig.bend_bones[0] < 0 || rig.bend_bones[1] < 0) return;
    const Vec3 up(0.0f, 0.0f, 1.0f);
    turn_bones(bones, rig.body, rig.pelvis, up, yaw);
    turn_bones(bones, rig.bend_masks[0], rig.bend_bones[0], up, -0.5f * yaw);
    turn_bones(bones, rig.bend_masks[1], rig.bend_bones[1], up, -0.5f * yaw);
}

// Bends spine, chest and neck about the character's left axis (+Y of the model) by the aim.
void apply_aim(const ModelRig& rig, AimBend bend, f32 weight, std::span<grim::Mat4> bones) {
    const f32 angles[3] = {bend.spine * weight, bend.chest * weight, bend.neck * weight};
    for (u32 b = 0; b < 3; ++b) {
        if (rig.bend_bones[b] < 0 || angles[b] == 0.0f) continue;
        turn_bones(bones, rig.bend_masks[b], rig.bend_bones[b], Vec3(0.0f, 1.0f, 0.0f), angles[b]);
    }
}

void draw_focus(const ClientFrame& f, const EntityState& es, const ModelRig& rig, const grim::Model& m,
                std::span<const grim::Mat4> bones, const grim::ModelInstance& body) {
    if (rig.focus < 0 || (es.effect_bits & kEfDead)) return;
    const grim::ModelHandle h = item_model(f, es.held_item);
    if (!grim::model_data(h)) return;
    grim::ModelInstance inst = body;
    inst.model = h;
    inst.skin = nullptr;
    inst.skin_count = 0;
    inst.transform = body.transform * grim::attachment_transform(m, bones, static_cast<u32>(rig.focus));
    grim::render_add_model(inst);
}

grim::ProfileCounter g_counter_characters("client.characters");

}  // namespace

grim::ModelHandle item_model(const ClientFrame& f, u32 item_plus_one) {
    if (!item_plus_one || !f.items || item_plus_one - 1u >= f.items->count()) return {};
    if (!cs_state().items_loaded) load_item_models(*f.items);
    return cs_state().items[item_plus_one - 1u];
}

CharacterClips character_clips_of(const grim::Model& model) {
    CharacterClips c;
    for (u32 i = 0; i < kCharClipCount; ++i) {
        c.index[i] = model.find_anim(character_clip_name(static_cast<CharClip>(i)));
        if (c.index[i] >= 0) c.seconds[i] = model.anim_duration(static_cast<u32>(c.index[i]));
    }
    character_clips_resolve(c);
    return c;
}

void character_pose(const grim::Model& model, const CharacterClips& clips, const CharacterAnim& anim,
                    const grim::BoneMask& upper_mask, grim::Pose& out) {
    static grim::Pose from;
    static grim::Pose upper;
    auto sample = [&](CharClip clip, f32 time, grim::Pose& pose) {
        const i32 index = clips.index[static_cast<u32>(clip)];
        if (index < 0) return false;
        grim::sample_anim(model, static_cast<u32>(index), time, character_clip_loops(clip), pose);
        return true;
    };
    auto sample_track = [&](const ClipTrack& track, grim::Pose& pose) {
        if (!sample(track.clip, track.time, pose)) grim::pose_set_bind(model, pose);
        const f32 w = clip_track_weight(track);
        if (w < 1.0f && sample(track.from, track.from_time, from)) grim::blend_poses(from, pose, w, pose);
    };
    sample_track(anim.base, out);
    if (anim.upper_weight <= 0.0f || !anim.upper.started) return;
    sample_track(anim.upper, upper);
    grim::blend_masked(out, upper, upper_mask, anim.upper_weight, out);
}

void character_event(const ClientFrame& frame, const GameEvent& e) {
    CharacterState& s = cs_state();
    const u32 ent = e.entity.index();
    if (ent >= kMaxEntities) return;
    CharacterView& v = s.views[ent];
    switch (e.type) {
        case GameEventType::Spell: {
            const u32 kind = e.flags & kSpellEvKindMask;
            if (kind == kSpellEvCast) {
                v.pending_cast = focus_cast_clip(focus_of(frame, e.id2));
                if (e.id2 && frame.items && e.id2 - 1u < frame.items->count() &&
                    frame.items->at(e.id2 - 1u).slot == ItemSlot::Utility) {
                    v.pending_cast = CharClip::CastThrow;
                }
            } else if (kind == kSpellEvMelee) {
                v.pending_cast = CharClip::Melee;
            } else if (kind == kSpellEvRechargeStart) {
                v.recharge_seconds = static_cast<f32>(e.iparam) / static_cast<f32>(grim::kTickRate);
                v.recharge_item = e.id2;
            }
            break;
        }
        case GameEventType::DamageTaken:
            if (!((e.iparam >> 8) & kDmgEvKilled)) v.pending_flinch = true;
            break;
        case GameEventType::Kill:
            v.death_dir = e.normal;
            v.has_death_dir = true;
            break;
        case GameEventType::Jump: v.pending_jump = true; break;
        case GameEventType::Spawn: v.has_death_dir = false; break;
        case GameEventType::ItemSwitch: {
            const char* sound = focus_draw_sound(focus_of(frame, e.id));
            if (!*sound || !grim::audio_initialized()) break;
            // An enemy behind a wall is only heard: the event says about where.
            Vec3 at = e.position != Vec3() ? e.position : frame.player_origin;
            for (const EntityState& es : frame.entities) {
                if (es.number == ent) at = es.origin;
            }
            const grim::SoundDefId def = grim::sound_def_find(sound);
            grim::PlayParams p = grim::PlayParams::at(at);
            p.entity = ent;
            if (def.valid()) grim::sound_play(def, p);
            break;
        }
        default: break;
    }
}

void character_draw(const ClientFrame& frame, const EntityState& es, f32 dt, const CharacterLook& look) {
    GRIM_PROFILE_COUNTER(g_counter_characters);
    const grim::Model* m = grim::model_data(look.model);
    if (!m || es.number >= kMaxEntities) return;
    CharacterView& v = cs_state().views[es.number];
    grim::ModelInstance inst;
    inst.model = look.model;
    const Vec3 feet = es.origin + Vec3(0.0f, 0.0f, static_cast<f32>(es.mins[2]));
    inst.transform = grim::model_transform(feet, grim::Angles(0.0f, es.angles[1], 0.0f));
    inst.team_color = look.team_color;
    // No character hides in a dark corner (light floor), and her team's edge colour outlines the character (rim
    // light; minions have none).
    inst.rim_color = look.rim_color;
    inst.flags = grim::MODEL_LIGHT_ORIGIN | grim::MODEL_MIN_LIGHT | look.flags;
    inst.light_origin = es.origin;
    if (es.effect_bits & kEfHurt) inst.flags |= grim::MODEL_FULLBRIGHT;  // one-tick hit flash
    const ModelRig* rig = m->skinned() ? rig_of(look.model, *m) : nullptr;
    if (!rig) {
        grim::render_add_model(inst);
        return;
    }
    const FocusClass focus = focus_of(frame, es.held_item);
    character_anim_advance(v.anim, rig->clips, input_of(frame, es, v, focus, dt));
    static grim::Pose pose;
    static grim::Mat4 model_space[grim::kMaxBones];
    static grim::SkinMatrix skin[grim::kMaxBones];
    const u32 bones = m->bone_count();
    character_pose(*m, rig->clips, v.anim, rig->upper, pose);
    const std::span<grim::Mat4> space(model_space, bones);
    grim::compute_model_space(*m, pose, space);
    apply_leg_yaw(*rig, v.anim.leg_yaw, space);
    apply_aim(*rig, character_aim_bend(es.angles[0]), v.anim.aim_weight, space);
    grim::compute_skin_matrices(*m, space, std::span<grim::SkinMatrix>(skin, bones));
    inst.skin = skin;
    inst.skin_count = bones;
    grim::render_add_model(inst);
    draw_focus(frame, es, *rig, *m, space, inst);
}

void character_forget(u32 entity) {
    if (entity < kMaxEntities) cs_state().views[entity] = CharacterView{};
}

void character_preload(const ItemTable& items) {
    if (!cs_state().items_loaded) load_item_models(items);
}

void character_reset() {
    for (CharacterView& v : cs_state().views) v = CharacterView{};
}

void character_reload_items() {
    CharacterState& s = cs_state();
    for (grim::ModelHandle& h : s.items) {
        if (h.valid()) grim::model_release(h);
        h = {};
    }
    s.items_loaded = false;  // the next character drawn loads them
    s.held.clear();
    s.held_loaded = false;
    for (grim::u64& w : s.held_reported) w = 0;
}

void character_shutdown() {
    character_reset();
    character_reload_items();
    cs_state().rig_count = 0;
}

}  // namespace game
