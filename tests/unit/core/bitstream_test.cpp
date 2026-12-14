// Tests for engine/core/bitstream.h: round trips and hostile-input edge cases.
#include <doctest.h>

#include <cmath>
#include <cstring>
#include <vector>

#include "core_test_util.h"
#include "engine/core/bitstream.h"
#include "engine/core/rng.h"

using namespace grim;

TEST_CASE("BitWriter/BitReader round trip of every field type") {
    u8 buffer[256] = {};
    BitWriter w(buffer, sizeof(buffer));
    w.write_bool(true);
    w.write_bits(5, 3);
    w.write_u8(0xAB);
    w.write_u16(0xBEEF);
    w.write_u32(0xDEADBEEFu);
    w.write_u64(0x0123456789ABCDEFull);
    w.write_i32(-123456);
    w.write_signed(-5, 4);
    w.write_signed(7, 4);
    w.write_var_u32(0);
    w.write_var_u32(127);
    w.write_var_u32(128);
    w.write_var_u32(0xFFFFFFFFu);
    w.write_var_i32(-1);
    w.write_var_i32(-2147483647 - 1);
    w.write_f32(3.14159f);
    w.write_f32(-0.0f);
    w.write_quantized(0.25f, -1.0f, 1.0f, 12);
    w.write_angle16(90.0f);
    CHECK(w.write_string("hello", 32));
    w.write_bytes("\x01\x02\x03", 3);
    w.align_to_byte();
    w.write_bytes("xyz", 3);  // aligned fast path
    CHECK_FALSE(w.overflowed());

    BitReader r(buffer, w.bytes_written());
    CHECK(r.read_bool());
    CHECK(r.read_bits(3) == 5u);
    CHECK(r.read_u8() == 0xAB);
    CHECK(r.read_u16() == 0xBEEF);
    CHECK(r.read_u32() == 0xDEADBEEFu);
    CHECK(r.read_u64() == 0x0123456789ABCDEFull);
    CHECK(r.read_i32() == -123456);
    CHECK(r.read_signed(4) == -5);
    CHECK(r.read_signed(4) == 7);
    CHECK(r.read_var_u32() == 0u);
    CHECK(r.read_var_u32() == 127u);
    CHECK(r.read_var_u32() == 128u);
    CHECK(r.read_var_u32() == 0xFFFFFFFFu);
    CHECK(r.read_var_i32() == -1);
    CHECK(r.read_var_i32() == -2147483647 - 1);
    CHECK(r.read_f32() == 3.14159f);
    const f32 neg_zero = r.read_f32();
    CHECK(neg_zero == 0.0f);
    CHECK(std::signbit(neg_zero));
    CHECK(r.read_quantized(-1.0f, 1.0f, 12) == doctest::Approx(0.25f).epsilon(1e-3));
    CHECK(r.read_angle16() == doctest::Approx(90.0f));
    char text[32];
    CHECK(r.read_string(text, sizeof(text), 32));
    CHECK(std::strcmp(text, "hello") == 0);
    u8 bytes[3];
    CHECK(r.read_bytes(bytes, 3));
    CHECK(bytes[2] == 3);
    r.align_to_byte();
    CHECK(r.read_bytes(bytes, 3));
    CHECK(std::memcmp(bytes, "xyz", 3) == 0);
    CHECK_FALSE(r.has_error());
    CHECK(r.at_end());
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
    CHECK(w.bits_written() == 10);
    CHECK(w.bytes_written() == 2);
}

TEST_CASE("BitWriter overflow is sticky and never writes past the buffer") {
    u8 buffer[5] = {0, 0, 0, 0, 0xEE};
    BitWriter w(buffer, 4);
    w.write_u32(0x11223344u);
    CHECK_FALSE(w.overflowed());
    w.write_bool(true);
    CHECK(w.overflowed());
    w.write_bits(0, 1);
    w.write_bytes("abc", 3);
    CHECK(w.bits_written() == 32);
    CHECK(buffer[4] == 0xEE);

    u8 small[2];
    BitWriter s(small, 2);
    s.write_bits(1, 3);
    s.write_bytes("ab", 2);  // needs 16 bits, only 13 left
    CHECK(s.overflowed());

    BitWriter null_writer(nullptr, 100);
    null_writer.write_u8(1);
    CHECK(null_writer.overflowed());
}

TEST_CASE("BitWriter rejects invalid bit counts") {
    grim_test::AssertCapture asserts;
    grim_test::LogCapture log;
    u8 buffer[8];
    BitWriter w(buffer, sizeof(buffer));
    w.write_bits(1, 0);
    CHECK(w.overflowed());
    CHECK(asserts.failures() == 1);
    BitWriter w2(buffer, sizeof(buffer));
    w2.write_bits(1, 33);
    CHECK(w2.overflowed());
}

TEST_CASE("BitReader underflow yields zeros and a sticky error") {
    const u8 data[2] = {0xFF, 0xFF};
    BitReader r(data, 2);
    CHECK(r.read_bits(12) == 0xFFFu);
    CHECK(r.read_bits(8) == 0u);  // only 4 bits left
    CHECK(r.has_error());
    CHECK(r.read_bits(1) == 0u);  // sticky even though nothing is consumed
    u8 out[4] = {9, 9, 9, 9};
    CHECK_FALSE(r.read_bytes(out, 4));
    CHECK(out[0] == 0);
    CHECK(out[3] == 0);

    BitReader zero(nullptr, 10);
    CHECK(zero.read_u8() == 0);
    CHECK(zero.has_error());

    BitReader bad(data, 2);
    CHECK(bad.read_bits(0) == 0u);
    CHECK(bad.has_error());
    BitReader bad33(data, 2);
    CHECK(bad33.read_bits(33) == 0u);
    CHECK(bad33.has_error());
}

TEST_CASE("BitReader validates hostile varints and strings") {
    // Six continuation groups: longer than any valid u32.
    const u8 long_varint[6] = {0x80, 0x80, 0x80, 0x80, 0x80, 0x01};
    BitReader r1(long_varint, sizeof(long_varint));
    CHECK(r1.read_var_u32() == 0u);
    CHECK(r1.has_error());

    // Fifth group carrying bits above 2^32.
    const u8 overflow_varint[5] = {0xFF, 0xFF, 0xFF, 0xFF, 0x1F};
    BitReader r2(overflow_varint, sizeof(overflow_varint));
    CHECK(r2.read_var_u32() == 0u);
    CHECK(r2.has_error());

    // String length beyond max_length.
    u8 buffer[64];
    BitWriter w(buffer, sizeof(buffer));
    w.write_string("abcdefghij", 64);
    char out[64];
    BitReader r3(buffer, w.bytes_written());
    CHECK_FALSE(r3.read_string(out, sizeof(out), 5));
    CHECK(r3.has_error());
    CHECK(out[0] == '\0');

    // String length beyond the output capacity.
    BitReader r4(buffer, w.bytes_written());
    CHECK_FALSE(r4.read_string(out, 4, 64));
    CHECK(r4.has_error());

    // String length claims more bytes than the packet holds.
    u8 lying[4];
    BitWriter lw(lying, sizeof(lying));
    lw.write_var_u32(100);
    lw.write_bytes("ab", 2);
    BitReader r5(lying, lw.bytes_written());
    CHECK_FALSE(r5.read_string(out, sizeof(out), 1000));
    CHECK(r5.has_error());

    // Truncation on the writer side.
    BitWriter tw(buffer, sizeof(buffer));
    CHECK_FALSE(tw.write_string("abcdef", 3));
    BitReader r6(buffer, tw.bytes_written());
    CHECK(r6.read_string(out, sizeof(out), 3));
    CHECK(std::strcmp(out, "abc") == 0);
}

TEST_CASE("BitReader bit limit") {
    const u8 data[2] = {0xFF, 0x01};
    BitReader r(data, 2);
    r.set_bit_limit(9);
    CHECK(r.read_bits(9) == 0x1FFu);
    CHECK(r.at_end());
    r.read_bool();
    CHECK(r.has_error());
}

TEST_CASE("bitstream random round trips with a fixed seed") {
    for (u64 seed = 1; seed <= 20; ++seed) {
        Rng rng(seed);
        struct Field {
            u32 bits;
            u32 value;
        };
        std::vector<Field> fields;
        std::vector<u8> buffer(4096);
        BitWriter w(buffer.data(), buffer.size());
        for (int i = 0; i < 500; ++i) {
            const u32 bits = static_cast<u32>(rng.range_i32(1, 32));
            u32 value = rng.next_u32();
            if (bits < 32) value &= (1u << bits) - 1u;
            fields.push_back({bits, value});
            w.write_bits(value, bits);
        }
        REQUIRE_FALSE(w.overflowed());
        BitReader r(buffer.data(), w.bytes_written());
        for (const Field& f : fields) REQUIRE(r.read_bits(f.bits) == f.value);
        CHECK_FALSE(r.has_error());
        // Every truncation of the buffer fails cleanly, never crashes.
        for (usize cut = 0; cut < w.bytes_written(); cut += 37) {
            BitReader t(buffer.data(), cut);
            for (const Field& f : fields) t.read_bits(f.bits);
            CHECK(t.has_error());
        }
    }
    // Random garbage parses without UB.
    Rng rng(77);
    std::vector<u8> junk(512);
    for (u8& b : junk) b = static_cast<u8>(rng.next_u32());
    BitReader r(junk.data(), junk.size());
    char text[16];
    for (int i = 0; i < 200 && !r.has_error(); ++i) {
        r.read_var_u32();
        r.read_string(text, sizeof(text), 15);
        r.read_quantized(0, 1, 7);
    }
    CHECK(true);
}

TEST_CASE("ByteReader bounds checks and array helpers") {
    struct Header {
        u32 magic;
        u16 version;
        u16 count;
    };
    u8 file[64] = {};
    ByteWriter w(file, sizeof(file));
    CHECK(w.write(Header{0x50534247u, 1, 3}));
    const u32 items[3] = {10, 20, 30};
    CHECK(w.write_bytes(items, sizeof(items)));
    CHECK(w.write_bytes("name\0", 5));
    CHECK(w.align(16));
    CHECK(w.tell() == 32);
    CHECK_FALSE(w.overflowed());

    ByteReader r(file, w.size());
    const Header h = r.read<Header>();
    CHECK(h.magic == 0x50534247u);
    CHECK(h.count == 3);
    Array<u32> out;
    CHECK(r.read_array(out, h.count, 16));
    CHECK(out.size() == 3);
    CHECK(out[2] == 30u);
    CHECK(r.read_cstring() == "name");
    CHECK(r.skip(r.remaining()));
    CHECK(r.at_end());
    CHECK_FALSE(r.has_error());

    // Count larger than allowed.
    ByteReader r2(file, w.size());
    r2.skip(sizeof(Header));
    CHECK_FALSE(r2.read_array(out, 3, 2));
    CHECK(r2.has_error());
    CHECK(out.empty());

    // Count implying more bytes than remain (and overflow-sized counts).
    ByteReader r3(file, w.size());
    CHECK_FALSE(r3.read_array(out, 0xFFFFFFFFFFFFull, 0xFFFFFFFFFFFFFFFFull));
    CHECK(r3.has_error());

    // Read past the end: zero result, sticky error.
    ByteReader r4(file, 6);
    CHECK(r4.read<u32>() == 0x50534247u);
    CHECK(r4.read<u32>() == 0u);
    CHECK(r4.has_error());
    CHECK(r4.read<u8>() == 0u);

    // Missing NUL terminator.
    const char unterminated[3] = {'a', 'b', 'c'};
    ByteReader r5(unterminated, 3);
    CHECK(r5.read_cstring().empty());
    CHECK(r5.has_error());

    // seek and zero-copy views.
    alignas(16) u8 aligned[32] = {};
    std::memcpy(aligned + 16, items, sizeof(items));
    ByteReader r6(aligned, sizeof(aligned));
    CHECK(r6.seek(16));
    auto view = r6.view_array<u32>(3, 3);
    REQUIRE(view.size() == 3);
    CHECK(view[1] == 20u);
    CHECK_FALSE(r6.seek(33));
    CHECK(r6.has_error());
    ByteReader r7(aligned + 1, 16);
    CHECK(r7.view_array<u32>(1, 1).empty());  // misaligned
    CHECK(r7.has_error());

    u32 fixed[2];
    ByteReader r8(items, sizeof(items));
    CHECK_FALSE(r8.read_array(fixed, 3, 2));  // exceeds caller capacity
}

TEST_CASE("ByteWriter overflow and seek") {
    u8 buffer[8];
    ByteWriter w(buffer, sizeof(buffer));
    CHECK(w.write<u32>(1));
    CHECK(w.seek(6));
    CHECK(buffer[4] == 0);  // gap zero-filled
    CHECK(w.write<u16>(0xFFFF));
    CHECK(w.size() == 8);
    CHECK_FALSE(w.write<u8>(1));
    CHECK(w.overflowed());
    CHECK_FALSE(w.write_zeros(0));  // sticky

    Array<u8> grow;
    ArrayByteWriter aw(grow);
    aw.write<u32>(0xAABBCCDD);
    aw.write_bytes("xy", 2);
    aw.align(8);
    CHECK(grow.size() == 8);
    CHECK(aw.patch<u16>(4, 0x1234));
    CHECK(grow[4] == 0x34);
    CHECK_FALSE(aw.patch<u32>(6, 0));
}
