// Tests for engine/core/bitstream.h: round trips and hostile input.
#include <doctest.h>

#include <algorithm>
#include <bit>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

#include "core_test_util.h"
#include "engine/core/bitstream.h"
#include "engine/core/rng.h"

using namespace grim;

namespace {

enum class Kind { Bits, Bool, U8, U16, U32, U64, VarU, VarI, F32, String, Count };

// One written field with its expected value and the writer position after it.
struct Field {
    Kind kind = Kind::Bits;
    u32 bits = 0;
    u64 value = 0;
    std::string text;
    usize end_bit = 0;
};

Field random_field(Rng& rng) {
    Field f;
    f.kind = static_cast<Kind>(rng.next_below(static_cast<u32>(Kind::Count)));
    const u32 r = rng.next_u32();
    switch (f.kind) {
        case Kind::Bits:
            f.bits = 1 + rng.next_below(32);
            f.value = r >> (32 - f.bits);
            break;
        case Kind::Bool: f.value = r & 1u; break;
        case Kind::U8: f.value = r & 0xFFu; break;
        case Kind::U16: f.value = r & 0xFFFFu; break;
        case Kind::U64: f.value = rng.next_u64(); break;
        case Kind::VarU:
        case Kind::VarI: f.value = r >> rng.next_below(32); break;  // all magnitudes
        case Kind::F32: {
            const f32 specials[] = {-0.0f, std::numeric_limits<f32>::infinity(), std::numeric_limits<f32>::quiet_NaN()};
            f.value = rng.next_below(4) == 0 ? std::bit_cast<u32>(specials[rng.next_below(3)]) : r;
            break;
        }
        case Kind::String:
            for (u32 k = rng.next_below(40); k > 0; --k) f.text += static_cast<char>('a' + rng.next_below(26));
            break;
        default: f.value = r; break;
    }
    return f;
}

void write_field(BitWriter& w, const Field& f) {
    const u32 v = static_cast<u32>(f.value);
    switch (f.kind) {
        case Kind::Bits: w.write_bits(v, f.bits); break;
        case Kind::Bool: w.write_bool(v != 0); break;
        case Kind::U8: w.write_u8(static_cast<u8>(v)); break;
        case Kind::U16: w.write_u16(static_cast<u16>(v)); break;
        case Kind::U64: w.write_u64(f.value); break;
        case Kind::VarU: w.write_var_u32(v); break;
        case Kind::VarI: w.write_var_i32(static_cast<i32>(v)); break;
        case Kind::F32: w.write_f32(std::bit_cast<f32>(v)); break;
        case Kind::String: w.write_string(f.text, 64); break;
        default: w.write_u32(v); break;
    }
}

// Reads one field; a field the reader has no data for must read as zero or as an empty string.
bool read_field(BitReader& r, const Field& f, bool cut) {
    const u64 want = cut ? 0 : f.value;
    switch (f.kind) {
        case Kind::Bits: return r.read_bits(f.bits) == want;
        case Kind::Bool: return r.read_bool() == (want != 0);
        case Kind::U8: return r.read_u8() == want;
        case Kind::U16: return r.read_u16() == want;
        case Kind::U64: return r.read_u64() == want;
        case Kind::VarU: return r.read_var_u32() == want;
        case Kind::VarI: return static_cast<u32>(r.read_var_i32()) == want;
        case Kind::F32: return std::bit_cast<u32>(r.read_f32()) == want;
        case Kind::String: {
            char out[65];
            const bool ok = r.read_string(out, sizeof(out), 64);
            return ok == !cut && (cut ? "" : f.text) == out;
        }
        default: return r.read_u32() == want;
    }
}

}  // namespace

TEST_CASE("bitstream property: mixed fields round-trip, truncate and overflow safely") {
    for (u64 seed = 1; seed <= 40; ++seed) {
        CAPTURE(seed);
        Rng rng(seed, 1001);
        std::vector<Field> fields(1 + rng.next_below(120));
        std::vector<u8> buffer(8192, 0);
        BitWriter w(buffer.data(), buffer.size());
        for (Field& f : fields) {
            f = random_field(rng);
            write_field(w, f);
            f.end_bit = w.bits_written();
        }
        REQUIRE_FALSE(w.overflowed());
        const usize total = w.bytes_written();

        // A buffer that is too small: sticky overflow, guard bytes untouched, the prefix identical to the full message.
        const usize small = rng.next_below(static_cast<u32>(total));
        std::vector<u8> guarded(small + 32, 0xA5);
        BitWriter s(guarded.data(), small);
        for (const Field& f : fields) write_field(s, f);
        CHECK(s.overflowed());
        for (usize g = small; g < guarded.size(); ++g) REQUIRE(guarded[g] == 0xA5);
        CHECK(std::memcmp(guarded.data(), buffer.data(), s.bits_written() / 8) == 0);

        // Every truncation: the fields before the cut read back exactly, the others as zeros with a sticky error.
        for (usize cut = 0; cut <= total; ++cut) {
            CAPTURE(cut);
            BitReader r(buffer.data(), cut);
            for (const Field& f : fields) {
                REQUIRE(read_field(r, f, f.end_bit > cut * 8));
                if (f.end_bit <= cut * 8) REQUIRE(r.bits_read() == f.end_bit);
            }
            CHECK(r.has_error() == (fields.back().end_bit > cut * 8));
        }
    }
}

TEST_CASE("bitstream property: the bytes are those of a writer that sets one bit at a time") {
    Rng rng(5, 1002);
    for (usize size = 1; size <= 24; ++size) {  // also the last bytes of a buffer, which are written in another way
        CAPTURE(size);
        for (int round = 0; round < 50; ++round) {
            std::vector<u8> expected(size, 0), buffer(size + 8, 0xA5);
            BitWriter w(buffer.data(), size);
            usize at = 0;
            while (at < size * 8) {
                const u32 bits = 1 + rng.next_below(static_cast<u32>(std::min<usize>(32, size * 8 - at)));
                const u32 value = rng.next_u32();
                w.write_bits(value, bits);
                for (u32 k = 0; k < bits; ++k, ++at) {
                    expected[at / 8] |= static_cast<u8>(((value >> k) & 1u) << (at % 8));
                }
                REQUIRE(w.bits_written() == at);
                REQUIRE(std::memcmp(buffer.data(), expected.data(), w.bytes_written()) == 0);
            }
            CHECK_FALSE(w.overflowed());
            w.write_bool(true);
            CHECK(w.overflowed());
            for (usize k = size; k < buffer.size(); ++k) REQUIRE(buffer[k] == 0xA5);
        }
    }
}

TEST_CASE("bit layout is LSB-first") {
    u8 buffer[2] = {0xFF, 0xFF};
    BitWriter w(buffer, 2);
    w.write_bits(1, 1);
    w.write_bits(0, 2);
    w.write_bits(0x1F, 5);
    w.write_bits(0x3, 2);
    CHECK(buffer[0] == 0xF9);  // 1, 00, 11111 -> 0b11111001
    CHECK(buffer[1] == 0x03);  // fresh byte cleared before writing
    CHECK(w.bytes_written() == 2);
}

TEST_CASE("bit counts outside 1..32 and null buffers are errors") {
    grim_test::AssertCapture asserts;
    grim_test::LogCapture log;
    u8 buffer[8] = {0xFF, 0xFF};
    for (const u32 bits : {0u, 33u}) {
        BitWriter w(buffer, sizeof(buffer));
        w.write_bits(1, bits);
        CHECK(w.overflowed());
        BitReader r(buffer, sizeof(buffer));
        CHECK(r.read_bits(bits) == 0u);
        CHECK(r.has_error());
    }
    CHECK(asserts.failures() == 2);
    BitWriter null_writer(nullptr, 100);
    null_writer.write_u8(1);
    CHECK(null_writer.overflowed());
    BitReader null_reader(nullptr, 10);
    CHECK(null_reader.read_u8() == 0);
    CHECK(null_reader.has_error());
}

TEST_CASE("BitReader rejects hostile varints and strings") {
    const u8 long_varint[6] = {0x80, 0x80, 0x80, 0x80, 0x80, 0x01};  // longer than any u32
    const u8 overflow_varint[5] = {0xFF, 0xFF, 0xFF, 0xFF, 0x1F};    // bits above 2^32
    BitReader r1(long_varint, sizeof(long_varint));
    CHECK(r1.read_var_u32() == 0u);
    CHECK(r1.has_error());
    BitReader r2(overflow_varint, sizeof(overflow_varint));
    CHECK(r2.read_var_u32() == 0u);
    CHECK(r2.has_error());

    u8 buffer[64];
    BitWriter w(buffer, sizeof(buffer));
    CHECK(w.write_string("abcdefghij", 64));
    char out[64];
    BitReader too_long(buffer, w.bytes_written());
    CHECK_FALSE(too_long.read_string(out, sizeof(out), 5));  // beyond max_length
    CHECK(too_long.has_error());
    CHECK(out[0] == '\0');
    BitReader no_room(buffer, w.bytes_written());
    CHECK_FALSE(no_room.read_string(out, 4, 64));  // beyond the output capacity
    CHECK(no_room.has_error());

    out[0] = out[1] = 'x';
    BitReader short_input(buffer, 1);
    CHECK_FALSE(short_input.read_bytes(out, 2));
    CHECK(short_input.has_error());
    CHECK((out[0] | out[1]) == 0);  // nothing uninitialised reaches the caller

    BitWriter tw(buffer, sizeof(buffer));
    CHECK_FALSE(tw.write_string("abcdef", 3));  // the writer truncates
    BitReader truncated(buffer, tw.bytes_written());
    CHECK(truncated.read_string(out, sizeof(out), 3));
    CHECK(std::string(out) == "abc");
}

TEST_CASE("ByteReader and ByteWriter check bounds") {
    struct Header {
        u32 magic;
        u16 version;
        u16 count;
    };
    u8 file[20] = {};
    ByteWriter w(file, sizeof(file));
    CHECK(w.write(Header{0x50534247u, 1, 3}));
    const u32 items[3] = {10, 20, 30};
    CHECK(w.write_bytes(items, sizeof(items)));
    CHECK(w.size() == sizeof(file));
    CHECK_FALSE(w.write<u8>(1));
    CHECK(w.overflowed());

    ByteReader r(file, w.size());
    CHECK(r.read<Header>().magic == 0x50534247u);
    Array<u32> out;
    CHECK(r.read_array(out, 3, 16));
    CHECK(out[2] == 30u);
    CHECK(r.at_end());
    CHECK_FALSE(r.has_error());
    CHECK(r.read<u32>() == 0u);  // past the end: zero, sticky error
    CHECK(r.has_error());

    // A count above the caller's limit, and one whose byte size overflows.
    for (const u64 count : {u64{3}, u64{0x7FFFFFFFFFFFFFFF}}) {
        ByteReader bad(file, w.size());
        CHECK(bad.skip(sizeof(Header)));
        CHECK_FALSE(bad.read_array(out, count, count == 3 ? 2 : count));
        CHECK(bad.has_error());
        CHECK(out.empty());
    }
}
