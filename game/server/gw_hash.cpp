// GameWorld::state_hash: a number that changes with anything the simulation of a later tick depends on. Demos store it per
// tick, and two runs of one build must give the same. Every component of GAME_COMPONENTS has its hash function here; all
// hash field by field, because the padding of a struct holds anything.
#include "engine/core/hash.h"
#include "engine/core/profile.h"
#include "game/server/game_system.h"
#include "game/server/gw_internal.h"

namespace game {

namespace {

struct StateHasher {
    grim::Hasher64 h{0x47414D4553544154ull};  // "GAMESTAT"

    template <typename T>
    void one(const T& v) {
        static_assert(std::is_arithmetic_v<T> || std::is_enum_v<T>, "a struct may have padding: hash its fields");
        h.update(&v, sizeof(T));
    }
    void one(const EntityHandle& v) { one(v.value); }
    void one(const Vec3& v) { all(v.x, v.y, v.z); }
    void one(const Angles& v) { all(v.pitch, v.yaw, v.roll); }
    template <typename T, usize N>
    void one(const T (&v)[N]) {
        for (const T& e : v) one(e);
    }
    void one(const PmoveState& v) { h.update(&v, sizeof(v)); }        // 4-byte fields only (pmove.h)
    void one(const PlayerSpellState& v) { h.update(&v, sizeof(v)); }  // explicit padding only (entity_state.h)
    void one(const SunderState& v) { h.update(&v, sizeof(v)); }       // explicit padding only (sunder.h)

    template <typename... T>
    void all(const T&... v) {
        (one(v), ...);
    }
};

void hash_core(StateHasher& s, const EntityCore& e) {
    s.all(e.generation, e.type, e.team, e.flags, e.origin, e.velocity, e.angles, e.mins, e.maxs, e.owner, e.model_id,
          e.next_think, e.effect_bits, e.mode_bits, e.event_seq, e.anim_seq, e.anim_cycle, e.loop_sound);
}

// The command queue is left out: a playback fills it per tick, a running server ahead of time.
void hash_component(StateHasher& s, const PlayerComponent& p) {
    s.all(p.team, p.alive, p.bot, p.pm, p.health, p.ward, p.has_hood, p.held_index, p.last_held_index,
          p.inventory_count, p.inventory, p.item_switch_tick, p.status_end_tick, p.cheats, p.commands_executed);
    s.all(p.gold, p.mode_flags, p.assists, p.mvps, p.round_kills, p.round_damage_from, p.last_enemy_attacker,
          p.last_enemy_damage_tick, p.last_enemy_item);
    s.all(p.spawn_tick, p.death_tick, p.respawn_tick, p.kills, p.deaths, p.damage_dealt, p.damage_taken,
          p.last_attacker, p.next_lava_tick, p.punch_angles, p.forced_angles, p.forced_angles_seq, p.spell);
    s.all(p.archetype, p.signature_charges, p.signature_flags, p.marked_by, p.marked_damage_mult, p.marked_from);
}

void hash_component(StateHasher& s, const MoverComponent& m) {
    s.all(m.state, m.offset, m.move_from, m.move_to, m.move_start_tick, m.move_ticks, m.return_tick, m.open_tick,
          m.health, m.activator, m.blocked_ticks);
}

void hash_component(StateHasher& s, const TriggerComponent& t) { s.all(t.enabled, t.fired, t.next_hurt_tick); }

void hash_component(StateHasher& s, const DummyComponent& d) {
    s.all(d.health, d.ward, d.dead, d.ducked, d.respawn_tick, d.hits, d.total_damage);
}

void hash_component(StateHasher& s, const BreakableComponent& b) { s.all(b.health, b.broken); }

void hash_component(StateHasher& s, const LightComponent& l) { s.all(l.style, l.on); }

void hash_component(StateHasher& s, const DroppedItemComponent& d) {
    s.all(d.item, d.charges, d.reserve, d.resting, d.fresh, d.dropper, d.pickup_tick, d.dropper_lock_until,
          d.spawn_tick, d.rest_tick);
}

void hash_component(StateHasher& s, const ProjectileComponent& p) {
    s.all(p.traj.type, p.traj.start_tick, p.traj.duration, p.traj.gravity, p.traj.base, p.traj.delta, p.owner, p.item,
          p.spell, p.expire_tick, p.predict_id, p.flags, p.radius, p.direct_damage, p.splash_damage, p.splash_radius,
          p.ward_penetration, p.user);
}

void hash_component(StateHasher& s, const MinionComponent& m) {
    s.all(m.kind, m.state, m.dead, m.path_count, m.path_index, m.pressed, m.health, m.owner, m.target, m.state_tick,
          m.end_tick, m.next_think_tick, m.swing_tick, m.next_swing_tick, m.death_tick, m.path_tick, m.dir, m.goal,
          m.path, m.yield_until, m.yield_dir, m.pm);
}

void hash_component(StateHasher& s, const BarrierComponent& b) {
    s.all(b.base, b.half, b.health, b.start_tick, b.rise_ticks, b.end_tick, b.free_tick, b.signature, b.broken, b.item,
          b.dissolve_ticks, b.weak_type, b.walkable, b.weak_mult);
}

}  // namespace

u64 GameWorld::state_hash() const {
    GRIM_PROFILE_SCOPE("state hash");
    StateHasher s;
    s.all(tick_, rng_seed_, move_vars_hash(move_vars_), game_rules_hash(rules_), entities_.live_count(), spawn_cursor_);
    const u32 hw = entities_.high_water();
    for (u32 i = 0; i < hw; ++i) {
        const EntityCore& e = entities_.at(i);
        if (e.type == EntityType::None) continue;
        s.one(i);
        hash_core(s, e);
#define GAME_POOL_HASH(type, capacity, name) \
    if (const type* c = name##_.get(i)) hash_component(s, *c);
        GAME_COMPONENTS(GAME_POOL_HASH)
#undef GAME_POOL_HASH
    }
    s.one(config_strings_.hash());
    if (game_rules_sunder(rules_)) s.one(sunder_);
    for (u32 i = 0; i < game_system_count(); ++i) {
        const GameSystem& system = game_system(i);
        if (system.on_state_hash) system.on_state_hash(*this, s.h, system.user);
    }
    return s.h.digest();
}

}  // namespace game
