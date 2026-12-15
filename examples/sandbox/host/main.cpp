// grim_sandbox: headless host of the sandbox example project (ADR-0016,
// examples/sandbox/README.md). Uses only engine modules: the project manifest
// names the game, its entity schema checks the map, and the sandbox rules
// (examples/sandbox/code) run it at the manifest's tick rate.
//
//   grim_sandbox -basedir examples/sandbox/content -game <dir with maps/*.gbsp>
//                [-map <name>] [-ticks N]
//
//   -basedir   the project's content (game.gdf, defs/entities.gdf)
//   -game      an extra game directory over it (compiled maps)
//   -map       map to run (default: the manifest's start_map)
//   -ticks     tick limit (default: 60 simulated seconds)
//
// Prints one summary line. Exit status: 0 every coin collected, 1 not
// finished within the limit, 2 the project or map failed to load.
#include <cstdio>

#include "engine/core/cmdline.h"
#include "engine/core/entity_schema.h"
#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/core/project.h"
#include "engine/core/string_util.h"
#include "engine/fs/fs.h"
#include "engine/fs/fs_project.h"
#include "examples/sandbox/code/sandbox_world.h"

namespace {

constexpr const char* kProjectId = "sandbox";

int fail(const char* what, const grim::Error& e) {
    grim::log_error("sandbox: %s: %s", what, e.message);
    return 2;
}

}  // namespace

int main(int argc, char** argv) {
    grim::cmdline_init(argc, argv);
    grim::memory_init(grim::MemoryConfig{});
    grim::FsConfig fs;
    fs.base_dir = grim::cmdline_value("-basedir");
    if (grim::Status st = grim::fs_init(fs); !st) return fail("game data", st.error());
    if (const char* game = grim::cmdline_value("-game")) {
        if (grim::Status st = grim::fs_mount_game_dir(game); !st) return fail("-game", st.error());
    }

    // The project: identity and simulation profile from game.gdf.
    grim::ProjectHost host;
    host.expected_id = kProjectId;
    host.tick_rate = 0;  // the sandbox runs at whatever rate the manifest asks for
    const grim::Result<grim::ProjectManifest> project = grim::fs_load_project_manifest(host);
    if (!project) return fail("game.gdf", project.error());
    grim::log_info("%s %s (Grimoire engine, API %u)", project->name.c_str(), project->version.c_str(),
                   grim::kEngineApiVersion);

    // Its entity schema.
    grim::EntitySchema schema(grim::MemTag::Game);
    {
        grim::Result<grim::Blob> text = grim::fs_read_text("defs/entities.gdf");
        if (!text) return fail("defs/entities.gdf", text.error());
        if (grim::Status st = schema.parse(std::string_view(text->c_str(), text->size()), "defs/entities.gdf"); !st) {
            return fail("entity schema", st.error());
        }
    }

    // The map.
    const char* map_arg = grim::cmdline_value("-map");
    const std::string_view map = map_arg ? std::string_view(map_arg) : project->start_map.view();
    if (map.empty()) {
        grim::log_error("sandbox: no -map and no start_map in game.gdf");
        return 2;
    }
    char path[256];
    grim::str_format(path, sizeof(path), "maps/%.*s.gbsp", static_cast<int>(map.size()), map.data());
    grim::Result<grim::Blob> bytes = grim::fs_read(path, grim::MemTag::Temp);
    if (!bytes) return fail(path, bytes.error());

    static sandbox::SandboxWorld world;  // large (map + collision): not on the stack
    if (grim::Status st =
            world.load(std::span<const grim::u8>(bytes->data(), bytes->size()), schema, map, project->tick_rate);
        !st) {
        return fail(path, st.error());
    }

    const grim::u32 limit =
        static_cast<grim::u32>(grim::cmdline_int("-ticks", static_cast<grim::i32>(60 * project->tick_rate)));
    while (!world.finished() && world.tick_count() < limit) world.tick();

    std::printf("sandbox: %.*s \"%.*s\": %u/%u coins, score %u, %u ticks (%.2f s at %u Hz), state %016llx: %s\n",
                static_cast<int>(map.size()), map.data(), static_cast<int>(world.title().size()), world.title().data(),
                world.coin_count() - world.coins_left(), world.coin_count(), world.score(), world.tick_count(),
                static_cast<double>(world.tick_count()) / static_cast<double>(project->tick_rate), project->tick_rate,
                static_cast<unsigned long long>(world.state_hash()), world.finished() ? "FINISHED" : "NOT FINISHED");
    grim::fs_shutdown();
    return world.finished() ? 0 : 1;
}
