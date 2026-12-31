// A deterministic in-process network simulation for tests/unit/netsim: one GameWorld + NetServer and N HeadlessClients
// joined by LoopbackTransports wrapped in FakeNetConditions, all driven by a ManualNetClock (no sleeping, identical on
// every run and platform).
#pragma once

#include <doctest.h>

#include <functional>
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

inline std::vector<u8> write_map(grim::GbspWriter& w) {
    grim::Array<u8> out(grim::MemTag::Tools);
    REQUIRE(w.write(out).ok());
    return std::vector<u8>(out.data(), out.data() + out.size());
}

// A 2048 x 2048 room with pillars, stairs, a ramp, a door and eight spawns.
inline std::vector<u8> build_room_map() {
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
    w.set_source("netsim_room", 0x5EEDC0DE);
    w.set_entities(ents);
    w.set_planes(col.planes());
    w.set_brushes(col.brushes());
    w.set_brush_sides(col.sides());
    w.set_models(col.models());
    return write_map(w);
}

// Two rooms with a solid wall at x = 0 between them, each its own visibility cluster that sees
// only itself. Spawns in map order: one in the west room, then three in the east room.
inline std::vector<u8> build_two_room_map() {
    namespace gbsp = grim::gbsp;
    grim::CollisionBuilder col;
    const f32 h = 256.0f;
    col.add_box(Vec3(-1056, -544, -32), Vec3(1056, 544, 0));
    col.add_box(Vec3(-1056, -544, h), Vec3(1056, 544, h + 32));
    col.add_box(Vec3(-1056, -544, 0), Vec3(-1024, 544, h));
    col.add_box(Vec3(1024, -544, 0), Vec3(1056, 544, h));
    col.add_box(Vec3(-1024, -544, 0), Vec3(1024, -512, h));
    col.add_box(Vec3(-1024, 512, 0), Vec3(1024, 544, h));
    col.add_box(Vec3(-16, -512, 0), Vec3(16, 512, h));

    std::string ents = "{\n\"classname\" \"worldspawn\"\n}\n";
    for (const char* origin : {"-512 0 40", "512 0 40", "512 256 40", "512 -256 40"}) {
        ents += std::string("{\n\"classname\" \"info_player_start\"\n\"origin\" \"") + origin + "\"\n}\n";
    }

    std::vector<gbsp::Plane> planes = col.planes();
    gbsp::Plane split{};
    split.normal[0] = 1.0f;
    planes.push_back(split);
    gbsp::Node node{};
    node.plane = static_cast<u32>(planes.size() - 1);
    node.children[0] = -(1 + 1);  // leaf 1: x >= 0
    node.children[1] = -(2 + 1);  // leaf 2: x < 0
    gbsp::Leaf leafs[3] = {};
    leafs[0].contents = gbsp::kContentsSolid;
    leafs[0].cluster = -1;
    leafs[1].cluster = 0;
    leafs[2].cluster = 1;
    for (u32 axis = 0; axis < 3; ++axis) {
        node.mins[axis] = -2048.0f;
        node.maxs[axis] = 2048.0f;
        for (gbsp::Leaf& leaf : leafs) {
            leaf.mins[axis] = -2048.0f;
            leaf.maxs[axis] = 2048.0f;
        }
    }
    const u8 rows[2] = {0x01, 0x02};
    std::vector<gbsp::Model> models = col.models();
    models[0].head_node = 0;

    grim::GbspWriter w;
    w.set_flags(gbsp::kHeaderHasVis);
    w.set_source("netsim_room", 0x5EEDC0DE);
    w.set_entities(ents);
    w.set_planes(planes);
    w.set_nodes(grim::Span<const gbsp::Node>(&node, 1));
    w.set_leafs(leafs);
    w.set_visibility_rows(2, rows);
    w.set_brushes(col.brushes());
    w.set_brush_sides(col.sides());
    w.set_models(models);
    return write_map(w);
}

struct MemoryMaps final : game::MapProvider {
    const std::vector<u8>* bytes = nullptr;
    grim::SharedBspMap server_copy;  // what a server of the same process has in memory
    grim::Result<grim::SharedBspMap> load(std::string_view name) override {
        return grim::SharedBspMap::load(grim::Span<const u8>(bytes->data(), bytes->size()), name);
    }
    grim::SharedBspMap in_use(std::string_view, u64) override { return server_copy; }
};

// A small room with an env_glow, an env_sprite and an env_fog_volume (the only brush model) next to the spawns.
inline std::vector<u8> build_decorated_map() {
    grim::CollisionBuilder col;
    col.add_box(Vec3(-544, -544, -32), Vec3(544, 544, 0));
    col.add_box(Vec3(-544, -544, 256), Vec3(544, 544, 288));
    col.add_box(Vec3(-544, -544, 0), Vec3(-512, 544, 256));
    col.add_box(Vec3(512, -544, 0), Vec3(544, 544, 256));
    col.add_box(Vec3(-512, -544, 0), Vec3(512, -512, 256));
    col.add_box(Vec3(-512, 512, 0), Vec3(512, 544, 256));
    const u32 fog = col.begin_model(Vec3());
    col.add_box(Vec3(100, 100, 0), Vec3(200, 200, 100));
    col.end_model();
    const std::string ents =
        "{\n\"classname\" \"worldspawn\"\n}\n"
        "{\n\"classname\" \"info_player_start\"\n\"origin\" \"0 0 40\"\n}\n"
        "{\n\"classname\" \"env_glow\"\n\"origin\" \"64 0 64\"\n}\n"
        "{\n\"classname\" \"env_sprite\"\n\"origin\" \"-64 0 64\"\n}\n"
        "{\n\"classname\" \"env_fog_volume\"\n\"model\" \"*" +
        std::to_string(fog) + "\"\n}\n";
    grim::GbspWriter w;
    w.set_source("netsim_room", 0x5EEDC0DE);
    w.set_entities(ents);
    w.set_planes(col.planes());
    w.set_brushes(col.brushes());
    w.set_brush_sides(col.sides());
    w.set_models(col.models());
    return write_map(w);
}

struct SimOptions {
    const char* first_name = "bot0";  // of client 0; the others are bot1, bot2, ...
    const char* password = "";
    const char* build = GAME_BUILD_ID;
    u32 clients = 3;
    u32 max_players = 8;
    f32 lag_ms = 50.0f;  // one way, both directions
    f32 loss_pct = 2.0f;
    f32 jitter_ms = 0.0f;
    f32 duplicate_pct = 0.0f;
    u64 seed = 1;
    u32 server_max_rate = 0;  // the server's cap of a client's rate (sv_maxrate); 0 = none
    game::HeadlessBehavior behavior = game::HeadlessBehavior::Random;
    std::vector<u8> (*build_map)() = build_room_map;
    bool occlusion = true;                   // NetServerConfig::occlusion
    f32 respawn_time = 3.0f;                 // GameRules::respawn_time
    const game::ItemTable* items = nullptr;  // the world's; nullptr: the few built-in ones
};

inline SimOptions perfect_network(u32 clients) {
    SimOptions o;
    o.lag_ms = 0.0f;
    o.loss_pct = 0.0f;
    o.clients = clients;
    return o;
}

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

    explicit Sim(const SimOptions& o) : opt(o) {
        // Server tables + one ~1 MB snapshot entity ring per client.
        grim::mem_set_budget(grim::MemTag::Network, 64 * grim::kMiB);
        map_bytes = opt.build_map();
        maps.bytes = &map_bytes;
        grim::FakeNetSettings fs;
        fs.lag_ms = o.lag_ms;
        fs.loss_pct = o.loss_pct;
        fs.jitter_ms = o.jitter_ms;
        fs.duplicate_pct = o.duplicate_pct;
        hub = std::make_unique<grim::LoopbackHub>();
        server_link = std::make_unique<grim::LoopbackTransport>(*hub);
        server_net = std::make_unique<grim::FakeNetConditions>(*server_link, 1000 + o.seed, &clock);
        server_net->set_settings(fs);
        REQUIRE(server_net->listen(0, 16).ok());
        world = std::make_unique<game::GameWorld>();
        game::GameWorldConfig wc;
        wc.rules.respawn_time = o.respawn_time;
        wc.items = o.items;
        wc.rules.cheats = o.items != nullptr;  // PlayerAction::Give
        REQUIRE(world->load_map_from_memory(grim::Span<const u8>(map_bytes.data(), map_bytes.size()), "netsim_room", wc)
                    .ok());
        game::NetServerConfig sc;
        sc.use_cvars = false;
        sc.clock = &clock;
        sc.max_clients = 8;
        sc.max_players = o.max_players;
        sc.cmd_prebuffer = 2;
        sc.max_rate = o.server_max_rate;
        sc.occlusion = o.occlusion;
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
            if (i == 0) hc.net.name.assign(o.first_name);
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

    // Runs `seconds` of simulated time: the clients at 128 frames per second, the server every tick; `each_frame` after
    // every client frame.
    void run(f64 seconds, const std::function<void()>& each_frame = nullptr) {
        const u32 frames = static_cast<u32>(seconds * 128.0 + 0.5);
        for (u32 f = 0; f < frames; ++f) {
            clock.advance(1.0 / 128.0);
            if (f % 2 == 0) {
                server->before_tick(*world);
                world->run_tick();
                server->after_tick(*world);
            }
            for (auto& b : bots) b->update(clock.now());
            if (each_frame) each_frame();
        }
    }

    u64 unexpected_disconnects() const {
        u64 n = 0;
        for (const auto& b : bots) n += b->client().unexpected_disconnects();
        return n;
    }
};

// A hand-driven connection that speaks the protocol badly on purpose.
struct RawClient {
    Sim& sim;
    grim::LoopbackTransport link;
    grim::NetConnection conn;
    bool connected = false;
    bool closed = false;
    grim::u16 gamestate_id = 0;

    explicit RawClient(Sim& s, const char* auth = "b=" GAME_BUILD_ID "&p=") : sim(s), link(*s.hub) {
        grim::PeerId peer = 0;
        REQUIRE(link.connect(grim::NetAddress::loopback(), &peer).ok());
        grim::NetConnectionConfig cc;
        cc.protocol_version = game::kNetGameProtocol;
        cc.clock = &sim.clock;
        conn.init_client(link, peer, cc, "mallory", false, auth);
    }
    // Runs the simulation with this client's messages pumped.
    void run(f64 seconds) {
        sim.run(seconds, [this] { pump(); });
    }
    // Answers the gamestate, so the server spawns the client.
    void begin(u32 rate) {
        run(0.25);
        REQUIRE(gamestate_id != 0);
        game::NetBegin b;
        b.gamestate_id = gamestate_id;
        b.rate = rate;
        u8 buf[64];
        REQUIRE(conn.send_reliable(buf, game::net_write_begin(b, buf, sizeof(buf))));
        run(0.25);
    }

private:
    void pump() {
        grim::NetEvent ev;
        grim::NetMessage m;
        while (link.poll(&ev)) {
            if (!conn.process(ev, &m)) continue;
            if (m.type == grim::NetMessageType::Connected) connected = true;
            if (m.type == grim::NetMessageType::Disconnected) closed = true;
            if (m.type == grim::NetMessageType::Reliable && m.size >= 7 && m.data[0] == game::kSvcGamestate) {
                grim::BitReader r(m.data, m.size);
                char build[32];
                r.read_u8();
                r.read_u32();
                r.read_u32();
                REQUIRE(r.read_string(build, sizeof(build), 31));
                gamestate_id = r.read_u16();
            }
        }
        if (conn.update(&m) && m.type == grim::NetMessageType::Disconnected) closed = true;
    }
};

}  // namespace netsim_test
