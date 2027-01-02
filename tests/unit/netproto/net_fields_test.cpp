// The netfield tables and the field delta codec (game/shared/net_fields.h). Hostile input is covered by the netproto and
// snapshot fuzz targets.
#include <doctest.h>

#include <bit>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <limits>
#include <vector>

#include "engine/core/bit_equal.h"
#include "game/shared/net_fields.h"
#include "netproto_test_util.h"

using namespace game;
using namespace netproto_test;

namespace {

struct Excluded {
    usize offset, size;
};

// Every byte of the struct is sent by exactly one field or is on the exclusion list: a new member that is not added to
// its table fails here instead of silently never reaching clients.
void check_coverage(const NetFieldTable& t, std::initializer_list<Excluded> excluded) {
    CAPTURE(std::string(t.name));
    std::vector<int> owners(t.struct_size, 0);
    for (u32 i = 0; i < t.count; ++i) {
        for (u32 b = 0; b < t.fields[i].size; ++b) ++owners[t.fields[i].offset + b];
    }
    for (const Excluded& e : excluded) {
        for (usize b = 0; b < e.size; ++b) ++owners[e.offset + b];
    }
    for (usize b = 0; b < owners.size(); ++b) {
        CAPTURE(b);
        CHECK(owners[b] == 1);
    }
}

// Encodes base -> next and decodes it on `held` (the client's copy of base). Returns the bits written.
template <typename T>
usize send_delta(const NetFieldTable& t, const T& base, const T& next, T* held) {
    u8 buf[1024];
    grim::BitWriter w(buf, sizeof(buf));
    CHECK(net_delta_write(w, t, &base, &next) == net_delta_changed_fields(t, &base, &next));
    REQUIRE_FALSE(w.overflowed());
    grim::BitReader r(buf, w.bytes_written());
    REQUIRE(net_delta_read(r, t, held, held));
    return w.bits_written();
}

// A chain of random edits, among them whole new states: the client always holds the server's quantised state, an
// unchanged state costs lc_bits and a full encode gives the same state.
template <typename T>
void check_delta_chain(const NetFieldTable& t, u64 seed) {
    CAPTURE(std::string(t.name));
    grim::Rng rng(seed, 9);
    T server{}, client{};
    for (int step = 0; step < 3000; ++step) {
        T next = server;
        edit_random_fields(rng, t, &next, step % 20 ? rng.next_below(5) : t.count);
        const usize bits = send_delta(t, server, next, &client);
        if (net_delta_changed_fields(t, &server, &next) == 0) CHECK(bits == t.lc_bits);
        CHECK(net_first_difference(t, &client, &next) == nullptr);
        T full{};
        send_delta(t, T{}, next, &full);
        CHECK(net_first_difference(t, &full, &next) == nullptr);
        server = next;
    }
}

}  // namespace

TEST_CASE("netfields: the tables are consistent and cover every byte of their structs") {
    CHECK(net_fields_self_check());
    // The number travels as the entity gap, the ticks in the snapshot header and the event group; the rest is padding.
    check_coverage(entity_state_fields(), {{offsetof(EntityState, number), 2},
                                           {offsetof(EntityState, pad), 1},
                                           {offsetof(EntityState, pos) + offsetof(Trajectory, pad), 3}});
    check_coverage(player_state_fields(), {{offsetof(PlayerState, server_tick), 4},
                                           {offsetof(PlayerState, pad), 1},
                                           {offsetof(PlayerState, pad2), 2},
                                           {offsetof(PlayerState, spell) + offsetof(PlayerSpellState, pad1), 2}});
    check_coverage(game_event_fields(), {{offsetof(GameEvent, tick), 4}, {offsetof(GameEvent, pad), 4}});
    check_coverage(usercmd_fields(), {});
}

TEST_CASE("netfields: delta chains deliver every field of every table without accumulating error") {
    check_delta_chain<EntityState>(entity_state_fields(), 5);
    check_delta_chain<PlayerState>(player_state_fields(), 6);
    check_delta_chain<GameEvent>(game_event_fields(), 7);
    check_delta_chain<UserCmd>(usercmd_fields(), 8);
}

TEST_CASE("netfields: a change below the quantum is not sent") {
    EntityState base{}, next{}, held{};
    base.origin.x = next.origin.x = 100.0f;
    next.origin.x += 0.01f;
    next.velocity.y = -0.0f;
    CHECK(net_delta_last_changed(entity_state_fields(), &base, &next) == 0);
    CHECK(send_delta(entity_state_fields(), base, next, &held) == entity_state_fields().lc_bits);
}

TEST_CASE("netfields: positions and angles keep their quantum, values out of range saturate") {
    grim::Rng rng(7, 1);
    const NetFieldTable& t = entity_state_fields();
    EntityState s{}, q{}, again{};
    for (int i = 0; i < 2000; ++i) {
        s.origin = random_vec(rng, 16380.0f);
        s.velocity = random_vec(rng, 4000.0f);
        s.angles[1] = rng.range_f32(0.0f, 360.0f);
        net_quantize_copy(t, &s, &q);
        for (usize a = 0; a < 3; ++a) {
            CHECK(std::fabs(q.origin[a] - s.origin[a]) <= 1.0f / 16.0f + 1e-3f);
            CHECK(std::fabs(q.velocity[a] - s.velocity[a]) <= 1.0f / 16.0f + 1e-3f);
        }
        const f32 turn = std::fabs(q.angles[1] - s.angles[1]);
        CHECK(std::fmin(turn, 360.0f - turn) <= 360.0f / 65536.0f);
        net_quantize_copy(t, &q, &again);
        CHECK(grim::bit_equal(q.origin, again.origin));
    }
    s.origin = Vec3(1.0e6f, -1.0e6f, std::nanf(""));
    net_quantize_copy(t, &s, &q);
    CHECK(q.origin == Vec3(16383.875f, -16384.0f, 0.0f));
}

TEST_CASE("netfields: Float fields are bit-exact; decoders reject non-finite floats and a bad field count") {
    const NetFieldTable& t = player_state_fields();
    for (f32 v : {0.0f, -0.0f, 1.0f, 4095.0f, -4096.0f, 4096.0f, 36.03125f, -1234.5678f, 1.0e-30f, 3.4e38f}) {
        PlayerState next{}, out{};
        next.pm.origin.x = v;
        send_delta(t, PlayerState{}, next, &out);
        CHECK(std::bit_cast<u32>(out.pm.origin.x) == std::bit_cast<u32>(v));
    }
    PlayerState base{}, next{};
    next.pm.origin.y = std::numeric_limits<f32>::infinity();
    u8 buf[256];
    grim::BitWriter w(buf, sizeof(buf));
    net_delta_write(w, t, &base, &next);
    grim::BitReader r(buf, w.bytes_written());
    CHECK_FALSE(net_delta_read(r, t, &base, &next));
    CHECK(r.has_error());
    const u8 bad_count[2] = {0x7F, 0x00};
    grim::BitReader r2(bad_count, 2);
    UserCmd c{};
    CHECK_FALSE(net_delta_read(r2, usercmd_fields(), &c, &c));
}

TEST_CASE("netfields: BitMark rewinds a writer in the middle of a byte") {
    u8 buf[16] = {};
    grim::BitWriter w(buf, sizeof(buf));
    w.write_bits(0x5, 3);
    const BitMark mark(w, buf);
    w.write_bits(0x1FFF, 13);
    mark.restore(w);
    CHECK(w.bits_written() == 3);
    w.write_bits(0x0, 5);
    w.write_bits(0x3, 2);
    grim::BitReader r(buf, w.bytes_written());
    CHECK(r.read_bits(3) == 0x5);
    CHECK(r.read_bits(5) == 0);
    CHECK(r.read_bits(2) == 0x3);
}
