// Server host.
#include "game/server/sv_main.h"

#include "engine/core/gdf.h"
#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/core/os.h"
#include "engine/core/profile.h"
#include "engine/core/string_util.h"
#include "engine/core/time.h"
#include "engine/fs/fs.h"
#include "game/server/bot_director.h"
#include "game/server/sv_archetypes.h"
#include "game/server/sv_conduct.h"
#include "game/server/sv_cvars.h"
#include "game/server/sv_lifetime.h"
#include "game/server/sv_minions.h"
#include "game/server/sv_movevars.h"
#include "game/server/sv_spell.h"
#include "game/server/sv_sunder.h"

namespace game {

namespace {

struct BotSlot {
    bool active = false;
    bool sunder = false;   // run by the BotDirector (behaviour "sunder"), not `brain`
    bool ordered = false;  // a Sunder bot under bot_goto or bot_use: `brain` runs it until sv_release_bot
    BotDifficulty difficulty = BotDifficulty::Normal;
    BotBrain brain;
    grim::FixedString<32> behavior;   // effective behavior on this map ("wander" when the route is missing)
    grim::FixedString<32> requested;  // behavior asked for by bot_add: kept across map changes
};

struct ServerState {
    bool initialized = false;
    ServerConfig config;
    GameWorld* world = nullptr;
    ItemTable items;
    SurfaceTable surfaces;
    grim::GdfDocument materials{grim::MemTag::Game};
    bool have_materials = false;
    RouteSet routes;
    BotSlot bots[kMaxPlayers];
    BotDirector* director = nullptr;  // the Sunder bots (bot_director.h)
    BotDefs bot_defs;                 // defs/bots.gdf
    u32 definitions_version = 0;      // counts the loads of the definitions
    DemoRecorder* recorder = nullptr;
    bool auto_recording = false;  // the recording is one of sv_autorecord
    MapRotation rotation;
    ServerNetHook* hook = nullptr;
    ServerTiming timing;
    ConductMonitor conduct;
    u32 movevars_modified = 0xFFFFFFFFu;
    u32 rules_modified = 0xFFFFFFFFu;
};

ServerState& state() {
    static ServerState s;
    return s;
}

u32 rules_modified_count() {
    return sv_respawn_time.modified_count() + mp_friendlyfire.modified_count() + sv_fall_damage.modified_count() +
           sv_cheats.modified_count() + sv_mode_cvars_modified();
}

bool valid_file_name(std::string_view name) {
    if (name.empty() || name.size() > 64) return false;
    for (char c : name) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
                        c == '-' || c == '.';
        if (!ok) return false;
    }
    return name[0] != '.';
}

void load_routes(std::string_view map) {
    ServerState& s = state();
    s.routes.clear();
    char path[128];
    grim::str_format(path, sizeof(path), "maps/%.*s.route.gdf", static_cast<int>(map.size()), map.data());
    if (!grim::fs_exists(path)) return;
    grim::Result<grim::Blob> text = grim::fs_read_text(path, grim::MemTag::Temp);
    if (!text) {
        grim::log_warn("server: %s", text.error().message);
        return;
    }
    if (grim::Status st = s.routes.parse(text->text(), path); !st) {
        grim::log_warn("server: %s", st.error().message);
        s.routes.clear();
        return;
    }
    grim::log_info("server: %u bot route(s) from %s", s.routes.count(), path);
}

struct PlayerRecord {
    u8 slot;
    u8 team;
    bool bot;
    grim::FixedString<kMaxPlayerNameLength> name;
};

u32 collect_players(PlayerRecord* out) {
    ServerState& s = state();
    u32 n = 0;
    if (!s.world || !s.world->loaded()) return 0;
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const PlayerComponent* p = s.world->player(slot);
        if (!p) continue;
        out[n].slot = static_cast<u8>(slot);
        out[n].team = p->team;
        out[n].bot = p->bot;
        out[n].name = p->name;
        ++n;
    }
    return n;
}

void configure_bot(u32 slot, std::string_view behavior, BotDifficulty difficulty) {
    ServerState& s = state();
    BotSlot& b = s.bots[slot];
    b.active = true;
    b.sunder = false;
    b.ordered = false;
    b.difficulty = difficulty;
    b.brain = BotBrain();
    b.behavior.assign(behavior);
    b.requested.assign(behavior);
    s.director->remove_bot(slot);
    const u64 seed = s.world ? s.world->rng_seed() ^ (0x9E3779B97F4A7C15ull * (slot + 1)) : slot;
    if (behavior == "sunder") {
        if (s.world && s.world->nav().loaded() && game_rules_sunder(s.world->rules())) {
            b.sunder = true;
            s.director->add_bot(slot, difficulty, seed);
            return;
        }
        grim::log_warn("server: sunder bots need a Sunder map with a navmesh; the bot wanders");
        b.brain.set_wander(seed);
        b.behavior.assign("wander");
        return;
    }
    if (behavior == "idle") {
        b.brain.set_idle();
        return;
    }
    if (behavior == "wander") {
        b.brain.set_wander(seed);
        return;
    }
    const Route* route = behavior.empty() ? (s.routes.count() ? &s.routes.at(0) : nullptr) : s.routes.find(behavior);
    if (route) {
        b.brain.set_route(*route);
        b.behavior.assign(route->name.view());
        return;
    }
    if (!behavior.empty()) {
        grim::log_warn("server: no route '%.*s' on this map; the bot wanders", static_cast<int>(behavior.size()),
                       behavior.data());
    }
    b.brain.set_wander(seed);
    b.behavior.assign("wander");
}

}  // namespace

namespace {

grim::Result<grim::Blob> read_defs(const char* path) { return grim::fs_read_text(path, grim::MemTag::Temp); }

// defs/items.gdf over the items in use. A missing or broken file leaves those, or the built-in items at the start.
void load_items(ServerState& s) {
    const grim::Result<grim::Blob> text = read_defs("defs/items.gdf");
    grim::Status st = text ? grim::Status() : grim::Status(text.error());
    if (text) {
        // Tried in a table of its own: a failed load empties the table.
        ItemTable* fresh = grim::mem_new<ItemTable>(grim::MemTag::Game);
        st = fresh->load_gdf(text->text(), "defs/items.gdf");
        const bool usable = st.ok() && fresh->count() > 0;
        grim::mem_delete(fresh);
        if (usable && s.items.load_gdf(text->text(), "defs/items.gdf").ok()) return;
    }
    if (!st) grim::log_error("server: %s", st.error().message);
    const bool keep = s.items.count() > 0;
    grim::log_warn("server: using the %s items", keep ? "previous" : "built-in");
    if (!keep) s.items.load_builtin();
}

// defs/bots.gdf, else the built-in values.
void load_bot_defs(ServerState& s) {
    s.bot_defs.load_builtin(s.items);
    if (!grim::fs_exists("defs/bots.gdf")) return;
    const grim::Result<grim::Blob> text = read_defs("defs/bots.gdf");
    if (!text) return;
    if (grim::Status st = s.bot_defs.load(text->text(), "defs/bots.gdf", s.items); !st) {
        grim::log_warn("server: %s; built-in bot definitions", st.error().message);
    }
}

// Reads the definitions of the next world: items and minions, modes and economy, archetypes, bots (the spell system
// reads the casts itself when the map loads). No world may be running on them. Surfaces and materials are read once,
// by sv_init: compiled maps refer to them by number.
void load_definitions(ServerState& s) {
    load_items(s);
    if (grim::Status st = sv_mode_load_definitions(); !st) {
        grim::log_warn("server: %s; keeping the previous game rules", st.error().message);
    }
    sv_archetypes_load_definitions();
    sv_minions_load_definitions();
    load_bot_defs(s);
    ++s.definitions_version;
}

BotDifficulty difficulty_of(i32 level) {
    const i32 v = level < 0 ? bot_difficulty.i() : level;
    return static_cast<BotDifficulty>(v < 0 ? 0 : (v > 2 ? 2 : v));
}

}  // namespace

// ---- Init ----

bool sv_init(const ServerConfig& config) {
    ServerState& s = state();
    sv_commands_link();
    sv_player_commands_link();
    sv_spells_init();      // the "spells" GameSystem (game/server/sv_spell.h)
    sv_sunder_init();      // MVP M3: the "sunder" GameSystem (game/server/sv_sunder.h)
    sv_archetypes_init();  // MVP M8: the "archetypes" GameSystem (game/server/sv_archetypes.h)
    sv_minions_init();     // MVP M8: the "minions" GameSystem (game/server/sv_minions.h)
    s.config = config;
    s.initialized = true;
    if (!s.director) s.director = grim::mem_new<BotDirector>(grim::MemTag::Game);
    load_definitions(s);
    bool surfaces_ok = false;
    if (grim::fs_exists("defs/surfaces.gdf")) {
        grim::Result<grim::Blob> text = grim::fs_read_text("defs/surfaces.gdf", grim::MemTag::Temp);
        surfaces_ok = text && s.surfaces.parse(text->text(), "defs/surfaces.gdf").ok() && s.surfaces.count() > 0;
    }
    if (!surfaces_ok) s.surfaces.load_builtin();
    s.have_materials = false;
    if (grim::fs_exists("defs/materials.gdf")) {
        grim::Result<grim::Blob> text = grim::fs_read_text("defs/materials.gdf", grim::MemTag::Temp);
        s.have_materials = text && grim::gdf_parse(text->text(), "defs/materials.gdf", s.materials).ok();
    }
    grim::log_info("server: %u items, %u surface types%s", s.items.count(), s.surfaces.count(),
                   s.have_materials ? "" : " (no materials.gdf: footstep surfaces unknown)");
    return true;
}

void sv_shutdown() {
    ServerState& s = state();
    sv_stop_record();
    if (s.world) {
        if (s.hook && s.world->loaded()) s.hook->on_map_unloading(*s.world);
        s.world->unload();
        grim::mem_delete(s.world);
        s.world = nullptr;
    }
    if (s.recorder) {
        grim::mem_delete(s.recorder);
        s.recorder = nullptr;
    }
    for (BotSlot& b : s.bots) b.active = false;
    if (s.director) {
        grim::mem_delete(s.director);
        s.director = nullptr;
    }
    s.routes.clear();
    s.hook = nullptr;
    s.initialized = false;
}

// ---- Settings ----

namespace {

// The random seed of the next world. Spread, the Seed's carrier and the bots follow from it, so a client that knew it
// could compute every shot before firing: a dedicated server draws a new one for every world.
u64 next_world_seed(const ServerState& s) {
    u64 seed = 0;
    if (grim::parse_u64(sv_seed.view(), &seed) && seed != 0) return seed;
    if (s.config.dedicated) {
        if (grim::os_random_u64(&seed)) return seed;
        grim::log_error("server: no random numbers from the system; the match seed is the public default");
    }
    return GameWorldConfig{}.rng_seed;
}

}  // namespace

GameRules sv_rules_from_cvars() {
    GameRules r;
    r.respawn_time = sv_respawn_time.f();
    r.friendly_fire = mp_friendlyfire.b() ? 1u : 0u;
    r.fall_damage = sv_fall_damage.b() ? 1u : 0u;
    r.cheats = sv_cheats.b() ? 1u : 0u;
    sv_mode_apply_cvars(r);
    game_rules_sanitize(r);
    return r;
}

GameWorldConfig sv_world_config() {
    ServerState& s = state();
    GameWorldConfig cfg;
    cfg.move_vars = sv_move_vars();
    cfg.rules = sv_rules_from_cvars();
    cfg.rng_seed = next_world_seed(s);
    cfg.items = &s.items;
    cfg.surfaces = &s.surfaces;
    cfg.materials = s.have_materials ? &s.materials : nullptr;
    cfg.buy_menu = &sv_buy_menu();
    cfg.keep_render_data = !s.config.dedicated;  // the client of a local game draws this copy of the map
    return cfg;
}

const ItemTable& sv_items() { return state().items; }

u32 sv_definitions_version() { return state().definitions_version; }

namespace {

// Whether two tables have the same names in the same order: a running world refers to their entries by number.
template <typename Table>
bool same_names(const Table& a, const Table& b) {
    if (a.count() != b.count()) return false;
    for (u32 i = 0; i < a.count(); ++i) {
        if (a.at(i).name.view() != b.at(i).name.view()) return false;
    }
    return true;
}

grim::Status changed_list(const char* what) {
    return grim::make_error(grim::ErrorCode::InvalidArgument,
                            "%s were added, removed, renamed or reordered; start the map again (`map` or "
                            "`map_restart`) to load them",
                            what);
}

// The files of one reload, all read and tried before anything of the running world changes.
struct ReloadedDefinitions {
    grim::Blob items_text;
    ItemTable items;
    MinionTable minions;
    ArchetypeTable archetypes;
    BotDefs bots;

    grim::Status read(const ServerState& s) {
        grim::Result<grim::Blob> text = read_defs("defs/items.gdf");
        if (!text) return text.error();
        items_text = std::move(*text);
        GRIM_TRY(items.load_gdf(items_text.text(), "defs/items.gdf"));
        if (!same_names(items, s.items)) return changed_list("items");
        GRIM_TRY(minions.load(items_text.text(), "defs/items.gdf"));
        if (!same_names(minions, sv_minion_defs())) return changed_list("minions");
        if (grim::fs_exists("defs/archetypes.gdf")) {
            text = read_defs("defs/archetypes.gdf");
            if (!text) return text.error();
            GRIM_TRY(archetypes.load_gdf(text->text(), "defs/archetypes.gdf"));
            if (!same_names(archetypes, sv_archetypes())) return changed_list("archetypes");
        }
        if (grim::fs_exists("defs/bots.gdf")) {
            text = read_defs("defs/bots.gdf");
            if (!text) return text.error();
            GRIM_TRY(bots.load(text->text(), "defs/bots.gdf", items));
        }
        return {};
    }
};

}  // namespace

grim::Status sv_reload_definitions() {
    ServerState& s = state();
    if (!s.world || !s.world->loaded()) return grim::make_error(grim::ErrorCode::InvalidArgument, "no map running");
    if (s.auto_recording) sv_stop_record();
    if (sv_recording()) {
        return grim::make_error(grim::ErrorCode::InvalidArgument, "not while recording a demo (stop first)");
    }
    ReloadedDefinitions* fresh = grim::mem_new<ReloadedDefinitions>(grim::MemTag::Game);
    grim::Status st = fresh->read(s);
    if (st) st = sv_mode_load_definitions();  // the last that can fail; it changes nothing when it does
    if (st) {
        load_definitions(s);
        if (!sv_spells_reload(*s.world, fresh->items_text.text(), "defs/items.gdf")) {
            st = grim::make_error(grim::ErrorCode::Corrupt, "spell definitions: see the log");
        }
    }
    grim::mem_delete(fresh);
    if (!st) return st;
    s.world->set_rules(sv_rules_from_cvars());
    s.world->write_buy_menu();
    grim::log_info("reload_defs: %u items, minions, archetypes, bots, game rules and economy (item hash %016llx)",
                   s.items.count(), static_cast<unsigned long long>(s.items.sim_hash()));
    return {};
}

// ---- Recording ----

namespace {

// Records the world from now on, which must be at tick 0, to demos/<name>.gdem.
grim::Status start_recording(ServerState& s, std::string_view name, DemoHashes hashes) {
    char rel[128];
    grim::str_format(rel, sizeof(rel), "demos/%.*s.gdem", static_cast<int>(name.size()), name.data());
    char path[1024];
    if (!grim::fs_user_path(rel, path, sizeof(path), true)) {
        return grim::make_error(grim::ErrorCode::NotFound, "record: no user directory to write '%s'", rel);
    }
    if (!s.recorder) s.recorder = grim::mem_new<DemoRecorder>(grim::MemTag::Demo);
    GRIM_TRY(s.recorder->open_file(path, demo_header_for_world(*s.world), hashes));
    s.world->set_recorder(s.recorder);
    grim::log_info("record: recording to %s", path);
    return {};
}

// The automatic recording of a world that just started (sv_autorecord).
void start_auto_recording(ServerState& s) {
    if (sv_autorecord.i() <= 0) return;
    sv_prune_auto_records(static_cast<u32>(sv_autorecord.i()));
    const auto name = sv_auto_record_name(s.world->map_name());
    if (grim::Status st = start_recording(s, name.view(), DemoHashes::EverySecond); !st) {
        grim::log_warn("%s", st.error().message);
        return;
    }
    s.auto_recording = true;
}

// After each tick: a failed or endless recording stops.
void watch_recording(ServerState& s) {
    if (!sv_recording()) return;
    if (s.recorder->failed()) {
        grim::log_error("record: write error, recording stopped");
        sv_stop_record();
    } else if (s.auto_recording && s.recorder->ticks() >= kAutoRecordTicks) {
        sv_stop_record();
    }
}

}  // namespace

// ---- Map ----

grim::Status sv_map(std::string_view name) {
    ServerState& s = state();
    if (!s.initialized) sv_init(ServerConfig{});
    if (!valid_file_name(name)) {
        return grim::make_error(grim::ErrorCode::InvalidArgument, "map: invalid name '%.*s'",
                                static_cast<int>(name.size()), name.data());
    }
    char path[128];
    grim::str_format(path, sizeof(path), "maps/%.*s.gbsp", static_cast<int>(name.size()), name.data());
    if (!grim::fs_exists(path)) {  // before anything of the running match is touched
        return grim::make_error(grim::ErrorCode::NotFound, "no map '%.*s' (%s)", static_cast<int>(name.size()),
                                name.data(), path);
    }
    // Keep the bots across the map change.
    PlayerRecord players[kMaxPlayers];
    const u32 n = collect_players(players);
    grim::FixedString<32> behaviors[kMaxPlayers];
    BotDifficulty difficulties[kMaxPlayers] = {};
    // The requested behavior, not the effective one: a route bot that wandered on
    // a map without its route takes the route again where it exists.
    for (u32 i = 0; i < n; ++i) {
        behaviors[i] = s.bots[players[i].slot].requested;
        difficulties[i] = s.bots[players[i].slot].difficulty;
    }
    sv_stop_record();
    if (s.world && s.world->loaded() && s.hook) s.hook->on_map_unloading(*s.world);
    if (!s.world) s.world = grim::mem_new<GameWorld>(grim::MemTag::Game);
    for (BotSlot& b : s.bots) b.active = false;
    const f64 t0 = grim::time_seconds();
    s.world->unload();
    if (s.hook) s.hook->on_map_released();
    load_definitions(s);
    if (grim::Status st = s.world->load_map(name, sv_world_config()); !st) {
        return st;
    }
    load_routes(name);
    s.director->on_map_loaded(*s.world, s.bot_defs);
    s.movevars_modified = sv_movevars_modified_count();
    s.rules_modified = rules_modified_count();
    for (u32 i = 0; i < n; ++i) {
        if (!players[i].bot) continue;
        sv_add_bot(players[i].name.view(), behaviors[i].view(), players[i].team, static_cast<i32>(difficulties[i]));
    }
    start_auto_recording(s);
    sv_reset_timing();
    grim::log_info("map: %.*s ready in %.1f ms", static_cast<int>(name.size()), name.data(),
                   (grim::time_seconds() - t0) * 1000.0);
    if (s.hook) s.hook->on_map_loaded(*s.world);
    return {};
}

namespace {

grim::Status restart_world(ServerState& s) {
    if (!s.world || !s.world->loaded()) return grim::make_error(grim::ErrorCode::InvalidArgument, "no map loaded");
    sv_stop_record();  // a demo has one tick 0
    PlayerRecord players[kMaxPlayers];
    const u32 n = collect_players(players);
    if (s.hook) s.hook->on_map_unloading(*s.world);
    load_definitions(s);
    GRIM_TRY(s.world->restart(sv_world_config()));
    s.director->on_map_loaded(*s.world, s.bot_defs);
    s.movevars_modified = sv_movevars_modified_count();
    s.rules_modified = rules_modified_count();
    for (u32 i = 0; i < n; ++i) {
        s.world->add_player(players[i].name.view(), players[i].team, players[i].bot, players[i].slot);
        BotSlot& b = s.bots[players[i].slot];
        if (!players[i].bot || !b.active) continue;
        b.ordered = false;
        if (b.sunder) {
            const u64 seed = s.world->rng_seed() ^ (0x9E3779B97F4A7C15ull * (players[i].slot + 1u));
            s.director->add_bot(players[i].slot, b.difficulty, seed);
        } else {
            b.brain.restart();
        }
    }
    sv_reset_timing();
    return {};
}

}  // namespace

grim::Status sv_restart() {
    ServerState& s = state();
    GRIM_TRY(restart_world(s));
    start_auto_recording(s);
    if (s.hook) s.hook->on_map_loaded(*s.world);
    return {};
}

bool sv_running() {
    ServerState& s = state();
    return s.world && s.world->loaded();
}

GameWorld* sv_world() { return sv_running() ? state().world : nullptr; }

// ---- Tick ----

namespace {

// Disconnects the players whose aim looks like a program's (sv_conduct.h).
void kick_suspects(ServerState& s) {
    if (!s.hook || !sv_conduct_kick.b()) return;
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const Conduct* conduct = s.conduct.of(slot);
        if (conduct && conduct_signs(*conduct) >= kConductKick) s.hook->kick_player(slot, "suspected cheating");
    }
}

}  // namespace

void sv_frame() {
    GRIM_PROFILE_SCOPE("server frame");
    ServerState& s = state();
    if (!sv_running()) return;
    GameWorld& w = *s.world;
    const f64 t0 = grim::time_seconds();
    if (s.hook) s.hook->before_tick(w);
    if (sv_bots_auto()) sv_bots_balance();  // after joins and leaves, before the brains think
    s.director->update(w);
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        BotSlot& b = s.bots[slot];
        if (!b.active) continue;
        const PlayerComponent* p = w.player(slot);
        if (!p || !p->bot) {
            b.active = false;
            s.director->remove_bot(slot);
            continue;
        }
        if (!b.sunder || b.ordered) {
            w.set_player_cmd(slot, b.brain.think(w, slot));
            continue;
        }
        const BotOutput out = s.director->think(w, slot);
        if (out.action != PlayerAction::None) w.player_action(slot, out.action, out.action_arg);
        w.set_player_cmd(slot, out.cmd);
        if ((bot_debug.i() == static_cast<i32>(slot) || bot_debug.i() == kBotDebugAll) && w.tick() % 32 == 0) {
            char line[384];
            s.director->bot(slot).describe(line, sizeof(line));
            // The held item with its charges and reserve, and the item the command selects (0: none).
            const bool holds = p->held_index < p->inventory_count;
            grim::log_info(
                "bot_debug %s%s t%u: pos (%.3f %.3f %.3f) speed %.0f cmd f%d s%d b%x i%u held %s %u/%u | %s",
                p->name.c_str(), p->alive ? "" : " (dead)", w.tick(), static_cast<double>(p->pm.origin.x),
                static_cast<double>(p->pm.origin.y), static_cast<double>(p->pm.origin.z),
                static_cast<double>(grim::length2d(p->pm.velocity)), out.cmd.forward, out.cmd.side, out.cmd.buttons,
                out.cmd.item_select, holds ? w.items().at(p->inventory[p->held_index]).name.c_str() : "nothing",
                holds ? p->spell.charges[p->held_index] : 0u, holds ? p->spell.reserve[p->held_index] : 0u, line);
        }
    }
    const u32 mv = sv_movevars_modified_count();
    if (mv != s.movevars_modified) {
        s.movevars_modified = mv;
        w.set_move_vars(sv_move_vars());
    }
    const u32 rules = rules_modified_count();
    if (rules != s.rules_modified) {
        s.rules_modified = rules;
        w.set_rules(sv_rules_from_cvars());
    }
    w.run_tick();
    s.conduct.after_tick(w);
    watch_recording(s);
    s.rotation.after_tick(w, s.auto_recording);
    if (s.hook) s.hook->after_tick(w);
    kick_suspects(s);
    const f64 ms = (grim::time_seconds() - t0) * 1000.0;
    ServerTiming& t = s.timing;
    ++t.ticks;
    t.last_ms = ms;
    t.total_ms += ms;
    if (ms > t.max_ms) t.max_ms = ms;
    t.last_allocs = grim::mem_frame_alloc_count();
}

const ServerTiming& sv_timing() { return state().timing; }
const ConductMonitor& sv_conduct() { return state().conduct; }
void sv_reset_timing() { state().timing = ServerTiming{}; }

void sv_set_net_hook(ServerNetHook* hook) { state().hook = hook; }
ServerNetHook* sv_net_hook() { return state().hook; }

// ---- Players and bots ----

i32 sv_add_bot(std::string_view name, std::string_view behavior, u8 team, i32 difficulty) {
    ServerState& s = state();
    if (!sv_running()) {
        grim::log_warn("bot_add: no map running");
        return -1;
    }
    if (s.world->player_count() >= static_cast<u32>(sv_maxplayers.i())) {
        grim::log_warn("bot_add: server full (sv_maxplayers %d)", sv_maxplayers.i());
        return -1;
    }
    char generated[kMaxPlayerNameLength];
    if (name.empty()) {
        grim::str_format(generated, sizeof(generated), "bot%u", s.world->player_count() + 1);
        name = generated;
    }
    const i32 slot = s.world->add_player(name, team, true);
    if (slot < 0) {
        grim::log_warn("bot_add: no free player slot");
        return -1;
    }
    const BotDifficulty skill = difficulty_of(difficulty);
    configure_bot(static_cast<u32>(slot), behavior, skill);
    grim::log_info("bot_add: '%s' in slot %d (%s%s%s)", s.world->player(static_cast<u32>(slot))->name.c_str(), slot,
                   s.bots[slot].behavior.c_str(), s.bots[slot].sunder ? ", " : "",
                   s.bots[slot].sunder ? bot_difficulty_name(skill) : "");
    return slot;
}

bool sv_remove_player(u32 slot) {
    ServerState& s = state();
    if (!sv_running() || slot >= kMaxPlayers) return false;
    s.bots[slot].active = false;
    s.director->remove_bot(slot);
    return s.world->remove_player(slot);
}

std::string_view sv_default_bot_behavior() {
    const GameWorld* w = sv_world();
    return w && w->nav().loaded() && game_rules_sunder(w->rules()) ? "sunder" : "wander";
}

const BotDirector* sv_bot_director() { return state().director; }

std::string_view sv_next_bot_name() {
    // The first defs/bots.gdf name no player uses.
    ServerState& s = state();
    for (u32 i = 0; i < s.bot_defs.name_count(); ++i) {
        const std::string_view name = s.bot_defs.name(i);
        bool used = false;
        for (u32 slot = 0; slot < kMaxPlayers && s.world && !used; ++slot) {
            const PlayerComponent* p = s.world->player(slot);
            used = p && grim::str_iequal(p->name.view(), name);
        }
        if (!used) return name;
    }
    return {};
}

BotBrain* sv_bot(u32 slot) {
    ServerState& s = state();
    return slot < kMaxPlayers && s.bots[slot].active ? &s.bots[slot].brain : nullptr;
}

BotBrain* sv_order_bot(u32 slot) {
    BotBrain* const brain = sv_bot(slot);
    if (brain) state().bots[slot].ordered = true;
    return brain;
}

void sv_release_bot(u32 slot) {
    if (!sv_bot(slot)) return;
    BotSlot& b = state().bots[slot];
    b.ordered = false;
    b.brain.set_use(false);
}

// ---- Demos ----

bool sv_recording() {
    ServerState& s = state();
    return s.recorder && s.recorder->active();
}

bool sv_auto_recording() { return state().auto_recording; }

grim::Status sv_record(std::string_view name) {
    ServerState& s = state();
    if (!sv_running()) return grim::make_error(grim::ErrorCode::InvalidArgument, "record: no map running");
    if (!valid_file_name(name)) {
        return grim::make_error(grim::ErrorCode::InvalidArgument, "record: invalid demo name '%.*s'",
                                static_cast<int>(name.size()), name.data());
    }
    // A demo starts from a fresh map: restart at tick 0 with the same players.
    GRIM_TRY(restart_world(s));
    const grim::Status st = start_recording(s, name, DemoHashes::EveryTick);
    if (s.hook) s.hook->on_map_loaded(*s.world);
    return st;
}

bool sv_stop_record() {
    ServerState& s = state();
    if (!s.recorder || !s.recorder->active()) return false;
    s.auto_recording = false;
    if (s.world) s.world->set_recorder(nullptr);
    const u64 hash = s.world && s.world->loaded() ? s.world->state_hash() : 0;
    const bool ok = s.recorder->finish(hash);
    grim::log_info("record: %s %s: %u ticks, %llu bytes, final hash %016llx", ok ? "wrote" : "FAILED",
                   s.recorder->path(), s.recorder->ticks(), static_cast<unsigned long long>(s.recorder->bytes()),
                   static_cast<unsigned long long>(hash));
    return ok;
}

namespace {
DemoViewerFn g_demo_viewer = nullptr;
}  // namespace

void sv_set_demo_viewer(DemoViewerFn viewer) { g_demo_viewer = viewer; }
DemoViewerFn sv_demo_viewer() { return g_demo_viewer; }

grim::Status sv_playdemo(std::string_view name, DemoPlaybackReport* report) {
    if (!valid_file_name(name)) {
        return grim::make_error(grim::ErrorCode::InvalidArgument, "playdemo: invalid demo name '%.*s'",
                                static_cast<int>(name.size()), name.data());
    }
    char rel[128];
    grim::str_format(rel, sizeof(rel), "demos/%.*s.gdem", static_cast<int>(name.size()), name.data());
    grim::Result<grim::Blob> bytes = grim::fs_read(rel, grim::MemTag::Demo);
    if (!bytes) return grim::error_with_context(bytes.error(), "playdemo");
    GameWorld* world = grim::mem_new<GameWorld>(grim::MemTag::Game);
    ConductMonitor* conduct = grim::mem_new<ConductMonitor>(grim::MemTag::Game);
    DemoPlayback play;
    grim::Status st = play.begin(*world, bytes->span(), sv_world_config());
    if (st) {
        for (;;) {
            const DemoPlayback::Step step = play.step();
            if (step == DemoPlayback::Step::Tick) {
                conduct->after_tick(*world);
                continue;
            }
            if (step == DemoPlayback::Step::Error) st = play.error();
            break;
        }
    }
    const DemoPlaybackReport r = play.report();
    conduct->report();
    play.end();
    grim::mem_delete(conduct);
    grim::mem_delete(world);
    if (report) *report = r;
    if (!st) return st;
    const bool match = r.complete && r.matches();
    grim::log_info("playdemo %s: %u ticks in %.1f ms (%.3f ms/tick), final hash %016llx, recorded %016llx: %s", rel,
                   r.ticks, r.seconds * 1000.0, r.ticks ? r.seconds * 1000.0 / r.ticks : 0.0,
                   static_cast<unsigned long long>(r.final_hash),
                   static_cast<unsigned long long>(r.recorded_final_hash),
                   match ? "DETERMINISTIC" : (r.complete ? "MISMATCH" : "incomplete demo"));
    if (r.mismatches) {
        grim::log_warn("playdemo: %u tick(s) differ, first at tick %u", r.mismatches, r.first_mismatch_tick);
    }
    if (!match) {
        return grim::make_error(grim::ErrorCode::Corrupt, "playdemo: %s",
                                r.complete ? "re-simulation does not match the recording" : "demo has no trailer");
    }
    return {};
}

grim::Status sv_demo_bot(std::string_view map, std::string_view route, f32 seconds, std::string_view demo_name) {
    ServerState& s = state();
    if (!(seconds > 0.0f) || seconds > 3600.0f) {
        return grim::make_error(grim::ErrorCode::InvalidArgument, "demo_bot: seconds must be in (0, 3600]");
    }
    GRIM_TRY(sv_map(map));
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        if (s.world->player(slot)) sv_remove_player(slot);
    }
    const i32 slot = sv_add_bot("runner", route, kTeamNone);
    if (slot < 0) return grim::make_error(grim::ErrorCode::Internal, "demo_bot: cannot add the bot");
    GRIM_TRY(sv_record(demo_name));
    const u32 ticks = seconds_to_ticks(seconds);
    sv_reset_timing();
    const f64 t0 = grim::time_seconds();
    for (u32 i = 0; i < ticks; ++i) {
        grim::mem_begin_frame();
        sv_frame();
    }
    const f64 wall = grim::time_seconds() - t0;
    const ServerTiming timing = sv_timing();
    if (!sv_stop_record()) return grim::make_error(grim::ErrorCode::Io, "demo_bot: recording failed");
    const BotBrain* brain = sv_bot(static_cast<u32>(slot));
    if (brain) {
        const BotStats& st = brain->stats();
        const f32 secs = static_cast<f32>(ticks) * grim::kTickSecondsF;
        grim::log_info(
            "demo_bot: %u ticks in %.1f ms (avg %.3f ms/tick, max %.3f ms); route '%s': %u waypoints, %u laps, "
            "%u stuck events, %u skipped, %u jumps, air %.0f%%, avg speed %.0f u/s, max %.0f u/s%s",
            ticks, wall * 1000.0, timing.ticks ? timing.total_ms / static_cast<f64>(timing.ticks) : 0.0, timing.max_ms,
            brain->route().name.c_str(), st.waypoints_reached, st.laps, st.stuck_events, st.skipped_waypoints, st.jumps,
            100.0 * st.air_ticks /
                static_cast<f64>(st.air_ticks + st.ground_ticks > 0 ? st.air_ticks + st.ground_ticks : 1),
            static_cast<double>(st.distance / secs), static_cast<double>(st.max_speed),
            brain->finished() ? ", finished" : "");
    }
    DemoPlaybackReport report;
    return sv_playdemo(demo_name, &report);
}

}  // namespace game
