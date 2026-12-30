// Sunder objectives: the Rift Seed (carrier, drops, returns), the plant and Seal channels, the eruption and radar
// spotting.
#include "engine/core/log.h"
#include "engine/core/profile.h"
#include "game/server/sv_spell.h"
#include "game/server/sv_sunder_internal.h"

namespace game {

namespace {

constexpr f32 kChannelMaxDisplacement = 8.0f;          // u from where the channel started (4.5)
constexpr f32 kSealRange = 64.0f;                      // horizontal distance to the Rift (4.7)
constexpr f32 kSeedSafeSampleSeconds = 0.5f;           // 4.4
constexpr f32 kSeedRestTimeout = 10.0f;                // a dropped seed not at rest by then returns
constexpr f32 kWorldFloor = -16384.0f;                 // below this a seed has fallen out of the map
constexpr u32 kSpotIntervalTicks = 6;                  // ~10 Hz
constexpr f32 kSpotFovCos = 0.5f;                      // 120 degree field of view (cos 60)
constexpr u64 kSeedStreamKey = 0x5345454443415252ull;  // "SEEDCARR"

const SunderRules& rules_of(const GameWorld& w) { return w.rules().sunder; }

Vec3 feet_of(const PlayerComponent& p) { return Vec3(p.pm.origin.x, p.pm.origin.y, pmove_feet_z(p.pm)); }
Vec3 eye_of(const PlayerComponent& p) { return p.pm.origin + Vec3(0.0f, 0.0f, pmove_hull_eye_offset(p.pm)); }

bool holds_item(const PlayerComponent& p, u16 item_plus_one) {
    return item_plus_one && p.held_index < p.inventory_count && p.inventory[p.held_index] == item_plus_one - 1u;
}

// On the ground of the world itself: not on a mover, a ladder, another player or in deep water.
bool on_solid_ground(const PlayerComponent& p) {
    return pmove_on_ground(p.pm) && p.pm.ground_model == 0 && !(p.pm.flags & kPmOnLadder) && p.pm.water_level < 2;
}

char nexus_at_feet(const GameWorld& w, const PlayerComponent& p) {
    const Vec3 f = feet_of(p);
    return w.nexus_site_at(grim::Bounds(f - Vec3(1.0f, 1.0f, 0.0f), f + Vec3(1.0f, 1.0f, 8.0f)));
}

bool displaced(const SunderState& s, const PlayerComponent& p) {
    return grim::length(feet_of(p) - s.channel_origin) > kChannelMaxDisplacement;
}

const EntityCore* rift_entity(const GameWorld& w) {
    const EntityCore* e = w.entity(w.sunder().seed);
    return e && e->type == EntityType::RiftSeed ? e : nullptr;
}

bool can_seal_from(const GameWorld& w, const PlayerComponent& p) {
    const EntityCore* rift = rift_entity(w);
    if (!rift || !on_solid_ground(p)) return false;
    if (grim::length2d(p.pm.origin - rift->origin) > kSealRange) return false;
    return w.path_clear(eye_of(p), rift->origin + Vec3(0.0f, 0.0f, 12.0f));
}

void set_channel_flags(GameWorld& w, u32 slot, u16 flags) {
    PlayerComponent* p = w.player(slot);
    if (!p) return;
    p->mode_flags = static_cast<u16>((p->mode_flags & ~(kModeRooted | kModePlanting | kModeSealing)) | flags);
    EntityCore& e = w.entities().at(GameWorld::player_entity_index(slot));
    e.mode_bits = static_cast<u16>(flags ? (e.mode_bits | kMbChannelling) : (e.mode_bits & ~kMbChannelling));
}

void start_plant(GameWorld& w, u32 slot) {
    SunderState& s = w.sunder();
    const PlayerComponent* p = w.player(slot);
    s.planter = static_cast<u8>(slot + 1);
    s.plant_start_tick = w.tick();
    s.channel_origin = feet_of(*p);
    set_channel_flags(w, slot, kModeRooted | kModePlanting);
    sunder_event(w, ModeEventKind::PlantStart, w.player_handle(slot));
}

void start_seal(GameWorld& w, u32 slot) {
    SunderState& s = w.sunder();
    const PlayerComponent* p = w.player(slot);
    s.sealer = static_cast<u8>(slot + 1);
    s.seal_start_tick = w.tick();
    s.seal_progress_base = s.seal_progress;
    s.seal_rate = sunder_seal_rate(rules_of(w), (p->mode_flags & kModeHasSigil) != 0);
    s.channel_origin = feet_of(*p);
    set_channel_flags(w, slot, kModeRooted | kModeSealing);
    sunder_event(w, ModeEventKind::SealStart, w.player_handle(slot));
}

void complete_plant(GameWorld& w, u32 slot) {
    SunderState& s = w.sunder();
    PlayerComponent* p = w.player(slot);
    const char site = nexus_at_feet(w, *p);
    const Vec3 at = feet_of(*p);
    const i32 index = w.find_inventory_item(slot, static_cast<u16>(sunder_seed_item(w) - 1u));
    if (index >= 0) w.remove_inventory_item(slot, static_cast<u32>(index));
    set_channel_flags(w, slot, 0);
    s.planter = 0;
    const EntityHandle rift = w.spawn_entity(EntityType::RiftSeed, "rift_planted");
    if (EntityCore* e = w.entity(rift)) {
        e->origin = at;
        e->team = kTeamCovenant;
        e->mins = Vec3(-12.0f, -12.0f, 0.0f);
        e->maxs = Vec3(12.0f, 12.0f, 24.0f);
        e->mode_bits = kMbRiftPlanted;
    }
    s.seed = rift;
    s.rift_site = site ? site : 'A';
    s.round_planter = static_cast<u8>(slot + 1);
    s.phase = MatchPhase::RiftPlanted;
    s.phase_end_tick = 0;
    s.rift_end_tick = w.tick() + sunder_ticks(rules_of(w).rift_timer);
    sunder_give_gold(w, slot, static_cast<i32>(rules_of(w).plant_reward), RewardReason::Plant);
    if (GameEvent* ev = sunder_event(w, ModeEventKind::Planted, w.player_handle(slot))) {
        ev->iparam = static_cast<i32>(static_cast<u8>(s.rift_site));
        ev->position = at;
    }
    game_log(w, grim::LogLevel::Info, "sunder: the Rift Seed is planted at Nexus %c", s.rift_site);
}

// The seed back to a safe place.
void return_seed(GameWorld& w, EntityCore& e) {
    SunderState& s = w.sunder();
    Vec3 to = s.seed_safe_origin;
    if (!s.seed_safe_valid) {
        to = e.origin;
        for (u32 i = 0; i < w.spawn_point_count(); ++i) {
            if (w.spawn_point(i).team == kTeamCovenant) {
                to = w.spawn_point(i).origin;
                break;
            }
        }
    }
    e.origin = to;
    e.velocity = Vec3();
    e.flags |= kEntTeleported;
    e.effect_bits ^= kEfTeleport;
    if (DroppedItemComponent* d = w.dropped_items().get(s.seed.index())) {
        d->resting = false;
        d->rest_tick = 0;
        d->spawn_tick = w.tick();
    }
    if (GameEvent* ev = sunder_event(w, ModeEventKind::SeedReturned, kNullEntity)) ev->position = to;
}

bool seed_in_hazard(const GameWorld& w, const EntityCore& e, const DroppedItemComponent& d) {
    if (e.origin.z < kWorldFloor) return true;
    const u32 contents = w.collision().point_contents(e.origin + Vec3(0.0f, 0.0f, 2.0f));
    if (contents & (grim::gbsp::kContentsLava | grim::gbsp::kContentsSlime)) return true;
    return !d.resting && w.tick() - d.spawn_tick > sunder_ticks(kSeedRestTimeout);
}

// The dropped seed entity, or kNullEntity (also finds a seed the world dropped by `drop`).
EntityHandle find_dropped_seed(const GameWorld& w, u16 seed) {
    const u32 hw = w.entities().high_water();
    for (u32 i = 0; i < hw; ++i) {
        const DroppedItemComponent* d = w.dropped_items().get(i);
        if (d && d->item == seed && w.entities().live(i)) return w.entities().handle_of(i);
    }
    return kNullEntity;
}

void mark_carrier(GameWorld& w, i32 carrier) {
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        if (!w.player(slot)) continue;
        EntityCore& e = w.entities().at(GameWorld::player_entity_index(slot));
        e.mode_bits = static_cast<u16>(static_cast<i32>(slot) == carrier ? (e.mode_bits | kMbSeedCarrier)
                                                                         : (e.mode_bits & ~kMbSeedCarrier));
    }
}

}  // namespace

// ---- The seed ----

i32 sunder_seed_carrier(const GameWorld& w) {
    const u16 seed = sunder_seed_item(w);
    if (!seed) return -1;
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const PlayerComponent* p = w.player(slot);
        if (p && p->alive && w.find_inventory_item(slot, static_cast<u16>(seed - 1u)) >= 0) {
            return static_cast<i32>(slot);
        }
    }
    return -1;
}

void sunder_assign_seed(GameWorld& w) {
    const u16 seed = sunder_seed_item(w);
    if (!seed) return;
    u32 candidates[kMaxPlayers];
    u32 n = 0;
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const PlayerComponent* p = w.player(slot);
        if (p && p->alive && p->team == kTeamCovenant) candidates[n++] = slot;
    }
    if (n == 0) return;
    // The match stream keyed by the round number: demos and logs reproduce the choice (4.1).
    grim::Rng rng = w.rng(kSeedStreamKey, w.sunder().round_number);
    const u32 slot = candidates[rng.next_below(n)];
    if (w.add_inventory_item(slot, static_cast<u16>(seed - 1u)) >= 0) {
        sunder_event(w, ModeEventKind::SeedTaken, w.player_handle(slot));
    }
}

void sunder_drop_carried(GameWorld& w, u32 slot) {
    const PlayerComponent* p = w.player(slot);
    if (!p) return;
    const u16 seed = sunder_seed_item(w);
    for (i32 i = static_cast<i32>(p->inventory_count) - 1; i >= 0; --i) {
        const u16 item = p->inventory[i];
        const ItemSlot cls = w.items().at(item).slot;
        if (cls != ItemSlot::Primary && cls != ItemSlot::Secondary && cls != ItemSlot::Objective) continue;
        const EntityHandle dropped = w.drop_inventory_item(slot, static_cast<u32>(i), false);
        if (dropped && seed && item == seed - 1u) {
            w.sunder().seed = dropped;
            if (GameEvent* ev = sunder_event(w, ModeEventKind::SeedDropped, w.player_handle(slot))) {
                ev->position = w.entity(dropped)->origin;
            }
        }
    }
}

void sunder_run_seed(GameWorld& w) {
    SunderState& s = w.sunder();
    if (s.phase == MatchPhase::RiftPlanted) {
        mark_carrier(w, -1);
        return;
    }
    const u16 seed = sunder_seed_item(w);
    if (!seed) return;
    const i32 carrier = sunder_seed_carrier(w);
    mark_carrier(w, carrier);
    if (carrier >= 0) {
        if (s.seed.valid()) {
            s.seed = kNullEntity;  // picked up
            sunder_event(w, ModeEventKind::SeedTaken, w.player_handle(static_cast<u32>(carrier)));
        }
        const PlayerComponent* p = w.player(static_cast<u32>(carrier));
        const u32 every = sunder_ticks(kSeedSafeSampleSeconds);
        const u32 contents = w.collision().point_contents(p->pm.origin);
        if (w.tick() % every == 0 && on_solid_ground(*p) && !(contents & grim::gbsp::kMaskLiquid)) {
            s.seed_safe_origin = feet_of(*p) + Vec3(0.0f, 0.0f, 4.0f);
            s.seed_safe_valid = 1;
        }
        return;
    }
    if (!w.entity(s.seed)) {
        const EntityHandle dropped = find_dropped_seed(w, seed);
        if (!dropped) return;
        s.seed = dropped;
        if (GameEvent* ev = sunder_event(w, ModeEventKind::SeedDropped, kNullEntity)) {
            ev->position = w.entity(dropped)->origin;
        }
    }
    EntityCore* e = w.entity(s.seed);
    const DroppedItemComponent* d = w.dropped_items().get(s.seed.index());
    if (e && d && seed_in_hazard(w, *e, *d)) return_seed(w, *e);
}

// ---- Channels ----

void sunder_channel_cmd(GameWorld& w, u32 slot, const UserCmd& cmd) {
    SunderState& s = w.sunder();
    const PlayerComponent* p = w.player(slot);
    if (!p || !p->alive) return;
    const bool use = (cmd.buttons & kButtonUse) != 0;
    const bool cast = (cmd.buttons & kButtonCast) != 0;
    const u16 seed = sunder_seed_item(w);
    if (s.planter == slot + 1) {
        // Released, or no longer holding the seed: cancelled (4.5).
        if (!(use || cast) || !holds_item(*p, seed)) sunder_cancel_channel_of(w, slot);
        return;
    }
    if (s.sealer == slot + 1) {
        if (!use || cast) sunder_cancel_channel_of(w, slot);  // released, or cast (4.7)
        return;
    }
    if (s.phase == MatchPhase::Live && p->team == kTeamCovenant && s.planter == 0 && (use || cast) &&
        holds_item(*p, seed) && on_solid_ground(*p) && nexus_at_feet(w, *p)) {
        start_plant(w, slot);
        return;
    }
    if (s.phase == MatchPhase::RiftPlanted && p->team == kTeamWardens && use && !cast && s.sealer == 0 &&
        can_seal_from(w, *p)) {
        start_seal(w, slot);
    }
}

void sunder_cancel_channel_of(GameWorld& w, u32 slot) {
    SunderState& s = w.sunder();
    if (s.planter == slot + 1) {
        s.planter = 0;
        set_channel_flags(w, slot, 0);
        sunder_event(w, ModeEventKind::PlantCancel, w.player_handle(slot));
    }
    if (s.sealer == slot + 1) {
        s.seal_progress = sunder_seal_after_cancel(rules_of(w), s.seal_progress);
        s.seal_progress_base = s.seal_progress;
        s.seal_rate = 0;
        s.sealer = 0;
        set_channel_flags(w, slot, 0);
        sunder_event(w, ModeEventKind::SealCancel, w.player_handle(slot));
    }
}

void sunder_cancel_channels(GameWorld& w) {
    const SunderState& s = w.sunder();
    if (s.planter) sunder_cancel_channel_of(w, s.planter - 1u);
    if (s.sealer) sunder_cancel_channel_of(w, s.sealer - 1u);
}

bool sunder_run_channels(GameWorld& w) {
    SunderState& s = w.sunder();
    if (s.planter) {
        const u32 slot = s.planter - 1u;
        const PlayerComponent* p = w.player(slot);
        const bool ok = p && p->alive && on_solid_ground(*p) && !displaced(s, *p) && nexus_at_feet(w, *p) &&
                        holds_item(*p, sunder_seed_item(w));
        if (!ok) {
            sunder_cancel_channel_of(w, slot);
        } else if (w.tick() - s.plant_start_tick + 1 >= sunder_ticks(rules_of(w).plant_time)) {
            complete_plant(w, slot);
        }
    }
    if (s.sealer && s.phase == MatchPhase::RiftPlanted) {
        const u32 slot = s.sealer - 1u;
        const PlayerComponent* p = w.player(slot);
        const bool ok = p && p->alive && !displaced(s, *p) && can_seal_from(w, *p);
        if (!ok) {
            sunder_cancel_channel_of(w, slot);
            return false;
        }
        s.seal_progress += s.seal_rate;
        if (s.seal_progress >= sunder_seal_total(rules_of(w))) {
            s.seal_progress = sunder_seal_total(rules_of(w));
            set_channel_flags(w, slot, 0);
            sunder_give_gold(w, slot, static_cast<i32>(rules_of(w).seal_reward), RewardReason::Seal);
            sunder_event(w, ModeEventKind::Sealed, w.player_handle(slot));
            return true;  // the sealer stays recorded for the round result and the MVP
        }
    }
    return false;
}

// ---- The eruption ----

void sunder_erupt(GameWorld& w) {
    const EntityCore* rift = rift_entity(w);
    if (!rift) return;
    const Vec3 centre = rift->origin + Vec3(0.0f, 0.0f, 12.0f);
    const f32 radius = rules_of(w).rift_radius;
    SunderScratch& sc = sunder_scratch(w);
    sc.erupting = true;
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const PlayerComponent* p = w.player(slot);
        if (!p || !p->alive || radius <= 0.0f) continue;
        const f32 d = grim::length(p->pm.origin - centre);
        if (d >= radius) continue;
        // 500 x (1 - distance / 1,500), ignoring wards and walls: a world death (4.6).
        DamageInfo info;
        info.amount = rules_of(w).rift_damage * (1.0f - d / radius);
        info.type = DamageType::Hazard;
        info.flags = kDamageNoWard | kDamageNoKnockback | kDamageNoFriendlyScale | kDamageNoSelfScale | kDamageArea;
        info.point = centre;
        info.direction = grim::normalize_or(p->pm.origin - centre, Vec3(0.0f, 0.0f, 1.0f));
        w.apply_damage(w.player_handle(slot), info);
    }
    sc.erupting = false;
    if (GameEvent* ev = sunder_event(w, ModeEventKind::Erupted, kNullEntity)) ev->position = centre;
}

// ---- Radar spotting ----

void sunder_run_spotting(GameWorld& w) {
    GRIM_PROFILE_SCOPE("spotting");
    SunderState& s = w.sunder();
    if (w.tick() < s.next_spot_tick) return;
    s.next_spot_tick = w.tick() + kSpotIntervalTicks;
    constexpr u16 kSpotBits = kMbSpottedByCovenant | kMbSpottedByWardens;
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        if (!w.player(slot)) continue;
        EntityCore& e = w.entities().at(GameWorld::player_entity_index(slot));
        e.mode_bits = static_cast<u16>(e.mode_bits & ~kSpotBits);
    }
    EntityCore* seed = w.entity(s.seed);
    if (seed && seed->type == EntityType::DroppedItem) seed->mode_bits = static_cast<u16>(seed->mode_bits & ~kSpotBits);
    // Two points in clusters that never see each other need no trace: the PVS holds every pair a line could join.
    const grim::BspMap& bsp = w.bsp();
    i32 eye_cluster[kMaxPlayers] = {};
    i32 body_cluster[kMaxPlayers] = {};
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const PlayerComponent* p = w.player(slot);
        if (!p || !p->alive || p->team == kTeamNone) continue;
        eye_cluster[slot] = bsp.cluster_for_point(eye_of(*p));
        body_cluster[slot] = bsp.cluster_for_point(p->pm.origin);
    }
    for (u32 v = 0; v < kMaxPlayers; ++v) {
        const PlayerComponent* viewer = w.player(v);
        if (!viewer || !viewer->alive || viewer->team == kTeamNone) continue;
        const Vec3 eye = eye_of(*viewer);
        const Vec3 fwd = grim::angles_forward(usercmd_angles(viewer->last_cmd));
        const u16 bit = mode_bit_spotted_by(viewer->team);
        auto sees = [&](Vec3 target, i32 cluster) {
            if (!bsp.cluster_visible(eye_cluster[v], cluster)) return false;
            const Vec3 to = target - eye;
            const f32 len = grim::length(to);
            if (len < 1.0f) return true;
            return grim::dot(fwd, to / len) >= kSpotFovCos && sv_sees(w, eye, target);
        };
        for (u32 t = 0; t < kMaxPlayers; ++t) {
            const PlayerComponent* target = w.player(t);
            if (!target || !target->alive || target->team == viewer->team || target->team == kTeamNone) continue;
            EntityCore& te = w.entities().at(GameWorld::player_entity_index(t));
            if (te.mode_bits & bit) continue;
            if (sees(eye_of(*target), eye_cluster[t]) || sees(target->pm.origin, body_cluster[t])) te.mode_bits |= bit;
        }
        if (seed && seed->type == EntityType::DroppedItem && viewer->team == kTeamWardens && !(seed->mode_bits & bit) &&
            sees(seed->origin + Vec3(0.0f, 0.0f, 4.0f), bsp.cluster_for_point(seed->origin + Vec3(0.0f, 0.0f, 4.0f)))) {
            seed->mode_bits |= bit;
        }
    }
}

}  // namespace game
