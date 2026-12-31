// Server console commands and cvars.
#include "engine/core/cmd.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "game/server/bot_director.h"
#include "game/server/game_system.h"
#include "game/server/map_rules.h"
#include "game/server/sv_conduct.h"
#include "game/server/sv_cvars.h"
#include "game/server/sv_main.h"

namespace game {

grim::Cvar sv_cheats("sv_cheats", "0", grim::CVAR_SERVER | grim::CVAR_REPLICATED,
                     "Allows cheat commands and cvars (noclip, god, ent_fire)", 0.0f, 1.0f);
grim::Cvar sv_maxplayers("sv_maxplayers", "10", grim::CVAR_SERVER, "Player slots (humans and bots)", 1.0f,
                         static_cast<f32>(kMaxPlayers));
grim::Cvar hostname("hostname", "Spellstrike Server", grim::CVAR_SERVER, "Server name shown to players");
grim::Cvar sv_respawn_time("sv_respawn_time", "3", grim::CVAR_SERVER,
                           "Sandbox: seconds from death to respawn (-1 = never)", -1.0f, 3600.0f);
grim::Cvar mp_friendlyfire("mp_friendlyfire", "1", grim::CVAR_SERVER,
                           "Friendly fire: 33% direct, 50% area damage between teammates (0 = off)", 0.0f, 1.0f);
grim::Cvar sv_fall_damage("sv_fall_damage", "1", grim::CVAR_SERVER, "Fall damage on/off", 0.0f, 1.0f);
grim::Cvar sv_seed("sv_seed", "0", grim::CVAR_SERVER | grim::CVAR_SECRET,
                   "World RNG seed for the next map, for repeatable tests (0 = a dedicated server draws a secret one)");
grim::Cvar sv_conduct_kick("sv_conduct_kick", "1", grim::CVAR_SERVER,
                           "Kicks a player whose aim looks like a program's in two ways (0 = only the log says so)",
                           0.0f, 1.0f);
grim::Cvar sv_dummy_report("sv_dummy_report", "0", grim::CVAR_SERVER,
                           "Logs every hit on a training dummy (damage, hit group, ward)", 0.0f, 1.0f);

i32 sv_find_player(const GameWorld& w, std::string_view name) {
    u32 slot = 0;
    if (grim::parse_u32(name, &slot) && slot < kMaxPlayers && w.player(slot)) return static_cast<i32>(slot);
    for (u32 s = 0; s < kMaxPlayers; ++s) {
        const PlayerComponent* p = w.player(s);
        if (p && grim::str_iequal(p->name.view(), name)) return static_cast<i32>(s);
    }
    return -1;
}

// A slot number or a player name; empty: the first human (else the first player) when default_first.
i32 sv_resolve_player(const char* arg, bool default_first) {
    GameWorld* w = sv_world();
    if (!w) return -1;
    if (!arg || !arg[0]) {
        if (!default_first) return -1;
        for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
            const PlayerComponent* p = w->player(slot);
            if (p && !p->bot) return static_cast<i32>(slot);
        }
        for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
            if (w->player(slot)) return static_cast<i32>(slot);
        }
        return -1;
    }
    return sv_find_player(*w, arg);
}

namespace {

void on_cheats_changed(grim::Cvar& cvar) { grim::cvar_set_cheats_allowed(cvar.b()); }

i32 resolve_player(const char* arg, bool default_first) { return sv_resolve_player(arg, default_first); }

u8 parse_team(const char* arg) {
    if (!arg || !arg[0]) return kTeamNone;
    if (grim::str_iequal(arg, "covenant") || grim::str_iequal(arg, "1")) return kTeamCovenant;
    if (grim::str_iequal(arg, "wardens") || grim::str_iequal(arg, "warden") || grim::str_iequal(arg, "2")) {
        return kTeamWardens;
    }
    return kTeamNone;
}

void cmd_map(const grim::CmdArgs& args) {
    if (args.argc() < 2) {
        grim::log_info("usage: map <name>   (loads maps/<name>.gbsp)");
        return;
    }
    if (grim::Status st = sv_map(args.argv(1)); !st) grim::log_error("map: %s", st.error().message);
}

void cmd_map_restart(const grim::CmdArgs&) {
    if (grim::Status st = sv_restart(); !st) grim::log_error("map_restart: %s", st.error().message);
}

void cmd_status(const grim::CmdArgs&) {
    GameWorld* w = sv_world();
    grim::log_info("hostname: %s", hostname.str());
    if (!w) {
        grim::log_info("no map running");
        return;
    }
    const ServerTiming& t = sv_timing();
    grim::log_info("map: %.*s  tick %u (%.1f s)  entities %u  players %u/%d%s", static_cast<int>(w->map_name().size()),
                   w->map_name().data(), w->tick(), w->time(), w->entities().live_count(), w->player_count(),
                   sv_maxplayers.i(), sv_recording() ? "  [recording]" : "");
    grim::log_info("tick time: last %.3f ms  avg %.3f ms  max %.3f ms over %llu ticks; heap allocations last tick: %u",
                   t.last_ms, t.ticks ? t.total_ms / static_cast<f64>(t.ticks) : 0.0, t.max_ms,
                   static_cast<unsigned long long>(t.ticks), t.last_allocs);
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const PlayerComponent* p = w->player(slot);
        if (!p) continue;
        const BotBrain* bot = sv_bot(slot);
        const BotDirector* director = sv_bot_director();
        const bool sunder_bot = director && director->has_bot(slot);
        grim::log_info(
            "  %2u %-16s %-8s %s hp %3.0f ward %3.0f  pos %7.1f %7.1f %7.1f  speed %5.0f  k/d %u/%u%s%s", slot,
            p->name.c_str(), team_name(p->team), p->alive ? "alive" : "dead ", static_cast<double>(p->health),
            static_cast<double>(p->ward), static_cast<double>(p->pm.origin.x), static_cast<double>(p->pm.origin.y),
            static_cast<double>(p->pm.origin.z), static_cast<double>(grim::length2d(p->pm.velocity)), p->kills,
            p->deaths, bot ? "  bot " : "",
            sunder_bot ? bot_goal_name(director->bot(slot).goal()) : (bot ? bot_behavior_name(bot->behavior()) : ""));
    }
    if (ServerNetHook* hook = sv_net_hook()) hook->print_status();
}

void cmd_bot_add(const grim::CmdArgs& args) {
    u8 team = parse_team(args.argv(3));
    // Sunder without a team: the smaller side, so `bot_add` fills both teams.
    if (team == kTeamNone && sv_world() && game_rules_sunder(sv_world()->rules())) team = sv_smaller_team();
    i32 difficulty = -1;
    if (args.argc() > 4 && (!grim::parse_i32(args.argv(4), &difficulty) || difficulty < 0 || difficulty > 2)) {
        grim::log_warn("bot_add: difficulty must be 0 (easy), 1 (normal) or 2 (hard)");
        return;
    }
    // No behaviour: the Sunder bot on a Sunder map with a navmesh, else the first route or wander.
    const std::string_view behavior = args.argc() > 2 ? std::string_view(args.argv(2)) : std::string_view();
    sv_add_bot(args.argv(1), behavior.empty() && sv_default_bot_behavior() == "sunder" ? "sunder" : behavior, team,
               difficulty);
}

void cmd_bot_kick(const grim::CmdArgs& args) {
    GameWorld* w = sv_world();
    if (!w) return;
    if (grim::str_iequal(args.argv(1), "all") || args.argc() < 2) {
        u32 n = 0;
        for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
            if (sv_bot(slot) && sv_remove_player(slot)) ++n;
        }
        grim::log_info("bot_kick: %u bot(s) removed", n);
        return;
    }
    const i32 slot = resolve_player(args.argv(1), false);
    if (slot < 0 || !sv_bot(static_cast<u32>(slot))) {
        grim::log_warn("bot_kick: no bot '%s'", args.argv(1));
        return;
    }
    sv_remove_player(static_cast<u32>(slot));
}

// The bot of the console argument, else -1 (with a warning naming the command).
i32 resolve_bot(const char* cmd, const char* arg) {
    const i32 slot = resolve_player(arg, false);
    if (slot < 0 || !sv_bot(static_cast<u32>(slot))) {
        grim::log_warn("%s: no bot '%s'", cmd, arg);
        return -1;
    }
    return slot;
}

// Where bot_goto sends a bot (feet position): a Nexus by its site letter, the planted Rift, or "x y z".
bool goto_target(const GameWorld& w, const grim::CmdArgs& args, Vec3* out) {
    const char* site = args.argv(2);
    if (args.argc() >= 5) {
        return grim::parse_f32(args.argv(2), &out->x) && grim::parse_f32(args.argv(3), &out->y) &&
               grim::parse_f32(args.argv(4), &out->z);
    }
    for (u32 i = 0; i < w.entities().high_water(); ++i) {
        const TriggerComponent* t = w.triggers().get(i);
        const bool nexus = t && t->kind == TriggerKind::Nexus && grim::str_iequal(std::string_view(&t->site, 1), site);
        const EntityCore& e = w.entities().at(i);
        const bool rift = grim::str_iequal(site, "rift") && e.type == EntityType::RiftSeed &&
                          grim::str_iequal(e.classname, "rift_planted");
        if (!nexus && !rift) continue;
        const grim::Bounds b = e.abs_bounds();
        *out = rift ? e.origin : Vec3((b.mins.x + b.maxs.x) * 0.5f, (b.mins.y + b.maxs.y) * 0.5f, b.mins.z);
        return true;
    }
    return false;
}

void cmd_bot_goto(const grim::CmdArgs& args) {
    GameWorld* w = sv_world();
    if (!w || (args.argc() != 3 && args.argc() != 5)) {
        grim::log_info("usage: bot_goto <bot> <site letter|rift|x y z|stop>   (runs straight there; stop: plays on)");
        return;
    }
    const i32 slot = resolve_bot("bot_goto", args.argv(1));
    if (slot < 0) return;
    if (grim::str_iequal(args.argv(2), "stop")) {
        sv_release_bot(static_cast<u32>(slot));
        return;
    }
    Vec3 target;
    if (!goto_target(*w, args, &target)) {
        grim::log_warn("bot_goto: no site '%s' on this map (a Nexus letter, rift once planted, or x y z)",
                       args.argv(2));
        return;
    }
    char name[32];
    grim::str_format(name, sizeof(name), "goto %s", args.argc() == 3 ? args.argv(2) : "point");
    sv_order_bot(static_cast<u32>(slot))->set_goto(target, name);
    grim::log_info("bot_goto: %s -> %.0f %.0f %.0f", w->player(static_cast<u32>(slot))->name.c_str(),
                   static_cast<double>(target.x), static_cast<double>(target.y), static_cast<double>(target.z));
}

void cmd_bot_use(const grim::CmdArgs& args) {
    if (!sv_world() || args.argc() < 2) {
        grim::log_info("usage: bot_use <bot> [1|0]   (holds use, standing still: plant / Seal; no value toggles)");
        return;
    }
    const i32 slot = resolve_bot("bot_use", args.argv(1));
    if (slot < 0) return;
    BotBrain* bot = sv_bot(static_cast<u32>(slot));
    bool on = !bot->use();
    if (args.argc() >= 3 && !grim::parse_bool(args.argv(2), &on)) {
        grim::log_info("bot_use: '%s' is not 1 or 0", args.argv(2));
        return;
    }
    if (on) sv_order_bot(static_cast<u32>(slot));
    bot->set_use(on);
    grim::log_info("bot_use: %s %s use", sv_world()->player(static_cast<u32>(slot))->name.c_str(),
                   on ? "holds" : "releases");
}

void cmd_record(const grim::CmdArgs& args) {
    if (args.argc() < 2) {
        grim::log_info("usage: record <name>   (writes <userdir>/demos/<name>.gdem; restarts the map)");
        return;
    }
    if (grim::Status st = sv_record(args.argv(1)); !st) grim::log_error("%s", st.error().message);
}

void cmd_stop(const grim::CmdArgs&) {
    if (!sv_stop_record()) grim::log_info("stop: not recording");
}

void cmd_demo_verify(const grim::CmdArgs& args) {
    if (args.argc() < 2) {
        grim::log_info("usage: demo_verify <name>   (re-simulates demos/<name>.gdem and checks determinism)");
        return;
    }
    DemoPlaybackReport report;
    if (grim::Status st = sv_playdemo(args.argv(1), &report); !st) grim::log_error("%s", st.error().message);
}

void cmd_playdemo(const grim::CmdArgs& args) {
    if (args.argc() < 2) {
        grim::log_info("usage: playdemo <name>   (plays demos/<name>.gdem; a dedicated server verifies it)");
        return;
    }
    if (DemoViewerFn viewer = sv_demo_viewer()) {
        viewer(args.argv(1), args.source() == grim::CmdSource::CommandLine);
        return;
    }
    cmd_demo_verify(args);
}

void cmd_demo_bot(const grim::CmdArgs& args) {
    if (args.argc() < 5) {
        grim::log_info("usage: demo_bot <map> <route> <seconds> <demo name>");
        return;
    }
    f32 seconds = 0.0f;
    if (!grim::parse_f32(args.argv(3), &seconds)) {
        grim::log_error("demo_bot: bad seconds '%s'", args.argv(3));
        return;
    }
    if (grim::Status st = sv_demo_bot(args.argv(1), args.argv(2), seconds, args.argv(4)); !st) {
        grim::log_error("%s", st.error().message);
    }
}

void toggle_cheat(const grim::CmdArgs& args, u16 flag, const char* name) {
    GameWorld* w = sv_world();
    const i32 slot = resolve_player(args.argv(1), true);
    if (!w || slot < 0) {
        grim::log_warn("%s: no such player", name);
        return;
    }
    // Rule cvars normally reach the world at the next frame; a cheat toggle in
    // the same command batch as "sv_cheats 1" needs them now (recorded input).
    w->set_rules(sv_rules_from_cvars());
    PlayerComponent* p = w->player(static_cast<u32>(slot));
    const u16 cheats = static_cast<u16>(p->cheats ^ flag);
    if (!w->set_player_cheats(static_cast<u32>(slot), cheats)) {
        grim::log_warn("%s: refused (sv_cheats 0)", name);
        return;
    }
    grim::log_info("%s %s for %s", name, (cheats & flag) ? "ON" : "OFF", p->name.c_str());
}

void cmd_noclip(const grim::CmdArgs& args) { toggle_cheat(args, kEntNoclip, "noclip"); }
void cmd_god(const grim::CmdArgs& args) { toggle_cheat(args, kEntGod, "god"); }

void cmd_kill(const grim::CmdArgs& args) {
    GameWorld* w = sv_world();
    const i32 slot = resolve_player(args.argv(1), true);
    if (!w || slot < 0) return;
    if (!w->kill_player(static_cast<u32>(slot))) grim::log_info("kill: player %d is not alive", slot);
}

void cmd_ent_list(const grim::CmdArgs& args) {
    GameWorld* w = sv_world();
    if (!w) return;
    const char* filter = args.argv(1);
    u32 shown = 0;
    for (u32 i = 0; i < w->entities().high_water(); ++i) {
        const EntityCore& e = w->entities().at(i);
        if (e.type == EntityType::None) continue;
        if (filter[0] && !grim::str_icontains(e.classname, filter)) continue;
        grim::log_info("%4u %-24s %-10s model %3d origin %7.1f %7.1f %7.1f flags %04x%s%.*s", i, e.classname,
                       entity_type_name(e.type), e.brush_model, static_cast<double>(e.origin.x),
                       static_cast<double>(e.origin.y), static_cast<double>(e.origin.z), e.flags,
                       e.targetname ? " name " : "", static_cast<int>(w->name_text(e.targetname).size()),
                       w->name_text(e.targetname).data());
        ++shown;
    }
    grim::log_info("%u entities", shown);
}

void cmd_ent_fire(const grim::CmdArgs& args) {
    GameWorld* w = sv_world();
    if (!w || args.argc() < 2) {
        grim::log_info("usage: ent_fire <targetname>");
        return;
    }
    const u32 n = w->console_fire(args.argv(1));
    grim::log_info("ent_fire: %u entit%s used", n, n == 1 ? "y" : "ies");
}

void cmd_conduct(const grim::CmdArgs&) { sv_conduct().report(); }

void cmd_dummies(const grim::CmdArgs&) {
    GameWorld* w = sv_world();
    if (!w) return;
    for (u32 i = 0; i < w->entities().high_water(); ++i) {
        const DummyComponent* d = w->dummies().get(i);
        if (!d) continue;
        grim::log_info("dummy %u: %s hp %.1f/%.0f ward %.1f hits %u total %.1f last %.1f (%s, raw %.1f) at tick %u", i,
                       d->dead ? "dead" : "up", static_cast<double>(d->health), static_cast<double>(d->max_health),
                       static_cast<double>(d->ward), d->hits, static_cast<double>(d->total_damage),
                       static_cast<double>(d->last_damage), hit_group_name(d->last_group),
                       static_cast<double>(d->last_raw), d->last_hit_tick);
    }
}

// The game's map rules on the loaded map: one line per rule and a verdict, for tools that read the log (map_report.py).
void cmd_map_rules(const grim::CmdArgs&) {
    const GameWorld* w = sv_world();
    if (!w) {
        grim::log_info("map_rules: FAIL (no map running)");
        return;
    }
    const MapRulesReport r = map_rules_check(*w);
    map_rules_write(r, w->map_name(), [](const char* line, void*) { grim::log_info("%s", line); }, nullptr);
}

// The pace of the loaded map (map_rules.h), for the picture of map_report.py.
void cmd_map_pace(const grim::CmdArgs&) {
    const GameWorld* w = sv_world();
    if (!w) {
        grim::log_info("map_pace: no map running");
        return;
    }
    map_pace_write(*w, MapRuleLimits{}, [](const char* line, void*) { grim::log_info("%s", line); }, nullptr);
}

// Logs dummy hits when sv_dummy_report is on.
void dummy_report_damage(GameWorld& w, EntityHandle target, const DamageInfo& info, const DamageResult& r, void*) {
    if (!sv_dummy_report.b() || !w.dummies().get(target.index())) return;
    const DummyComponent* d = w.dummies().get(target.index());
    grim::log_info("dummy %u hit: %s %.1f raw -> %.1f health, %.1f ward (hp %.1f, ward %.1f)%s", target.index(),
                   hit_group_name(info.hit_group), static_cast<double>(r.scaled), static_cast<double>(r.to_health),
                   static_cast<double>(r.to_ward), static_cast<double>(d->health), static_cast<double>(d->ward),
                   r.killed ? " KILLED" : "");
}

grim::ConCommand g_map("map", cmd_map, "Loads a map: map <name>");
grim::ConCommand g_map_restart("map_restart", cmd_map_restart,
                               "Restarts the current map at tick 0 keeping the players");
grim::ConCommand g_status("status", cmd_status, "Prints the map, tick time and players");
grim::ConCommand g_bot_add(
    "bot_add", cmd_bot_add,
    "Adds a bot: bot_add [name] [sunder|idle|wander|<route>] [none|covenant|wardens] [difficulty 0-2]");
grim::ConCommand g_bot_kick("bot_kick", cmd_bot_kick, "Removes bots: bot_kick <name|slot|all>");
grim::ConCommand g_bot_goto("bot_goto", cmd_bot_goto,
                            "Sends a bot straight to a Nexus, the planted Rift or a point (cheat): bot_goto <bot> "
                            "<A|B|rift|x y z|stop>",
                            grim::CMD_CHEAT);
grim::ConCommand g_bot_use("bot_use", cmd_bot_use,
                           "Makes a bot hold use, standing still: plant or Seal (cheat): bot_use <bot> [1|0]",
                           grim::CMD_CHEAT);
grim::ConCommand g_record("record", cmd_record, "Records a demo: record <name> (restarts the map)");
grim::ConCommand g_stop("stop", cmd_stop, "Stops recording");
grim::ConCommand g_playdemo(
    "playdemo", cmd_playdemo,
    "Plays a demo (client) or re-simulates it and checks determinism (server): playdemo <name>");
grim::ConCommand g_demo_verify("demo_verify", cmd_demo_verify,
                               "Re-simulates a demo and checks determinism: demo_verify <name>");
grim::ConCommand g_demo_bot("demo_bot", cmd_demo_bot,
                            "Records a bot demo headless: demo_bot <map> <route> <seconds> <name>");
grim::ConCommand g_noclip("noclip", cmd_noclip, "Toggles noclip: noclip [player]", grim::CMD_CHEAT);
grim::ConCommand g_god("god", cmd_god, "Toggles god mode: god [player]", grim::CMD_CHEAT);
grim::ConCommand g_kill("kill", cmd_kill, "Kills a player: kill [player]");
grim::ConCommand g_ent_list("ent_list", cmd_ent_list, "Lists entities: ent_list [class filter]");
grim::ConCommand g_ent_fire("ent_fire", cmd_ent_fire, "Uses every entity with a targetname: ent_fire <name>",
                            grim::CMD_CHEAT);
grim::ConCommand g_map_rules("map_rules", cmd_map_rules, "Checks the loaded map against the game's map rules.");
grim::ConCommand g_map_pace("map_pace", cmd_map_pace,
                            "Prints when each team can reach each place of the map, and where two rushes meet");
grim::ConCommand g_conduct(
    "conduct", cmd_conduct,
    "Prints how the players aim, and which signs of a program stand out; demo_verify does it for a "
    "recording");
grim::ConCommand g_dummies("dummies", cmd_dummies, "Prints the training dummies' damage reports");

}  // namespace

void sv_commands_link() {
    sv_cheats.set_on_change(on_cheats_changed);
    grim::cvar_set_cheats_allowed(sv_cheats.b());
    GameSystem report;
    report.name = "dummy_report";
    report.order = 1000;
    report.on_damage = dummy_report_damage;
    register_game_system(report);
}

}  // namespace game
