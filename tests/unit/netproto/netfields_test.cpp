// Netfield tables and the field delta codec (game/shared/net_fields.h):
// table self-check, quantisation round trips and error bounds, exact floats,
// random delta round trips, hostile input.
#include <doctest.h>

#include <bit>
#include <cmath>
#include <cstring>
#include <vector>

#include "engine/core/bit_equal.h"
#include "engine/core/rng.h"
#include "game/shared/net_fields.h"
#include "netproto_test_util.h"

using namespace game;
using namespace netproto_test;

TEST_CASE("netfields: built-in tables are consistent") {
    CHECK(net_fields_self_check());
    CHECK(entity_state_fields().count > 30);
    CHECK(player_state_fields().count > 80);
    CHECK((1u << player_state_fields().lc_bits) > player_state_fields().count);
    CHECK(usercmd_fields().count == 11);
}

TEST_CASE("netfields: position, velocity and angle quantisation error bounds") {
    grim::Rng rng(7, 1);
    const NetFieldTable& t = entity_state_fields();
    for (int i = 0; i < 20000; ++i) {
        EntityState s{};
        s.origin = random_vec(rng, 16380.0f);
        s.velocity = random_vec(rng, 4000.0f);
        s.angles[0] = rng.range_f32(-89.0f, 89.0f);
        s.angles[1] = rng.range_f32(0.0f, 360.0f);
        EntityState q{};
        net_quantize_copy(t, &s, &q);
        for (int a = 0; a < 3; ++a) {
            CHECK(std::fabs(q.origin[static_cast<grim::usize>(a)] - s.origin[static_cast<grim::usize>(a)]) <=
                  1.0f / 16.0f + 1e-3f);
            CHECK(std::fabs(q.velocity[static_cast<grim::usize>(a)] - s.velocity[static_cast<grim::usize>(a)]) <=
                  1.0f / 16.0f + 1e-3f);
        }
        CHECK(angle_error(q.angles[0], s.angles[0]) <= 360.0f / 65536.0f);
        CHECK(angle_error(q.angles[1], s.angles[1]) <= 360.0f / 65536.0f);
        // Quantisation is idempotent: what a client holds re-quantises to itself.
        EntityState qq{};
        net_quantize_copy(t, &q, &qq);
        CHECK(net_first_difference(t, &q, &qq) == nullptr);
        CHECK(grim::bit_equal(q.origin, qq.origin));
    }
}

TEST_CASE("netfields: out-of-range values saturate instead of wrapping") {
    EntityState s{};
    s.origin = Vec3(1.0e6f, -1.0e6f, 20000.0f);
    s.velocity = Vec3(9000.0f, -9000.0f, 0.0f);
    s.mins[0] = -32768;
    EntityState q{};
    net_quantize_copy(entity_state_fields(), &s, &q);
    CHECK(q.origin.x == doctest::Approx(16383.875f));
    CHECK(q.origin.y == doctest::Approx(-16384.0f));
    CHECK(q.velocity.x == doctest::Approx(4095.875f));
    CHECK(q.velocity.y == doctest::Approx(-4096.0f));
    CHECK(q.mins[0] == -32768);
    // Non-finite input quantises to zero.
    s.origin.x = std::nanf("");
    net_quantize_copy(entity_state_fields(), &s, &q);
    CHECK(q.origin.x == 0.0f);
}

TEST_CASE("netfields: Float fields are bit-exact, including -0.0 and small integers") {
    const NetFieldTable& t = player_state_fields();
    const f32 values[] = {0.0f, -0.0f,     1.0f,        -1.0f,    4095.0f, -4096.0f,   4096.0f,
                          0.5f, 36.03125f, -1234.5678f, 1.0e-30f, 3.4e38f, 16383.875f, -7.0f};
    for (f32 v : values) {
        PlayerState base{};
        PlayerState next = base;
        next.pm.origin.x = v;
        next.pm.velocity.z = -v;
        u8 buf[256];
        grim::BitWriter w(buf, sizeof(buf));
        net_delta_write(w, t, &base, &next);
        REQUIRE(!w.overflowed());
        grim::BitReader r(buf, w.bytes_written());
        PlayerState out{};
        REQUIRE(net_delta_read(r, t, &base, &out));
        CHECK(std::bit_cast<u32>(out.pm.origin.x) == std::bit_cast<u32>(v));
        CHECK(std::bit_cast<u32>(out.pm.velocity.z) == std::bit_cast<u32>(-v));
    }
}

TEST_CASE("netfields: decoders reject non-finite floats") {
    PlayerState base{};
    PlayerState next = base;
    next.pm.origin.y = std::numeric_limits<f32>::infinity();
    u8 buf[256];
    grim::BitWriter w(buf, sizeof(buf));
    net_delta_write(w, player_state_fields(), &base, &next);
    grim::BitReader r(buf, w.bytes_written());
    PlayerState out{};
    CHECK_FALSE(net_delta_read(r, player_state_fields(), &base, &out));
    CHECK(r.has_error());
}

TEST_CASE("netfields: random EntityState deltas round-trip to the quantised value") {
    grim::Rng rng(11, 2);
    const NetFieldTable& t = entity_state_fields();
    std::vector<u8> buf(4096);
    u64 total_bits = 0;
    for (int i = 0; i < 5000; ++i) {
        const EntityState base = random_entity_state(rng);
        EntityState next = base;
        mutate_entity_state(rng, next, static_cast<int>(rng.range_i32(0, 12)));
        grim::BitWriter w(buf.data(), buf.size());
        const u32 changed = net_delta_write(w, t, &base, &next);
        REQUIRE(!w.overflowed());
        total_bits += w.bits_written();
        CHECK(changed == net_delta_changed_fields(t, &base, &next));
        // The client holds the quantised base; decode on top of it.
        EntityState qbase{};
        net_quantize_copy(t, &base, &qbase);
        EntityState out{};
        grim::BitReader r(buf.data(), w.bytes_written());
        REQUIRE(net_delta_read(r, t, &qbase, &out));
        EntityState expect{};
        net_quantize_copy(t, &next, &expect);
        const NetField* diff = net_first_difference(t, &out, &expect);
        CHECK_MESSAGE(diff == nullptr, (diff ? diff->name : ""));
        // Identical structs cost exactly lc_bits.
        grim::BitWriter w2(buf.data(), buf.size());
        CHECK(net_delta_write(w2, t, &next, &next) == 0);
        CHECK(w2.bits_written() == t.lc_bits);
    }
    MESSAGE("average EntityState delta: " << static_cast<double>(total_bits) / 5000.0 / 8.0 << " bytes");
}

TEST_CASE("netfields: random PlayerState deltas round-trip exactly") {
    grim::Rng rng(13, 3);
    const NetFieldTable& t = player_state_fields();
    std::vector<u8> buf(4096);
    for (int i = 0; i < 3000; ++i) {
        const PlayerState base = random_player_state(rng);
        PlayerState next = random_player_state(rng);
        if (rng.next_bool()) next.pm = base.pm;
        grim::BitWriter w(buf.data(), buf.size());
        net_delta_write(w, t, &base, &next);
        REQUIRE(!w.overflowed());
        PlayerState out = base;
        grim::BitReader r(buf.data(), w.bytes_written());
        REQUIRE(net_delta_read(r, t, &out, &out));  // in-place (aliased) decode
        CHECK(net_first_difference(t, &out, &next) == nullptr);
        // Every pmove field travels as an exact float or integer: bit-identical.
        CHECK(grim::bit_equal(out.pm, next.pm));
    }
}

TEST_CASE("netfields: hostile delta input never reads out of bounds") {
    grim::Rng rng(17, 4);
    std::vector<u8> bytes;
    for (int i = 0; i < 20000; ++i) {
        const u32 n = static_cast<u32>(rng.range_i32(0, 64));
        bytes.resize(n);
        for (u8& b : bytes) b = static_cast<u8>(rng.next_u32());
        grim::BitReader r(bytes.data(), bytes.size());
        EntityState es{};
        (void)net_delta_read(r, entity_state_fields(), &es, &es);
        grim::BitReader r2(bytes.data(), bytes.size());
        PlayerState ps{};
        (void)net_delta_read(r2, player_state_fields(), &ps, &ps);
        grim::BitReader r3(bytes.data(), bytes.size());
        UserCmd uc{};
        (void)net_delta_read(r3, usercmd_fields(), &uc, &uc);
    }
    // lc beyond the field count is malformed.
    u8 lc_bad[2] = {0x7F, 0x00};
    grim::BitReader r(lc_bad, 2);
    UserCmd uc{};
    CHECK_FALSE(net_delta_read(r, usercmd_fields(), &uc, &uc));
}

TEST_CASE("netfields: BitMark rewinds cleanly mid-byte") {
    u8 buf[16] = {};
    grim::BitWriter w(buf, sizeof(buf));
    w.write_bits(0x5, 3);
    const BitMark mark(w, buf);
    w.write_bits(0x1F, 5);
    w.write_bits(0xFF, 8);
    mark.restore(w);
    CHECK(w.bits_written() == 3);
    w.write_bits(0x0, 5);
    w.write_bits(0x3, 2);
    grim::BitReader r(buf, w.bytes_written());
    CHECK(r.read_bits(3) == 0x5);
    CHECK(r.read_bits(5) == 0);
    CHECK(r.read_bits(2) == 0x3);
}
