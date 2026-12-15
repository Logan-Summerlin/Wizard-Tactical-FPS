// Property tests for engine/core/bitstream: random sequences of MIXED field
// types (bits, bool, u64, signed, var ints, raw floats incl. NaN/Inf/-0,
// quantised values, angles, byte blocks, strings, byte alignment) written
// and read back against a recorded model.
//   * full round trip: every field reads back (lossy fields within one step)
//     and the reader consumes exactly bits_written() bits;
//   * a writer whose buffer is too small overflows stickily and never
//     writes past it (guard bytes);
//   * every truncation of the message: fields that end before the cut still
//     read back exactly, the reader reports an error by the end, and failed
//     reads yield the documented zero values;
//   * set_bit_limit() at the exact size passes, one bit less fails.
#include <doctest.h>

#include <cmath>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

#include "engine/core/bitstream.h"
#include "engine/core/math.h"
#include "engine/core/rng.h"

using namespace grim;

namespace {

enum class Kind { Bits, Bool, U64, Signed, VarU, VarI, F32, Quant, Angle, Bytes, String, Align };

struct Field {
    Kind kind = Kind::Bits;
    u32 bits = 0;  // Bits/Signed/Quant width
    u64 u = 0;     // expected integer value (or raw float bits)
    i32 i = 0;
    f32 f = 0.0f;  // Quant/Angle input
    f32 lo = 0.0f, hi = 0.0f;
    std::string s;      // Bytes/String payload
    usize end_bit = 0;  // writer position after the field
};

Field random_field(Rng& rng) {
    Field fl;
    fl.kind = static_cast<Kind>(rng.next_below(12));
    switch (fl.kind) {
        case Kind::Bits:
            fl.bits = 1 + rng.next_below(32);
            fl.u = rng.next_u32() & (fl.bits == 32 ? 0xFFFFFFFFu : ((1u << fl.bits) - 1u));
            break;
        case Kind::Bool: fl.u = rng.next_bool() ? 1u : 0u; break;
        case Kind::U64: fl.u = rng.next_u64(); break;
        case Kind::Signed: {
            fl.bits = 2 + rng.next_below(31);
            const i64 lim = i64{1} << (fl.bits - 1);
            fl.i = static_cast<i32>(static_cast<i64>(rng.next_u64() % static_cast<u64>(2 * lim)) - lim);
            break;
        }
        case Kind::VarU: fl.u = rng.next_u32() >> rng.next_below(32); break;  // all magnitudes
        case Kind::VarI: fl.i = static_cast<i32>(rng.next_u32()) >> rng.next_below(32); break;
        case Kind::F32: {
            const f32 specials[] = {0.0f,
                                    -0.0f,
                                    std::numeric_limits<f32>::infinity(),
                                    -std::numeric_limits<f32>::infinity(),
                                    std::numeric_limits<f32>::quiet_NaN(),
                                    std::numeric_limits<f32>::denorm_min(),
                                    1e38f};
            const f32 v = rng.next_below(4) == 0 ? specials[rng.next_below(7)] : rng.range_f32(-1e6f, 1e6f);
            fl.u = std::bit_cast<u32>(v);
            break;
        }
        case Kind::Quant:
            fl.bits = 1 + rng.next_below(24);
            fl.lo = rng.range_f32(-500.0f, 500.0f);
            fl.hi = fl.lo + rng.range_f32(0.5f, 1000.0f);
            fl.f = rng.range_f32(fl.lo - 50.0f, fl.hi + 50.0f);  // includes clamped values
            break;
        case Kind::Angle: fl.f = rng.range_f32(-1000.0f, 1000.0f); break;
        case Kind::Bytes:
        case Kind::String: {
            const u32 len = rng.next_below(fl.kind == Kind::String ? 40 : 70);
            for (u32 k = 0; k < len; ++k)
                fl.s += static_cast<char>(fl.kind == Kind::String ? 'a' + rng.next_below(26) : rng.next_below(256));
            break;
        }
        case Kind::Align: break;
    }
    return fl;
}

void write_field(BitWriter& w, const Field& fl) {
    switch (fl.kind) {
        case Kind::Bits: w.write_bits(static_cast<u32>(fl.u), fl.bits); break;
        case Kind::Bool: w.write_bool(fl.u != 0); break;
        case Kind::U64: w.write_u64(fl.u); break;
        case Kind::Signed: w.write_signed(fl.i, fl.bits); break;
        case Kind::VarU: w.write_var_u32(static_cast<u32>(fl.u)); break;
        case Kind::VarI: w.write_var_i32(fl.i); break;
        case Kind::F32: w.write_f32(std::bit_cast<f32>(static_cast<u32>(fl.u))); break;
        case Kind::Quant: w.write_quantized(fl.f, fl.lo, fl.hi, fl.bits); break;
        case Kind::Angle: w.write_angle16(fl.f); break;
        case Kind::Bytes: w.write_bytes(fl.s.data(), fl.s.size()); break;
        case Kind::String: w.write_string(fl.s, 64); break;
        case Kind::Align: w.align_to_byte(); break;
    }
}

// Reads one field; returns true when it matches the model. `failed_ok`:
// the field crosses or follows the end of the data, so the documented zero
// value is expected (regression: read_u64 returned the low half of a field
// cut between its halves).
bool read_field(BitReader& r, const Field& fl, bool failed_ok) {
    switch (fl.kind) {
        case Kind::Bits: return r.read_bits(fl.bits) == (failed_ok ? 0u : fl.u);
        case Kind::Bool: return r.read_bool() == (failed_ok ? false : fl.u != 0);
        case Kind::U64: return r.read_u64() == (failed_ok ? 0u : fl.u);
        case Kind::Signed: return r.read_signed(fl.bits) == (failed_ok ? 0 : fl.i);
        case Kind::VarU: return r.read_var_u32() == (failed_ok ? 0u : fl.u);
        case Kind::VarI: return r.read_var_i32() == (failed_ok ? 0 : fl.i);
        case Kind::F32: return std::bit_cast<u32>(r.read_f32()) == (failed_ok ? 0u : fl.u);
        case Kind::Quant: {
            const f32 v = r.read_quantized(fl.lo, fl.hi, fl.bits);
            if (failed_ok) return v == fl.lo;
            const f64 step = (static_cast<f64>(fl.hi) - fl.lo) / static_cast<f64>((1u << fl.bits) - 1u);
            const f32 clamped = clamp(fl.f, fl.lo, fl.hi);
            return std::fabs(static_cast<f64>(v) - clamped) <= step * 0.5 + 1e-3;
        }
        case Kind::Angle: {
            const f32 v = r.read_angle16();
            if (failed_ok) return v == 0.0f;
            return std::fabs(angle_delta(v, fl.f)) <= 360.0f / 65536.0f;
        }
        case Kind::Bytes: {
            std::string out(fl.s.size(), '\x7f');
            const bool ok = r.read_bytes(out.data(), out.size());
            if (failed_ok) return out == std::string(fl.s.size(), '\0') || ok;
            return ok && out == fl.s;
        }
        case Kind::String: {
            char out[65];
            const bool ok = r.read_string(out, sizeof(out), 64);
            if (failed_ok) return !ok ? out[0] == '\0' : true;
            return ok && fl.s == out;
        }
        case Kind::Align: r.align_to_byte(); return true;
    }
    return false;
}

}  // namespace

TEST_CASE("bitstream property: mixed field sequences round-trip, truncate and overflow safely") {
    for (u64 seed = 1; seed <= 40; ++seed) {
        CAPTURE(seed);
        Rng rng(seed, 1001);
        std::vector<Field> fields;
        std::vector<u8> buffer(8192, 0);
        BitWriter w(buffer.data(), buffer.size());
        const int count = 1 + static_cast<int>(rng.next_below(120));
        for (int i = 0; i < count; ++i) {
            Field fl = random_field(rng);
            write_field(w, fl);
            fl.end_bit = w.bits_written();
            fields.push_back(fl);
        }
        REQUIRE_FALSE(w.overflowed());
        const usize total_bits = w.bits_written();
        const usize total_bytes = w.bytes_written();

        // Full round trip.
        {
            BitReader r(buffer.data(), total_bytes);
            for (usize k = 0; k < fields.size(); ++k) {
                CAPTURE(k);
                CAPTURE(static_cast<int>(fields[k].kind));
                REQUIRE(read_field(r, fields[k], false));
                REQUIRE(r.bits_read() == fields[k].end_bit);
            }
            CHECK_FALSE(r.has_error());
            CHECK(r.bits_read() == total_bits);
        }
        // Exact bit limit passes; one bit less fails.
        {
            BitReader r(buffer.data(), total_bytes);
            r.set_bit_limit(total_bits);
            for (const Field& fl : fields) read_field(r, fl, false);
            CHECK_FALSE(r.has_error());
            if (total_bits > 0 && fields.back().kind != Kind::Align) {
                BitReader s(buffer.data(), total_bytes);
                s.set_bit_limit(total_bits - 1);
                for (const Field& fl : fields) read_field(s, fl, false);
                CHECK(s.has_error());
            }
        }
        // Writing the same fields into a buffer that is too small: sticky
        // overflow, guard bytes untouched, the prefix before the overflow
        // point identical to the full message.
        if (total_bytes > 1) {
            const usize small = rng.next_below(static_cast<u32>(total_bytes));
            std::vector<u8> guarded(small + 32, 0xA5);
            BitWriter s(guarded.data(), small);
            for (const Field& fl : fields) write_field(s, fl);
            CHECK(s.overflowed());
            CHECK(s.bits_written() <= small * 8);
            for (usize g = small; g < guarded.size(); ++g) REQUIRE(guarded[g] == 0xA5);
            const usize good_bytes = s.bits_written() / 8;
            CHECK(std::memcmp(guarded.data(), buffer.data(), good_bytes) == 0);
        }
        // Every truncation: complete fields before the cut read back exactly;
        // the reader ends in the error state; reads past the end give zeros.
        for (usize cut = 0; cut < total_bytes; ++cut) {
            BitReader r(buffer.data(), cut);
            for (usize k = 0; k < fields.size(); ++k) {
                CAPTURE(cut);
                CAPTURE(k);
                CAPTURE(static_cast<int>(fields[k].kind));
                if (fields[k].end_bit <= cut * 8) {
                    REQUIRE(read_field(r, fields[k], false));
                } else {
                    CHECK(read_field(r, fields[k], true));  // documented zero values
                }
            }
            // A message that ends in zero padding can be cut inside the
            // padding without an error; otherwise the reader must notice.
            if (fields.back().end_bit > cut * 8) CHECK(r.has_error());
        }
    }
}
