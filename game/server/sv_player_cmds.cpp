// The player's console commands that change the simulation outside of
// UserCmds (MVP M2/M3, M8): give, drop, buy, sell, ready, unready, archetype, the cheats
// setpos and setang, and the definition reload. Each becomes a recorded
// GameWorld::player_action (setpos / setang: GameWorld::set_player_pose).
//
// On a listen server (and the dedicated server's console) the command acts
// on the named player, by default the first human. A client of a remote
// server forwards the command (kClcCommand); the server runs
// sv_player_command() for the sender's slot.
#include "engine/core/cmd.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "game/server/sv_archetypes.h"
#include "game/server/sv_cvars.h"
#include "game/server/sv_main.h"
#include "game/shared/demo.h"

namespace game {

namespace {

PlayerCommandForwarder g_forwarder = nullptr;

// An item by name ("fog_scroll") or display name ("Fog Scroll"), case-insensitive. -1 when unknown.
i32 find_item(const ItemTable& items, std::string_view name) {
    const i32 exact = items.find_id(name);
    if (exact >= 0) return exact;
    for (u32 i = 0; i < items.count(); ++i) {
        if (grim::str_iequal(items.at(i).name.view(), name) ||
            grim::str_iequal(items.at(i).display_name.view(), name)) {
            return static_cast<i32>(i);
        }
    }
    return -1;
}

struct ParsedCommand {
    PlayerAction action = PlayerAction::None;
    bool needs_item = false;
    bool needs_archetype = false;  // an archetype name, or "auto" / "random"
};

ParsedCommand parse_name(std::string_view verb) {
    if (verb == "give") return {PlayerAction::Give, true};
    if (verb == "drop") return {PlayerAction::Drop, false};
    if (verb == "buy") return {PlayerAction::Buy, true};
    if (verb == "sell") return {PlayerAction::Sell, true};
    if (verb == "jointeam") return {PlayerAction::JoinTeam};
    if (verb == "ready") return {PlayerAction::Ready, false};
    if (verb == "unready") return {PlayerAction::Unready, false};
    if (verb == "archetype") return {PlayerAction::Archetype, false, true};
    return {};
}

// Applies one player command to `slot`. `item` is the item argument ("" when none).
bool apply(u32 slot, const ParsedCommand& pc, std::string_view verb, std::string_view item) {
    GameWorld* w = sv_world();
    if (!w) return false;
    u16 arg = 0;
    if (pc.action == PlayerAction::JoinTeam) {
        const auto* player = w->player(slot);
        if (!player || !game_rules_sunder(w->rules()) ||
            (w->sunder().phase != MatchPhase::Warmup && (player->alive || player->deaths || player->death_tick))) {
            grim::log_info("jointeam: only during warmup");
            return false;
        }
        u32 humans[kTeamCount]{};
        for (u32 i = 0; i < kMaxPlayers; ++i) {
            const auto* q = w->player(i);
            if (i != slot && q && !q->bot && q->team < kTeamCount) ++humans[q->team];
        }
        const auto limit = static_cast<u32>(grim::cvar_find("mp_team_size")->i());
        if (grim::str_iequal(item, "auto")) {
            // The side with more of the other humans, until it fills. With as many on both sides (or
            // nobody else yet) the player stays where the server put them (mp_humanteam).
            if (humans[kTeamWardens] != humans[kTeamCovenant]) {
                arg = humans[kTeamWardens] > humans[kTeamCovenant] ? kTeamWardens : kTeamCovenant;
            } else {
                arg = player->team == kTeamWardens ? kTeamWardens : kTeamCovenant;
            }
            if (humans[arg] >= limit) arg = team_opponent(static_cast<u8>(arg));
        } else if (grim::str_iequal(item, "covenant")) arg = kTeamCovenant;
        else if (grim::str_iequal(item, "wardens")) arg = kTeamWardens;
        else return false;
        if (humans[arg] >= limit) return false;
        if (player->team == arg) return true;
        if (sv_bots_auto()) {
            u32 occupied = 0;
            for (u32 i = 0; i < kMaxPlayers; ++i) {
                const auto* q = w->player(i);
                if (q && q->team == arg) ++occupied;
            }
            if (occupied >= limit && !sv_bots_make_room(static_cast<u8>(arg))) return false;
        }
        const bool ok = w->player_action(slot, pc.action, arg);
        if (sv_bots_auto()) sv_bots_balance();
        return ok;
    }
    if (pc.needs_item) {
        const i32 id = find_item(w->items(), item);
        if (id < 0) {
            grim::log_info("%.*s: unknown item '%.*s'", static_cast<int>(verb.size()), verb.data(),
                           static_cast<int>(item.size()), item.data());
            return false;
        }
        arg = static_cast<u16>(id + 1);
    }
    if (pc.needs_archetype && !grim::str_iequal(item, "auto") && !grim::str_iequal(item, "random")) {
        const i32 id = sv_archetype_find(item);
        if (id < 0) {
            grim::log_info("archetype: unknown or not playable '%.*s' (wizard, warlock, auto)",
                           static_cast<int>(item.size()), item.data());
            return false;
        }
        arg = static_cast<u16>(id + 1);
    }
    if (pc.action == PlayerAction::Give) {
        // Rule cvars normally reach the world at the next frame; `sv_cheats 1; give x` needs them now.
        w->set_rules(sv_rules_from_cvars());
    }
    if (!w->player_action(slot, pc.action, arg)) {
        grim::log_info("%.*s: refused", static_cast<int>(verb.size()), verb.data());
        return false;
    }
    return true;
}

// Console form: "<verb> [item] [player]".
void cmd_player(const grim::CmdArgs& args) {
    const std::string_view verb = args.argv(0);
    const ParsedCommand pc = parse_name(verb);
    if (pc.action == PlayerAction::None) return;
    if (!sv_world()) {
        // Connected to a remote server: it acts on our own player.
        if (g_forwarder) {
            char line[160];
            grim::str_format(line, sizeof(line), "%.*s %s", static_cast<int>(verb.size()), verb.data(), args.argv(1));
            g_forwarder(line);
        } else {
            grim::log_info("%.*s: no game running", static_cast<int>(verb.size()), verb.data());
        }
        return;
    }
    if ((pc.needs_item || pc.needs_archetype) && args.argc() < 2) {
        grim::log_info("usage: %.*s <%s> [player]", static_cast<int>(verb.size()), verb.data(),
                       pc.needs_item ? "item" : "archetype|auto");
        return;
    }
    const i32 slot = sv_resolve_player(
        args.argv(pc.needs_item || pc.needs_archetype || pc.action == PlayerAction::JoinTeam ? 2 : 1), true);
    if (slot < 0) {
        grim::log_info("%.*s: no such player", static_cast<int>(verb.size()), verb.data());
        return;
    }
    apply(static_cast<u32>(slot), pc, verb, args.argv(1));
}

// "setpos x y z" / "setang pitch yaw roll": parts and the three numbers. False when malformed.
bool parse_pose(std::string_view verb, const char* const* nums, u8* parts, Vec3* origin, Angles* angles) {
    f32 v[3] = {};
    for (u32 i = 0; i < 3; ++i) {
        if (!nums[i] || !grim::parse_f32(nums[i], &v[i])) return false;
    }
    if (verb == "setpos") {
        *parts = kPoseOrigin;
        *origin = Vec3(v[0], v[1], v[2]);
    } else {
        *parts = kPoseAngles;
        *angles = Angles(v[0], v[1], v[2]);
    }
    return true;
}

bool apply_pose(u32 slot, std::string_view verb, u8 parts, Vec3 origin, Angles angles) {
    GameWorld* w = sv_world();
    if (!w) return false;
    // Rule cvars normally reach the world at the next frame; `sv_cheats 1; setpos ...` needs them now.
    w->set_rules(sv_rules_from_cvars());
    if (!w->set_player_pose(slot, parts, origin, angles)) {
        grim::log_info("%.*s: refused (needs sv_cheats 1 and a living player)", static_cast<int>(verb.size()),
                       verb.data());
        return false;
    }
    return true;
}

// Console form: "setpos <x> <y> <z> [player]", "setang <pitch> <yaw> <roll> [player]".
void cmd_pose(const grim::CmdArgs& args) {
    const std::string_view verb = args.argv(0);
    const char* const nums[3] = {args.argv(1), args.argv(2), args.argv(3)};
    u8 parts = 0;
    Vec3 origin;
    Angles angles;
    if (!parse_pose(verb, nums, &parts, &origin, &angles)) {
        grim::log_info("usage: %s [player]", verb == "setpos" ? "setpos <x> <y> <z>" : "setang <pitch> <yaw> <roll>");
        return;
    }
    if (!sv_world()) {
        if (!g_forwarder) {
            grim::log_info("%.*s: no game running", static_cast<int>(verb.size()), verb.data());
            return;
        }
        char line[160];
        grim::str_format(line, sizeof(line), "%.*s %s %s %s", static_cast<int>(verb.size()), verb.data(), nums[0],
                         nums[1], nums[2]);
        g_forwarder(line);
        return;
    }
    const i32 slot = sv_resolve_player(args.argv(4), true);
    if (slot < 0) {
        grim::log_info("%.*s: no such player", static_cast<int>(verb.size()), verb.data());
        return;
    }
    apply_pose(static_cast<u32>(slot), verb, parts, origin, angles);
}

void cmd_reload_defs(const grim::CmdArgs&) {
    if (grim::Status st = sv_reload_definitions(); !st) {
        grim::log_warn("reload_defs: %s", st.error().message);
    }
}

grim::ConCommand g_give("give", cmd_player, "Gives an item (cheat): give <item> [player]", grim::CMD_CHEAT);
grim::ConCommand g_drop("drop", cmd_player, "Drops the held item (a focus, a wand or the Rift Seed): drop [player]");
grim::ConCommand g_buy("buy", cmd_player, "Buys an item: buy <item> [player]");
grim::ConCommand g_sell("sell", cmd_player, "Sells an item bought this round back (freeze time): sell <item> [player]");
grim::ConCommand g_jointeam("jointeam", cmd_player, "Choose auto, covenant or wardens during warmup");
grim::ConCommand g_ready("ready", cmd_player, "Warmup: ready to start the match: ready [player]");
grim::ConCommand g_unready("unready", cmd_player, "Warmup: not ready: unready [player]");
grim::ConCommand g_archetype("archetype", cmd_player,
                             "Chooses an archetype (warmup, halftime, a half's first freeze time): archetype "
                             "<wizard|warlock|auto> [player]");
grim::ConCommand g_setpos("setpos", cmd_pose, "Moves a player (cheat): setpos <x> <y> <z> [player]", grim::CMD_CHEAT);
grim::ConCommand g_setang("setang", cmd_pose, "Turns a player's view (cheat): setang <pitch> <yaw> <roll> [player]",
                          grim::CMD_CHEAT);
grim::ConCommand g_reload_defs("reload_defs", cmd_reload_defs,
                               "Reloads defs/items.gdf into the running game (same items, new numbers)",
                               grim::CMD_CHEAT);

}  // namespace

bool sv_player_command(u32 slot, std::string_view line) {
    // "<verb> [item]": the player of `slot` only (a remote client cannot name another player).
    const usize sp = line.find(' ');
    const std::string_view verb = line.substr(0, sp);
    if (verb == "setpos" || verb == "setang") {
        if (!sv_cheats.b()) return false;
        grim::CmdArgs args;
        args.tokenize(line);
        const char* const nums[3] = {args.argv(1), args.argv(2), args.argv(3)};
        u8 parts = 0;
        Vec3 origin;
        Angles angles;
        return parse_pose(verb, nums, &parts, &origin, &angles) && apply_pose(slot, verb, parts, origin, angles);
    }
    std::string_view item = sp == std::string_view::npos ? std::string_view() : line.substr(sp + 1);
    while (!item.empty() && item.front() == ' ') item.remove_prefix(1);
    const usize end = item.find(' ');
    if (end != std::string_view::npos) item = item.substr(0, end);
    const ParsedCommand pc = parse_name(verb);
    if (pc.action == PlayerAction::None) return false;
    if (pc.action == PlayerAction::Give && !sv_cheats.b()) return false;
    return apply(slot, pc, verb, item);
}

void sv_set_player_command_forwarder(PlayerCommandForwarder forwarder) { g_forwarder = forwarder; }

void sv_player_commands_link() {
    GRIM_UNUSED(g_give);
    GRIM_UNUSED(g_drop);
    GRIM_UNUSED(g_buy);
    GRIM_UNUSED(g_sell);
    GRIM_UNUSED(g_ready);
    GRIM_UNUSED(g_unready);
    GRIM_UNUSED(g_archetype);
    GRIM_UNUSED(g_reload_defs);
    GRIM_UNUSED(g_setpos);
    GRIM_UNUSED(g_setang);
}

}  // namespace game
