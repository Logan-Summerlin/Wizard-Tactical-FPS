// Netfield delta codec properties (QA principles section 6, "Networking:
// serialization"), complementing netfields_test.cpp:
//
//   * coverage: every byte of EntityState, PlayerState, GameEvent and UserCmd
//     is sent by exactly one field or is on a short, named exclusion list (a
//     new struct member that is not added to a table fails here instead of
//     silently never reaching clients);
//   * per field and kind, random values round-trip exactly (integers, exact
//     floats, varints) or within the field's documented quantum (fixed
//     point: half a step, saturating at the range; angles: one step);
//   * a full encode (delta from the default state) and a delta from any
//     baseline decode to the same quantised state, and chains of deltas
//     through random states never accumulate error;
//   * an unchanged state costs exactly lc_bits; a single changed field is
//     the only field that changes on decode.
#include <doctest.h>

#include <bit>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <vector>

#include "engine/core/bit_equal.h"
#include "engine/core/math.h"
#include "engine/core/rng.h"
#include "game/shared/net_fields.h"
#include "game/shared/net_protocol.h"
#include "netproto_test_util.h"

using namespace game;
using namespace netproto_test;

namespace {

struct Excluded {
    usize offset;
    usize size;
    const char* why;
};

// Bytes of each struct that are intentionally not netfields.
const Excluded kEntityStateExcluded[] = {
    {offsetof(EntityState, number), sizeof(u16), "number: sent as the entity gap in the snapshot"},
    {offsetof(EntityState, pos) + offsetof(Trajectory, pad), 3, "Trajectory padding"},
};
const Excluded kPlayerStateExcluded[] = {
    {offsetof(PlayerState, server_tick), sizeof(u32), "server_tick: the snapshot header tick"},
    {offsetof(PlayerState, pad), sizeof(u16), "padding"},
    {offsetof(PlayerState, pad2), sizeof(u16), "padding"},
    {offsetof(PlayerState, spell) + offsetof(PlayerSpellState, pad0), 3, "PlayerSpellState padding"},
};
const Excluded kGameEventExcluded[] = {
    {offsetof(GameEvent, tick), sizeof(u32), "tick: written once per tick group"},
    {offsetof(GameEvent, pad), 2 * sizeof(u32), "padding"},
};

void check_coverage(const NetFieldTable& t, const Excluded* ex, usize ex_count) {
    CAPTURE(t.name);
    std::vector<int> owner(t.struct_size, 0);
    for (u32 i = 0; i < t.count; ++i) {
        for (u32 b = 0; b < t.fields[i].size; ++b) ++owner[t.fields[i].offset + b];
    }
    for (usize k = 0; k < ex_count; ++k) {
        for (usize b = 0; b < ex[k].size; ++b) {
            CAPTURE(ex[k].why);
            CHECK(owner[ex[k].offset + b] == 0);  // an exclusion that became a field must leave the list
            owner[ex[k].offset + b] = -1;
        }
    }
    for (usize b = 0; b < owner.size(); ++b) {
        CAPTURE(b);
        CHECK(owner[b] != 0);  // neither sent nor excluded
        CHECK(owner[b] <= 1);  // sent twice
    }
}

f32 random_any_float(grim::Rng& rng) {
    switch (rng.next_below(8)) {
        case 0: return 0.0f;
        case 1: return -0.0f;
        case 2: return static_cast<f32>(rng.range_i32(-5000, 5000));
        case 3: return std::bit_cast<f32>(rng.next_u32() & 0x807FFFFFu);  // denormals
        case 4: {
            u32 bits = rng.next_u32();
            if ((bits & 0x7F800000u) == 0x7F800000u) bits &= 0xBFFFFFFFu;  // keep it finite
            return std::bit_cast<f32>(bits);
        }
        default: return rng.range_f32(-20000.0f, 20000.0f);
    }
}

f32 angle_diff(f32 a, f32 b) {
    f32 d = std::fmod(std::fabs(a - b), 360.0f);
    return d > 180.0f ? 360.0f - d : d;
}

// Writes `raw` into field f of a zeroed object of the table's size, encodes
// the delta from zero, decodes it on zero and returns the decoded bytes.
std::vector<u8> round_trip_field(const NetFieldTable& t, const NetField& f, const std::vector<u8>& obj, bool* ok) {
    std::vector<u8> zero(t.struct_size, 0);
    std::vector<u8> buf(1024, 0);
    grim::BitWriter w(buf.data(), buf.size());
    net_delta_write(w, t, zero.data(), obj.data());
    std::vector<u8> out(t.struct_size, 0);
    grim::BitReader r(buf.data(), w.bytes_written());
    *ok = !w.overflowed() && net_delta_read(r, t, zero.data(), out.data());
    GRIM_UNUSED(f);
    return out;
}

// The five checks below store a random value in field f of `obj` (a zeroed
// object of the table's size) and return whether the round trip delivered what
// the field's kind documents.

// Float: any finite bit pattern, exactly.
bool float_round_trips(const NetFieldTable& t, const NetField& f, grim::Rng& rng, std::vector<u8>* obj) {
    u8* p = obj->data() + f.offset;
    bool ok = false;
    const f32 v = random_any_float(rng);
    std::memcpy(p, &v, 4);
    const std::vector<u8> out = round_trip_field(t, f, *obj, &ok);
    return ok && std::memcmp(out.data() + f.offset, p, 4) == 0;
}

// Fixed point: within half a step, saturating at the range.
bool fixed_round_trips(const NetFieldTable& t, const NetField& f, grim::Rng& rng, std::vector<u8>* obj) {
    u8* p = obj->data() + f.offset;
    bool ok = false;
    const f32 range = static_cast<f32>(1u << (f.bits - 1)) / f.scale;
    const f32 v = rng.range_f32(-1.25f * range, 1.25f * range);
    std::memcpy(p, &v, 4);
    const std::vector<u8> out = round_trip_field(t, f, *obj, &ok);
    f32 q;
    std::memcpy(&q, out.data() + f.offset, 4);
    const f32 hi = range - 1.0f / f.scale;
    const f32 expect = grim::clamp(v, -range, hi);
    return ok && std::fabs(q - expect) <= 0.5f / f.scale + 1e-3f;
}

// Angles: within one step, whatever the number of turns.
bool angle_round_trips(const NetFieldTable& t, const NetField& f, grim::Rng& rng, std::vector<u8>* obj) {
    u8* p = obj->data() + f.offset;
    bool ok = false;
    const f32 v = rng.range_f32(-720.0f, 720.0f);
    std::memcpy(p, &v, 4);
    const std::vector<u8> out = round_trip_field(t, f, *obj, &ok);
    f32 q;
    std::memcpy(&q, out.data() + f.offset, 4);
    const f32 step = 360.0f / (f.kind == NetFieldKind::Angle16 ? 65536.0f : 256.0f);
    return ok && angle_diff(q, v) <= step + 1e-4f;
}

// Integers. In range: exact. Out of range (u32 draws on narrow fields): saturated.
bool int_round_trips(const NetFieldTable& t, const NetField& f, grim::Rng& rng, std::vector<u8>* obj) {
    u8* p = obj->data() + f.offset;
    bool ok = false;
    const u32 raw = rng.next_u32();
    std::memcpy(p, &raw, f.size);
    const std::vector<u8> out = round_trip_field(t, f, *obj, &ok);
    i64 in_v = 0, out_v = 0;
    if (f.kind == NetFieldKind::UInt) {
        u32 a = 0, b = 0;
        std::memcpy(&a, p, f.size);
        std::memcpy(&b, out.data() + f.offset, f.size);
        in_v = a;
        out_v = b;
        const i64 hi = f.bits >= 32 ? 0xFFFFFFFFll : ((1ll << f.bits) - 1);
        return ok && out_v == (in_v > hi ? hi : in_v);
    }
    if (f.size == 1) {
        // Sign-extend the byte (two's complement) without a signed char.
        in_v = static_cast<i64>(p[0]) - (p[0] >= 0x80u ? 256 : 0);
        out_v = static_cast<i64>(out[f.offset]) - (out[f.offset] >= 0x80u ? 256 : 0);
    } else if (f.size == 2) {
        i16 a, b;
        std::memcpy(&a, p, 2);
        std::memcpy(&b, out.data() + f.offset, 2);
        in_v = a;
        out_v = b;
    } else {
        i32 a, b;
        std::memcpy(&a, p, 4);
        std::memcpy(&b, out.data() + f.offset, 4);
        in_v = a;
        out_v = b;
    }
    const i64 lo = -(1ll << (f.bits - 1));
    const i64 hi = (1ll << (f.bits - 1)) - 1;
    return ok && out_v == (in_v < lo ? lo : (in_v > hi ? hi : in_v));
}

// Variable-length integers: exactly.
bool var_round_trips(const NetFieldTable& t, const NetField& f, grim::Rng& rng, std::vector<u8>* obj) {
    u8* p = obj->data() + f.offset;
    bool ok = false;
    const u32 raw = rng.next_below(4) == 0 ? rng.next_u32() : rng.next_below(1000);
    std::memcpy(p, &raw, 4);
    const std::vector<u8> out = round_trip_field(t, f, *obj, &ok);
    return ok && std::memcmp(out.data() + f.offset, p, 4) == 0;
}

// Dispatches to the check of the field's kind.
bool random_value_round_trips(const NetFieldTable& t, const NetField& f, grim::Rng& rng, std::vector<u8>* obj) {
    switch (f.kind) {
        case NetFieldKind::Float: return float_round_trips(t, f, rng, obj);
        case NetFieldKind::Fixed: return fixed_round_trips(t, f, rng, obj);
        case NetFieldKind::Angle16:
        case NetFieldKind::Angle8: return angle_round_trips(t, f, rng, obj);
        case NetFieldKind::UInt:
        case NetFieldKind::SInt: return int_round_trips(t, f, rng, obj);
        case NetFieldKind::VarUInt:
        case NetFieldKind::VarDelta: return var_round_trips(t, f, rng, obj);
    }
    return true;
}

void check_field_round_trips(const NetFieldTable& t, u64 seed) {
    grim::Rng rng(seed, 21);
    u32 failures = 0;
    for (u32 i = 0; i < t.count; ++i) {
        const NetField& f = t.fields[i];
        CAPTURE(t.name);
        CAPTURE(f.name);
        for (int k = 0; k < 400; ++k) {
            std::vector<u8> obj(t.struct_size, 0);
            failures += random_value_round_trips(t, f, rng, &obj) ? 0u : 1u;
            // Nothing else in the struct changed.
            bool ok = false;
            const std::vector<u8> out = round_trip_field(t, f, obj, &ok);
            for (u32 j = 0; j < t.count; ++j) {
                if (j == i) continue;
                failures += net_field_wire(t.fields[j], out.data()) == 0 ? 0u : 1u;
            }
        }
    }
    CHECK(failures == 0);
}

template <typename T>
T quantised(const NetFieldTable& t, const T& s) {
    T q{};
    net_quantize_copy(t, &s, &q);
    return q;
}

// Encodes base -> next, decodes on `held` (the client's copy of base).
template <typename T>
bool apply_delta(const NetFieldTable& t, const T& base, const T& next, T* held, u32* bits = nullptr) {
    std::vector<u8> buf(4096, 0);
    grim::BitWriter w(buf.data(), buf.size());
    net_delta_write(w, t, &base, &next);
    if (w.overflowed()) return false;
    if (bits) *bits = static_cast<u32>(w.bits_written());
    grim::BitReader r(buf.data(), w.bytes_written());
    return net_delta_read(r, t, held, held);
}

}  // namespace

TEST_CASE("netfields property: every byte is sent by exactly one field or deliberately excluded") {
    check_coverage(entity_state_fields(), kEntityStateExcluded, GRIM_ARRAY_COUNT(kEntityStateExcluded));
    check_coverage(player_state_fields(), kPlayerStateExcluded, GRIM_ARRAY_COUNT(kPlayerStateExcluded));
    check_coverage(game_event_fields(), kGameEventExcluded, GRIM_ARRAY_COUNT(kGameEventExcluded));
    check_coverage(usercmd_fields(), nullptr, 0);
}

TEST_CASE("netfields property: every field round-trips exactly or within its quantum") {
    check_field_round_trips(entity_state_fields(), 1);
    check_field_round_trips(player_state_fields(), 2);
    check_field_round_trips(game_event_fields(), 3);
    check_field_round_trips(usercmd_fields(), 4);
}

TEST_CASE("netfields property: delta chains equal a full encode and never accumulate error") {
    for (u64 seed : {5ull, 6ull, 7ull}) {
        CAPTURE(seed);
        grim::Rng rng(seed, 9);
        const NetFieldTable& et = entity_state_fields();
        u32 failures = 0;
        for (int chain = 0; chain < 40; ++chain) {
            // The client starts from the default state (no baseline) or from a random baseline.
            const bool from_default = rng.next_bool();
            EntityState server = from_default ? net_default_entity_state() : random_entity_state(rng);
            EntityState client = quantised(et, server);
            for (int step = 0; step < 200; ++step) {
                EntityState next = server;
                if (rng.next_below(20) == 0) {
                    next = random_entity_state(rng);  // a teleport / a reused entity number
                } else {
                    mutate_entity_state(rng, next, static_cast<int>(rng.range_i32(0, 4)));
                }
                failures += apply_delta(et, server, next, &client) ? 0u : 1u;
                const EntityState expect = quantised(et, next);
                failures += net_first_difference(et, &client, &expect) == nullptr ? 0u : 1u;
                // Bit-exact on every sent field (re-quantising is idempotent).
                const EntityState requant = quantised(et, client);
                failures += grim::bit_equal(requant.origin, expect.origin) ? 0u : 1u;
                // A full encode (from the default state) decodes to the same thing.
                EntityState full = net_default_entity_state();
                failures += apply_delta(et, net_default_entity_state(), next, &full) ? 0u : 1u;
                failures += net_first_difference(et, &full, &client) == nullptr ? 0u : 1u;
                server = next;
            }
        }
        // PlayerState: exact, aliased decode, long chains.
        const NetFieldTable& pt = player_state_fields();
        PlayerState server = net_default_player_state();
        PlayerState client = server;
        for (int step = 0; step < 3000; ++step) {
            PlayerState next = rng.next_below(10) == 0 ? random_player_state(rng) : server;
            next.pm.origin = next.pm.origin + random_vec(rng, 3.0f);
            next.pm.velocity = random_vec(rng, 400.0f);
            next.command_number = server.command_number + 1;
            failures += apply_delta(pt, server, next, &client) ? 0u : 1u;
            failures += net_first_difference(pt, &client, &next) == nullptr ? 0u : 1u;
            failures += grim::bit_equal(client.pm, next.pm) ? 0u : 1u;
            server = next;
        }
        CHECK(failures == 0);
    }
}

TEST_CASE("netfields property: unchanged costs lc_bits, a single change touches only its field") {
    grim::Rng rng(77, 1);
    const NetFieldTable* tables[] = {&entity_state_fields(), &player_state_fields(), &game_event_fields(),
                                     &usercmd_fields()};
    u32 failures = 0;
    for (const NetFieldTable* t : tables) {
        CAPTURE(t->name);
        for (int k = 0; k < 300; ++k) {
            // A random struct: random bytes, then quantised (what a client could hold).
            std::vector<u8> raw(t->struct_size);
            for (u8& b : raw) b = static_cast<u8>(rng.next_u32());
            std::vector<u8> base(t->struct_size, 0);
            for (u32 i = 0; i < t->count; ++i) {
                // Field-wise valid values: a finite float or an integer.
                const NetField& f = t->fields[i];
                if (f.kind == NetFieldKind::Float || f.kind == NetFieldKind::Fixed || f.kind == NetFieldKind::Angle16 ||
                    f.kind == NetFieldKind::Angle8) {
                    const f32 v = rng.range_f32(-1000.0f, 1000.0f);
                    std::memcpy(base.data() + f.offset, &v, 4);
                } else {
                    std::memcpy(base.data() + f.offset, raw.data() + f.offset, f.size);
                }
            }
            net_quantize_copy(*t, base.data(), base.data());
            std::vector<u8> buf(4096, 0);
            grim::BitWriter w(buf.data(), buf.size());
            failures += net_delta_write(w, *t, base.data(), base.data()) == 0 ? 0u : 1u;
            failures += w.bits_written() == t->lc_bits ? 0u : 1u;
            // Change one field to a different wire value.
            const u32 i = rng.next_below(t->count);
            const NetField& f = t->fields[i];
            std::vector<u8> next = base;
            const u32 wire = net_field_wire(f, base.data());
            u32 nw = wire ^ 1u;  // the lowest bit always changes the wire value
            if (f.kind == NetFieldKind::Float) {
                f32 v;
                std::memcpy(&v, base.data() + f.offset, 4);
                v = v + 1.0f;
                nw = std::bit_cast<u32>(v);
            }
            if (!net_field_store(f, next.data(), nw)) continue;
            if (net_field_wire(f, next.data()) == wire) continue;  // (an angle step that rounds back)
            grim::BitWriter w2(buf.data(), buf.size());
            failures += net_delta_write(w2, *t, base.data(), next.data()) == 1 ? 0u : 1u;
            failures += w2.bits_written() >= t->lc_bits + i + 1 ? 0u : 1u;
            std::vector<u8> out = base;
            grim::BitReader r(buf.data(), w2.bytes_written());
            failures += net_delta_read(r, *t, out.data(), out.data()) ? 0u : 1u;
            failures += net_first_difference(*t, out.data(), next.data()) == nullptr ? 0u : 1u;
            failures += net_first_difference(*t, out.data(), base.data()) == &f ? 0u : 1u;
        }
    }
    CHECK(failures == 0);
}
