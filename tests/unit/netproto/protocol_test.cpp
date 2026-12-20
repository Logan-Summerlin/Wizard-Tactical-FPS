// Game protocol messages (game/shared/net_protocol.h, net_snapshot.h):
// command packets, begin, config strings, gamestate, snapshots (delta
// against random bases, budget handling, events), and fuzzing of every
// decoder with random bytes, truncations and bit flips.
#include <doctest.h>

#include <algorithm>
#include <cstring>
#include <memory>
#include <vector>

#include "engine/core/bit_equal.h"
#include "engine/core/rng.h"
#include "game/shared/net_snapshot.h"
#include "netproto_test_util.h"

using namespace game;
using namespace netproto_test;

namespace {

std::vector<SnapshotEntity> random_entity_set(grim::Rng& rng, u32 count) {
    std::vector<SnapshotEntity> v;
    std::vector<bool> used(kMaxEntities, false);
    while (v.size() < count) {
        const u32 n = static_cast<u32>(rng.range_i32(1, kMaxEntities - 1));
        if (used[n]) continue;
        used[n] = true;
        SnapshotEntity e;
        e.number = static_cast<u16>(n);
        e.state = random_entity_state(rng);
        e.state.number = e.number;
        v.push_back(e);
    }
    std::sort(v.begin(), v.end(), [](const SnapshotEntity& a, const SnapshotEntity& b) { return a.number < b.number; });
    return v;
}

// What the client holds for an entity set (quantised states).
std::vector<SnapshotEntity> quantised(const std::vector<SnapshotEntity>& in) {
    std::vector<SnapshotEntity> out = in;
    for (SnapshotEntity& e : out) net_quantize_copy(entity_state_fields(), &e.state, &e.state);
    return out;
}

void check_same_set(const SnapshotEntity* a, u32 na, const std::vector<SnapshotEntity>& b) {
    REQUIRE(na == b.size());
    for (u32 i = 0; i < na; ++i) {
        CHECK(a[i].number == b[i].number);
        const NetField* diff = net_first_difference(entity_state_fields(), &a[i].state, &b[i].state);
        CHECK_MESSAGE(diff == nullptr, "entity " << a[i].number << " field " << (diff ? diff->name : ""));
    }
}

}  // namespace

TEST_CASE("protocol: command packets carry 1-3 consecutive commands") {
    grim::Rng rng(21, 1);
    for (int i = 0; i < 2000; ++i) {
        NetCmdPacket p;
        p.gamestate_id = static_cast<u16>(rng.range_i32(1, 65535));
        p.need_full_snapshot = rng.next_bool();
        p.newest_snapshot_tick = rng.next_u32();
        p.count = static_cast<u32>(rng.range_i32(1, 3));
        const u32 first = rng.next_u32();
        for (u32 k = 0; k < p.count; ++k) p.cmds[k] = random_cmd(rng, first + k, 1000 + k);
        if (rng.next_bool()) {  // typical: only a few fields change between consecutive commands
            for (u32 k = 1; k < p.count; ++k) {
                const u32 n = p.cmds[k].command_number;
                p.cmds[k] = p.cmds[k - 1];
                p.cmds[k].command_number = n;
                p.cmds[k].tick = p.cmds[k - 1].tick + 1;
            }
        }
        u8 buf[256];
        const u32 n = net_write_cmd_packet(p, buf, sizeof(buf));
        REQUIRE(n > 0);
        CHECK(n <= 3 + 2 + 5 + 3 * 22);
        NetCmdPacket q;
        REQUIRE(net_read_cmd_packet(buf, n, &q));
        CHECK(q.gamestate_id == p.gamestate_id);
        CHECK(q.need_full_snapshot == p.need_full_snapshot);
        CHECK(q.newest_snapshot_tick == p.newest_snapshot_tick);
        REQUIRE(q.count == p.count);
        for (u32 k = 0; k < p.count; ++k) CHECK(q.cmds[k] == p.cmds[k]);
    }
}

TEST_CASE("protocol: typical command packet size") {
    NetCmdPacket p;
    p.gamestate_id = 3;
    p.newest_snapshot_tick = 123456;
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
    const u32 n = net_write_cmd_packet(p, buf, sizeof(buf));
    MESSAGE("3-command packet: " << n << " bytes (+10 connection header)");
    CHECK(n > 0);
    CHECK(n <= 40);  // ~36: the oldest command is sent in full, the others as small deltas
}

TEST_CASE("protocol: command packets with gaps or bad counts are rejected") {
    NetCmdPacket p;
    p.gamestate_id = 1;
    p.count = 2;
    p.cmds[0].command_number = 10;
    p.cmds[1].command_number = 12;  // not consecutive
    u8 buf[128];
    const u32 n = net_write_cmd_packet(p, buf, sizeof(buf));
    REQUIRE(n > 0);
    NetCmdPacket q;
    CHECK_FALSE(net_read_cmd_packet(buf, n, &q));
    p.count = 0;
    CHECK(net_write_cmd_packet(p, buf, sizeof(buf)) == 0);
}

TEST_CASE("protocol: begin round trip") {
    NetBegin b;
    b.gamestate_id = 77;
    b.rate = 25000;
    b.interp_ticks = 3;
    b.snapshot_rate = 32;
    u8 buf[32];
    const u32 n = net_write_begin(b, buf, sizeof(buf));
    REQUIRE(n > 0);
    NetBegin c;
    REQUIRE(net_read_begin(buf, n, &c));
    CHECK(c.gamestate_id == 77);
    CHECK(c.rate == 25000);
    CHECK(c.interp_ticks == 3);
    CHECK(c.snapshot_rate == 32);
    CHECK_FALSE(net_read_begin(buf, n - 1, &c));
}

TEST_CASE("protocol: config strings message carries changes since a serial") {
    ConfigStrings cs;
    cs.set(kCsMapName, "ashford_gb");
    const u32 s0 = cs.serial();
    cs.set(kCsModels + 3, "models/props/barrel");
    cs.set(kCsLightStyles + 32, "mmamammmmammamamaaamammma");
    cs.set(kCsPlayers + 4, "bob\\covenant\\0");
    std::vector<u8> buf(4096);
    const u32 n = net_write_config_strings(5, cs, s0, buf.data(), static_cast<u32>(buf.size()));
    REQUIRE(n > 0);
    struct Got {
        std::vector<u32> index;
        std::vector<std::string> text;
        std::vector<u32> serial;
    } got;
    u16 id = 0;
    u32 serial = 0;
    REQUIRE(net_read_config_strings(
        buf.data(), n, &id, &serial,
        [](void* user, const NetConfigString& e) {
            Got* g = static_cast<Got*>(user);
            g->index.push_back(e.index);
            g->text.emplace_back(e.text);
            g->serial.push_back(e.serial);
        },
        &got));
    CHECK(id == 5);
    CHECK(serial == cs.serial());
    REQUIRE(got.index.size() == 3);
    CHECK(got.index[0] == kCsModels + 3);
    CHECK(got.text[0] == "models/props/barrel");
    CHECK(got.index[2] == kCsPlayers + 4);
    CHECK(got.serial[2] == cs.modified_serial(kCsPlayers + 4));
}

TEST_CASE("protocol: gamestate round trip") {
    auto baselines = std::make_unique<NetBaselines>();
    auto baselines2 = std::make_unique<NetBaselines>();
    baselines->clear();
    grim::Rng rng(31, 1);
    for (u32 n = 1; n < 300; n += 3) {
        baselines->states[n] = random_entity_state(rng);
        baselines->states[n].number = static_cast<u16>(n);
        baselines->valid[n] = 1;
    }
    ConfigStrings cs;
    cs.set(kCsVersion, "spellstrike sim 1");
    cs.set(kCsMapName, "gb_box");
    for (u32 i = 1; i < 60; ++i) {
        char name[32];
        std::snprintf(name, sizeof(name), "models/thing%u", i);
        cs.model_index(name);
    }
    NetGamestateInfo info;
    info.sim_version = 1;
    info.build_id = "release-123";
    info.gamestate_id = 9;
    info.server_tick = 4242;
    info.snapshot_interval = 2;
    info.client_slot = 3;
    info.map_name.assign("gb_box");
    info.map_checksum = 0x0123456789ABCDEFull;
    info.move_vars.gravity = 600.0f;
    info.rules.cheats = 1;
    info.cs_serial = cs.serial();
    info.item_count = 5;
    for (u32 i = 0; i < 5; ++i) info.item_speed[i] = 200.0f + static_cast<f32>(i);
    std::vector<u8> buf(256 * 1024);
    const u32 n = net_write_gamestate(info, cs, *baselines, buf.data(), static_cast<u32>(buf.size()));
    REQUIRE(n > 0);
    MESSAGE("gamestate: " << n << " bytes");
    NetGamestateInfo got;
    ConfigStrings cs2;
    REQUIRE(net_read_gamestate(buf.data(), n, &got, &cs2, baselines2.get()));
    CHECK(got.gamestate_id == 9);
    CHECK(got.build_id == info.build_id);
    CHECK(got.server_tick == 4242);
    CHECK(got.snapshot_interval == 2);
    CHECK(got.client_slot == 3);
    CHECK(got.map_name.view() == "gb_box");
    CHECK(got.map_checksum == info.map_checksum);
    CHECK(move_vars_equal(got.move_vars, info.move_vars));
    CHECK(got.rules.cheats == 1);
    CHECK(got.item_count == 5);
    CHECK(got.item_speed[4] == 204.0f);
    CHECK(cs2.hash() == cs.hash());
    for (u32 i = 0; i < kMaxEntities; ++i) {
        CHECK(baselines2->valid[i] == baselines->valid[i]);
        if (!baselines->valid[i]) continue;
        EntityState q{};
        net_quantize_copy(entity_state_fields(), &baselines->states[i], &q);
        CHECK(net_first_difference(entity_state_fields(), &q, &baselines2->states[i]) == nullptr);
    }
    // Truncations are rejected.
    for (u32 cut = 0; cut < n; cut += 1 + cut / 4) {
        CHECK_FALSE(net_read_gamestate(buf.data(), cut, &got, &cs2, baselines2.get()));
    }
}

TEST_CASE("protocol: snapshot deltas against random bases decode to the new set") {
    grim::Rng rng(41, 1);
    auto baselines = std::make_unique<NetBaselines>();
    baselines->clear();
    for (u32 n = 0; n < 200; ++n) {
        baselines->states[n] = random_entity_state(rng);
        baselines->valid[n] = n % 3 == 0;
    }
    std::vector<u8> buf(kNetGamePayloadBytes);
    std::vector<SnapshotEntity> frame(kMaxSnapshotEntities);
    std::vector<SnapshotEntity> decoded(kMaxSnapshotEntities);
    auto out = std::make_unique<SnapshotDecodeOutput>();
    for (int iter = 0; iter < 300; ++iter) {
        // Base and next share most entities; some move, some appear or vanish.
        std::vector<SnapshotEntity> base = random_entity_set(rng, static_cast<u32>(rng.range_i32(0, 40)));
        std::vector<SnapshotEntity> next;
        for (const SnapshotEntity& e : base) {
            if (rng.range_i32(0, 9) == 0) continue;  // removed
            SnapshotEntity n = e;
            if (rng.range_i32(0, 2) == 0) mutate_entity_state(rng, n.state, static_cast<int>(rng.range_i32(1, 4)));
            next.push_back(n);
        }
        for (const SnapshotEntity& e : random_entity_set(rng, static_cast<u32>(rng.range_i32(0, 8)))) {
            if (std::none_of(next.begin(), next.end(), [&](const SnapshotEntity& x) { return x.number == e.number; })) {
                next.push_back(e);
            }
        }
        std::sort(next.begin(), next.end(),
                  [](const SnapshotEntity& a, const SnapshotEntity& b) { return a.number < b.number; });
        const PlayerState base_ps = random_player_state(rng);
        PlayerState ps = base_ps;
        ps.pm.origin = ps.pm.origin + random_vec(rng, 5.0f);
        ps.command_number += 1;

        std::vector<GameEvent> events;
        for (u32 t = 990; t < 1000; ++t) {
            const u32 k = static_cast<u32>(rng.range_i32(0, 2));
            for (u32 e = 0; e < k; ++e) {
                GameEvent ev{};
                ev.type = GameEventType::Footstep;
                ev.tick = t;
                ev.entity = EntityHandle::make(5, 3);
                ev.position = random_vec(rng, 1000.0f);
                ev.id = 2;
                ev.iparam = 1;
                ev.fparam = 250.0f;
                events.push_back(ev);
            }
        }

        SnapshotEncodeInput in;
        in.header.gamestate_id = 4;
        in.header.tick = 1000;
        in.header.delta_tick = base.empty() ? 0 : 995;
        in.header.cmd_buffer = 2;
        in.header.cs_serial = 0;
        in.base_player = &base_ps;
        in.player = &ps;
        in.events = grim::Span<const GameEvent>(events.data(), events.size());
        in.events_from_tick = 992;
        in.events_through_tick = 999;
        std::vector<SnapshotEntity> qbase = quantised(base);
        in.base_entities = grim::Span<const SnapshotEntity>(base.data(), base.size());
        in.entities = grim::Span<const SnapshotEntity>(next.data(), next.size());
        in.baselines = baselines.get();
        const SnapshotEncodeResult res =
            net_write_snapshot(in, buf.data(), static_cast<u32>(buf.size()), frame.data(), kMaxSnapshotEntities);
        REQUIRE(res.bytes > 0);
        CHECK(res.entities_deferred == 0);
        CHECK(res.events_complete_tick == 999);

        SnapshotDecodeInput din;
        PlayerState qbase_ps{};
        net_quantize_copy(player_state_fields(), &base_ps, &qbase_ps);
        din.base_player = &qbase_ps;
        din.base_entities = grim::Span<const SnapshotEntity>(qbase.data(), qbase.size());
        din.baselines = baselines.get();
        REQUIRE(net_read_snapshot(buf.data(), res.bytes, din, out.get(), decoded.data(), kMaxSnapshotEntities));
        CHECK(out->header.tick == 1000);
        CHECK(out->header.delta_tick == in.header.delta_tick);
        CHECK(out->header.events_complete_tick == 999);
        CHECK(out->player.command_number == ps.command_number);
        CHECK(grim::bit_equal(out->player.pm, ps.pm));
        check_same_set(decoded.data(), out->entity_count, quantised(next));
        // The encoder's frame record equals the new set.
        REQUIRE(res.frame_count == next.size());
        u32 expected_events = 0;
        for (const GameEvent& e : events) expected_events += e.tick > 992 ? 1u : 0u;
        CHECK(out->event_count == expected_events);
    }
}

TEST_CASE("protocol: snapshot budget defers entities consistently") {
    grim::Rng rng(43, 1);
    auto baselines = std::make_unique<NetBaselines>();
    baselines->clear();
    std::vector<u8> buf(kNetGamePayloadBytes);
    std::vector<SnapshotEntity> frame(kMaxSnapshotEntities);
    std::vector<SnapshotEntity> decoded(kMaxSnapshotEntities);
    auto out = std::make_unique<SnapshotDecodeOutput>();
    // 200 brand-new entities cannot fit 1,190 bytes.
    std::vector<SnapshotEntity> next = random_entity_set(rng, 200);
    std::vector<SnapshotEntity> client;  // what the client holds (quantised)
    u32 rounds = 0;
    for (; rounds < 40; ++rounds) {
        SnapshotEncodeInput in;
        in.header.gamestate_id = 1;
        in.header.tick = 100 + rounds;
        in.header.delta_tick = rounds ? 100 + rounds - 1 : 0;
        std::vector<SnapshotEntity> server_base(frame.begin(),
                                                frame.begin() + (rounds ? static_cast<long>(client.size()) : 0));
        in.base_entities = grim::Span<const SnapshotEntity>(server_base.data(), server_base.size());
        in.entities = grim::Span<const SnapshotEntity>(next.data(), next.size());
        in.baselines = baselines.get();
        in.events_from_tick = in.header.tick - 1;
        in.events_through_tick = in.header.tick - 1;
        const SnapshotEncodeResult res =
            net_write_snapshot(in, buf.data(), static_cast<u32>(buf.size()), frame.data(), kMaxSnapshotEntities);
        REQUIRE(res.bytes > 0);
        CHECK(res.bytes <= kNetGamePayloadBytes);
        SnapshotDecodeInput din;
        din.base_entities = grim::Span<const SnapshotEntity>(client.data(), client.size());
        din.baselines = baselines.get();
        REQUIRE(net_read_snapshot(buf.data(), res.bytes, din, out.get(), decoded.data(), kMaxSnapshotEntities));
        client.assign(decoded.begin(), decoded.begin() + out->entity_count);
        // Client view == encoder frame record (quantised).
        std::vector<SnapshotEntity> rec(frame.begin(), frame.begin() + res.frame_count);
        check_same_set(client.data(), static_cast<u32>(client.size()), quantised(rec));
        if (res.entities_deferred == 0) break;
    }
    MESSAGE("200 new entities delivered in " << rounds + 1 << " snapshots");
    CHECK(rounds > 0);
    check_same_set(client.data(), static_cast<u32>(client.size()), quantised(next));
}

TEST_CASE("protocol: events beyond the cap are deferred by whole ticks") {
    std::vector<GameEvent> events;
    for (u32 t = 50; t < 60; ++t) {
        for (u32 k = 0; k < 20; ++k) {
            GameEvent ev{};
            ev.type = GameEventType::Sound;
            ev.tick = t;
            ev.id = k + 1;
            ev.position = Vec3(static_cast<f32>(k), 0.0f, 0.0f);
            events.push_back(ev);
        }
    }
    std::vector<u8> buf(kNetGamePayloadBytes);
    std::vector<SnapshotEntity> frame(kMaxSnapshotEntities);
    SnapshotEncodeInput in;
    in.header.gamestate_id = 1;
    in.header.tick = 60;
    in.events = grim::Span<const GameEvent>(events.data(), events.size());
    in.events_from_tick = 49;
    in.events_through_tick = 59;
    const SnapshotEncodeResult res =
        net_write_snapshot(in, buf.data(), static_cast<u32>(buf.size()), frame.data(), kMaxSnapshotEntities);
    REQUIRE(res.bytes > 0);
    CHECK(res.events_written == 60);  // 3 whole ticks of 20 (the cap is 64)
    CHECK(res.events_complete_tick == 52);
    auto out = std::make_unique<SnapshotDecodeOutput>();
    std::vector<SnapshotEntity> decoded(kMaxSnapshotEntities);
    REQUIRE(net_read_snapshot(buf.data(), res.bytes, SnapshotDecodeInput{}, out.get(), decoded.data(),
                              kMaxSnapshotEntities));
    CHECK(out->event_count == 60);
    CHECK(out->header.events_complete_tick == 52);
    CHECK(out->events[59].tick == 52);
    CHECK(out->events[59].id == 20);
}

TEST_CASE("protocol: snapshot config strings and MoveVars blocks") {
    ConfigStrings cs;
    cs.set(kCsMapName, "gb_box");
    const u32 s0 = cs.serial();
    cs.set(kCsPlayers + 1, "carol\\wardens\\0");
    MoveVars mv = move_vars_default();
    mv.maxspeed = 400.0f;
    std::vector<u8> buf(kNetGamePayloadBytes);
    std::vector<SnapshotEntity> frame(kMaxSnapshotEntities);
    SnapshotEncodeInput in;
    in.header.gamestate_id = 2;
    in.header.tick = 10;
    in.header.cs_serial = cs.serial();
    in.config_strings = &cs;
    in.cs_from_serial = s0;
    in.move_vars = &mv;
    in.events_from_tick = 8;
    in.events_through_tick = 9;
    const SnapshotEncodeResult res =
        net_write_snapshot(in, buf.data(), static_cast<u32>(buf.size()), frame.data(), kMaxSnapshotEntities);
    REQUIRE(res.bytes > 0);
    CHECK(res.cs_written == 1);
    auto out = std::make_unique<SnapshotDecodeOutput>();
    std::vector<SnapshotEntity> decoded(kMaxSnapshotEntities);
    REQUIRE(net_read_snapshot(buf.data(), res.bytes, SnapshotDecodeInput{}, out.get(), decoded.data(),
                              kMaxSnapshotEntities));
    REQUIRE(out->cs_count == 1);
    CHECK(out->cs[0].index == kCsPlayers + 1);
    CHECK(out->cs[0].text == "carol\\wardens\\0");
    CHECK(out->cs[0].serial == cs.modified_serial(kCsPlayers + 1));
    CHECK(out->has_move_vars);
    CHECK(out->move_vars.maxspeed == 400.0f);
    CHECK((out->header.flags & kSnapNoPlayer) != 0);
    // Too many changes: the encoder reports an overflow instead.
    for (u32 i = 1; i < 60; ++i) {
        char name[32];
        std::snprintf(name, sizeof(name), "sounds/s%u", i);
        cs.sound_index(name);
    }
    in.header.cs_serial = cs.serial();
    const SnapshotEncodeResult res2 =
        net_write_snapshot(in, buf.data(), static_cast<u32>(buf.size()), frame.data(), kMaxSnapshotEntities);
    CHECK(res2.bytes > 0);
    CHECK(res2.cs_overflow);
    CHECK(res2.cs_written == 0);
}

TEST_CASE("protocol: fuzzing every decoder with random bytes, truncations and bit flips") {
    grim::Rng rng(51, 9);
    auto baselines = std::make_unique<NetBaselines>();
    baselines->clear();
    auto out = std::make_unique<SnapshotDecodeOutput>();
    std::vector<SnapshotEntity> decoded(kMaxSnapshotEntities);
    std::vector<SnapshotEntity> base = random_entity_set(rng, 30);
    PlayerState base_ps = random_player_state(rng);
    SnapshotDecodeInput din;
    din.base_player = &base_ps;
    din.base_entities = grim::Span<const SnapshotEntity>(base.data(), base.size());
    din.baselines = baselines.get();
    ConfigStrings cs;
    NetGamestateInfo gs;

    // A valid snapshot and gamestate to mutate.
    std::vector<u8> snap(kNetGamePayloadBytes);
    std::vector<SnapshotEntity> frame(kMaxSnapshotEntities);
    std::vector<SnapshotEntity> next = base;
    for (SnapshotEntity& e : next) mutate_entity_state(rng, e.state, 2);
    PlayerState ps = random_player_state(rng);
    SnapshotEncodeInput in;
    in.header.gamestate_id = 3;
    in.header.tick = 500;
    in.header.delta_tick = 498;
    in.base_player = &base_ps;
    in.player = &ps;
    in.base_entities = din.base_entities;
    in.entities = grim::Span<const SnapshotEntity>(next.data(), next.size());
    in.baselines = baselines.get();
    in.events_from_tick = 498;
    in.events_through_tick = 499;
    const SnapshotEncodeResult res =
        net_write_snapshot(in, snap.data(), static_cast<u32>(snap.size()), frame.data(), kMaxSnapshotEntities);
    REQUIRE(res.bytes > 0);
    snap.resize(res.bytes);
    REQUIRE(net_read_snapshot(snap.data(), res.bytes, din, out.get(), decoded.data(), kMaxSnapshotEntities));

    std::vector<u8> gsbuf(64 * 1024);
    ConfigStrings cs0;
    cs0.set(kCsMapName, "gb_box");
    NetGamestateInfo gi;
    gi.gamestate_id = 1;
    gi.map_name.assign("gb_box");
    const u32 gsn = net_write_gamestate(gi, cs0, *baselines, gsbuf.data(), static_cast<u32>(gsbuf.size()));
    REQUIRE(gsn > 0);
    gsbuf.resize(gsn);

    u32 accepted = 0;
    std::vector<u8> m;
    for (int i = 0; i < 30000; ++i) {
        const int mode = static_cast<int>(rng.range_i32(0, 3));
        const std::vector<u8>& src = (i & 1) ? snap : gsbuf;
        if (mode == 0) {  // random bytes with a plausible id
            m.resize(static_cast<size_t>(rng.range_i32(0, 300)));
            for (u8& b : m) b = static_cast<u8>(rng.next_u32());
            if (!m.empty()) {
                const u32 id = (i & 1) ? static_cast<u32>(kSvcSnapshot) : static_cast<u32>(kSvcGamestate);
                m[0] = static_cast<u8>(rng.range_i32(0, 4) == 0 ? rng.next_u32() : id);
            }
        } else if (mode == 1) {  // truncation
            m.assign(src.begin(), src.begin() + static_cast<long>(rng.range_i32(0, static_cast<i32>(src.size()))));
        } else {  // bit flips
            m = src;
            const int flips = static_cast<int>(rng.range_i32(1, 4));
            for (int f = 0; f < flips && !m.empty(); ++f) {
                const u32 bit = rng.next_u32() % static_cast<u32>(m.size() * 8);
                m[bit / 8] = static_cast<u8>(m[bit / 8] ^ (1u << (bit % 8)));
            }
        }
        const u32 sz = static_cast<u32>(m.size());
        const u8* p = m.empty() ? nullptr : m.data();
        SnapshotHeader h;
        (void)net_read_snapshot_header(p, sz, &h);
        if (net_read_snapshot(p, sz, din, out.get(), decoded.data(), kMaxSnapshotEntities)) {
            ++accepted;
            CHECK(out->entity_count <= kMaxSnapshotEntities);
            for (u32 k = 1; k < out->entity_count; ++k) CHECK(decoded[k - 1].number < decoded[k].number);
        }
        (void)net_read_gamestate(p, sz, &gs, &cs, baselines.get());
        NetCmdPacket cp;
        (void)net_read_cmd_packet(p, sz, &cp);
        NetBegin nb;
        (void)net_read_begin(p, sz, &nb);
        (void)net_read_config_strings(p, sz, nullptr, nullptr, nullptr, nullptr);
    }
    MESSAGE("fuzz: " << accepted << " mutated snapshots still decoded (bit flips in values)");
}

TEST_CASE("rcon and print are distinct, bounded console messages") {
    for (auto id : {kClcRcon, kSvcPrint}) {
        NetConsoleMessage msg, out;
        msg.password = "admin";
        msg.text = "map_restart";
        u8 bytes[600];
        auto n = net_write_console(id, msg, bytes, sizeof(bytes));
        REQUIRE(n > 0);
        CHECK_FALSE(net_read_console(id, bytes, n - 1, &out));
        REQUIRE(net_read_console(id, bytes, n, &out));
        CHECK(out.text == msg.text);
        CHECK(out.password.view() == (id == kClcRcon ? "admin" : ""));
    }
}
