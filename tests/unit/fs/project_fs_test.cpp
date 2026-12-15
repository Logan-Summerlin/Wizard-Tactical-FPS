// Tests for engine/fs/fs_project.h: loading game.gdf through the VFS.
#include <doctest.h>

#include <string>

#include "engine/fs/fs_project.h"
#include "tests/unit/fs/fs_test_util.h"

using namespace fs_test;

namespace {

grim::Status init_base(const TempDir& dir) {
    grim::FsConfig config;
    const std::string base = dir.sub("base");
    config.base_dir = base.c_str();
    return grim::fs_init(config);
}

const char* const kManifest = "manifest 1\nproject demo {\n    name \"Demo\"\n    version \"3\"\n    engine_api 1\n}\n";

}  // namespace

TEST_CASE("fs_project: loads and host-checks game.gdf from the search path") {
    TempDir dir("project_ok");
    write_file(dir.path() / "base" / "game.gdf", kManifest);
    REQUIRE(init_base(dir).ok());
    grim::ProjectHost host;
    host.expected_id = "demo";
    const grim::Result<grim::ProjectManifest> m = grim::fs_load_project_manifest(host);
    REQUIRE(m.ok());
    CHECK(m->name.view() == "Demo");
    CHECK(m->user_dir.view() == "Demo");

    // A later game directory overrides the manifest like any other file.
    write_file(dir.path() / "mod" / "game.gdf",
               "manifest 1\nproject demo {\n    name \"Demo Mod\"\n    version \"4\"\n    engine_api 1\n}\n");
    REQUIRE(grim::fs_mount_dir(dir.sub("mod").c_str()).ok());
    const grim::Result<grim::ProjectManifest> modded = grim::fs_load_project_manifest(host);
    REQUIRE(modded.ok());
    CHECK(modded->name.view() == "Demo Mod");
    grim::fs_shutdown();
}

TEST_CASE("fs_project: missing, invalid and incompatible manifests") {
    TempDir dir("project_err");
    write_file(dir.path() / "base" / "readme.txt", "no manifest here");
    REQUIRE(init_base(dir).ok());
    grim::ProjectHost host;
    host.expected_id = "demo";
    CHECK(grim::fs_load_project_manifest(host).code() == grim::ErrorCode::NotFound);

    // Missing: the fallback identity, with the host's id.
    const grim::Result<grim::ProjectManifest> fallback = grim::fs_load_project_manifest_or_fallback(host, "Demo");
    REQUIRE(fallback.ok());
    CHECK(fallback->id.view() == "demo");
    CHECK(fallback->user_dir.view() == "Demo");

    // Invalid: the error names the file and line, and there is no fallback.
    write_file(dir.path() / "base" / "game.gdf", "manifest 1\nproject demo {\n    nmae \"x\"\n}\n");
    const grim::Result<grim::ProjectManifest> bad = grim::fs_load_project_manifest_or_fallback(host, "Demo");
    REQUIRE_FALSE(bad.ok());
    CHECK(std::string(bad.error().message).find("game.gdf:3: nmae: unknown key") != std::string::npos);

    // Another project's data is refused.
    write_file(dir.path() / "base" / "game.gdf", kManifest);
    grim::ProjectHost other;
    other.expected_id = "spellstrike";
    const grim::Result<grim::ProjectManifest> wrong = grim::fs_load_project_manifest_or_fallback(other, "X");
    REQUIRE_FALSE(wrong.ok());
    CHECK(wrong.code() == grim::ErrorCode::Unsupported);
    grim::fs_shutdown();
}

TEST_CASE("fs_project: a host that accepts any tick rate loads a 32 Hz project") {
    TempDir dir("project_rate");
    write_file(dir.path() / "base" / "game.gdf",
               "manifest 1\nproject slow {\n    name \"Slow\"\n    version \"1\"\n    engine_api 1\n"
               "    tick_rate 32\n}\n");
    REQUIRE(init_base(dir).ok());
    grim::ProjectHost fixed;  // 64 Hz, like the SPELLSTRIKE hosts
    CHECK(grim::fs_load_project_manifest(fixed).code() == grim::ErrorCode::Unsupported);
    grim::ProjectHost any;
    any.tick_rate = 0;  // like grim_sandbox and modelview
    const grim::Result<grim::ProjectManifest> m = grim::fs_load_project_manifest(any);
    REQUIRE(m.ok());
    CHECK(m->tick_rate == 32);
    grim::fs_shutdown();
}
