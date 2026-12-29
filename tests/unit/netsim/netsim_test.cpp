// A real server and headless clients over simulated networks with a manual clock (netsim_test_util.h): prediction,
// reconciliation, interpolation, snapshots, rates, access control and hostile clients, end to end.
#include <doctest.h>

#include <map>
#include <string>
#include <vector>

#include "engine/core/cvar.h"
#include "engine/core/rng.h"
#include "game/server/sv_spell.h"
#include "game/shared/net_fields.h"
#include "game/shared/status.h"
#include "netsim_test_util.h"
#include "test_support.h"

using namespace game;
using namespace netsim_test;

namespace {

SimOptions perfect_network(u32 clients) {
    SimOptions o;
    o.lag_ms = 0.0f;
    o.loss_pct = 0.0f;
    o.clients = clients;
    return o;
}

// What the server sent about one of its ticks.
struct ServerFrame {
    PlayerState players[kMaxPlayers];
    bool valid[kMaxPlayers] = {};
    std::vector<SnapshotEntity> entities;
};

// As replicated_type() in sv_net.cpp.
bool replicated(const EntityState& s) {
    const EntityType type = static_cast<EntityType>(s.type);
    const bool point = type == EntityType::Info || type == EntityType::Trigger || type == EntityType::Light;
    if (type == EntityType::Effect) return s.brush_model >= 0;
    return !point || s.model_id != 0;
}

ServerFrame capture(const GameWorld& w) {
    ServerFrame f;
    for (u32 s = 0; s < kMaxPlayers; ++s) f.valid[s] = w.fill_player_state(s, f.players[s]);
    for (u32 i = 1; i < w.entities().high_water(); ++i) {
        SnapshotEntity e;
        if (!w.fill_entity_state(i, e.state) || !replicated(e.state)) continue;
        e.number = static_cast<u16>(i);
        net_quantize_copy(entity_state_fields(), &e.state, &e.state);
        f.entities.push_back(e);
    }
    return f;
}

// A delta applied to a wrong base would leave a difference behind.
void check_snapshot(const NetClient& c, const ServerFrame& sent) {
    const PlayerState& player = c.server_player();
    REQUIRE(sent.valid[player.slot]);
    CHECK(net_first_difference(player_state_fields(), &player, &sent.players[player.slot]) == nullptr);
    const grim::Span<const SnapshotEntity> got = c.latest_entities();
    REQUIRE(got.size() == sent.entities.size());
    for (usize i = 0; i < got.size(); ++i) {
        CHECK(got[i].number == sent.entities[i].number);
        CHECK(net_first_difference(entity_state_fields(), &got[i].state, &sent.entities[i].state) == nullptr);
    }
}

// The entities a client sees are the server's: the same numbers, handles, types and (the ones at rest) the same places.
void check_same_entities(const GameWorld& w, const NetClient& c) {
    CHECK(c.entity_count() + 1 >= w.player_count());
    for (u32 i = 0; i < c.entity_count(); ++i) {
        const EntityState& got = c.entity(i);
        CAPTURE(got.number);
        EntityState sent{}, want{};
        REQUIRE(w.fill_entity_state(got.number, sent));
        net_quantize_copy(entity_state_fields(), &sent, &want);
        CHECK(got.handle == want.handle);
        CHECK(got.type == want.type);
        CHECK(got.brush_model == want.brush_model);
        CHECK(got.held_item == want.held_item);
        if (want.velocity == Vec3()) CHECK(length(got.origin - want.origin) < 0.25f);
    }
}

}  // namespace

TEST_CASE("netsim: clients stay connected and predict, reconcile and interpolate the server's state on any network") {
    struct Case {
        f32 lag, jitter, loss, dup;
    };
    for (const Case& k : {Case{0, 0, 0, 0}, Case{50, 0, 2, 0}, Case{40, 35, 3, 10}, Case{100, 60, 15, 15}}) {
        CAPTURE(k.lag);
        CAPTURE(k.loss);
        SimOptions o;
        o.lag_ms = k.lag;
        o.jitter_ms = k.jitter;
        o.loss_pct = k.loss;
        o.duplicate_pct = k.dup;
        Sim sim(o);
        std::map<u32, ServerFrame> history;
        u32 compared[3] = {}, last_tick[3] = {};
        sim.run(8.0, [&] {
            history[sim.world->tick()] = capture(*sim.world);
            if (history.size() > 256) history.erase(history.begin());
            for (u32 i = 0; i < 3; ++i) {
                const NetClient& c = sim.bots[i]->client();
                const u32 tick = c.latest_snapshot_tick();
                if (!c.active() || !c.has_server_player() || tick == last_tick[i]) continue;
                last_tick[i] = tick;
                check_snapshot(c, history[tick]);
                ++compared[i];
            }
        });
        CHECK(sim.unexpected_disconnects() == 0);
        CHECK(sim.server->stats().disconnects == 0);
        u64 stale = 0;
        for (u32 i = 0; i < 3; ++i) {
            const NetClient& c = sim.bots[i]->client();
            const NetClientStats& s = c.stats();
            CHECK(c.state() == NetClientState::Active);
            CHECK(c.local_view().valid);
            CHECK(compared[i] > 100);
            CHECK(s.pred_checked > (k.jitter > 0.0f ? 100u : 400u));  // late snapshots are dropped
            CHECK(s.snapshots_malformed == 0);
            CHECK(s.interp_backwards == 0);
            stale += s.snapshots_stale + c.connection_stats().stale_dropped;
            // Other characters aside: their hulls are only known as of the last snapshot.
            const u64 errors = s.pred_errors - s.pred_errors_kind[kPredErrCharacter];
            if (k.loss == 0.0f) CHECK(errors == 0);
            if (k.loss == 2.0f) {
                CHECK(errors * 100 <= s.pred_checked);
                // At 100 ms round trip about 7-9 commands are in flight, and two snapshots of delay hide the loss.
                CHECK(s.replays > 4 * s.reconciles);
                CHECK(s.replays < 16 * s.reconciles);
                CHECK(s.replays_max < 40);
                CHECK(s.interp_frozen * 50 < s.interp_frames);
                CHECK(s.snapshot_bytes < 400 * s.snapshots_received);
            }
        }
        if (k.jitter > 0.0f) CHECK(stale > 0);  // reordering really happened
        sim.server_net->set_settings({});
        for (auto& n : sim.client_nets) n->set_settings({});
        sim.run(1.0);
        for (const auto& b : sim.bots) check_same_entities(*sim.world, b->client());
    }
}

TEST_CASE("netsim: the simulation is deterministic") {
    u64 hashes[2] = {}, bytes[2] = {};
    for (int run = 0; run < 2; ++run) {
        SimOptions o;
        o.clients = 2;
        Sim sim(o);
        sim.run(4.0);
        hashes[run] = sim.world->state_hash();
        bytes[run] = sim.bots[0]->client().stats().snapshot_bytes;
    }
    CHECK(hashes[0] == hashes[1]);
    CHECK(bytes[0] == bytes[1]);
}

TEST_CASE("netsim: a map restart sends a new gamestate and the clients continue; a client that leaves is removed") {
    Sim sim(SimOptions{});
    sim.run(2.0);
    const u16 id0 = sim.server->gamestate_id();
    // What sv_restart does around GameWorld::restart when nobody is put back.
    sim.server->on_map_unloading(*sim.world);
    REQUIRE(sim.world->restart(GameWorldConfig()).ok());
    sim.server->on_map_loaded(*sim.world);
    CHECK(sim.server->gamestate_id() != id0);
    sim.run(3.0);
    for (const auto& b : sim.bots) {
        CHECK(b->client().state() == NetClientState::Active);
        CHECK(b->client().gamestate().gamestate_id == sim.server->gamestate_id());
        CHECK(b->client().stats().gamestates == 2);
        CHECK(b->client().stats().map_loads == 1);  // the same map is not loaded again
    }
    CHECK(sim.world->player_count() == 3);
    sim.bots[1]->disconnect("leaving");
    sim.run(0.5);
    CHECK(sim.world->player_count() == 2);
    CHECK(sim.server->active_count() == 2);
    CHECK(sim.unexpected_disconnects() == 0);
}

TEST_CASE("netsim: snapshots are choked to the lower of the client's rate and the server's cap") {
    struct Case {
        u32 client_rate, server_cap, rate;
    };
    for (const Case& k : {Case{6000, 0, 6000}, Case{25000, 6000, 6000}, Case{5000, 6000, 5000},
                          Case{25000, 100, kMinRate}, Case{25000, 0, 25000}}) {
        CAPTURE(k.client_rate);
        CAPTURE(k.server_cap);
        SimOptions o;
        o.clients = 2;
        o.server_max_rate = k.server_cap;
        Sim sim(o);
        NetClient& c = sim.bots[0]->client();
        NetClientConfig cfg = c.config();
        cfg.rate = k.client_rate;
        c.set_config(cfg);
        sim.run(6.0);
        NetServerClientInfo info;
        REQUIRE(sim.server->client_info(0, &info));
        CHECK(info.rate == k.rate);
        CHECK(static_cast<f64>(info.snapshot_bytes) / 6.0 < k.rate * 1.2);
        CHECK((info.snapshots_choked > 100) == (k.rate <= 6000));
        CHECK((c.net_graph().choke_pct > 10.0f) == (k.rate <= 6000));
        CHECK(c.state() == NetClientState::Active);
        const NetClientStats& s = c.stats();
        CHECK((s.server_choked > 0) == (k.rate <= 6000));
        CHECK(s.pred_errors == s.pred_errors_kind[kPredErrCharacter]);
        CHECK(s.interp_backwards == 0);
    }
}

TEST_CASE("netsim: running through a door mispredicts only until the client hears of its move") {
    SimOptions o;
    o.clients = 1;
    o.behavior = HeadlessBehavior::Scripted;
    Sim sim(o);
    ScriptStep wait, run;
    wait.ticks = 128;
    run.ticks = 100000;
    run.forward = 127;
    sim.bots[0]->script().add(wait);
    sim.bots[0]->script().add(run);
    sim.bots[0]->script().set_start_yaw(0.0f);
    sim.run(1.0);
    // 200 units in front of the door (x = -8..8, y = 200..328), facing it.
    NetServerClientInfo info;
    REQUIRE(sim.server->client_info(0, &info));
    const u32 slot = static_cast<u32>(info.slot);
    PlayerComponent* p = sim.world->player(slot);
    REQUIRE(p);
    p->pm = pmove_spawn_state(Vec3(-220.0f, 264.0f, 40.0f));
    pmove_drop_to_floor(p->pm, sim.world->move_vars(), CollisionPmoveWorld(&sim.world->collision()));
    sim.world->entity(sim.world->player_handle(slot))->origin = p->pm.origin;
    sim.run(1.0);  // the server state jumps: settle
    sim.bots[0]->client().reset_stats();
    sim.run(4.0);
    const NetClientStats& s = sim.bots[0]->client().stats();
    CHECK(sim.bots[0]->client().server_player().pm.origin.x > 100.0f);
    CHECK(s.pred_checked > 200);
    CHECK(s.pred_errors_kind[kPredErrOther] == 0);
    CHECK(s.pred_errors <= 20);
}

TEST_CASE("netsim: an item chosen by its slot key is in the hand at once, and the server agrees") {
    SimOptions o;
    o.clients = 1;
    o.behavior = HeadlessBehavior::Scripted;
    o.lag_ms = 100.0f;
    o.loss_pct = 0.0f;
    Sim sim(o);
    for (const u8 select : {item_select_for_slot(ItemSlot::Secondary), item_select_for_slot(ItemSlot::Melee),
                            item_select_for_slot(ItemSlot::Primary), kItemSelectNext}) {
        ScriptStep s;
        s.ticks = 40;
        s.item_select = select;
        sim.bots[0]->script().add(s);
    }
    sim.run(2.0);
    const NetClient& c = sim.bots[0]->client();
    NetServerClientInfo info;
    REQUIRE(sim.server->client_info(0, &info));
    const PlayerComponent* p = sim.world->player(static_cast<u32>(info.slot));
    REQUIRE(p);
    REQUIRE(p->inventory_count >= 3);
    u32 switches = 0;
    u8 before = p->held_index;
    sim.run(6.0, [&] {
        if (p->held_index == before) return;
        before = p->held_index;
        ++switches;
        // The command arrives 100 ms after the key: the client shows the item since then.
        CHECK(c.local_view().state.held_index == before);
    });
    CHECK(switches >= 8);
}

TEST_CASE("netsim: a released transport is never used again") {
    Sim sim(perfect_network(1));
    sim.run(0.5);
    NetClient client;
    NetClientConfig cfg = sim.bots[0]->client().config();
    cfg.name = "late";
    REQUIRE(client.init(cfg).ok());
    const auto update = [&] { client.update(sim.clock.now(), nullptr); };
    for (int connection = 0; connection < 2; ++connection) {
        auto link = std::make_unique<grim::LoopbackTransport>(*sim.hub);
        REQUIRE(client.connect(*link, grim::NetAddress::loopback()).ok());
        sim.run(1.0, update);
        CHECK(client.state() != NetClientState::Disconnected);
        client.disconnect("leaving");
        client.release_transport();
        link.reset();  // any later call through it would be a use after free
        sim.run(0.125, update);
        CHECK(client.state() == NetClientState::Disconnected);
    }
}

namespace {

// A hand-driven connection that speaks the protocol badly on purpose.
struct RawClient {
    Sim& sim;
    grim::LoopbackTransport link;
    grim::NetConnection conn;
    bool connected = false;
    bool closed = false;
    u16 gamestate_id = 0;

    explicit RawClient(Sim& s, const char* auth = "b=" GAME_BUILD_ID "&p=") : sim(s), link(*s.hub) {
        grim::PeerId peer = 0;
        REQUIRE(link.connect(grim::NetAddress::loopback(), &peer).ok());
        grim::NetConnectionConfig cc;
        cc.protocol_version = kNetGameProtocol;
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
        NetBegin b;
        b.gamestate_id = gamestate_id;
        b.rate = rate;
        u8 buf[64];
        REQUIRE(conn.send_reliable(buf, net_write_begin(b, buf, sizeof(buf))));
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
            if (m.type == grim::NetMessageType::Reliable && m.size >= 7 && m.data[0] == kSvcGamestate) {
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

// Sets a cvar for the length of a test.
struct CvarScope {
    grim::Cvar* cvar;
    CvarScope(const char* name, const char* value) : cvar(grim::cvar_find(name)) {
        REQUIRE(cvar);
        cvar->set(value);
    }
    ~CvarScope() { cvar->reset(); }
    CvarScope(const CvarScope&) = delete;
    CvarScope& operator=(const CvarScope&) = delete;
};

}  // namespace

TEST_CASE("netsim: hostile client input is validated, rejected or dropped") {
    Sim sim(perfect_network(1));
    RawClient evil(sim);
    evil.begin(0xFFFFFFFFu);  // the rate is clamped
    REQUIRE(sim.server->active_count() == 2);
    grim::Rng rng(99, 1);
    u8 buf[1200];
    // 120 garbage packets stay below the abuse limit (256 malformed packets).
    for (u32 i = 0; i < 120; ++i) {
        NetCmdPacket p;
        p.gamestate_id = evil.gamestate_id;
        p.count = 3;
        for (u32 k = 0; k < 3; ++k) {
            UserCmd& c = p.cmds[k];
            c.command_number = 1000 + i * 3 + k;
            c.tick = sim.world->tick() + (i % 5 == 0 ? 5000 : 0);  // every fifth packet claims the future
            c.forward = -128;
            c.pitch = 0x7FFF;
            c.buttons = 0xFFFF;
            c.interp_ticks = 255;
        }
        evil.conn.send_unreliable(buf, net_write_cmd_packet(p, buf, sizeof(buf)));
        // Garbage with a valid id and pure noise.
        const u32 len = static_cast<u32>(rng.range_i32(1, 200));
        for (u32 k = 0; k < len; ++k) buf[k] = static_cast<u8>(rng.next_u32());
        if (i % 2 == 0) buf[0] = kClcMove;
        evil.conn.send_unreliable(buf, len);
        evil.run(1.0 / 64.0);
    }
    NetServerClientInfo info;
    REQUIRE(sim.server->client_info(1, &info));
    CHECK(info.connected);
    CHECK(info.rate == kMaxRate);
    CHECK(info.cmd_packets_malformed > 50);
    CHECK(info.cmds_rejected > 0);
    CHECK(info.cmds_clamped > 0);
    // The executed commands are sane.
    const PlayerComponent* p = sim.world->player(static_cast<u32>(info.slot));
    REQUIRE(p);
    CHECK(p->last_cmd.forward == -127);
    CHECK(usercmd_pitch(p->last_cmd) <= kMaxPitch + 0.01f);
    CHECK((p->last_cmd.buttons & ~kButtonMaskValid) == 0);
    CHECK(p->last_cmd.interp_ticks <= 8);
    // A malformed reliable message gets the client dropped; the others are unaffected.
    buf[0] = 0xEE;
    buf[1] = 0x01;
    REQUIRE(evil.conn.send_reliable(buf, 2));
    evil.run(0.25);
    CHECK(evil.closed);
    CHECK(sim.server->stats().protocol_errors == 1);
    CHECK(sim.server->active_count() == 1);
    CHECK(sim.bots[0]->client().state() == NetClientState::Active);
}

TEST_CASE("netsim: after a paused listen server the command clock restarts without a burst") {
    Sim sim(perfect_network(1));
    sim.run(3.0);
    NetClient& c = sim.bots[0]->client();
    const u64 resnaps = c.stats().cmd_resnaps, bursts = c.stats().cmd_bursts;
    NetServerClientInfo before, after;
    sim.server->client_info(0, &before);
    // The server stands still for 10 s while the client's clock runs on (a pause menu).
    for (u32 f = 0; f < 1280; ++f) {
        sim.clock.advance(1.0 / 128.0);
        sim.server->poll_idle();
        c.update(sim.clock.now(), nullptr);
    }
    c.resync_clock();
    sim.run(3.0);
    sim.server->client_info(0, &after);
    CHECK(c.state() == NetClientState::Active);
    CHECK(c.stats().cmd_resnaps == resnaps);
    CHECK(c.stats().cmd_bursts == bursts);
    CHECK(after.cmds_overflow == before.cmds_overflow);
}

TEST_CASE("netsim: a full server, a wrong password and another build are refused with their reasons") {
    SimOptions o = perfect_network(2);
    o.max_players = 1;
    {
        Sim sim(o);
        sim.run(1);
        const u32 rejected = sim.bots[0]->client().active() ? 1 : 0;
        CHECK(sim.bots[1 - rejected]->client().active());
        CHECK(sim.bots[rejected]->client().disconnect_reason() == grim::kNetDisconnectServerFull);
    }
    o.clients = 1;
    {
        const CvarScope password("sv_password", "friend");
        for (const char* tried : {"", "wrong", "friend"}) {
            CAPTURE(std::string(tried));
            o.password = tried;
            Sim sim(o);
            sim.run(1);
            const NetClient& c = sim.bots[0]->client();
            CHECK(c.active() == (std::string(tried) == "friend"));
            if (!c.active()) CHECK(c.disconnect_reason() == kNetGameDisconnectBadPassword);
        }
    }
    o.build = "other-build";
    Sim sim(o);
    sim.run(1);
    CHECK(sim.bots[0]->client().disconnect_reason() == kNetGameDisconnectVersion);
}

TEST_CASE("netsim: a client whose map was edited is refused, one with another light run is not") {
    using grim::gbsp::Header;
    const auto refused_with = [](void (*edit)(std::vector<u8>&, const Header&)) {
        Sim sim(perfect_network(1));
        std::vector<u8> bytes = sim.map_bytes;
        Header h;
        std::memcpy(&h, bytes.data(), sizeof(h));
        edit(bytes, h);
        sim.maps.bytes = &bytes;
        sim.run(1);
        const NetClient& c = sim.bots[0]->client();
        return c.active() ? 0u : c.disconnect_reason();
    };
    CHECK(refused_with([](std::vector<u8>& b, const Header&) { b[offsetof(Header, source_checksum)] ^= 0x5A; }) == 0);
    CHECK(refused_with([](std::vector<u8>& b, const Header& h) {
              const u32 none = 0;  // the first brush is not solid any more
              std::memcpy(b.data() + h.lumps[grim::gbsp::kLumpBrushes].offset + offsetof(grim::gbsp::Brush, contents),
                          &none, sizeof(none));
          }) == kNetGameDisconnectMapLoad);
}

TEST_CASE("netsim: a client in the server's process uses the server's copy of the map, also after another load of it") {
    Sim sim(perfect_network(1));
    sim.maps.server_copy = sim.world->shared_bsp();
    sim.run(1);
    const NetClient& c = sim.bots[0]->client();
    REQUIRE(c.active());
    CHECK(&*c.map() == &sim.world->bsp());
    sim.server->on_map_unloading(*sim.world);
    const grim::Span<const u8> bytes(sim.map_bytes.data(), sim.map_bytes.size());
    REQUIRE(sim.world->load_map_from_memory(bytes, "netsim_room", GameWorldConfig()).ok());
    sim.maps.server_copy = sim.world->shared_bsp();
    sim.server->on_map_loaded(*sim.world);
    sim.run(1);
    REQUIRE(c.active());
    CHECK(&*c.map() == &sim.world->bsp());
    CHECK(c.stats().map_loads == 2);
}

TEST_CASE("netsim: a fifth password failure locks the address for sixty seconds") {
    Sim sim(perfect_network(0));
    const CvarScope password("sv_password", "friend");
    for (int i = 0; i < 6; ++i) {
        RawClient attempt(sim, i == 5 ? "b=" GAME_BUILD_ID "&p=friend" : "b=" GAME_BUILD_ID "&p=bad");
        attempt.run(0.25);
        CHECK(attempt.conn.disconnect_reason() == kNetGameDisconnectBadPassword);
    }
    sim.clock.advance(61);
    RawClient allowed(sim, "b=" GAME_BUILD_ID "&p=friend");
    allowed.run(0.25);
    CHECK(allowed.connected);
}

TEST_CASE("netsim: rcon needs permission and the right password") {
    Sim sim(perfect_network(0));
    RawClient user(sim);
    user.begin(25000);
    REQUIRE(sim.server->active_count() == 1);
    const CvarScope secret("rcon_password", "admin"), unsafe("sv_rcon_unsafe", "0"), setting("sv_maxrate", "0");
    auto command = [&](const char* password) {
        NetConsoleMessage msg;
        msg.text = "sv_maxrate 12345";
        msg.password.assign(password);
        u8 bytes[600];
        REQUIRE(user.conn.send_reliable(bytes, net_write_console(kClcRcon, msg, bytes, sizeof(bytes))));
        user.run(0.125);
        return setting.cvar->i();
    };
    CHECK(command("admin") == 0);
    unsafe.cvar->set("1");
    CHECK(command("wrong") == 0);
    CHECK(command("admin") == 12345);
}

TEST_CASE("netsim: only a server that never answered gets the no-answer text") {
    for (const bool answered : {false, true}) {
        CAPTURE(answered);
        Sim sim(perfect_network(1));
        const NetClient& c = sim.bots[0]->client();
        if (answered) sim.run(1.0);
        CHECK(c.active() == answered);
        for (u32 step = 0; step < 12 * 64; ++step) {  // the client runs on alone
            sim.clock.advance(1.0 / 64.0);
            sim.bots[0]->update(sim.clock.now());
        }
        CHECK(c.state() == NetClientState::Disconnected);
        CHECK(c.disconnect_reason() == grim::kNetDisconnectTimeout);
        CHECK((std::string(c.disconnect_text()).find("no answer") == std::string::npos) == answered);
    }
}

TEST_CASE("netsim: events without an entity or a place reach every client once") {
    Sim sim(perfect_network(2));
    sim.run(2.0);
    GameEvent* ev = sim.world->push_event(GameEventType::Mode, kNullEntity);
    REQUIRE(ev);
    ev->flags = static_cast<u8>(ModeEventKind::RoundLive);
    ev->iparam = 4242;
    u32 seen[2] = {};
    // Sent with the next snapshot, before the world's next tick clears it.
    sim.server->after_tick(*sim.world);
    sim.run(1.0, [&] {
        for (u32 i = 0; i < 2; ++i) {
            for (const GameEvent& e : sim.bots[i]->client().events()) {
                if (e.type == GameEventType::Mode && e.iparam == 4242) ++seen[i];
            }
        }
    });
    CHECK(seen[0] == 1);
    CHECK(seen[1] == 1);
}

TEST_CASE("netsim: a dead player receives what a living teammate can see") {
    SimOptions o = perfect_network(3);
    o.behavior = HeadlessBehavior::Idle;
    o.build_map = build_two_room_map;
    o.respawn_time = -1.0f;
    Sim sim(o);
    sim.run(1.0);
    GameWorld& w = *sim.world;
    // One player alone in the west room; a teammate and an enemy together in the east room.
    u32 viewer = 0;
    while (viewer < 3 && w.player(viewer)->pm.origin.x >= 0.0f) ++viewer;
    REQUIRE(viewer < 3);
    const u32 mate = (viewer + 1) % 3, enemy = (viewer + 2) % 3;
    w.set_player_team(viewer, kTeamCovenant);
    w.set_player_team(mate, kTeamCovenant);
    w.set_player_team(enemy, kTeamWardens);
    const NetClient* client = nullptr;
    for (const auto& b : sim.bots) {
        if (b->client().own_entity() == GameWorld::player_entity_index(viewer)) client = &b->client();
    }
    REQUIRE(client != nullptr);
    const auto sees = [&](u32 slot) {
        for (u32 i = 0; i < client->entity_count(); ++i) {
            if (client->entity(i).number == GameWorld::player_entity_index(slot)) return true;
        }
        return false;
    };
    sim.run(1.0);
    CHECK(sees(mate));  // teammates are always sent (radar)
    CHECK_FALSE(sees(enemy));
    w.kill(w.player_handle(viewer), DamageInfo{});
    sim.run(1.0);
    REQUIRE_FALSE(w.player(viewer)->alive);
    CHECK(sees(enemy));
    w.kill(w.player_handle(mate), DamageInfo{});  // nobody left to spectate: only what the corpse's place shows
    sim.run(1.0);
    CHECK_FALSE(sees(enemy));
}

TEST_CASE("netsim: glows and sprites stay on the server, a fog volume is sent") {
    SimOptions o = perfect_network(1);
    o.build_map = build_decorated_map;
    Sim sim(o);
    sim.run(1.0);
    u32 on_server = 0, on_client = 0;
    for (u32 i = 1; i < sim.world->entities().high_water(); ++i) {
        on_server += sim.world->entities().at(i).type == EntityType::Effect ? 1u : 0u;
    }
    const NetClient& c = sim.bots[0]->client();
    for (u32 i = 0; i < c.entity_count(); ++i) {
        if (static_cast<EntityType>(c.entity(i).type) != EntityType::Effect) continue;
        ++on_client;
        CHECK(c.entity(i).brush_model >= 1);
    }
    CHECK(on_server == 3);
    CHECK(on_client == 1);
}

TEST_CASE("netsim: a kill in a tick with more events than fit arrives at once, and the next ticks are not held back") {
    Sim sim(perfect_network(1));
    sim.run(2.0);
    const EntityHandle victim = sim.world->player_handle(0);
    for (u32 i = 0; i < 100; ++i) {
        GameEvent* ev = sim.world->push_event(GameEventType::Sound, victim);
        if (!ev) break;
        ev->id = i + 1;
        ev->position = Vec3(static_cast<f32>(i), 1.5f, 2.5f);
    }
    GameEvent* kill = sim.world->push_event(GameEventType::Kill, victim);
    REQUIRE(kill);
    kill->iparam = 4242;
    u32 kills = 0, sounds = 0, last_sound = 0, later = 0;
    const auto count = [&] {
        for (const GameEvent& e : sim.bots[0]->client().events()) {
            kills += e.type == GameEventType::Kill && e.iparam == 4242 ? 1u : 0u;
            later += e.type == GameEventType::Mode && e.iparam == 77 ? 1u : 0u;
            if (e.type != GameEventType::Sound) continue;
            ++sounds;
            CHECK(e.id > last_sound);  // in their order
            last_sound = e.id;
        }
    };
    sim.server->after_tick(*sim.world);
    sim.run(3.0 / 64.0, count);
    GameEvent* next = sim.world->push_event(GameEventType::Mode, kNullEntity);
    REQUIRE(next);
    next->iparam = 77;
    sim.server->after_tick(*sim.world);
    sim.run(8.0 / 64.0, count);
    CHECK(kills == 1);
    CHECK(sounds > 5);
    CHECK(sounds < 100);
    CHECK(later == 1);
}

TEST_CASE("netsim: what a client cannot see or hear is not told: silent steps, the place of a kill") {
    SimOptions o = perfect_network(2);
    o.behavior = HeadlessBehavior::Idle;
    o.build_map = build_two_room_map;
    Sim sim(o);
    sim.run(1.0);
    GameWorld& w = *sim.world;
    const u32 west = w.player(0)->pm.origin.x < 0.0f ? 0u : 1u, east = 1 - west;
    const NetClient* clients[2] = {};
    for (const auto& b : sim.bots)
        clients[b->client().own_entity() == GameWorld::player_entity_index(west) ? 0 : 1] = &b->client();
    struct Heard {
        u32 silent = 0, loud = 0;
        Vec3 near_kill, far_kill;
    } heard[2];
    const Vec3 here = w.player(east)->pm.origin;
    const Vec3 far_away(9000.0f, 0.0f, 40.0f);  // east of the wall and out of earshot
    const EntityHandle walker = w.player_handle(east);
    const auto step = [&](i32 audible) {
        GameEvent* ev = w.push_event(GameEventType::Footstep, walker);
        REQUIRE(ev);
        ev->position = here;
        ev->iparam = audible;
    };
    step(0);
    step(1);
    for (const Vec3 at : {here, far_away}) {
        GameEvent* ev = w.push_event(GameEventType::Kill, walker);
        REQUIRE(ev);
        ev->position = at;
        ev->iparam = at.x > 1000.0f ? 2 : 1;
    }
    sim.server->after_tick(w);
    sim.run(0.5, [&] {
        for (u32 i = 0; i < 2; ++i) {
            for (const GameEvent& e : clients[i]->events()) {
                if (e.type == GameEventType::Footstep && e.entity == walker)
                    ++(e.iparam ? heard[i].loud : heard[i].silent);
                if (e.type == GameEventType::Kill)
                    (e.iparam == 2 ? heard[i].far_kill : heard[i].near_kill) = e.position;
            }
        }
    });
    CHECK(heard[0].silent == 0);
    CHECK(heard[0].loud == 1);
    CHECK(length(heard[0].near_kill - here) < 1.0f);  // within earshot
    CHECK(heard[0].far_kill == Vec3());
    CHECK(heard[1].silent == 1);  // the walker itself
    CHECK(length(heard[1].far_kill - far_away) < 1.0f);
}

TEST_CASE("netsim: a player whose name the world cleaned keeps one body over restarts") {
    SimOptions o = perfect_network(1);
    o.first_name = "Zo\xC3\xAB;x";
    Sim sim(o);
    sim.run(1.0);
    REQUIRE(sim.world->player_count() == 1);
    for (int restart = 0; restart < 3; ++restart) {
        // As sv_restart: the same players in the same slots.
        const std::string name(sim.world->player(0)->name.view());
        sim.server->on_map_unloading(*sim.world);
        REQUIRE(sim.world->restart(GameWorldConfig()).ok());
        REQUIRE(sim.world->add_player(name, kTeamNone, false, 0) == 0);
        sim.server->on_map_loaded(*sim.world);
        sim.run(1.0);
        CHECK(sim.world->player_count() == 1);
        CHECK(sim.server->active_count() == 1);
    }
}

TEST_CASE("netsim: the player of a client that sends nothing stops") {
    SimOptions o = perfect_network(1);
    o.behavior = HeadlessBehavior::Scripted;
    Sim sim(o);
    ScriptStep run;
    run.ticks = 100000;
    run.forward = 127;
    sim.bots[0]->script().add(run);
    sim.run(1.0);
    const auto server_only = [&](u32 ticks) {
        for (u32 i = 0; i < ticks; ++i) {
            sim.clock.advance(1.0 / 64.0);
            sim.server->before_tick(*sim.world);
            sim.world->run_tick();
            sim.server->after_tick(*sim.world);
        }
    };
    REQUIRE(sim.world->player_count() == 1);
    const Vec3 start = sim.world->player(0)->pm.origin;
    server_only(64);
    const Vec3 stopped = sim.world->player(0)->pm.origin;
    CHECK(length(stopped - start) > 10.0f);  // a short gap is bridged with the last input
    CHECK(length(stopped - start) < 150.0f);
    server_only(128);
    CHECK(length(sim.world->player(0)->pm.origin - stopped) < 0.01f);
}

TEST_CASE("netsim: a fight with the game's items: every client hears of every death and of all its own damage once") {
    ItemTable items;
    REQUIRE(items.load_gdf(grim_test::read_source_text("content/defs/items.gdf"), "items.gdf").ok());
    REQUIRE(items.count() > 20);
    struct Spells {
        Spells() { sv_spells_init(); }
        ~Spells() { sv_spells_shutdown(); }
        Spells(const Spells&) = delete;
        Spells& operator=(const Spells&) = delete;
    } const spells;
    SimOptions o;
    o.clients = 4;
    o.loss_pct = 5.0f;
    o.behavior = HeadlessBehavior::Scripted;
    o.respawn_time = 1.0f;
    o.items = &items;
    Sim sim(o);
    // Two against two, 300 units apart in the open part of the room.
    const char* const weapons[] = {"frostshard_staff", "chain_lightning_tome", "stormcaller_staff", "hellfire_censer"};
    for (u32 i = 0; i < 4; ++i) {
        ScriptStep tap;  // taps for the bolts, holds for the streams
        tap.ticks = 24;
        tap.buttons = kButtonCast;
        ScriptStep rest;
        rest.ticks = 8;
        for (u32 n = 0; n < 32; ++n) REQUIRE((sim.bots[i]->script().add(tap) && sim.bots[i]->script().add(rest)));
        sim.bots[i]->script().set_start_yaw(i % 2 ? 180.0f : 0.0f);
    }
    sim.run(1.0);
    struct Seen {
        u32 deaths = 0, damage = 0;
    };
    Seen server[4], client[4];
    u32 last_tick = 0;
    bool fighting = true;
    const auto watch = [&] {
        GameWorld& w = *sim.world;
        if (w.tick() != last_tick) {
            last_tick = w.tick();
            for (const GameEvent& e : w.events()) {
                for (u32 i = 0; i < 4; ++i) {
                    server[i].deaths += e.type == GameEventType::Kill ? 1u : 0u;
                    server[i].damage +=
                        e.type == GameEventType::DamageTaken && e.entity == w.player_handle(i) ? 1u : 0u;
                }
            }
            for (u32 i = 0; i < 4; ++i) {
                PlayerComponent* p = w.player(i);
                const Vec3 post(i % 2 ? 150.0f : -150.0f, i < 2 ? 760.0f : 840.0f, 40.0f);
                if (!fighting || !p->alive || grim::distance(p->pm.origin, post) < 64.0f) continue;
                p->pm = pmove_spawn_state(post);  // back from the spawn point, armed
                w.entity(w.player_handle(i))->origin = post;
                const i32 item = items.find_id(weapons[i]);
                REQUIRE(item >= 0);
                w.player_action(i, PlayerAction::Give, static_cast<u16>(item + 1));
            }
        }
        for (const auto& b : sim.bots) {
            const u32 slot = b->client().own_entity() - GameWorld::player_entity_index(0);
            if (slot >= 4) continue;
            for (const GameEvent& e : b->client().events()) {
                client[slot].deaths += e.type == GameEventType::Kill ? 1u : 0u;
                client[slot].damage +=
                    e.type == GameEventType::DamageTaken && e.entity == sim.world->player_handle(slot) ? 1u : 0u;
            }
        }
    };
    sim.run(20.0, watch);
    fighting = false;
    for (const auto& b : sim.bots) b->script().clear();  // nobody casts any more
    sim.run(2.0, watch);                                 // the last events arrive
    CHECK(server[0].deaths > 5);
    for (u32 i = 0; i < 4; ++i) {
        CAPTURE(i);
        CHECK(server[i].damage > 5);
        CHECK(client[i].deaths == server[i].deaths);
        CHECK(client[i].damage == server[i].damage);
    }
    CHECK(sim.unexpected_disconnects() == 0);
}

TEST_CASE("netsim: a slow is predicted from its end tick, and an error counts once with its whole size") {
    SimOptions o;
    o.clients = 1;
    o.loss_pct = 0.0f;
    o.behavior = HeadlessBehavior::Scripted;
    Sim sim(o);
    ScriptStep run;
    run.ticks = 100000;
    run.forward = 127;
    sim.bots[0]->script().add(run);
    sim.bots[0]->script().set_start_yaw(0.0f);
    sim.run(1.0);
    PlayerComponent* p = sim.world->player(0);
    REQUIRE(p);
    p->pm = pmove_spawn_state(Vec3(-950.0f, 800.0f, 40.0f));
    pmove_drop_to_floor(p->pm, sim.world->move_vars(), CollisionPmoveWorld(&sim.world->collision()));
    sim.world->entity(sim.world->player_handle(0))->origin = p->pm.origin;
    sim.run(1.0);
    NetClient& c = sim.bots[0]->client();
    c.reset_stats();
    status_apply(p->status_end_tick, kStatusRime, sim.world->tick(), 1.0f);
    sim.run(0.5);
    // The client heard of the slow a round trip late: one error, as large as what it had run too far.
    CHECK(c.stats().pred_errors == 1);
    CHECK(c.stats().pred_errors_kind[kPredErrOther] == 1);
    CHECK(c.stats().pred_error_max[kPredErrOther] > 2.0f);
    c.reset_stats();
    sim.run(1.5);  // it ends on time on both sides
    CHECK(sim.world->tick() > p->status_end_tick[kStatusRime] + 32);
    CHECK(c.stats().pred_checked > 80);
    CHECK(c.stats().pred_errors == 0);
}

namespace {

// Gives every connection of a transport the same address, as a flood from one machine has.
class OneAddress final : public grim::Transport {
public:
    OneAddress(grim::Transport& inner, grim::NetAddress address) : inner_(inner), address_(address) {}
    const char* name() const override { return "one address"; }
    grim::Status listen(grim::u16 port, u32 max_peers) override { return inner_.listen(port, max_peers); }
    grim::Status connect(const grim::NetAddress& a, grim::PeerId* p) override { return inner_.connect(a, p); }
    bool send(grim::PeerId peer, grim::NetChannel channel, const void* data, u32 size) override {
        return inner_.send(peer, channel, data, size);
    }
    void disconnect(grim::PeerId peer, u32 reason) override { inner_.disconnect(peer, reason); }
    bool poll(grim::NetEvent* out) override {
        if (!inner_.poll(out)) return false;
        out->address = address_;
        return true;
    }
    void flush() override { inner_.flush(); }
    void shutdown() override { inner_.shutdown(); }
    bool peer_stats(grim::PeerId peer, grim::NetPeerStats* out) const override { return inner_.peer_stats(peer, out); }
    bool peer_address(grim::PeerId peer, grim::NetAddress* out) const override {
        return inner_.peer_address(peer, out);
    }
    u32 peers(grim::PeerId* out, u32 capacity) const override { return inner_.peers(out, capacity); }
    bool is_server() const override { return inner_.is_server(); }
    bool is_active() const override { return inner_.is_active(); }
    grim::NetAddress local_address() const override { return inner_.local_address(); }

private:
    grim::Transport& inner_;
    grim::NetAddress address_;
};

}  // namespace

TEST_CASE("netsim: silent connections of one address cannot hold a server full") {
    grim::ManualNetClock clock{1.0};
    grim::LoopbackHub hub;
    grim::LoopbackTransport server_link(hub);
    OneAddress flood(server_link, grim::NetAddress::from_ipv4(0x0A000001u, 1234));
    REQUIRE(flood.listen(0, 32).ok());
    NetServer server;
    NetServerConfig config;
    config.use_cvars = false;
    config.clock = &clock;
    config.max_clients = 8;
    REQUIRE(server.start(flood, config).ok());
    std::vector<std::unique_ptr<grim::LoopbackTransport>> silent;
    for (int i = 0; i < 8; ++i) {
        silent.push_back(std::make_unique<grim::LoopbackTransport>(hub));
        REQUIRE(silent.back()->connect(grim::NetAddress::loopback()).ok());
    }
    const auto run = [&](f64 seconds) {
        for (u32 t = 0; t < static_cast<u32>(seconds * 64.0); ++t) {
            clock.advance(1.0 / 64.0);
            server.poll_idle();
        }
    };
    const auto waiting = [&] {
        grim::PeerId peers[32];
        return server_link.peers(peers, 32);
    };
    run(1.0);
    CHECK(server.stats().rejects == 4);
    CHECK(waiting() == 4);
    run(2.5);  // the others have not said Hello in time
    CHECK(waiting() == 0);
    CHECK(server.stats().disconnects == 4);
    server.stop("done");
}
