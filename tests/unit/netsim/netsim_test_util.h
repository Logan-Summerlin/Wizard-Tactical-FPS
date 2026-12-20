// A deterministic in-process network simulation for tests/unit/netsim: one
// GameWorld + NetServer and N HeadlessClients joined by LoopbackTransports
// wrapped in FakeNetConditions, all driven by a ManualNetClock (no sleeping,
// identical on every run and platform).
#pragma once

#include <doctest.h>

#include <memory>
#include <string>
#include <vector>

#include "engine/bsp/gbsp_writer.h"
#include "engine/collision/collision_builder.h"
#include "engine/core/memory.h"
#include "engine/net/connection.h"
#include "engine/net/fake_net.h"
#include "engine/net/loopback_transport.h"
#include "game/client_net/headless_client.h"
#include "game/server/game_world.h"
#include "game/server/sv_net.h"

namespace netsim_test {

using grim::f32;
using grim::f64;
using grim::u32;
using grim::u64;
using grim::u8;
using grim::Vec3;

// A 2048 x 2048 room with pillars, stairs, a ramp, a door and eight spawns.
inline std::vector<u8> build_room_map(u64 checksum = 0x5EEDC0DE) {
    grim::CollisionBuilder col;
    const f32 h = 384.0f;
    col.add_box(Vec3(-1056, -1056, -32), Vec3(1056, 1056, 0));     // floor
    col.add_box(Vec3(-1056, -1056, h), Vec3(1056, 1056, h + 32));  // ceiling
    col.add_box(Vec3(-1056, -1056, 0), Vec3(-1024, 1056, h));
    col.add_box(Vec3(1024, -1056, 0), Vec3(1056, 1056, h));
    col.add_box(Vec3(-1024, -1056, 0), Vec3(1024, -1024, h));
    col.add_box(Vec3(-1024, 1024, 0), Vec3(1024, 1056, h));
    // Pillars and crates.
    col.add_box(Vec3(-400, -400, 0), Vec3(-336, -336, h));
    col.add_box(Vec3(336, -400, 0), Vec3(400, -336, h));
    col.add_box(Vec3(-400, 336, 0), Vec3(-336, 400, h));
    col.add_box(Vec3(500, 500, 0), Vec3(564, 564, 48));
    col.add_box(Vec3(-700, 0, 0), Vec3(-636, 64, 16));
    // Stairs up to a ledge, and a ramp.
    col.add_stairs(Vec3(600, -800, 0), grim::RampDir::PosX, 8, 16.0f, 16.0f, 128.0f);
    col.add_box(Vec3(728, -800, 0), Vec3(1024, -672, 128));
    col.add_wedge(Vec3(-900, -900, 0), grim::Vec2(256, 128), grim::RampDir::PosX, 0.0f, 64.0f);
    // A door (brush model *1), opens upwards when touched.
    const u32 door = col.begin_model(Vec3());
    col.add_box(Vec3(-8, 200, 0), Vec3(8, 328, 128));
    col.end_model();

    std::string ents = "{\n\"classname\" \"worldspawn\"\n\"message\" \"netsim room\"\n}\n";
    ents += "{\n\"classname\" \"func_door\"\n\"model\" \"*" + std::to_string(door) +
            "\"\n\"angle\" \"-1\"\n\"speed\" \"200\"\n\"lip\" \"8\"\n\"wait\" \"1\"\n}\n";
    const int spawns[8][2] = {{-800, -200}, {800, 200},  {-200, 800}, {200, -800},
                              {-600, 600},  {600, -400}, {0, 0},      {-500, -700}};
    for (const auto& s : spawns) {
        ents += "{\n\"classname\" \"info_player_start\"\n\"origin\" \"" + std::to_string(s[0]) + " " +
                std::to_string(s[1]) + " 40\"\n\"angle\" \"" + std::to_string((s[0] + s[1]) % 360 + 360) + "\"\n}\n";
    }
    grim::GbspWriter w;
    w.set_source("netsim_room", checksum);
    w.set_entities(ents);
    w.set_planes(col.planes());
    w.set_brushes(col.brushes());
    w.set_brush_sides(col.sides());
    w.set_models(col.models());
    grim::Array<grim::u8> out(grim::MemTag::Tools);
    const grim::Status st = w.write(out);
    REQUIRE(st.ok());
    return std::vector<u8>(out.data(), out.data() + out.size());
}

struct MemoryMaps final : game::MapProvider {
    const std::vector<u8>* bytes = nullptr;
    grim::Status load(std::string_view name, u64 checksum, grim::BspMap& map) override {
        GRIM_UNUSED(checksum);
        return map.load(grim::Span<const u8>(bytes->data(), bytes->size()), grim::MemTag::Map, name);
    }
};

struct SimOptions {
    const char* password = "";
    const char* build = GAME_BUILD_ID;
    u32 clients = 3;
    u32 max_players = 8;
    f64 seconds = 10.0;
    f32 lag_ms = 50.0f;  // one way, both directions
    f32 loss_pct = 2.0f;
    f32 jitter_ms = 0.0f;
    u64 seed = 1;
    u32 client_fps = 128;     // client frames per second (multiple of 64)
    u32 server_max_rate = 0;  // the server's cap of a client's rate (sv_maxrate); 0 = none
    game::HeadlessBehavior behavior = game::HeadlessBehavior::Random;
};

struct Sim {
    Sim(const Sim&) = delete;
    Sim& operator=(const Sim&) = delete;
    SimOptions opt;
    std::vector<u8> map_bytes;
    MemoryMaps maps;
    grim::ManualNetClock clock{1.0};
    std::unique_ptr<grim::LoopbackHub> hub;
    std::unique_ptr<grim::LoopbackTransport> server_link;
    std::unique_ptr<grim::FakeNetConditions> server_net;
    std::unique_ptr<game::GameWorld> world;
    std::unique_ptr<game::NetServer> server;
    std::vector<std::unique_ptr<grim::LoopbackTransport>> client_links;
    std::vector<std::unique_ptr<grim::FakeNetConditions>> client_nets;
    std::vector<std::unique_ptr<game::HeadlessClient>> bots;
    u32 ticks = 0;

    explicit Sim(const SimOptions& o) : opt(o) {
        // Server tables + one ~1 MB snapshot entity ring per client.
        grim::mem_set_budget(grim::MemTag::Network, 64 * grim::kMiB);
        map_bytes = build_room_map();
        maps.bytes = &map_bytes;
        grim::FakeNetSettings fs;
        fs.lag_ms = o.lag_ms;
        fs.loss_pct = o.loss_pct;
        fs.jitter_ms = o.jitter_ms;
        hub = std::make_unique<grim::LoopbackHub>();
        server_link = std::make_unique<grim::LoopbackTransport>(*hub);
        server_net = std::make_unique<grim::FakeNetConditions>(*server_link, 1000 + o.seed, &clock);
        server_net->set_settings(fs);
        REQUIRE(server_net->listen(0, 16).ok());
        world = std::make_unique<game::GameWorld>();
        game::GameWorldConfig wc;
        REQUIRE(world->load_map_from_memory(grim::Span<const u8>(map_bytes.data(), map_bytes.size()), "netsim_room", wc)
                    .ok());
        game::NetServerConfig sc;
        sc.use_cvars = false;
        sc.clock = &clock;
        sc.max_clients = 8;
        sc.max_players = o.max_players;
        sc.cmd_prebuffer = 2;
        sc.max_rate = o.server_max_rate;
        sc.server_info = "netsim";
        server = std::make_unique<game::NetServer>();
        REQUIRE(server->start(*server_net, sc).ok());
        server->on_map_loaded(*world);
        for (u32 i = 0; i < o.clients; ++i) {
            client_links.push_back(std::make_unique<grim::LoopbackTransport>(*hub));
            client_nets.push_back(
                std::make_unique<grim::FakeNetConditions>(*client_links.back(), 2000 + o.seed * 31 + i, &clock));
            client_nets.back()->set_settings(fs);
            game::HeadlessConfig hc;
            hc.net.password.assign(o.password);
            hc.net.build_id.assign(o.build);
            hc.net.name.format("bot%u", i);
            hc.net.clock = &clock;
            hc.net.maps = &maps;
            hc.net.use_cvars = false;
            hc.behavior = o.behavior;
            hc.seed = o.seed * 977 + i;
            bots.push_back(std::make_unique<game::HeadlessClient>());
            REQUIRE(bots.back()->init(hc).ok());
            REQUIRE(bots.back()->connect(*client_nets.back(), grim::NetAddress::loopback()).ok());
        }
    }

    ~Sim() {
        for (auto& b : bots) b->disconnect("done");
        if (server) server->stop("done");
        bots.clear();
        client_nets.clear();
        client_links.clear();
        server.reset();
        server_net.reset();
        server_link.reset();
        world.reset();
        hub.reset();
    }

    // Runs `seconds` of simulated time: clients every 1/client_fps, the server every tick.
    void run(f64 seconds, void (*per_tick)(Sim&, void*) = nullptr, void* user = nullptr) {
        const u32 sub = opt.client_fps / 64 ? opt.client_fps / 64 : 1;
        const u32 steps = static_cast<u32>(seconds * 64.0 + 0.5) * sub;
        for (u32 s = 0; s < steps; ++s) {
            clock.advance(1.0 / (64.0 * sub));
            if (s % sub == 0) {
                server->before_tick(*world);
                world->run_tick();
                server->after_tick(*world);
                ++ticks;
                if (per_tick) per_tick(*this, user);
            }
            for (auto& b : bots) b->update(clock.now());
        }
    }

    u64 unexpected_disconnects() const {
        u64 n = 0;
        for (const auto& b : bots) n += b->client().unexpected_disconnects();
        return n;
    }
};

}  // namespace netsim_test
