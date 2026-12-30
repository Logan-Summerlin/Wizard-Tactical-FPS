// The game protocol messages (game/shared/net_protocol.h, net_snapshot.h): sizes, limits and what happens when a snapshot
// is full. The exact round trip of every message and hostile input are checked by the netproto and snapshot fuzz targets.
#include <doctest.h>

#include <memory>
#include <string>
#include <vector>

#include "game/shared/sunder.h"
#include "netproto_test_util.h"

using namespace game;
using namespace netproto_test;

namespace {

// A snapshot buffer with the encoder's frame record and the decoder's output.
struct SnapshotIo {
    std::vector<u8> bytes = std::vector<u8>(kNetGamePayloadBytes);
    std::vector<SnapshotEntity> frame = std::vector<SnapshotEntity>(kMaxSnapshotEntities);
    std::vector<SnapshotEntity> decoded = std::vector<SnapshotEntity>(kMaxSnapshotEntities);
    std::unique_ptr<SnapshotDecodeOutput> out = std::make_unique<SnapshotDecodeOutput>();
    SnapshotEncodeResult sent;

    void write(const SnapshotEncodeInput& in) {
        sent = net_write_snapshot(in, bytes.data(), static_cast<u32>(bytes.size()), frame.data(), kMaxSnapshotEntities);
        REQUIRE(sent.bytes > 0);
    }
    void read(const SnapshotDecodeInput& in = SnapshotDecodeInput{}) {
        REQUIRE(net_read_snapshot(bytes.data(), sent.bytes, in, out.get(), decoded.data(), kMaxSnapshotEntities));
    }
};

void check_same_set(const std::vector<SnapshotEntity>& a, const std::vector<SnapshotEntity>& b) {
    REQUIRE(a.size() == b.size());
    for (usize i = 0; i < a.size(); ++i) {
        CHECK(a[i].number == b[i].number);
        CHECK(net_first_difference(entity_state_fields(), &a[i].state, &b[i].state) == nullptr);
    }
}

}  // namespace

TEST_CASE("protocol: a command packet carries 1-3 consecutive commands in at most 40 bytes") {
    NetCmdPacket p, q;
    p.gamestate_id = 3;
    p.newest_snapshot_tick = 123456;
    p.need_full_snapshot = true;
    p.count = 3;
    for (u32 k = 0; k < 3; ++k) {
        UserCmd& c = p.cmds[k];
        c.command_number = 500000 + k;
        c.tick = 123450 + k;
        usercmd_set_angles(c, grim::Angles(5.0f, 90.0f + static_cast<f32>(k) * 0.7f, 0.0f));
        c.forward = 127;
        c.side = k == 2 ? -127 : 0;
        c.buttons = kButtonJump;
        c.interp_ticks = 2;
    }
    u8 buf[128];
    u32 n = net_write_cmd_packet(p, buf, sizeof(buf));
    CHECK(n <= 40);
    REQUIRE(net_read_cmd_packet(buf, n, &q));
    CHECK(q.gamestate_id == 3);
    CHECK(q.newest_snapshot_tick == 123456);
    CHECK(q.need_full_snapshot);
    REQUIRE(q.count == 3);
    for (u32 k = 0; k < 3; ++k) CHECK(q.cmds[k] == p.cmds[k]);
    p.cmds[2].command_number += 1;  // a gap
    n = net_write_cmd_packet(p, buf, sizeof(buf));
    CHECK_FALSE(net_read_cmd_packet(buf, n, &q));
    p.count = 0;
    CHECK(net_write_cmd_packet(p, buf, sizeof(buf)) == 0);
}

TEST_CASE("protocol: rcon and print are distinct, bounded console messages") {
    for (const auto id : {kClcRcon, kSvcPrint}) {
        NetConsoleMessage msg, out;
        msg.password = "admin";
        msg.text = "map_restart";
        u8 bytes[600];
        const u32 n = net_write_console(id, msg, bytes, sizeof(bytes));
        REQUIRE(n > 0);
        CHECK_FALSE(net_read_console(id, bytes, n - 1, &out));
        REQUIRE(net_read_console(id, bytes, n, &out));
        CHECK(out.text == msg.text);
        CHECK(out.password.view() == (id == kClcRcon ? "admin" : ""));
    }
}

TEST_CASE("protocol: entities that do not fit a snapshot follow in the next ones") {
    grim::Rng rng(43, 1);
    SnapshotIo io;
    const std::vector<SnapshotEntity> next = random_entities(rng, 200, 7);
    std::vector<SnapshotEntity> server_base, client;
    u32 rounds = 0;
    do {
        SnapshotEncodeInput in;
        in.header.gamestate_id = 1;
        in.header.tick = 100 + rounds;
        in.header.delta_tick = rounds ? in.header.tick - 1 : 0;
        in.base_entities = {server_base.data(), server_base.size()};
        in.entities = {next.data(), next.size()};
        in.events_from_tick = in.events_through_tick = in.header.tick - 1;
        io.write(in);
        SnapshotDecodeInput din;
        din.base_entities = {client.data(), client.size()};
        io.read(din);
        client.assign(io.decoded.begin(), io.decoded.begin() + io.out->entity_count);
        server_base.assign(io.frame.begin(), io.frame.begin() + io.sent.frame_count);
        check_same_set(client, server_base);
    } while (io.sent.entities_deferred > 0 && ++rounds < 40);
    CHECK(rounds > 0);
    check_same_set(client, next);
}

TEST_CASE("protocol: of too many events the kills and hits go first, then the newest") {
    std::vector<GameEvent> events;
    for (u32 i = 0; i < 200; ++i) {
        GameEvent ev{};
        ev.type = i == 3 ? GameEventType::Kill : (i % 50 == 7 ? GameEventType::DamageTaken : GameEventType::Sound);
        ev.tick = 50 + i / 20;
        ev.id = i;
        events.push_back(ev);
    }
    SnapshotEncodeInput in;
    in.header.gamestate_id = 1;
    in.header.tick = 60;
    in.events = {events.data(), events.size()};
    in.events_from_tick = 49;
    in.events_through_tick = 59;
    SnapshotIo io;
    io.write(in);
    io.read();
    CHECK(io.sent.events_written == kMaxSnapshotEvents);
    CHECK(io.sent.events_dropped == 200 - kMaxSnapshotEvents);
    CHECK(io.sent.events_complete_tick == 59);
    REQUIRE(io.out->event_count == kMaxSnapshotEvents);
    CHECK(io.out->events[0].id == 3);
    u32 hits = 0;
    for (u32 i = 1; i < io.out->event_count; ++i) {
        const GameEvent& e = io.out->events[i];
        CHECK(e.tick >= io.out->events[i - 1].tick);
        if (e.type == GameEventType::DamageTaken) ++hits;
        if (e.type == GameEventType::Sound) CHECK(e.tick >= 56);
    }
    CHECK(hits == 4);
    CHECK(io.out->events[kMaxSnapshotEvents - 1].id == 199);
}

TEST_CASE("protocol: a team's gold goes to that team only, also after a change of sides") {
    ConfigStrings cs;
    cs.set(kCsMapTitle, "title");
    cs.set(team_gold_string(kTeamCovenant), "00320");
    cs.set(team_gold_string(kTeamWardens), "104b0");
    PlayerState warden, covenant;
    warden.team = kTeamWardens;
    covenant.team = kTeamCovenant;
    const auto sent = [&](const PlayerState* base, const PlayerState* player, u32 from) {
        SnapshotEncodeInput in;
        in.header.gamestate_id = 1;
        in.header.tick = 60;
        in.header.cs_serial = cs.serial();
        in.events_from_tick = in.events_through_tick = 59;
        in.config_strings = &cs;
        in.cs_from_serial = from;
        in.base_player = base;
        in.player = player;
        SnapshotIo io;
        io.write(in);
        SnapshotDecodeInput din;
        din.base_player = base;
        io.read(din);
        std::string text;
        for (u32 i = 0; i < io.out->cs_count; ++i) text += std::string(io.out->cs[i].text) + ";";
        return text;
    };
    CHECK(sent(&warden, &warden, 0) == "title;104b0;");
    CHECK(sent(&warden, &warden, cs.serial()) == "");
    CHECK(sent(nullptr, &warden, cs.serial()) == "104b0;");  // after the gamestate, which has neither
    CHECK(sent(&warden, &covenant, cs.serial()) == "00320;");
    CHECK(sent(nullptr, nullptr, 0) == "title;");
    CHECK(sunder_gold_of("00320104b0", 1) == 1200);
    CHECK(sunder_gold_of("00320104b0", 0) == 800);
    CHECK(sunder_gold_of("00320104b0", 2) == -1);
    CHECK(sunder_gold_of("0032", 0) == -1);

    u8 buf[256];
    const u32 n = net_write_config_strings(3, cs, 0, kTeamCovenant, buf, sizeof(buf));
    std::string text;
    REQUIRE(net_read_config_strings(
        buf, n, nullptr, nullptr,
        [](void* user, const NetConfigString& e) { *static_cast<std::string*>(user) += std::string(e.text) + ";"; },
        &text));
    CHECK(text == "title;00320;");
}

TEST_CASE("protocol: a snapshot carries changed config strings and MoveVars, or reports too many strings") {
    ConfigStrings cs;
    cs.set(kCsMapName, "gb_box");
    MoveVars mv;
    mv.maxspeed = 400.0f;
    SnapshotEncodeInput in;
    in.header.gamestate_id = 2;
    in.header.tick = 10;
    in.config_strings = &cs;
    in.cs_from_serial = cs.serial();
    in.move_vars = &mv;
    in.events_from_tick = 8;
    in.events_through_tick = 9;
    cs.set(kCsPlayers + 1, "carol\\wardens\\0");
    in.header.cs_serial = cs.serial();
    SnapshotIo io;
    io.write(in);
    io.read();
    REQUIRE(io.out->cs_count == 1);
    CHECK(io.out->cs[0].index == kCsPlayers + 1);
    CHECK(io.out->cs[0].text == "carol\\wardens\\0");
    CHECK(io.out->cs[0].serial == cs.modified_serial(kCsPlayers + 1));
    REQUIRE(io.out->has_move_vars);
    CHECK(io.out->move_vars.maxspeed == 400.0f);
    CHECK((io.out->header.flags & kSnapNoPlayer) != 0);
    for (u32 i = 1; i < 60; ++i) cs.sound_index("sounds/s" + std::to_string(i));
    in.header.cs_serial = cs.serial();
    io.write(in);
    CHECK(io.sent.cs_overflow);
    CHECK(io.sent.cs_written == 0);
}
