// A real server host (sv_init, sv_map, sv_frame) on a temporary game directory, for tests.
#pragma once

#include <doctest.h>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "engine/core/cvar.h"
#include "engine/core/time.h"
#include "engine/fs/fs.h"
#include "game/server/sv_main.h"
#include "game/server/sv_spell.h"
#include "test_support.h"
#include "tests/unit/game/game_test_util.h"

namespace gtest {

using namespace game;

// A server on a temporary game directory with the maps cyc_a (which has routes; it runs) and cyc_b, and a user directory.
struct ServerHost {
    // Test programs run at the same time: each has a directory of its own.
    std::filesystem::path base =
        std::filesystem::temp_directory_path() / ("grim_server_test_" + std::to_string(grim::time_nanoseconds()));
    std::string base_text = base.string();
    // `defs`: whether the shipped definition files are there from the start. `first`: the bytes of cyc_a, else a room.
    explicit ServerHost(bool defs = false, const std::vector<u8>& first = {}) {
        std::filesystem::remove_all(base);
        std::filesystem::create_directories(base / "maps");
        if (defs) {
            std::filesystem::copy(grim_test::source_path("content/defs"), base / "defs",
                                  std::filesystem::copy_options::recursive);
        }
        for (const char* name : {"cyc_a", "cyc_b"}) {
            MapBuilder b;
            b.room(Vec3(-1024, -1024, 0), Vec3(1024, 1024, 256));
            b.world_box(Vec3(-100, -100, 0), Vec3(100, 100, 64));
            for (int i = 0; i < 8; ++i) b.spawn(Vec3(-800.0f + 200.0f * static_cast<f32>(i), -600, 40));
            const bool given = !first.empty() && std::string(name) == "cyc_a";
            const std::vector<u8> bytes = given ? first : b.build(name);
            std::ofstream(base / "maps" / (std::string(name) + ".gbsp"), std::ios::binary)
                .write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        }
        std::ofstream(base / "maps" / "cyc_a.route.gdf") << "route loop { loop true\n point -600 -600 0\n point 600 "
                                                            "-600 0\n point 600 600 0\n point -600 600 0\n}\n";
        grim::FsConfig fc;
        fc.base_dir = base_text.c_str();
        REQUIRE(grim::fs_init(fc).ok());
        REQUIRE(grim::fs_mount_user_dir((base / "user").string().c_str()).ok());
        REQUIRE(sv_init(ServerConfig()));
        REQUIRE(sv_map("cyc_a").ok());
    }
    ~ServerHost() {
        sv_shutdown();
        sv_spells_shutdown();
        grim::fs_shutdown();
        std::filesystem::remove_all(base);
    }
    // Replaces the first `from` in defs/<file>.
    void edit(const char* file, const std::string& from, const std::string& to) const {
        const std::filesystem::path path = base / "defs" / file;
        std::stringstream text;
        text << std::ifstream(path, std::ios::binary).rdbuf();
        std::string s = text.str();
        REQUIRE_MESSAGE(s.find(from) != std::string::npos, from);
        s.replace(s.find(from), from.size(), to);
        std::ofstream(path, std::ios::binary) << s;
    }
    ServerHost(const ServerHost&) = delete;
    ServerHost& operator=(const ServerHost&) = delete;
};

// Sets cvars for one test.
struct CvarsOf {
    std::vector<grim::Cvar*> set;
    CvarsOf(std::initializer_list<std::pair<const char*, const char*>> values) {
        for (const auto& [name, value] : values) {
            grim::Cvar* c = grim::cvar_find(name);
            REQUIRE_MESSAGE(c, name);
            c->set(value);
            set.push_back(c);
        }
    }
    ~CvarsOf() {
        for (grim::Cvar* c : set) c->reset();
    }
    CvarsOf(const CvarsOf&) = delete;
    CvarsOf& operator=(const CvarsOf&) = delete;
};

}  // namespace gtest
