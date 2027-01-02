// GameWorld: life cycle, inputs, the tick, names, entities, events and the game log.
#include <cmath>
#include <cstdarg>
#include <cstring>
#include <utility>

#include "engine/core/bit_equal.h"
#include "engine/core/log.h"
#include "engine/core/profile.h"
#include "engine/core/string_util.h"
#include "engine/fs/fs.h"
#include "game/server/gw_internal.h"
#include "game/shared/demo.h"
#include "game/shared/world_collision.h"

namespace game {

Vec3 movedir_from_angle(f32 angle) {
    if (angle == -1.0f) return Vec3(0.0f, 0.0f, 1.0f);
    if (angle == -2.0f) return Vec3(0.0f, 0.0f, -1.0f);
    f32 s = 0.0f, c = 1.0f;
    grim::det_sincos(grim::deg_to_rad(angle), &s, &c);
    return Vec3(c, s, 0.0f);
}

GameWorld::GameWorld() {
    builtin_items_.load_builtin();
    items_ = &builtin_items_;
}

GameWorld::~GameWorld() { unload(); }

// ---- Loading ----

grim::Status GameWorld::load_map(std::string_view name, const GameWorldConfig& config) {
    unload();
    if (name.empty() || name.size() >= 64) {
        return grim::make_error(grim::ErrorCode::InvalidArgument, "map name '%.*s' invalid",
                                static_cast<int>(name.size()), name.data());
    }
    for (char c : name) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
                        c == '-' || c == '.';
        if (!ok) return grim::make_error(grim::ErrorCode::InvalidArgument, "map name contains '%c'", c);
    }
    char path[128];
    grim::str_format(path, sizeof(path), "maps/%.*s.gbsp", static_cast<int>(name.size()), name.data());
    grim::Result<grim::Blob> blob = grim::fs_read(path, grim::MemTag::Temp);
    if (!blob) return grim::error_with_context(blob.error(), path);
    return load_map_from_memory(blob->span(), name, config);
}

grim::Status GameWorld::load_map_from_memory(grim::Span<const u8> gbsp, std::string_view name,
                                             const GameWorldConfig& config) {
    unload();
    map_name_.assign(name);
    grim::Result<grim::SharedBspMap> map = grim::SharedBspMap::load(gbsp, name);
    if (!map) {
        unload();
        return map.error();
    }
    bsp_ = std::move(*map);
    if (grim::Status st = finish_load(config); !st) {
        unload();
        return st;
    }
    return {};
}

grim::Status GameWorld::finish_load(const GameWorldConfig& config) {
    GRIM_TRY(build_world_collision(*bsp_, collision_));
    GRIM_TRY(map_entities_.parse(bsp_->entities_text()));
    // The navmesh is for bots and minions only: a bad one costs them their paths, not the map.
    if (grim::Status st = nav_.load(bsp_->lump_bytes(grim::gbsp::kLumpNavMesh)); !st) {
        grim::log_warn("game: %.*s: %s (bots have no paths)", static_cast<int>(map_name_.size()), map_name_.data(),
                       st.error().message);
    }
    items_ = config.items ? config.items : &builtin_items_;
    buy_menu_ = config.buy_menu;
    if (config.surfaces) {
        compute_brush_surfaces(*bsp_, config.materials, *config.surfaces, brush_surfaces_);
    } else {
        brush_surfaces_.clear();
        brush_surfaces_.resize(bsp_->brushes().size(), 0);
    }
    compute_alpha_tested_brushes(*bsp_, alpha_tested_brushes_);
    if (!config.keep_render_data) bsp_.drop_render_data();  // from here on nothing of the faces is read
    model_entity_.clear();
    model_entity_.resize(collision_.model_count(), static_cast<i16>(-1));
    loaded_ = true;
    reset_simulation(config);
    grim::log_info("game: map '%s' loaded: %u entities (%u map), %u brush models, %u spawn points", map_name_.c_str(),
                   entities_.live_count(), map_entities_.count(), collision_.model_count(), spawn_point_count());
    return {};
}

grim::Status GameWorld::restart(const GameWorldConfig& config) {
    if (!loaded_) return grim::make_error(grim::ErrorCode::InvalidArgument, "restart: no map loaded");
    for (u32 i = 0; i < game_system_count(); ++i) {
        const GameSystem& s = game_system(i);
        if (s.on_map_unload) s.on_map_unload(*this, s.user);
    }
    items_ = config.items ? config.items : items_;
    buy_menu_ = config.buy_menu ? config.buy_menu : buy_menu_;
    reset_simulation(config);
    return {};
}

void GameWorld::unload() {
    if (loaded_) {
        for (u32 i = 0; i < game_system_count(); ++i) {
            const GameSystem& s = game_system(i);
            if (s.on_map_unload) s.on_map_unload(*this, s.user);
        }
    }
    loaded_ = false;
    collision_.clear();
    map_entities_.clear();
    nav_.unload();
    bsp_.reset();
    brush_surfaces_.reset();
    alpha_tested_brushes_.reset();
    model_entity_.reset();
    clear_entities();
    config_strings_.clear();
    events_.clear();
    name_count_ = 0;
    tick_ = 0;
    recorder_open_tick_ = -1;
}

void GameWorld::clear_entities() {
    entities_.clear();
    for (EntityFuncs& funcs : funcs_) funcs = EntityFuncs{};
#define GAME_POOL_CLEAR(type, capacity, name) name##_.clear();
    GAME_COMPONENTS(GAME_POOL_CLEAR)
#undef GAME_POOL_CLEAR
    spawn_points_.clear();
}

void GameWorld::reset_simulation(const GameWorldConfig& config) {
    clear_entities();
    for (u32& c : spawn_cursor_) c = 0;
    for (u32 i = 0; i < name_count_; ++i) names_[i].clear();
    name_count_ = 0;
    config_strings_.clear();
    events_.clear();
    stats_ = TickStats{};
    sunder_ = SunderState{};
    for (u32 m = 0; m < collision_.model_count(); ++m) {
        collision_.set_model_transform(m, Vec3(), 0.0f);
        collision_.set_model_solid(m, true);
    }
    for (i16& entity : model_entity_) entity = -1;

    move_vars_ = config.move_vars;
    move_vars_sanitize(move_vars_);
    rules_ = config.rules;
    game_rules_sanitize(rules_);
    rng_seed_ = config.rng_seed;
    tick_ = 0;
    recorder_open_tick_ = -1;

    entities_.alloc_reserved(EntityTable::kWorldIndex, EntityType::World);
    entities_.at(EntityTable::kWorldIndex).classname = "worldspawn";
    entities_.at(EntityTable::kWorldIndex).brush_model = 0;
    entities_.at(EntityTable::kWorldIndex).flags = kEntSolid | kEntStatic;

    char text[kConfigStringLength];
    grim::str_format(text, sizeof(text), "spellstrike sim %u", kGameSimVersion);
    config_strings_.set(kCsVersion, text);
    config_strings_.set(kCsMapName, map_name_.view());
    grim::str_format(text, sizeof(text), "%016llx", static_cast<unsigned long long>(map_hash()));
    config_strings_.set(kCsMapHash, text);
    config_strings_.set(kCsMode, game_rules_sunder(rules_) ? "sunder" : "sandbox");
    for (u32 i = 0; i < items_->count() && i + 1 < kCsMaxItems; ++i) {
        config_strings_.set(kCsItems + i + 1, items_->at(i).name.view());
    }
    write_buy_menu();

    WorldAccess::spawn_map(*this);

    for (u32 i = 0; i < game_system_count(); ++i) {
        const GameSystem& s = game_system(i);
        if (s.on_map_load) s.on_map_load(*this, s.user);
    }
}

void GameWorld::write_buy_menu() {
    buy_menu_write(game_rules_sunder(rules_) ? buy_menu_ : nullptr, *items_, config_strings_);
}

u64 GameWorld::map_hash() const { return bsp_->simulation_hash(); }

// ---- Inputs ----

void GameWorld::note_input() {
    if (recorder_ && recorder_open_tick_ != static_cast<i64>(tick_)) {
        recorder_->on_tick_begin(tick_);
        recorder_open_tick_ = tick_;
    }
}

void GameWorld::set_move_vars(const MoveVars& vars) {
    MoveVars v = vars;
    move_vars_sanitize(v);
    if (move_vars_equal(v, move_vars_)) return;
    note_input();
    if (recorder_) recorder_->on_move_vars(v);
    move_vars_ = v;
}

void GameWorld::set_rules(const GameRules& rules) {
    GameRules r = rules;
    game_rules_sanitize(r);
    if (grim::bit_equal(r, rules_)) return;
    note_input();
    if (recorder_) recorder_->on_rules(r);
    const bool mode_changed = r.mode != rules_.mode;
    rules_ = r;
    if (mode_changed) {
        // A new mode starts from its first phase (the mode's system takes over at the next tick).
        sunder_ = SunderState{};
        config_strings_.set(kCsMode, game_rules_sunder(rules_) ? "sunder" : "sandbox");
        write_buy_menu();
    }
    if (!rules_.cheats) {
        // Cheats switched off: clear every player's cheat flags (recorded as such).
        for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
            PlayerComponent* p = player(slot);
            if (p && p->cheats) set_player_cheats(slot, 0);
        }
    }
}

bool GameWorld::set_player_cheats(u32 slot, u16 cheats) {
    PlayerComponent* p = player(slot);
    if (!p) return false;
    cheats &= static_cast<u16>(kEntNoclip | kEntGod);
    if (cheats && !rules_.cheats) return false;
    if (p->cheats == cheats) return true;
    note_input();
    if (recorder_) recorder_->on_cheats(slot, cheats);
    p->cheats = cheats;
    EntityCore& e = entities_.at(player_entity_index(slot));
    e.flags = static_cast<u16>((e.flags & ~(kEntNoclip | kEntGod)) | cheats);
    if (!(cheats & kEntNoclip) && p->alive) {
        // Leaving noclip: let pmove categorise from scratch (stuck nudge if inside a wall).
        p->pm.flags &= ~static_cast<u32>(kPmOnGround);
    }
    return true;
}

bool GameWorld::kill_player(u32 slot) {
    PlayerComponent* p = player(slot);
    if (!p || !p->alive) return false;
    note_input();
    if (recorder_) recorder_->on_kill_player(slot);
    DamageInfo info;
    info.attacker = player_handle(slot);
    info.inflictor = info.attacker;
    info.type = DamageType::Generic;
    info.flags = kDamageInstantKill | kDamageIgnoreGod | kDamageNoTag | kDamageNoKnockback;
    kill(player_handle(slot), info);
    return true;
}

bool GameWorld::player_action(u32 slot, PlayerAction action, u16 arg) {
    PlayerComponent* p = player(slot);
    if (!p || action == PlayerAction::None || action >= PlayerAction::Count) return false;
    if (action == PlayerAction::Give && !rules_.cheats) return false;
    note_input();
    if (recorder_) recorder_->on_player_action(slot, action, arg);
    const EntityHandle h = player_handle(slot);
    switch (action) {
        case PlayerAction::Give: {
            if (!p->alive || arg == 0 || arg > items_->count()) return false;
            const u16 id = static_cast<u16>(arg - 1u);
            // A second item of a slot that holds one (primary, secondary, melee) replaces it.
            const ItemSlot cls = items_->at(id).slot;
            if (cls == ItemSlot::Primary || cls == ItemSlot::Secondary || cls == ItemSlot::Melee) {
                const i32 old = find_inventory(slot, cls);
                if (old >= 0) remove_inventory_item(slot, static_cast<u32>(old));
            }
            const i32 index = add_inventory_item(slot, id);
            if (index < 0) return false;
            select_item(slot, static_cast<u8>(index + 1));
            return true;
        }
        case PlayerAction::Drop:
            if (!p->alive || p->held_index >= p->inventory_count) return false;
            return drop_inventory_item(slot, p->held_index, true).valid();
        default: break;
    }
    for (u32 i = 0; i < game_system_count(); ++i) {
        const GameSystem& s = game_system(i);
        if (s.on_player_action) s.on_player_action(*this, h, action, arg, s.user);
    }
    return true;
}

bool GameWorld::set_player_pose(u32 slot, u8 parts, Vec3 origin, Angles angles) {
    PlayerComponent* p = player(slot);
    if (!p || !p->alive || !rules_.cheats || parts == 0 || (parts & ~kPoseAll) != 0) return false;
    const f32 values[6] = {origin.x, origin.y, origin.z, angles.pitch, angles.yaw, angles.roll};
    for (const f32 v : values) {
        if (!std::isfinite(v)) return false;
    }
    note_input();
    if (recorder_) recorder_->on_set_pose(slot, parts, origin, angles);
    EntityCore& e = entities_.at(player_entity_index(slot));
    if (parts & kPoseOrigin) {
        // Like a spawn at `origin`, keeping the crouch (pmove categorises the ground next tick).
        const u32 ducked = p->pm.flags & static_cast<u32>(kPmDucked);
        PmoveState st = pmove_spawn_state(origin);
        st.flags = (st.flags & ~static_cast<u32>(kPmOnGround)) | ducked |
                   (p->pm.flags & static_cast<u32>(kPmJumpHeld | kPmDuckHeld));
        if (ducked) st.view_offset = kEyeOffsetDuck;
        p->pm = st;
        e.origin = p->pm.origin;
        e.velocity = Vec3();
        e.flags |= kEntTeleported;  // clients snap instead of interpolating
    }
    if (parts & kPoseAngles) {
        p->forced_angles = angles;
        ++p->forced_angles_seq;
        usercmd_set_angles(p->last_cmd, angles);
        e.angles = Angles(0.0f, angles.yaw, 0.0f);
    }
    return true;
}

u32 GameWorld::console_fire(std::string_view targetname) {
    if (!loaded_ || targetname.empty() || targetname.size() > kMaxNameLength - 1) return 0;
    // The demo format records printable ASCII target names only (GDEM op FireTargets): refuse anything else instead of
    // recording an op that makes the demo unreadable (tests/unit/game/demo_test.cpp).
    for (const char c : targetname) {
        if (static_cast<unsigned char>(c) < 0x20 || static_cast<unsigned char>(c) >= 0x7F) return 0;
    }
    note_input();
    if (recorder_) recorder_->on_fire_targets(targetname);
    const u16 name = find_name(targetname);
    return name ? fire_targets(name, kNullEntity) : 0;
}

bool GameWorld::set_player_cmd(u32 slot, const UserCmd& cmd) {
    PlayerComponent* p = player(slot);
    if (!p) return false;
    if (p->queue_count >= kMaxCmdQueue) return false;
    UserCmd c = cmd;
    usercmd_sanitize(c);
    p->queue[(p->queue_head + p->queue_count) % kMaxCmdQueue] = c;
    ++p->queue_count;
    return true;
}

// ---- Tick ----

void GameWorld::run_tick() {
    GRIM_PROFILE_SCOPE("world tick");
    if (!loaded_) return;
    note_input();
    // Drop the previous tick's events; keep those the inputs of this tick
    // pushed before it ran (console kill / ent_fire, players joining).
    events_.retain_tick(tick_);
    stats_ = TickStats{};
    const u32 hw = entities_.high_water();
    for (u32 i = 0; i < hw; ++i) {
        EntityCore& e = entities_.at(i);
        if (e.type == EntityType::None) continue;
        e.flags &= static_cast<u16>(~kEntTeleported);
        e.effect_bits &= static_cast<u16>(~kEfHurt);
    }
    for (u32 i = 0; i < game_system_count(); ++i) {
        const GameSystem& s = game_system(i);
        if (s.on_tick_begin) s.on_tick_begin(*this, s.user);
    }
    run_movers();
    run_dummies();
    run_players();
    run_dropped_items();
    run_thinks();
    for (u32 i = 0; i < game_system_count(); ++i) {
        const GameSystem& s = game_system(i);
        if (s.on_tick_end) s.on_tick_end(*this, s.user);
    }
    stats_.events = events_.size();
    const u32 done = tick_;
    ++tick_;
    if (recorder_) recorder_->on_tick_end(*this, done);
}

void GameWorld::run_movers() {
    const u32 hw = entities_.high_water();
    for (u32 i = 0; i < hw; ++i) {
        if (movers_.has(i) && entities_.live(i)) WorldAccess::run_mover(*this, i);
    }
}

void GameWorld::run_dummies() {
    const u32 hw = entities_.high_water();
    for (u32 i = 0; i < hw; ++i) {
        if (dummies_.has(i) && entities_.live(i)) WorldAccess::dummy_think(*this, i);
    }
}

void GameWorld::run_thinks() {
    const u32 hw = entities_.high_water();
    for (u32 i = 0; i < hw; ++i) {
        EntityCore& e = entities_.at(i);
        if (e.type == EntityType::None || e.next_think == 0 || e.next_think > tick_ || !funcs_[i].think) continue;
        e.next_think = 0;  // one-shot: the callback re-arms it
        funcs_[i].think(*this, entities_.handle_of(i));
    }
}

// ---- Names ----

u16 GameWorld::intern_name(std::string_view name) {
    if (name.empty()) return 0;
    const u16 existing = find_name(name);
    if (existing) return existing;
    if (name_count_ >= kMaxNames || name.size() >= kMaxNameLength) {
        grim::log_warn("game: name table full or name too long: '%.*s'", static_cast<int>(name.size()), name.data());
        return 0;
    }
    names_[name_count_].assign(name);
    return static_cast<u16>(++name_count_);
}

u16 GameWorld::find_name(std::string_view name) const {
    if (name.empty()) return 0;
    for (u32 i = 0; i < name_count_; ++i) {
        if (names_[i].view() == name) return static_cast<u16>(i + 1);
    }
    return 0;
}

std::string_view GameWorld::name_text(u16 id) const {
    return id >= 1 && id <= name_count_ ? names_[id - 1].view() : std::string_view();
}

// ---- Entities ----

EntityHandle GameWorld::spawn_entity(EntityType type, const char* classname) {
    if (type == EntityType::Player || type == EntityType::World) return kNullEntity;
    const EntityHandle h = entities_.alloc(type);
    if (!h) {
        grim::log_warn("game: entity table full, '%s' not spawned", classname ? classname : "?");
        return kNullEntity;
    }
    EntityCore& e = entities_.at(h.index());
    e.classname = classname ? classname : "";
    e.spawn_tick = tick_;
    funcs_[h.index()] = EntityFuncs{};
    return h;
}

void GameWorld::free_entity(EntityHandle h) {
    EntityCore* e = entities_.core(h);
    if (!e || e->type == EntityType::World) return;
    if (e->type == EntityType::Player) {
        const i32 slot = player_slot(h);
        if (slot >= 0) remove_player(static_cast<u32>(slot));
        return;
    }
    for (u32 i = 0; i < game_system_count(); ++i) {
        const GameSystem& s = game_system(i);
        if (s.on_entity_free) s.on_entity_free(*this, h, s.user);
    }
    const u32 index = h.index();
    if (e->brush_model >= 0 && static_cast<usize>(e->brush_model) < model_entity_.size() &&
        model_entity_[static_cast<usize>(e->brush_model)] == static_cast<i16>(index)) {
        model_entity_[static_cast<usize>(e->brush_model)] = -1;
        collision_.set_model_solid(static_cast<u32>(e->brush_model), false);
    }
#define GAME_POOL_REMOVE(type, capacity, name) name##_.remove(index);
    GAME_COMPONENTS(GAME_POOL_REMOVE)
#undef GAME_POOL_REMOVE
    funcs_[index] = EntityFuncs{};
    entities_.free(h);
}

EntityHandle GameWorld::entity_for_model(i32 model) const {
    if (model < 1 || static_cast<usize>(model) >= model_entity_.size()) return kNullEntity;
    const i16 index = model_entity_[static_cast<usize>(model)];
    return index < 0 ? kNullEntity : entities_.handle_of(static_cast<u32>(index));
}

// ---- Events ----

GameEvent* GameWorld::push_event(GameEventType type, EntityHandle entity) {
    GameEvent* e = events_.push(type, tick_);
    if (e) e->entity = entity;
    return e;
}

void GameWorld::entity_event(EntityHandle h, GameEventType type, u8 parm) {
    EntityCore* e = entities_.core(h);
    if (!e) return;
    e->event_type = static_cast<u8>(type);
    e->event_parm = parm;
    ++e->event_seq;
}

// ---- Game log ----

void game_log_prefix(const GameWorld& w, char* out, usize capacity) {
    const u32 hundredths = static_cast<u32>(w.time() * 100.0 + 0.5);
    const u32 minutes = hundredths / 6000u;
    const u32 rest = hundredths % 6000u;
    const u16 round = game_rules_sunder(w.rules()) ? w.sunder().round_number : u16{0};
    if (round) {
        grim::str_format(out, capacity, "[tick %u %u:%02u.%02u r%u]", w.tick(), minutes, rest / 100u, rest % 100u,
                         round);
    } else {
        grim::str_format(out, capacity, "[tick %u %u:%02u.%02u]", w.tick(), minutes, rest / 100u, rest % 100u);
    }
}

void game_log(const GameWorld& w, grim::LogLevel level, const char* fmt, ...) {
    if (!grim::log_enabled(level)) return;
    char prefix[64];
    game_log_prefix(w, prefix, sizeof(prefix));
    char message[1024];
    va_list args;
    va_start(args, fmt);
    grim::str_formatv(message, sizeof(message), fmt, args);
    va_end(args);
    grim::log_write(level, "%s %s", prefix, message);
}

}  // namespace game
