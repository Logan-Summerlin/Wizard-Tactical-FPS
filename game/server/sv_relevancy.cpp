// What a client is told (see sv_relevancy.h).
#include "game/server/sv_relevancy.h"

#include <cmath>
#include <cstring>
#include <new>

#include "engine/core/memory.h"
#include "engine/core/profile.h"
#include "game/shared/damage.h"
#include "game/shared/effect_events.h"
#include "game/shared/sunder.h"

namespace game {

namespace {

constexpr f32 kSpellRadius = 2048.0f;  // casts, impacts, doors: how far their sound and light tell of them
constexpr f32 kStepRadius = 1400.0f;   // steps, jumps, landings, splashes, items: the loudest of their sounds
constexpr f32 kVoiceRadius = 1400.0f;  // a character's voice
constexpr f32 kDrawRadius = 600.0f;    // a focus is drawn
// A sound is placed on a grid of a sixteenth of its distance: about five degrees, as well as an ear can tell.
constexpr f32 kMinSoundGrid = 16.0f;
constexpr f32 kMaxSoundGrid = 64.0f;
constexpr f32 kRadarGrid = 32.0f;  // a pixel or two on the radar; within the margins of CharacterSight

Vec3 snap(Vec3 p, f32 grid) {
    const auto cell = [grid](f32 v) { return (std::floor(v / grid) + 0.5f) * grid; };
    return Vec3(cell(p.x), cell(p.y), cell(p.z));
}

bool is_character_type(u8 type) {
    return type == static_cast<u8>(EntityType::Player) || type == static_cast<u8>(EntityType::Minion);
}

grim::Bounds entity_bounds(const EntityState& e) {
    Vec3 mins(static_cast<f32>(e.mins[0]), static_cast<f32>(e.mins[1]), static_cast<f32>(e.mins[2]));
    Vec3 maxs(static_cast<f32>(e.maxs[0]), static_cast<f32>(e.maxs[1]), static_cast<f32>(e.maxs[2]));
    if (!(maxs.x > mins.x) || !(maxs.y > mins.y) || !(maxs.z > mins.z)) {
        mins = Vec3(-16.0f);
        maxs = Vec3(16.0f);
    }
    return grim::Bounds(e.origin + mins, e.origin + maxs);
}

// The state without what the other side sees on its radar: that they have spotted or marked one of us is theirs to know.
void hide_enemy_marks(EntityState& e, u8 reader_team) {
    constexpr u16 kTeamBits = kMbSpottedByCovenant | kMbSpottedByWardens | kMbMarkedByCovenant | kMbMarkedByWardens;
    const u16 readable = static_cast<u16>(mode_bit_spotted_by(reader_team) | mode_bit_marked_by(reader_team));
    e.mode_bits = static_cast<u16>(e.mode_bits & (~kTeamBits | readable));
}

// An enemy on the radar only: a dot, and what a teammate would call out.
void reduce_to_radar(EntityState& e) {
    e.origin = snap(e.origin, kRadarGrid);
    e.velocity = Vec3();
    for (f32& a : e.angles) a = 0.0f;
    e.effect_bits &= static_cast<u16>(kEfTeleport | kEfOnGround);
    e.mode_bits &= static_cast<u16>(kMbSpottedByCovenant | kMbSpottedByWardens);
    e.anim_cycle = 0;
    e.duck_frac = 0;
    e.event_type = e.event_parm = e.event_seq = 0;
}

}  // namespace

bool replicated_type(const EntityState& s) {
    switch (static_cast<EntityType>(s.type)) {
        case EntityType::Info:
        case EntityType::Trigger:
        case EntityType::Light: return s.model_id != 0;
        // Glows and flames: the client draws them from the map (cl_map_fx.h). One with a brush model (a fog
        // volume) is sent, because prediction must know that it is not solid.
        case EntityType::Effect: return s.brush_model >= 0;
        case EntityType::Sound: return s.loop_sound != 0;  // silent, or a loop the client plays from the map
        default: return true;
    }
}

// ---- The world ----

Relevancy::Relevancy() {
    states_ = static_cast<EntityState*>(grim::mem_alloc(sizeof(EntityState) * kMaxEntities, 16, grim::MemTag::Network));
    valid_ = static_cast<u8*>(grim::mem_alloc(kMaxEntities, 16, grim::MemTag::Network));
    clusters_ = static_cast<grim::ClusterCache*>(
        grim::mem_alloc(sizeof(grim::ClusterCache) * kMaxEntities, 16, grim::MemTag::Network));
    for (u32 i = 0; i < kMaxEntities; ++i) {
        new (&states_[i]) EntityState();
        new (&clusters_[i]) grim::ClusterCache();
    }
    std::memset(valid_, 0, kMaxEntities);
}

Relevancy::~Relevancy() {
    grim::mem_free(states_);
    grim::mem_free(valid_);
    grim::mem_free(clusters_);
}

void Relevancy::reset(const GameWorld& w) {
    for (u32 i = 0; i < kMaxEntities; ++i) clusters_[i].clear();
    sight_.reset(w);
    high_ = 0;
    present_count_ = 0;
}

void Relevancy::begin_tick(const GameWorld& w, bool pvs, bool occlusion) {
    pvs_ = pvs;
    occlusion_ = occlusion;
    const u32 high_water = w.entities().high_water();
    high_ = high_water < kMaxEntities ? high_water : kMaxEntities;
    present_count_ = 0;
    valid_[0] = 0;
    for (u32 i = 1; i < high_; ++i) {
        const bool valid = w.entities().at(i).type != EntityType::None && w.fill_entity_state(i, states_[i]) &&
                           replicated_type(states_[i]);
        valid_[i] = valid ? u8{1} : u8{0};
        if (valid) present_[present_count_++] = static_cast<u16>(i);
    }
}

// ---- The client ----

void Relevancy::add_eye(const GameWorld& w, u32 slot, Vec3 eye, Vec3 body) {
    i32 cluster = w.bsp().cluster_for_point(eye);
    if (cluster < 0) cluster = w.bsp().cluster_for_point(body);  // the eye touches a wall
    eye_slot_[eye_count_] = slot;
    eye_[eye_count_] = eye;
    cluster_[eye_count_] = cluster;
    cull_pvs_ = (eye_count_ == 0 || cull_pvs_) && cluster >= 0;
    ++eye_count_;
}

// A living player looks with their own eyes, a dead one of a team with those of every living teammate, and with those
// of the corpse only while nobody is left.
void Relevancy::find_eyes(const GameWorld& w, const PlayerState& ps) {
    if (!ps.alive && ps.team != kTeamNone) {
        for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
            const u32 i = GameWorld::player_entity_index(slot);
            if (i >= high_ || !valid_[i] || slot == ps.slot) continue;
            const EntityState& e = states_[i];
            if (e.team != ps.team || (e.effect_bits & (kEfDead | kEfHidden))) continue;
            add_eye(w, slot, e.origin + Vec3(0.0f, 0.0f, e.duck_frac > 127 ? kEyeOffsetDuck : kEyeOffsetStand),
                    e.origin);
        }
    }
    if (eye_count_ == 0) {
        add_eye(w, ps.slot, ps.pm.origin + Vec3(0.0f, 0.0f, pmove_hull_eye_offset(ps.pm)), ps.pm.origin);
    }
    cull_pvs_ = cull_pvs_ && pvs_;
}

bool Relevancy::in_pvs(const GameWorld& w, u32 index) {
    return !cull_pvs_ || clusters_[index].visible_from(w.bsp(), cluster_, eye_count_, entity_bounds(states_[index]));
}

bool Relevancy::place_visible(const GameWorld& w, i32 cluster) const {
    if (eye_count_ == 0) return false;
    if (!cull_pvs_) return true;
    for (u32 i = 0; i < eye_count_; ++i) {
        if (w.bsp().cluster_visible(cluster_[i], cluster)) return true;
    }
    return false;
}

f32 Relevancy::distance_to(Vec3 at) const {
    f32 best = 1e30f;
    for (u32 i = 0; i < eye_count_; ++i) best = grim::min(best, grim::length(at - eye_[i]));
    return best;
}

Relevancy::Tier Relevancy::tier_of(const GameWorld& w, u32 index) {
    const EntityState& e = states_[index];
    // Collision for prediction: movers, walls and breakables, and the Barriers players conjure.
    if (index == own_ || (e.brush_model >= 0 && e.solid == static_cast<u8>(SolidKind::BrushModel)) ||
        static_cast<EntityType>(e.type) == EntityType::Barrier) {
        return Tier::Seen;
    }
    if (eye_count_ == 0) return Tier::Unknown;  // no player, no eyes
    const bool player = static_cast<EntityType>(e.type) == EntityType::Player;
    if (player && team_ != kTeamNone && e.team == team_) return Tier::Seen;
    if (e.mode_bits & mode_bit_marked_by(team_)) return Tier::Seen;  // a Hex Mark shows its target through walls
    if (!in_pvs(w, index)) return Tier::Unknown;
    const bool lives = is_character_type(e.type) && !(e.effect_bits & kEfDead);
    // A channel reaches round the corner its caster stands behind, and is heard as long as it lasts.
    if (!occlusion_ || !lives || (e.effect_bits & kEfSpellChanneling)) return Tier::Seen;
    if (e.team != kTeamNone && e.team == team_) return Tier::Seen;  // the team's minions
    for (u32 i = 0; i < eye_count_; ++i) {
        if (sight_.may_see(w, eye_slot_[i], index)) return Tier::Seen;
    }
    return (e.mode_bits & mode_bit_spotted_by(team_)) ? Tier::Radar : Tier::Unknown;
}

void Relevancy::view_as(const GameWorld& w, const PlayerState* ps) {
    GRIM_PROFILE_SCOPE("relevancy");
    own_ = ps ? GameWorld::player_entity_index(ps->slot) : 0;
    team_ = ps ? ps->team : static_cast<u8>(kTeamNone);
    eye_count_ = 0;
    cull_pvs_ = false;
    if (ps) find_eyes(w, *ps);
    told_count_ = 0;
    for (Tier& tier : tier_) tier = Tier::Unknown;
    for (u32 k = 0; k < present_count_ && told_count_ < kMaxSnapshotEntities; ++k) {
        const u32 i = present_[k];
        tier_[i] = tier_of(w, i);
        if (tier_[i] == Tier::Unknown || i == own_) continue;  // the own player is in the PlayerState
        SnapshotEntity& out = told_[told_count_++];
        out.number = static_cast<u16>(i);
        out.state = states_[i];
        hide_enemy_marks(out.state, team_);
        if (tier_[i] == Tier::Radar) reduce_to_radar(out.state);
    }
}

// ---- Events ----

bool Relevancy::knows(EntityHandle h) const {
    return h.index() != 0 && h.index() < kMaxEntities && tier_[h.index()] == Tier::Seen;
}

bool Relevancy::is_ally(EntityHandle h) const {
    const u32 i = h.index();
    return is_own(h) || (i != 0 && i < high_ && valid_[i] && team_ != kTeamNone && states_[i].team == team_);
}

// Whether the client sees the place of the event or is in earshot of it. An event at no place is known only with its
// entity.
bool Relevancy::place_known(const GameWorld& w, const PlacedEvent& placed) const {
    const Vec3 at = placed.event.position;
    if (at == Vec3()) return false;
    return distance_to(at) <= kSpellRadius || place_visible(w, placed.cluster);
}

// Whether a sound at `at` reaches an ear of the client; `e` then tells about where it is.
bool Relevancy::hear(Vec3 at, f32 radius, GameEvent* e) const {
    const f32 distance = distance_to(at);
    if (distance > radius) return false;
    f32 grid = kMinSoundGrid;
    while (grid < kMaxSoundGrid && grid * 16.0f < distance) grid *= 2.0f;
    e->position = snap(at, grid);
    return true;
}

// Steps, jumps, landings, splashes: of an entity the client does not see they are sounds, without a name.
bool Relevancy::tell_step(GameEvent* e) const {
    if (knows(e->entity)) return true;
    if (e->type == GameEventType::Footstep && e->iparam == 0) return false;  // silent: nothing to hear
    if (!hear(e->position, kStepRadius, e)) return false;
    e->entity = e->other = kNullEntity;
    if (e->type != GameEventType::Land) e->fparam = 0.0f;  // the speed
    return true;
}

// What the round tells: announcements are for everyone, the rest is for one side or one player.
bool Relevancy::tell_mode_event(const GameWorld& w, const PlacedEvent& placed, GameEvent* e) const {
    switch (static_cast<ModeEventKind>(e->flags)) {
        case ModeEventKind::Reward:
        case ModeEventKind::Bought:
        case ModeEventKind::Sold:
        case ModeEventKind::BuyRefused: return is_own(e->entity);
        case ModeEventKind::SeedDropped:
        case ModeEventKind::SeedTaken:
        case ModeEventKind::SeedReturned: return team_ == kTeamCovenant;
        case ModeEventKind::PlantStart:
        case ModeEventKind::PlantCancel:
        case ModeEventKind::SealCancel: return is_ally(e->entity);
        case ModeEventKind::SealStart:  // the Covenant is warned, wherever they are
            if (is_ally(e->entity)) return true;
            e->entity = named(e->entity);
            return team_ == kTeamCovenant;
        case ModeEventKind::Planted:
        case ModeEventKind::Sealed:
            // Everyone hears at which Nexus; where in it is for the Wardens to find.
            if (team_ != kTeamCovenant && !place_known(w, placed)) e->position = Vec3();
            e->entity = named(e->entity);
            return true;
        default: return true;
    }
}

bool Relevancy::tell_spell_event(const GameWorld& w, const PlacedEvent& placed, GameEvent* e) const {
    switch (e->flags & kSpellEvKindMask) {
        // For the caster's own screen and speakers.
        case kSpellEvDryFire:
        case kSpellEvStatus:
        case kSpellEvHeal: return is_own(e->entity);
        case kSpellEvSignature:
            if (e->iparam != kSignatureEvCast) return is_own(e->entity);
            break;
        // They move a body or a projectile the client draws, and make no sound.
        case kSpellEvRechargeStart:
        case kSpellEvRechargeDone:
        case kSpellEvChargeStart:
        case kSpellEvChargeCancel:
        case kSpellEvChannelStop: return knows(e->entity);
        case kSpellEvProjectile:
        case kSpellEvFizzle: return knows(e->entity) || knows(e->other);
        default: break;
    }
    // Loud and bright: a cast tells of its caster.
    if (!knows(e->entity) && !place_known(w, placed)) return false;
    e->other = named(e->other);
    if ((e->flags & kSpellEvKindMask) == kSpellEvMelee) e->fparam2 = 0.0f;  // the damage
    return true;
}

// The victim learns everything, the attacker that they hit, and who sees or hears the victim that it was hurt.
bool Relevancy::tell_damage(const GameWorld& w, const PlacedEvent& placed, GameEvent* e) const {
    if (is_own(e->entity)) return true;
    const bool own_hit = is_own(e->other);
    if (!own_hit && !knows(e->entity)) {
        const u32 i = e->entity.index();
        const bool speaks = i < high_ && valid_[i] && is_character_type(states_[i].type);
        if (!speaks || !hear(states_[i].origin, kVoiceRadius, e)) return false;
    } else if (!own_hit && !is_ally(e->entity) && !place_visible(w, placed.cluster)) {
        return false;  // a wall or a Barrier, which everyone knows, far away
    }
    // How much it hurt, and what is left of a ward, is the victim's to know.
    constexpr i32 kPublicFlags = kDmgEvHeadshot | kDmgEvKilled | kDmgEvSelf | kDmgEvFriendly;
    const i32 group = own_hit ? (e->iparam & 0xFF) : 0;
    e->iparam = group | (((e->iparam >> 8) & kPublicFlags) << 8);
    e->fparam = e->fparam2 = 0.0f;
    if (!own_hit) {
        e->other = named(e->other);
        e->normal = Vec3();
        e->id = 0;
        e->id2 = 0;
    }
    return true;
}

bool Relevancy::tell_event(const GameWorld& w, const PlacedEvent& placed, GameEvent* out) const {
    *out = placed.event;
    GameEvent* e = out;
    if (!is_own(e->entity)) e->command = 0;  // only the caster's client compares it with what it has shown
    if (is_own(e->entity) && e->type != GameEventType::Mode) return true;
    switch (e->type) {
        case GameEventType::LightStyle: return true;
        case GameEventType::Message: return !e->other.valid() || is_own(e->other);
        case GameEventType::Kill:
            // Everyone reads who killed whom; where is for those who see or hear it.
            if (is_own(e->other) || knows(e->entity) || place_known(w, placed)) return true;
            e->position = Vec3();
            e->normal = Vec3();
            return true;
        case GameEventType::Mode: return tell_mode_event(w, placed, e);
        case GameEventType::Spell: return tell_spell_event(w, placed, e);
        case GameEventType::DamageTaken: return tell_damage(w, placed, e);
        case GameEventType::Footstep:
        case GameEventType::Jump:
        case GameEventType::Land:
        case GameEventType::Water: return tell_step(e);
        case GameEventType::ItemPickup:
        case GameEventType::ItemDrop:
            if (knows(e->entity)) return true;
            e->id = 0;  // which item
            return tell_step(e);
        case GameEventType::ItemSwitch: {
            if (knows(e->entity)) return true;
            const u32 i = e->entity.index();
            if (i >= high_ || !valid_[i] || !hear(states_[i].origin, kDrawRadius, e)) return false;
            e->entity = kNullEntity;
            e->id2 = 0;  // what was held before
            e->iparam = 0;
            return true;
        }
        case GameEventType::Spawn:
        case GameEventType::Teleport:
        case GameEventType::Use: return knows(e->entity) && (is_own(e->other) || !e->other.valid());
        default: break;
    }
    // Sounds, effects, impacts, movers: whoever sees the place or is in earshot.
    if (!e->entity.valid() && e->position == Vec3()) return true;  // of nobody and at no place: for everyone
    if (!knows(e->entity) && !place_known(w, placed)) return false;
    if (e->type == GameEventType::Impact) {
        const u32 i = e->entity.index();
        const bool body = i != 0 && i < high_ && valid_[i] && is_character_type(states_[i].type);
        // Sparks on a body behind a wall: nobody sees them but the one who shot it.
        if (body && !knows(e->entity) && !is_own(e->other)) return false;
        e->fparam = 0.0f;  // the damage
        if (!is_own(e->other)) e->iparam = 0;
    }
    e->entity = named(e->entity);
    e->other = named(e->other);
    return true;
}

}  // namespace game
