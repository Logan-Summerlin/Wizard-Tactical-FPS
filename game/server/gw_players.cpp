// Players, commands, movement, inventories, training dummies and the replicated state structs.
#include <cstring>

#include "engine/core/log.h"
#include "engine/core/profile.h"
#include "engine/core/string_util.h"
#include "game/server/gw_internal.h"
#include "game/server/sv_archetypes.h"
#include "game/shared/player_step.h"

namespace game {

namespace {

constexpr f32 kDummyStrafeDistance = 64.0f;  // units each side
constexpr f32 kDummyStrafePeriod = 4.0f;     // seconds per full left-right cycle
constexpr u32 kDummyCrouchCycleTicks = 192;  // 3 s cycle ...
constexpr u32 kDummyCrouchTicks = 64;        // ... crouched during the last second

bool boxes_overlap(const grim::Bounds& a, const grim::Bounds& b) {
    return a.mins.x < b.maxs.x && a.maxs.x > b.mins.x && a.mins.y < b.maxs.y && a.maxs.y > b.mins.y &&
           a.mins.z < b.maxs.z && a.maxs.z > b.mins.z;
}

void sanitize_name(std::string_view in, grim::FixedString<kMaxPlayerNameLength>& out) {
    out.clear();
    for (char c : in) {
        if (out.size() >= kMaxPlayerNameLength - 1) break;
        const unsigned char u = static_cast<unsigned char>(c);
        if (u < 0x20 || u >= 0x7F || c == '"' || c == '\\' || c == ';') c = '_';
        out.append_char(c);
    }
    if (out.empty()) out.assign("player");
}

UserCmd idle_cmd(const UserCmd& last) {
    UserCmd c{};
    c.command_number = last.command_number;
    c.tick = last.tick;
    c.pitch = last.pitch;
    c.yaw = last.yaw;
    c.view_fraction = last.view_fraction;
    return c;
}

}  // namespace

// ---- Accessors ----

PlayerComponent* GameWorld::player(u32 slot) {
    return slot < kMaxPlayers ? players_.get(player_entity_index(slot)) : nullptr;
}

const PlayerComponent* GameWorld::player(u32 slot) const {
    return slot < kMaxPlayers ? players_.get(player_entity_index(slot)) : nullptr;
}

EntityHandle GameWorld::player_handle(u32 slot) const {
    if (slot >= kMaxPlayers || !players_.has(player_entity_index(slot))) return kNullEntity;
    return entities_.handle_of(player_entity_index(slot));
}

i32 GameWorld::player_slot(EntityHandle h) const {
    const EntityCore* e = entities_.core(h);
    if (!e || e->type != EntityType::Player || !players_.has(h.index())) return -1;
    return static_cast<i32>(h.index() - EntityTable::kFirstPlayerIndex);
}

const ItemDef* GameWorld::held_item(u32 slot) const {
    const PlayerComponent* p = player(slot);
    if (!p || p->held_index >= p->inventory_count) return nullptr;
    return &items_->at(p->inventory[p->held_index]);
}

f32 GameWorld::player_max_speed(const PlayerComponent& p) const {
    if (p.held_index >= p.inventory_count) return kNoItemMoveSpeed;
    const ItemDef& d = items_->at(p.inventory[p.held_index]);
    return player_item_speed(d.move_speed, d.move_speed_zoomed, p.spell.zoom);
}

bool GameWorld::select_item(u32 slot, u8 item_select) {
    PlayerComponent* p = player(slot);
    if (!p || !p->alive || p->inventory_count == 0 || item_select == 0) return false;
    const u32 count = p->inventory_count;
    ItemSlot slots[kMaxInventory] = {};
    for (u32 i = 0; i < count; ++i) slots[i] = items_->at(p->inventory[i]).slot;
    const u32 index = inventory_select_index(slots, count, p->held_index, p->last_held_index, item_select);
    if (index >= count || index == p->held_index) return false;
    const u16 old_item = p->held_index < count ? static_cast<u16>(p->inventory[p->held_index] + 1) : 0;
    p->last_held_index = p->held_index;
    p->held_index = static_cast<u8>(index);
    p->item_switch_tick = tick_ + seconds_to_ticks(kItemDeploySeconds);
    if (GameEvent* ev = push_event(GameEventType::ItemSwitch, player_handle(slot))) {
        ev->id = static_cast<u32>(p->inventory[index]) + 1u;
        ev->id2 = old_item;
        ev->iparam = static_cast<i32>(index);
    }
    return true;
}

// ---- Joining and leaving ----

i32 GameWorld::add_player(std::string_view name, u8 team, bool bot, i32 slot) {
    if (!loaded_) return -1;
    if (team >= kTeamCount) team = kTeamNone;
    if (slot < 0) {
        for (u32 s = 0; s < kMaxPlayers; ++s) {
            if (!players_.has(player_entity_index(s))) {
                slot = static_cast<i32>(s);
                break;
            }
        }
        if (slot < 0) return -1;
    }
    if (static_cast<u32>(slot) >= kMaxPlayers || players_.has(player_entity_index(static_cast<u32>(slot)))) return -1;
    const u32 s = static_cast<u32>(slot);
    grim::FixedString<kMaxPlayerNameLength> clean;
    sanitize_name(name, clean);
    note_input();
    if (recorder_) recorder_->on_add_player(s, team, bot, clean.view());
    const EntityHandle h = entities_.alloc_reserved(player_entity_index(s), EntityType::Player);
    if (!h) return -1;
    PlayerComponent* p = players_.add(h.index());
    if (!p) {
        entities_.free(h);
        return -1;
    }
    p->slot = static_cast<u8>(s);
    p->team = team;
    p->bot = bot;
    p->name = clean;
    EntityCore& e = entities_.at(h.index());
    e.classname = "player";
    e.team = team;
    e.spawn_tick = tick_;
    if (bot) e.flags |= kEntBot;
    funcs_[h.index()] = EntityFuncs{};
    set_player_info(s, {});
    spawn_player(s);
    return slot;
}

bool GameWorld::remove_player(u32 slot) {
    const EntityHandle h = player_handle(slot);
    if (!h) return false;
    note_input();
    if (recorder_) recorder_->on_remove_player(slot);
    for (u32 i = 0; i < game_system_count(); ++i) {
        const GameSystem& s = game_system(i);
        if (s.on_entity_free) s.on_entity_free(*this, h, s.user);
    }
    players_.remove(h.index());
    funcs_[h.index()] = EntityFuncs{};
    entities_.free(h);
    config_strings_.set(kCsPlayers + slot, "");
    return true;
}

namespace {

// Whether a living player stands where someone spawning at `origin` would.
bool spawn_occupied(const GameWorld& w, Vec3 origin) {
    const grim::Bounds box(origin + kHullStandMins - Vec3(0.0f, 0.0f, 8.0f), origin + kHullStandMaxs);
    for (u32 s = 0; s < kMaxPlayers; ++s) {
        const PlayerComponent* p = w.player(s);
        if (!p || !p->alive) continue;
        if (boxes_overlap(box,
                          grim::Bounds(p->pm.origin + pmove_hull_mins(p->pm), p->pm.origin + pmove_hull_maxs(p->pm)))) {
            return true;
        }
    }
    return false;
}

// A free place for one more player next to a taken spawn point: reachable in a straight line and with a floor. The
// point itself when there is none.
Vec3 free_spot_near(const GameWorld& w, Vec3 origin) {
    constexpr f32 kStep = 40.0f;  // hulls are 32 wide
    constexpr f32 kFloorBelow = 64.0f;
    for (i32 ring = 1; ring <= 2; ++ring) {
        for (i32 x = -ring; x <= ring; ++x) {
            for (i32 y = -ring; y <= ring; ++y) {
                if (grim::max(grim::abs(x), grim::abs(y)) != ring) continue;
                const Vec3 to = origin + Vec3(static_cast<f32>(x) * kStep, static_cast<f32>(y) * kStep, 0.0f);
                const auto blocked = [&](Vec3 from, Vec3 end) {
                    return w.collision()
                        .trace(from, end, kHullStandMins, kHullStandMaxs, grim::gbsp::kMaskPlayerSolid)
                        .hit();
                };
                if (!blocked(origin, to) && blocked(to, to - Vec3(0.0f, 0.0f, kFloorBelow)) && !spawn_occupied(w, to)) {
                    return to;
                }
            }
        }
    }
    return origin;
}

}  // namespace

i32 GameWorld::select_spawn_point(u8 team) {
    const u32 n = static_cast<u32>(spawn_points_.size());
    if (n == 0) return -1;
    // The team's own points first (round-robin from the team cursor), then the neutral ones in map order; the first
    // unoccupied one wins. A team without points and a player without a team use anyone's; a team with points never spawns
    // at the enemy's.
    u32 own[kMaxSpawnPoints];
    u32 other[kMaxSpawnPoints];
    u32 own_count = 0;
    u32 other_count = 0;
    for (u32 i = 0; i < n; ++i) {
        if (spawn_points_[i].team == team) own[own_count++] = i;
    }
    for (u32 i = 0; i < n; ++i) {
        const u8 owner = spawn_points_[i].team;
        if (owner != team && (owner == kTeamNone || team == kTeamNone || own_count == 0)) other[other_count++] = i;
    }
    const auto occupied = [&](u32 c) { return spawn_occupied(*this, spawn_points_[c].origin); };
    const u32 t = team < kTeamCount ? team : 0;
    const u32 start = own_count ? spawn_cursor_[t] % own_count : 0;
    for (u32 k = 0; k < own_count; ++k) {
        const u32 c = own[(start + k) % own_count];
        if (occupied(c)) continue;
        spawn_cursor_[t] = start + k + 1;
        return static_cast<i32>(c);
    }
    for (u32 k = 0; k < other_count; ++k) {
        if (!occupied(other[k])) return static_cast<i32>(other[k]);
    }
    game_log(*this, grim::LogLevel::Debug, "game: every spawn point is occupied (team %s)", team_name(team));
    if (own_count) {
        spawn_cursor_[t] = start + 1;
        return static_cast<i32>(own[start]);
    }
    return other_count ? static_cast<i32>(other[0]) : -1;
}

void GameWorld::spawn_player(u32 slot) {
    PlayerComponent* p = player(slot);
    if (!p) return;
    const EntityHandle h = player_handle(slot);
    EntityCore& e = entities_.at(h.index());
    Vec3 origin(0.0f, 0.0f, 40.0f);
    f32 yaw = 0.0f;
    const i32 sp = select_spawn_point(p->team);
    if (sp >= 0) {
        origin = spawn_points_[static_cast<u32>(sp)].origin;
        if (spawn_occupied(*this, origin)) origin = free_spot_near(*this, origin);
        yaw = spawn_points_[static_cast<u32>(sp)].yaw;
    }
    CollisionPmoveWorld pw(&collision_);
    p->pm = pmove_spawn_state(origin);
    pmove_drop_to_floor(p->pm, move_vars_, pw);
    p->alive = true;
    p->health = kDefaultHealth;
    p->ward = 0.0f;
    p->has_hood = false;
    // Sandbox: the fixed loadout. Game modes give their own in GameSystem::on_player_spawn.
    p->inventory_count =
        game_rules_sunder(rules_) ? u8{0} : static_cast<u8>(sandbox_loadout(*items_, p->inventory, kMaxInventory));
    p->held_index = p->inventory_count > 0 ? 0 : kNoHeldItem;
    p->last_held_index = kNoHeldItem;
    p->item_switch_tick = tick_;
    for (u32& t : p->status_end_tick) t = 0;
    p->spell = PlayerSpellState{};
    p->spawn_tick = tick_;
    p->respawn_tick = 0;
    p->last_attacker = kNullEntity;
    p->next_lava_tick = 0;
    p->punch_angles = Vec3();
    p->forced_angles = Angles(0.0f, yaw, 0.0f);
    ++p->forced_angles_seq;
    usercmd_set_angles(p->last_cmd, p->forced_angles);
    p->last_cmd.buttons = 0;
    e.origin = p->pm.origin;
    e.velocity = Vec3();
    e.angles = p->forced_angles;
    e.mins = kHullStandMins;
    e.maxs = kHullStandMaxs;
    e.flags = static_cast<u16>((e.flags & ~(kEntDead | kEntHidden)) | kEntSolid | kEntDamageable | p->cheats);
    e.effect_bits = static_cast<u16>((e.effect_bits & ~kEfDead) ^ kEfTeleport);
    e.flags |= kEntTeleported;
    if (GameEvent* ev = push_event(GameEventType::Spawn, h)) ev->position = e.origin;
    WorldAccess::systems_player_spawn(*this, h);
}

void GameWorld::set_player_info(u32 slot, std::string_view extra) {
    const PlayerComponent* p = player(slot);
    if (!p) return;
    char info[kConfigStringLength];
    // An empty view's data() may be null, and %.*s must not get a null pointer even with precision 0
    // (GCC 13 -O3 rejects it: -Wformat-overflow in the linux-release build).
    const char* extra_text = extra.empty() ? "" : extra.data();
    grim::str_format(info, sizeof(info), "%s\\%s\\%d%.*s", p->name.c_str(), team_name(p->team), p->bot ? 1 : 0,
                     static_cast<int>(extra.size()), extra_text);
    config_strings_.set(kCsPlayers + slot, info);
}

void GameWorld::set_player_team(u32 slot, u8 team) {
    PlayerComponent* p = player(slot);
    if (!p || team >= kTeamCount || p->team == team) return;
    p->team = team;
    entities_.at(player_entity_index(slot)).team = team;
    set_player_info(slot, {});
}

void GameWorld::despawn_player(u32 slot) {
    PlayerComponent* p = player(slot);
    if (!p) return;
    EntityCore& e = entities_.at(player_entity_index(slot));
    p->alive = false;
    p->health = 0.0f;
    p->respawn_tick = 0;
    p->pm.velocity = Vec3();
    // The command queue stays: a despawn and respawn inside one tick (a round start) runs this
    // tick's queued command as playback does; a player who stays out consumes it without effect.
    e.flags = static_cast<u16>((e.flags & ~(kEntSolid | kEntDamageable)) | kEntDead | kEntHidden);
    e.effect_bits |= kEfDead;
    e.velocity = Vec3();
}

// ---- Per-tick ----

void GameWorld::run_players() {
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        PlayerComponent* p = player(slot);
        if (!p) continue;
        if (!p->alive) {
            // Dead: commands are consumed (and recorded) without effect.
            while (p->queue_count > 0) {
                const UserCmd cmd = p->queue[p->queue_head];
                p->queue_head = (p->queue_head + 1) % kMaxCmdQueue;
                --p->queue_count;
                note_input();
                if (recorder_) recorder_->on_cmd(slot, cmd);
                p->last_cmd = cmd;
                ++stats_.cmds;
            }
            if (p->respawn_tick != 0 && tick_ >= p->respawn_tick) spawn_player(slot);
            continue;
        }
        // One command per tick; catch up (at most kMaxCmdsPerTick) when more than two are waiting (network jitter).
        // Playback runs exactly what was recorded: every queued command.
        u32 budget = 1;
        if (playback_) {
            budget = p->queue_count;
        } else if (p->queue_count > 2) {
            budget = p->queue_count - 1;
            if (budget > kMaxCmdsPerTick) budget = kMaxCmdsPerTick;
        }
        u32 ran = 0;
        while (ran < budget && p->queue_count > 0 && p->alive) {
            const UserCmd cmd = p->queue[p->queue_head];
            p->queue_head = (p->queue_head + 1) % kMaxCmdQueue;
            --p->queue_count;
            run_player_cmd(slot, cmd);
            ++ran;
        }
        if (ran == 0 && !playback_ && p->alive) run_player_cmd(slot, idle_cmd(p->last_cmd));
    }
    // Everybody has cast: now those die who were hit.
    for (u32 i = 0; i < cast_death_count_; ++i) {
        WorldAccess::character_died(*this, cast_deaths_[i].victim, cast_deaths_[i].info);
    }
    cast_death_count_ = 0;
}

void GameWorld::run_player_cmd(u32 slot, const UserCmd& cmd_in) {
    GRIM_PROFILE_SCOPE("player command");
    PlayerComponent* p = player(slot);
    if (!p) return;
    UserCmd cmd = cmd_in;
    usercmd_sanitize(cmd);
    note_input();
    if (recorder_) recorder_->on_cmd(slot, cmd);
    ++p->commands_executed;
    ++stats_.cmds;
    const EntityHandle h = player_handle(slot);
    usercmd_apply_mode_flags(cmd, p->mode_flags);  // freeze time, channels (recorded raw, applied here)

    if (cmd.item_select) select_item(slot, cmd.item_select);

    if (p->cheats & kEntNoclip) {
        pmove_noclip(p->pm, cmd);
    } else {
        PmoveBox boxes[kMaxCharacters + kMaxBarriers];
        u32 owners[kMaxCharacters + kMaxBarriers];
        const u32 nboxes = build_character_boxes(h, boxes, owners, kMaxCharacters + kMaxBarriers);
        CollisionPmoveWorld pw(&collision_);
        pw.set_boxes(grim::Span<const PmoveBox>(boxes, nboxes));
        pw.set_brush_surfaces(brush_surfaces_.span());
        PmoveEvents ev;
        player_move(p->pm, cmd, player_max_speed(*p), p->status_end_tick, tick_, move_vars_, pw, &ev);
        ++stats_.pmoves;
        if (p->pm.ground_model <= -2 && static_cast<u32>(-2 - p->pm.ground_model) < nboxes) {
            slide_off_barrier(*p, owners[-2 - p->pm.ground_model]);
        }
        sync_player_core(slot);
        handle_pmove_events(slot, ev);
    }
    sync_player_core(slot);
    entities_.at(h.index()).angles = usercmd_angles(cmd);
    if (p->alive) touch_after_move(slot);
    if (p->alive) player_use(slot, cmd);
    p->last_cmd = cmd;
    if (p->alive) {
        casting_ = h;
        for (u32 i = 0; i < game_system_count(); ++i) {
            const GameSystem& s = game_system(i);
            if (s.on_player_cmd) s.on_player_cmd(*this, h, cmd, s.user);
            if (!p->alive) break;
        }
        casting_ = kNullEntity;
    }
}

void GameWorld::slide_off_barrier(PlayerComponent& p, u32 entity) {
    const BarrierComponent* b = barriers_.get(entity);
    if (!b || b->walkable || !entities_.live(entity)) return;
    // A barrier that cannot be stood on (an Ice Wall): the player slides off it, away from its middle, and falls.
    const Vec3 away = grim::normalize_or(Vec3(p.pm.origin.x - b->base.x, p.pm.origin.y - b->base.y, 0.0f),
                                         grim::angles_forward(Angles(0.0f, entities_.at(entity).angles.yaw, 0.0f)));
    const f32 along = grim::dot(p.pm.velocity, away);
    if (along < kBarrierSlideSpeed) p.pm.velocity += away * (kBarrierSlideSpeed - along);
    p.pm.flags &= ~static_cast<u32>(kPmOnGround);
    p.pm.ground_model = -1;
    p.pm.ground_brush = -1;
}

void GameWorld::sync_player_core(u32 slot) {
    PlayerComponent* p = player(slot);
    if (!p) return;
    EntityCore& e = entities_.at(player_entity_index(slot));
    e.origin = p->pm.origin;
    e.velocity = p->pm.velocity;
    e.mins = pmove_hull_mins(p->pm);
    e.maxs = pmove_hull_maxs(p->pm);
    u16 bits =
        static_cast<u16>(e.effect_bits & ~(kEfDucked | kEfOnGround | kEfInWater | kEfOnLadder | kEfGod | kEfNoclip));
    if (pmove_ducked(p->pm)) bits |= kEfDucked;
    if (pmove_on_ground(p->pm)) bits |= kEfOnGround;
    if (p->pm.water_level >= 2) bits |= kEfInWater;
    if (p->pm.flags & kPmOnLadder) bits |= kEfOnLadder;
    if (p->cheats & kEntGod) bits |= kEfGod;
    if (p->cheats & kEntNoclip) bits |= kEfNoclip;
    e.effect_bits = bits;
}

u32 GameWorld::build_character_boxes(EntityHandle skip, PmoveBox* boxes, u32* owners, u32 capacity) const {
    u32 n = 0;
    for (u32 s = 0; s < kMaxPlayers && n < capacity; ++s) {
        const PlayerComponent* q = player(s);
        if (!q || !q->alive || (q->cheats & kEntNoclip)) continue;
        const u32 index = player_entity_index(s);
        if (index == skip.index()) continue;
        boxes[n].mins = q->pm.origin + pmove_hull_mins(q->pm);
        boxes[n].maxs = q->pm.origin + pmove_hull_maxs(q->pm);
        boxes[n].contents = grim::gbsp::kContentsSolid;
        owners[n++] = index;
    }
    const u32 hw = dummies_.size() + minions_.size() > 0 ? entities_.high_water() : 0u;
    for (u32 i = 0; i < hw && n < capacity; ++i) {
        const DummyComponent* d = dummies_.get(i);
        const MinionComponent* m = minions_.get(i);
        if ((!d || d->dead) && (!m || m->dead)) continue;
        if (i == skip.index()) continue;
        const EntityCore& e = entities_.at(i);
        boxes[n].mins = e.origin + e.mins;
        boxes[n].maxs = e.origin + e.maxs;
        boxes[n].contents = grim::gbsp::kContentsSolid;
        owners[n++] = i;
    }
    grim::Bounds walls[kMaxBarriers];
    EntityHandle wall_owner[kMaxBarriers];
    const u32 nb = barrier_boxes(walls, wall_owner, kMaxBarriers);
    for (u32 k = 0; k < nb && n < capacity; ++k) {
        boxes[n].mins = walls[k].mins;
        boxes[n].maxs = walls[k].maxs;
        boxes[n].contents = grim::gbsp::kContentsSolid;
        owners[n++] = wall_owner[k].index();
    }
    return n;
}

void GameWorld::handle_pmove_events(u32 slot, const PmoveEvents& ev) {
    PlayerComponent* p = player(slot);
    if (!p || ev.flags == 0) return;
    const EntityHandle h = player_handle(slot);
    const Vec3 feet(p->pm.origin.x, p->pm.origin.y, pmove_feet_z(p->pm));
    auto surface_of_ground = [&]() -> u32 {
        if (ev.ground_brush < 0 || static_cast<usize>(ev.ground_brush) >= brush_surfaces_.size()) return 0;
        return brush_surfaces_[static_cast<usize>(ev.ground_brush)];
    };
    if (ev.has(kPmEvJumped) || ev.has(kPmEvLadderJump) || ev.has(kPmEvWaterJump)) {
        if (GameEvent* e = push_event(GameEventType::Jump, h)) e->position = feet;
    }
    if (ev.has(kPmEvFootstep)) {
        if (GameEvent* e = push_event(GameEventType::Footstep, h)) {
            e->position = feet;
            e->id = ev.footstep_surface;
            e->iparam = ev.footstep_audible ? 1 : 0;
            e->fparam = grim::length2d(p->pm.velocity);
        }
    }
    if (ev.has(kPmEvLanded)) {
        if (GameEvent* e = push_event(GameEventType::Land, h)) {
            e->position = feet;
            e->id = surface_of_ground();
            e->iparam = ev.land_speed > move_vars_.fall_safe ? 1 : 0;
            e->fparam = ev.land_speed;
        }
    }
    if (ev.has(kPmEvEnterWater) || ev.has(kPmEvLeaveWater) || ev.has(kPmEvHeadUnder) || ev.has(kPmEvHeadOut)) {
        const i32 kinds[4] = {kWaterEnter, kWaterLeave, kWaterHeadUnder, kWaterHeadOut};
        const u32 bits[4] = {kPmEvEnterWater, kPmEvLeaveWater, kPmEvHeadUnder, kPmEvHeadOut};
        for (int k = 0; k < 4; ++k) {
            if (!ev.has(bits[k])) continue;
            if (GameEvent* e = push_event(GameEventType::Water, h)) {
                e->position = p->pm.origin;
                e->iparam = kinds[k];
                e->id = ev.water_contents;
            }
        }
    }
    if (ev.has(kPmEvStuck))
        game_log(*this, grim::LogLevel::Debug, "game: player %u stuck at %.1f %.1f %.1f", slot,
                 static_cast<double>(p->pm.origin.x), static_cast<double>(p->pm.origin.y),
                 static_cast<double>(p->pm.origin.z));
    if (ev.has(kPmEvFallDamage) && rules_.fall_damage) {
        DamageInfo info;
        info.amount = ev.fall_damage;
        info.type = DamageType::Fall;
        info.flags = kDamageNoWard | kDamageNoKnockback;
        if (ev.fall_lethal) info.flags |= kDamageInstantKill;
        info.point = feet;
        info.direction = Vec3(0.0f, 0.0f, -1.0f);
        apply_damage(h, info);
    }
}

void GameWorld::touch_after_move(u32 slot) {
    PlayerComponent* p = player(slot);
    if (!p || !p->alive) return;
    const EntityHandle h = player_handle(slot);
    const grim::Bounds hull(p->pm.origin + pmove_hull_mins(p->pm), p->pm.origin + pmove_hull_maxs(p->pm));
    grim::FixedArray<u32, 64> models;
    // Solid brush entities within 1 unit (doors, plats, breakables).
    const grim::Bounds near(hull.mins - Vec3(1.0f), hull.maxs + Vec3(1.0f));
    collision_.models_touching_box(near, grim::gbsp::kMaskPlayerSolid, [&](u32 model) { models.push_back(model); });
    // Volumes the hull touches (triggers, zones, liquids).
    collision_.models_touching_box(hull, grim::gbsp::kContentsTrigger | grim::gbsp::kMaskLiquid,
                                   [&](u32 model) { models.push_back(model); });
    // Deterministic order: ascending model, duplicates removed.
    for (usize i = 1; i < models.size(); ++i) {
        const u32 v = models[i];
        usize j = i;
        while (j > 0 && models[j - 1] > v) {
            models[j] = models[j - 1];
            --j;
        }
        models[j] = v;
    }
    u32 last = 0xFFFFFFFFu;
    for (const u32 model : models) {
        if (model == last) continue;
        last = model;
        if (!p->alive) break;
        const EntityHandle target = entity_for_model(static_cast<i32>(model));
        if (!target) continue;
        const EntityFuncs& f = funcs_[target.index()];
        if (!f.touch) continue;
        if (const MoverComponent* m = movers_.get(target.index()); m && m->kind == MoverKind::Plat) {
            // Plats react to riders only.
            if (!pmove_on_ground(p->pm) || p->pm.ground_model != static_cast<i32>(model)) continue;
        }
        const bool was_teleported = (entities_.at(h.index()).flags & kEntTeleported) != 0;
        f.touch(*this, target, h);
        if (!was_teleported && (entities_.at(h.index()).flags & kEntTeleported)) break;  // moved away: stop touching
    }
}

void GameWorld::player_use(u32 slot, const UserCmd& cmd) {
    PlayerComponent* p = player(slot);
    if (!p || !(cmd.buttons & kButtonUse) || (p->last_cmd.buttons & kButtonUse)) return;
    const Vec3 eye = p->pm.origin + Vec3(0.0f, 0.0f, pmove_hull_eye_offset(p->pm));
    const Vec3 end = eye + grim::angles_forward(usercmd_angles(cmd)) * kUseRange;
    const grim::TraceResult tr = collision_.trace(eye, end, Vec3(), Vec3(), grim::gbsp::kMaskPlayerSolid);
    if (!tr.hit() || tr.model < 1) return;
    const EntityHandle target = entity_for_model(tr.model);
    const MoverComponent* m = target ? movers_.get(target.index()) : nullptr;
    if (m && m->use_opens) use_entity(target, player_handle(slot));
}

// ---- Training dummies ----

void WorldAccess::dummy_think(GameWorld& w, u32 index) {
    DummyComponent& d = *w.dummies().get(index);
    EntityCore& e = w.entities().at(index);
    const u32 tick = w.tick();
    if (d.dead) {
        if (d.respawn_tick == 0 || tick < d.respawn_tick) return;
        d.dead = false;
        d.respawn_tick = 0;
        d.health = d.max_health;
        d.ward = d.max_ward;
        e.flags = static_cast<u16>((e.flags & ~kEntDead) | kEntSolid | kEntDamageable);
        e.effect_bits = static_cast<u16>((e.effect_bits & ~kEfDead) ^ kEfTeleport);
        e.flags |= kEntTeleported;
        if (GameEvent* ev = w.push_event(GameEventType::Spawn, w.entities().handle_of(index))) ev->position = e.origin;
    }
    Vec3 origin = d.home;
    Vec3 velocity;
    if (d.spawnflags & 1u) {
        f32 s = 0.0f, c = 1.0f;
        grim::det_sincos(grim::deg_to_rad(d.yaw), &s, &c);
        const Vec3 left(-s, c, 0.0f);
        const f32 phase = static_cast<f32>(tick % static_cast<u32>(kDummyStrafePeriod * grim::kTickRate)) *
                          grim::kTickSecondsF * (grim::kTwoPi / kDummyStrafePeriod);
        f32 ps = 0.0f, pc = 1.0f;
        grim::det_sincos(phase, &ps, &pc);
        origin += left * (kDummyStrafeDistance * ps);
        velocity = left * (kDummyStrafeDistance * pc * (grim::kTwoPi / kDummyStrafePeriod));
    }
    bool ducked = false;
    if (d.spawnflags & 2u) ducked = (tick % kDummyCrouchCycleTicks) >= kDummyCrouchCycleTicks - kDummyCrouchTicks;
    d.ducked = ducked;
    if (ducked) {
        origin.z -= kDuckHullShift;  // feet stay planted
        e.mins = kHullDuckMins;
        e.maxs = kHullDuckMaxs;
        e.effect_bits |= kEfDucked;
    } else {
        e.mins = kHullStandMins;
        e.maxs = kHullStandMaxs;
        e.effect_bits &= static_cast<u16>(~kEfDucked);
    }
    e.origin = origin;
    e.velocity = velocity;
    e.angles = Angles(0.0f, d.yaw, 0.0f);
}

// ---- Replicated state ----

namespace {

i16 to_i16(f32 v) {
    if (!(v > -32768.0f)) return -32768;
    if (!(v < 32767.0f)) return 32767;
    return static_cast<i16>(v < 0.0f ? v - 0.5f : v + 0.5f);
}

u8 to_unorm8(f32 v) {
    const f32 c = grim::clamp(v, 0.0f, 1.0f);
    return static_cast<u8>(c * 255.0f + 0.5f);
}

}  // namespace

bool GameWorld::fill_entity_state(u32 index, EntityState& out) const {
    out = EntityState{};
    if (index >= kMaxEntities) return false;
    const EntityCore& e = entities_.at(index);
    if (e.type == EntityType::None || e.type == EntityType::World || e.has(kEntHidden)) return false;
    out.number = static_cast<u16>(index);
    out.type = static_cast<u8>(e.type);
    out.team = e.team;
    out.handle = entities_.handle_of(index).value;
    out.origin = e.origin;
    out.velocity = e.velocity;
    out.angles[0] = e.angles.pitch;
    out.angles[1] = e.angles.yaw;
    out.angles[2] = e.angles.roll;
    out.model_id = static_cast<u16>(e.model_id);
    out.owner = e.owner.valid() ? static_cast<u16>(e.owner.index() + 1) : 0;
    out.anim_seq = e.type == EntityType::Sound ? 0 : e.anim_seq;
    out.anim_cycle = e.anim_cycle;
    out.effect_bits = e.effect_bits;
    out.mode_bits = e.mode_bits;
    out.loop_sound = e.loop_sound;
    out.event_type = e.event_type;
    out.event_parm = e.event_parm;
    out.event_seq = e.event_seq;
    out.brush_model = static_cast<i16>(e.brush_model);
    if (e.brush_model >= 0) {
        if (e.has(kEntSolid) && collision_.model_solid(static_cast<u32>(e.brush_model))) {
            out.solid = static_cast<u8>(SolidKind::BrushModel);
        }
    } else if (e.has(kEntSolid) && !e.has(kEntDead)) {
        out.solid = static_cast<u8>(SolidKind::Box);
    }
    for (int a = 0; a < 3; ++a) {
        out.mins[a] = to_i16(e.mins[static_cast<usize>(a)]);
        out.maxs[a] = to_i16(e.maxs[static_cast<usize>(a)]);
    }
    out.pos.type = TrajectoryType::Stationary;
    // Only prediction asks where something at rest is exactly, and only of brush models (PredictionWorld::prepare).
    if (e.brush_model >= 0) out.pos.base = e.origin;
    if (const PlayerComponent* p = players_.get(index)) {
        out.duck_frac = to_unorm8(p->pm.duck_amount);
        if (p->held_index < p->inventory_count) out.held_item = static_cast<u16>(p->inventory[p->held_index] + 1);
        if (!p->alive) out.effect_bits |= kEfDead;
    } else if (const DummyComponent* d = dummies_.get(index)) {
        out.health_frac = to_unorm8(d->max_health > 0.0f ? d->health / d->max_health : 0.0f);
        out.duck_frac = d->ducked ? 255 : 0;
        if (d->dead) out.effect_bits |= kEfDead;
    } else if (const MinionComponent* mn = minions_.get(index)) {
        out.health_frac = to_unorm8(mn->max_health > 0.0f ? mn->health / mn->max_health : 0.0f);
        if (mn->dead) out.effect_bits |= kEfDead;
    } else if (const BarrierComponent* wall = barriers_.get(index)) {
        out.health_frac = to_unorm8(wall->max_health > 0.0f ? wall->health / wall->max_health : 0.0f);
        out.held_item = wall->item;  // an item's barrier: the client draws it in that item's look
    } else if (const BreakableComponent* b = breakables_.get(index)) {
        out.health_frac = b->broken ? 0 : 255;
    } else if (const MoverComponent* m = movers_.get(index)) {
        if (m->state == MoverState::Opening || m->state == MoverState::Closing) {
            out.pos.type = TrajectoryType::LinearStop;
            out.pos.start_tick = m->move_start_tick;
            out.pos.duration = m->move_ticks;
            out.pos.base = m->move_from;
            out.pos.delta =
                (m->move_to - m->move_from) * (static_cast<f32>(grim::kTickRate) / static_cast<f32>(m->move_ticks));
        }
    } else if (const ProjectileComponent* pr = projectiles_.get(index)) {
        out.pos = pr->traj;
    } else if (const DroppedItemComponent* di = dropped_items_.get(index)) {
        out.held_item = di->item;  // dropped items: which item lies there
    }
    return true;
}

bool GameWorld::fill_player_state(u32 slot, PlayerState& out) const {
    out = PlayerState{};
    const PlayerComponent* p = player(slot);
    if (!p) return false;
    out.pm = p->pm;
    out.command_number = p->last_cmd.command_number;
    out.server_tick = tick_;
    out.entity = static_cast<u16>(player_entity_index(slot));
    out.slot = static_cast<u8>(slot);
    out.team = p->team;
    const f32 hp = p->health > 0.0f ? p->health : 0.0f;
    out.health = static_cast<i16>(hp > 0.0f && hp < 1.0f ? 1 : static_cast<i16>(hp + 0.999f));
    out.ward = static_cast<i16>(p->ward > 0.0f ? p->ward + 0.999f : 0.0f);
    out.alive = p->alive ? 1 : 0;
    out.has_hood = p->has_hood ? 1 : 0;
    out.held_index = p->held_index;
    out.inventory_count = p->inventory_count;
    for (u32 i = 0; i < kMaxInventory; ++i)
        out.inventory[i] = i < p->inventory_count ? static_cast<u16>(p->inventory[i] + 1) : 0;
    out.item_move_speed = player_max_speed(*p);
    out.item_switch_tick = p->item_switch_tick;
    for (u32 i = 0; i < kStatusCount; ++i) out.status_end_tick[i] = p->status_end_tick[i];
    out.view_height = p->pm.view_offset;
    out.punch_angles[0] = p->punch_angles.x;
    out.punch_angles[1] = p->punch_angles.y;
    out.punch_angles[2] = p->punch_angles.z;
    out.forced_angles[0] = p->forced_angles.pitch;
    out.forced_angles[1] = p->forced_angles.yaw;
    out.forced_angles[2] = p->forced_angles.roll;
    out.forced_angles_seq = p->forced_angles_seq;
    out.respawn_tick = p->respawn_tick;
    out.flags = static_cast<u16>(p->cheats | (p->bot ? kEntBot : 0) | (p->alive ? 0 : kEntDead));
    out.kills = p->kills;
    out.deaths = p->deaths;
    out.spell = p->spell;
    out.gold = static_cast<u16>(p->gold > 65535 ? 65535 : p->gold);
    out.mode_flags = p->mode_flags;
    out.assists = p->assists;
    out.last_held_index = p->last_held_index;
    out.recharge_scale = sv_archetype_recharge_scale(*this, *p);
    return true;
}

// ---- System hooks ----

void WorldAccess::systems_player_spawn(GameWorld& w, EntityHandle player) {
    for (u32 i = 0; i < game_system_count(); ++i) {
        const GameSystem& s = game_system(i);
        if (s.on_player_spawn) s.on_player_spawn(w, player, s.user);
    }
}

void WorldAccess::systems_player_death(GameWorld& w, EntityHandle victim, const DamageInfo& info) {
    for (u32 i = 0; i < game_system_count(); ++i) {
        const GameSystem& s = game_system(i);
        if (s.on_player_death) s.on_player_death(w, victim, info, s.user);
    }
}

void WorldAccess::systems_damage(GameWorld& w, EntityHandle target, const DamageInfo& info, const DamageResult& r) {
    for (u32 i = 0; i < game_system_count(); ++i) {
        const GameSystem& s = game_system(i);
        if (s.on_damage) s.on_damage(w, target, info, r, s.user);
    }
}

}  // namespace game
