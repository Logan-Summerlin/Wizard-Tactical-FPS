// Barriers on the server (see sv_barrier.h; docs/design/archetypes.md 2, arsenal-v2.md 2.10).
#include "game/server/sv_barrier.h"

#include "game/server/sv_archetypes.h"
#include "game/server/sv_combat.h"

namespace game {

namespace {

constexpr f32 kRiftClearance = 64.0f;  // a barrier keeps this far from the planted Rift (its Seal range)
constexpr f32 kSeedClearance = 16.0f;  // and this far from a dropped seed

bool boxes_overlap(const grim::Bounds& a, Vec3 mins, Vec3 maxs) {
    return a.mins.x < maxs.x && a.maxs.x > mins.x && a.mins.y < maxs.y && a.maxs.y > mins.y && a.mins.z < maxs.z &&
           a.maxs.z > mins.z;
}

// A barrier must not cover a living character, the dropped seed or the planted Rift's Seal range.
bool barrier_clear(const GameWorld& w, const grim::Bounds& box) {
    const u32 hw = w.entities().high_water();
    for (u32 i = 0; i < hw; ++i) {
        const EntityCore& e = w.entities().at(i);
        const bool character = e.type == EntityType::Player || e.type == EntityType::Minion;
        if (!character || e.has(kEntDead) || !e.has(kEntSolid)) continue;
        if (e.type == EntityType::Player && (!w.players().get(i) || !w.players().get(i)->alive)) continue;
        if (boxes_overlap(box, e.origin + e.mins, e.origin + e.maxs)) return false;
    }
    const EntityCore* seed = w.entity(w.sunder().seed);
    if (!seed) return true;
    const bool rift = (seed->mode_bits & kMbRiftPlanted) != 0;
    const f32 m = rift ? kRiftClearance : kSeedClearance;
    return !boxes_overlap(box, seed->origin - Vec3(m, m, m), seed->origin + Vec3(m, m, rift ? 128.0f : m));
}

// The barrier's height at `tick`: it rises over rise_ticks, then stands.
f32 barrier_height(const BarrierComponent& b, u32 tick) {
    const f32 full = b.half.z * 2.0f;
    if (b.rise_ticks == 0 || tick >= b.start_tick + b.rise_ticks) return full;
    return full * static_cast<f32>(tick - b.start_tick + 1u) / static_cast<f32>(b.rise_ticks);
}

void play_end_sound(GameWorld& w, EntityHandle eh, const BarrierComponent& b) {
    if (b.signature > 0) {
        // The Wizard's: its signature's sound, registered when first needed.
        const SignatureDef& sig = sv_archetypes().signature(b.signature - 1u);
        if (!sig.end_sound.empty()) {
            combat_sound_event(w, eh, w.config_strings().sound_index(sig.end_sound.view()), b.base);
        }
        return;
    }
    combat_sound_event(w, eh, b.end_sound, b.base);
}

}  // namespace

bool sv_barrier_placement(const GameWorld& world, f32 range, Vec3 size, Vec3 eye, Vec3 forward, BarrierPlacement* out) {
    if (!barrier_placement(world.collision(), range, size, world.move_vars().standable_normal, eye, forward, out)) {
        return false;
    }
    const f32 height = out->half.z * 2.0f;
    const grim::Bounds box(out->base - Vec3(out->half.x, out->half.y, 0.0f),
                           out->base + Vec3(out->half.x, out->half.y, height));
    return barrier_clear(world, box);
}

EntityHandle sv_barrier_spawn(GameWorld& world, const BarrierSpawn& spawn) {
    const EntityHandle eh =
        world.barriers().size() < kMaxBarriers ? world.spawn_entity(EntityType::Barrier, spawn.classname) : kNullEntity;
    BarrierComponent* b = eh ? world.barriers().add(eh.index()) : nullptr;
    if (!b) {
        if (eh) world.free_entity(eh);
        return kNullEntity;
    }
    const u32 dissolve = seconds_to_ticks(spawn.dissolve_time);
    *b = BarrierComponent{};
    b->base = spawn.place.base;
    b->half = spawn.place.half;
    b->health = spawn.health;
    b->max_health = spawn.health;
    b->start_tick = world.tick();
    b->rise_ticks = seconds_to_ticks(spawn.rise_time);
    b->end_tick = world.tick() + seconds_to_ticks(spawn.duration);
    b->free_tick = b->end_tick + dissolve + 1u;
    b->signature = spawn.signature;
    b->item = spawn.item;
    b->end_sound = spawn.end_sound;
    b->dissolve_ticks = dissolve;
    b->weak_type = spawn.weak_type;
    b->weak_mult = spawn.weak_mult;
    b->walkable = spawn.walkable;
    EntityCore& e = *world.entity(eh);
    e.flags = static_cast<u16>(e.flags | kEntSolid | kEntDamageable);
    e.team = spawn.team;
    e.owner = spawn.owner;
    e.angles = Angles(0.0f, spawn.place.yaw, 0.0f);
    e.model_id = spawn.model_id;
    return eh;
}

void sv_barrier_down(GameWorld& world, EntityHandle barrier) {
    EntityCore* e = world.entity(barrier);
    BarrierComponent* b = world.barriers().get(barrier.index());
    if (!e || !b) return;
    e->flags = static_cast<u16>((e->flags & ~(kEntSolid | kEntDamageable)) | kEntDead);
    e->effect_bits |= kEfDead;
    b->end_tick = world.tick();
    b->free_tick = world.tick() + b->dissolve_ticks + 1u;
    play_end_sound(world, barrier, *b);
}

void sv_barriers_run(GameWorld& world) {
    if (world.barriers().size() == 0) return;
    const u32 tick = world.tick();
    const u32 hw = world.entities().high_water();
    for (u32 i = 0; i < hw; ++i) {
        BarrierComponent* b = world.barriers().get(i);
        if (!b || !world.entities().live(i)) continue;
        const EntityHandle eh = world.entities().handle_of(i);
        EntityCore& e = world.entities().at(i);
        if (tick >= b->free_tick) {
            world.free_entity(eh);
            continue;
        }
        if (!(e.effect_bits & kEfDead) && (b->broken || tick >= b->end_tick)) sv_barrier_down(world, eh);
        const f32 full = b->half.z * 2.0f;
        f32 height = barrier_height(*b, tick);
        if (e.effect_bits & kEfDead) {
            const u32 sink = b->free_tick - b->end_tick;
            height = full * (1.0f - static_cast<f32>(tick - b->end_tick) / static_cast<f32>(sink > 0 ? sink : 1u));
        }
        // The model's base sinks below the floor; the solid box is the part above it.
        e.origin = b->base + Vec3(0.0f, 0.0f, height - full);
        e.mins = Vec3(-b->half.x, -b->half.y, full - height);
        e.maxs = Vec3(b->half.x, b->half.y, full);
    }
}

EntityHandle sv_barrier_of(const GameWorld& world, EntityHandle owner, u16 item_plus_one) {
    if (!item_plus_one || world.barriers().size() == 0) return kNullEntity;
    const u32 hw = world.entities().high_water();
    for (u32 i = 0; i < hw; ++i) {
        const BarrierComponent* b = world.barriers().get(i);
        if (!b || !world.entities().live(i) || b->item != item_plus_one) continue;
        const EntityCore& e = world.entities().at(i);
        if (e.owner == owner && !(e.effect_bits & kEfDead)) return world.entities().handle_of(i);
    }
    return kNullEntity;
}

}  // namespace game
