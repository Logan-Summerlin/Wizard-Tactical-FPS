// movelab: Spike B movement lab command line (see movelab.h).
//
//   movelab <map.gbsp> [--scenario all|jump|crouchjump|ledges|bhop|strafe|stairs|surf|ladder|water|accel|stop|slopes|falls]
//           [--report <out.md>] [--item <move speed>]
//   movelab --builtin [same options]   built-in replica of lab_movement (no map file)
//
// Exit status: 0 success, 1 failure (map not loadable, features missing),
// 2 usage error.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "engine/bsp/bsp_map.h"
#include "engine/collision/collision_builder.h"
#include "engine/core/log.h"
#include "game/shared/move_vars.h"
#include "game/shared/world_collision.h"
#include "tools/movelab/lab_scenarios.h"
#include "tools/movelab/movelab.h"

namespace {

void usage() {
    std::fprintf(stderr,
                 "usage: movelab <map.gbsp> [--scenario NAME[,NAME...]] [--report <out.md>] [--item SPEED]\n"
                 "       movelab --builtin [...]\n"
                 "scenarios: all");
    for (const std::string& n : movelab::scenario_names()) std::fprintf(stderr, " %s", n.c_str());
    std::fprintf(stderr, "\n");
}

std::vector<std::string> split(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == ',') {
            if (!cur.empty()) out.push_back(cur);
            cur.clear();
        } else {
            cur += c;
        }
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

}  // namespace

int main(int argc, char** argv) {
    std::string map_path;
    std::string report_path;
    std::string scenario = "all";
    bool builtin = false;
    float item = 250.0f;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--scenario" && i + 1 < argc) {
            scenario = argv[++i];
        } else if (a == "--report" && i + 1 < argc) {
            report_path = argv[++i];
        } else if (a == "--item" && i + 1 < argc) {
            item = std::strtof(argv[++i], nullptr);
            if (!(item > 0.0f && item <= 2000.0f)) {
                usage();
                return 2;
            }
        } else if (a == "--builtin") {
            builtin = true;
        } else if (a == "-h" || a == "--help") {
            usage();
            return 0;
        } else if (!a.empty() && a[0] != '-' && map_path.empty()) {
            map_path = a;
        } else {
            usage();
            return 2;
        }
    }
    if (map_path.empty() == !builtin) {
        usage();
        return 2;
    }
    std::vector<std::string> names = scenario == "all" ? movelab::scenario_names() : split(scenario);
    for (const std::string& n : names) {
        bool known = false;
        for (const std::string& k : movelab::scenario_names()) known |= k == n;
        if (!known) {
            std::fprintf(stderr, "movelab: unknown scenario '%s'\n", n.c_str());
            usage();
            return 2;
        }
    }

    grim::BspMap map;
    grim::CollisionWorld world;
    movelab::LabContext ctx;
    ctx.item_speed = item;
    if (builtin) {
        grim::CollisionBuilder b;
        movelab::build_lab_world(b);
        const grim::Status st = world.build(b.data(), grim::MemTag::Tools);
        if (!st) {
            std::fprintf(stderr, "movelab: built-in world: %s\n", st.error().message);
            return 1;
        }
        ctx.kind = movelab::MapKind::Lab;
        ctx.spawn = movelab::lab::kSpawn;
        ctx.map_name = "built-in replica of lab_movement";
    } else {
        std::ifstream f(map_path, std::ios::binary);
        if (!f) {
            std::fprintf(stderr, "movelab: cannot open %s\n", map_path.c_str());
            return 1;
        }
        const std::vector<char> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        grim::Status st =
            map.load(grim::Span<const grim::u8>(reinterpret_cast<const grim::u8*>(bytes.data()), bytes.size()),
                     grim::MemTag::Tools);
        if (!st) {
            std::fprintf(stderr, "movelab: %s: %s\n", map_path.c_str(), st.error().message);
            return 1;
        }
        st = game::build_world_collision(map, world, grim::MemTag::Tools);
        if (!st) {
            std::fprintf(stderr, "movelab: %s: %s\n", map_path.c_str(), st.error().message);
            return 1;
        }
        const std::string ents(map.entities_text());
        ctx.kind = movelab::classify_map(ents.c_str(), &ctx.spawn, &ctx.spawn_yaw);
        ctx.map_name = map_path;
    }
    game::CollisionPmoveWorld pworld(&world);
    ctx.world = &pworld;

    std::string md;
    md += "# movelab report: " + ctx.map_name + "\n\n";
    const char* kind = ctx.kind == movelab::MapKind::Lab   ? "lab_movement layout"
                       : ctx.kind == movelab::MapKind::Box ? "gb_box layout"
                                                           : "generic map (spawn-only scenarios)";
    char line[512];
    std::snprintf(line, sizeof(line),
                  "Map kind: %s. Spawn (%.0f, %.0f, %.0f) yaw %.0f. Item speed %.0f u/s. MoveVars hash 0x%016llx "
                  "(defaults: PROJECT_PLAN 7.3 + D-11 + D-12).\n\n",
                  kind, static_cast<double>(ctx.spawn.x), static_cast<double>(ctx.spawn.y),
                  static_cast<double>(ctx.spawn.z), static_cast<double>(ctx.spawn_yaw),
                  static_cast<double>(ctx.item_speed), static_cast<unsigned long long>(game::move_vars_hash(ctx.vars)));
    md += line;
    const int missing = movelab::run_scenarios(ctx, names, md);
    std::fputs(md.c_str(), stdout);
    if (!report_path.empty()) {
        std::ofstream out(report_path, std::ios::binary);
        if (!out) {
            std::fprintf(stderr, "movelab: cannot write %s\n", report_path.c_str());
            return 1;
        }
        out << md;
    }
    if (missing > 0) {
        std::fprintf(stderr, "movelab: %d feature(s) not found on this map\n", missing);
        return 1;
    }
    return 0;
}
