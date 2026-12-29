// Map rotation, automatic match recordings and hibernation of the server host.
#include "game/server/sv_lifetime.h"

#include <ctime>

#include "engine/core/array.h"
#include "engine/core/cmd.h"
#include "engine/core/log.h"
#include "engine/core/os.h"
#include "engine/core/string_util.h"
#include "engine/fs/fs.h"
#include "game/server/sv_main.h"

namespace game {

grim::Cvar sv_autorecord("sv_autorecord", "0", grim::CVAR_SERVER,
                         "Records every match to <userdir>/demos/auto_<date>_<map>.gdem and keeps the last N "
                         "(0 = off; about 1 MB per minute with ten players)",
                         0.0f, 1000.0f);

namespace {

grim::Cvar sv_mapcycle("sv_mapcycle", "", grim::CVAR_SERVER,
                       "Maps played in turn, separated by spaces: the next one starts when a match is over "
                       "(empty = the same map again)");
grim::Cvar sv_hibernate("sv_hibernate", "0", grim::CVAR_SERVER,
                        "Dedicated server: seconds without a player after which the match starts again and waits, "
                        "using no processor time (0 = never)",
                        0.0f, 86400.0f);

constexpr std::string_view kAutoPrefix = "auto_";

using DemoName = grim::FixedString<128>;

void collect_auto_record(const char* path, void* user) {
    std::string_view name = path;
    name.remove_prefix(name.rfind('/') + 1);
    if (name.starts_with(kAutoPrefix)) static_cast<grim::Array<DemoName>*>(user)->push_back(DemoName(path));
}

bool map_exists(std::string_view map) {
    char path[128];
    grim::str_format(path, sizeof(path), "maps/%.*s.gbsp", static_cast<int>(map.size()), map.data());
    return grim::fs_exists(path);
}

// The entry of sv_mapcycle after `current` that exists ("" when there is none), the first one when `current` is not in it.
grim::FixedString<64> next_map(std::string_view current) {
    grim::Array<std::string_view> maps(grim::MemTag::Temp);
    std::string_view rest = sv_mapcycle.view();
    while (!rest.empty()) {
        const usize end = grim::min(rest.find(' '), rest.size());
        if (end > 0) maps.push_back(rest.substr(0, end));
        rest.remove_prefix(grim::min(end + 1, rest.size()));
    }
    usize at = 0;
    while (at < maps.size() && maps[at] != current) ++at;
    for (usize i = 1; i <= maps.size(); ++i) {
        const std::string_view map = maps[(at < maps.size() ? at + i : i - 1) % maps.size()];
        if (map_exists(map)) return grim::FixedString<64>(map);
        grim::log_warn("sv_mapcycle: no map '%.*s'", static_cast<int>(map.size()), map.data());
    }
    return {};
}

void queue_map(const grim::FixedString<64>& map) {
    char line[96];
    grim::str_format(line, sizeof(line), "map %s\n", map.c_str());
    grim::cbuf_add_text(line, grim::CmdSource::Console);
}

void cmd_nextmap(const grim::CmdArgs&) {
    const GameWorld* w = sv_world();
    const grim::FixedString<64> map = next_map(w ? w->map_name() : std::string_view());
    if (map.empty()) {
        grim::log_warn("nextmap: sv_mapcycle names no map");
        return;
    }
    queue_map(map);
}

grim::ConCommand g_nextmap("nextmap", cmd_nextmap, "Starts the next map of sv_mapcycle");

}  // namespace

grim::FixedString<96> sv_auto_record_name(std::string_view map) {
    char date[32] = "undated";
    std::tm local{};
    if (grim::detail::os_local_time(std::time(nullptr), &local)) {
        std::strftime(date, sizeof(date), "%Y%m%d-%H%M%S", &local);
    }
    grim::FixedString<96> name;
    name.format("%s%s_%.*s", kAutoPrefix.data(), date, static_cast<int>(map.size()), map.data());
    return name;
}

void sv_prune_auto_records(u32 keep) {
    grim::Array<DemoName> names(grim::MemTag::Temp);
    grim::fs_list("demos", "gdem", collect_auto_record, &names);  // sorted by name
    for (usize i = 0; i + keep < names.size() + 1 && i < names.size(); ++i) grim::fs_remove_user(names[i].view());
}

void MapRotation::after_tick(const GameWorld& world, bool auto_recording) {
    const MatchPhase phase = world.sunder().phase;
    // Tick 1: the last phase was one of the map before.
    const bool over = last_phase_ == MatchPhase::MatchEnd && phase != MatchPhase::MatchEnd && world.tick() > 1;
    last_phase_ = phase;
    if (!over) return;
    if (const grim::FixedString<64> map = next_map(world.map_name()); !map.empty()) {
        queue_map(map);
    } else if (auto_recording) {
        grim::cbuf_add_text("map_restart\n", grim::CmdSource::Console);
    }
}

bool ServerSleep::asleep(u32 clients, f64 now) {
    if (clients > 0 || last_client_ < 0.0 || !(sv_hibernate.f() > 0.0f)) last_client_ = now;
    const bool sleep = now - last_client_ > static_cast<f64>(sv_hibernate.f()) && sv_hibernate.f() > 0.0f;
    if (sleep && !asleep_) {
        grim::log_info("server: nobody here for %d s, waiting for a player", sv_hibernate.i());
        grim::cbuf_add_text("map_restart\n", grim::CmdSource::Console);  // the next player starts a fresh match
    }
    if (!sleep && asleep_) grim::log_info("server: awake");
    asleep_ = sleep;
    return sleep;
}

}  // namespace game
