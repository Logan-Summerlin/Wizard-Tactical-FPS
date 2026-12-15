// Fuzz target: bit and byte streams (engine/core/bitstream.h), the readers
// every network message and binary file goes through.
//
// Input layout: u16 n, then n bytes of stream data (what the readers parse),
// then an operation stream driving three phases:
//   1. BitReader: a sequence of reads of every kind (bits, signed, var ints,
//      floats, quantised, angles, bytes, strings, alignment, bit limits) over
//      the data. Invariants: the position never passes the end, the error
//      flag is sticky, failed reads yield zeros / empty strings.
//   2. ByteReader: typed reads, skip/seek, read_array (both forms),
//      view_array, read_cstring. An empty data region is read through
//      ByteReader(nullptr, 0) (a missing file).
//   3. Round trip: values decoded from the operation bytes are written with
//      BitWriter into a small buffer and read back with BitReader; every
//      value must come back exactly (quantised values within half a step),
//      and a writer that overflowed must report it.
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "engine/core/array.h"
#include "engine/core/bitstream.h"
#include "engine/core/math_scalar.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using namespace grim;

void check(bool ok) {
    if (!ok) std::abort();
}

void phase_bit_reader(const u8* data, usize size, grim_fuzz::Reader& ops) {
    BitReader r(size ? data : nullptr, size);
    const usize total_bits = size * 8;
    char str[64];
    u8 bytes[96];
    for (int i = 0; i < 256 && !ops.empty(); ++i) {
        const u8 op = ops.u8();
        const bool was_error = r.has_error();
        const usize before = r.bits_read();
        switch (op % 16u) {
            case 0: {
                const u32 bits = ops.u8() % 34u;  // includes the invalid 0 and 33
                const u32 v = r.read_bits(bits);
                if (bits >= 1 && bits < 32) check(v < (1u << bits));
                if (bits == 0 || bits > 32) check(v == 0 && r.has_error());
                break;
            }
            case 1: grim_fuzz::consume(r.read_bool()); break;
            case 2: grim_fuzz::consume(r.read_u8()); break;
            case 3: grim_fuzz::consume(r.read_u16()); break;
            case 4: grim_fuzz::consume(r.read_u64()); break;
            case 5: {
                const u32 bits = 1u + ops.u8() % 32u;
                const i32 v = r.read_signed(bits);
                if (bits < 32) check(v >= -(1ll << (bits - 1)) && v < (1ll << (bits - 1)));
                break;
            }
            case 6: grim_fuzz::consume(r.read_var_u32()); break;
            case 7: grim_fuzz::consume(r.read_var_i32()); break;
            case 8: grim_fuzz::consume(r.read_f32()); break;
            case 9: {
                const f32 lo = static_cast<f32>(static_cast<i16>(ops.u16()));
                const f32 hi = lo + 1.0f + static_cast<f32>(ops.u16());
                const u32 bits = 1u + ops.u8() % 31u;
                const f32 v = r.read_quantized(lo, hi, bits);
                check(v >= lo && v <= hi);
                break;
            }
            case 10: {
                const f32 a = r.read_angle16();
                check(a >= 0.0f && a < 360.0f);
                break;
            }
            case 11: {
                const usize n = ops.u8() % sizeof(bytes);
                std::memset(bytes, 0xAB, sizeof(bytes));
                if (!r.read_bytes(bytes, n)) {
                    for (usize k = 0; k < n; ++k) check(bytes[k] == 0);  // zero-filled on error
                }
                break;
            }
            case 12: {
                const usize cap = 1u + ops.u8() % sizeof(str);
                const u32 max_length = ops.u8();
                if (r.read_string(str, cap, max_length)) {
                    check(std::strlen(str) < cap && std::strlen(str) <= max_length);
                } else {
                    check(str[0] == '\0' && r.has_error());
                }
                break;
            }
            case 13: r.align_to_byte(); break;
            case 14: r.set_bit_limit(ops.u16()); break;
            default: grim_fuzz::consume(r.read_u32()); break;
        }
        check(r.bits_read() <= total_bits);
        check(r.bits_read() + r.bits_remaining() <= total_bits);
        if (was_error) check(r.has_error());                  // sticky
        if (op % 16u != 14u) check(r.bits_read() >= before);  // only set_bit_limit moves back
    }
    // Every read after an error yields zero.
    if (r.has_error()) {
        check(r.read_bits(7) == 0 && r.read_u64() == 0 && r.read_var_u32() == 0);
    }
}

void phase_byte_reader(const u8* data, usize size, grim_fuzz::Reader& ops) {
    ByteReader r(size ? data : nullptr, size);
    Array<u32> arr(MemTag::Temp);
    u16 fixed[64];
    for (int i = 0; i < 128 && !ops.empty(); ++i) {
        const u8 op = ops.u8();
        const bool was_error = r.has_error();
        switch (op % 10u) {
            case 0: grim_fuzz::consume(r.read<u8>()); break;
            case 1: grim_fuzz::consume(r.read<u32>()); break;
            case 2: grim_fuzz::consume(r.read<u64>()); break;
            case 3: grim_fuzz::consume(r.skip(ops.u16())); break;
            case 4: grim_fuzz::consume(r.seek(ops.u16())); break;
            case 5: {
                const u64 count = ops.u32();
                const u64 max_count = ops.u16();
                if (r.read_array(arr, count, max_count)) {
                    check(arr.size() == count && count <= max_count);
                } else {
                    check(arr.empty() && r.has_error());
                }
                break;
            }
            case 6: {
                const u64 count = ops.u32();
                grim_fuzz::consume(r.read_array(fixed, count, 64));
                break;
            }
            case 7: {
                const auto view = r.view_array<u32>(ops.u16(), ops.u16());
                for (u32 v : view) grim_fuzz::consume(v);
                break;
            }
            case 8: {
                const std::string_view s = r.read_cstring();
                if (!r.has_error()) check(s.find('\0') == std::string_view::npos);
                break;
            }
            default: {
                u8 buf[32];
                grim_fuzz::consume(r.read_bytes(buf, ops.u8() % sizeof(buf)));
                break;
            }
        }
        check(r.tell() <= r.size());
        check(r.remaining() == r.size() - r.tell());
        if (was_error) check(r.has_error());
    }
}

// Writes values decoded from the op stream, then reads them back.
void phase_round_trip(grim_fuzz::Reader& ops) {
    enum Kind : u8 { kBits, kSigned, kVarU, kVarI, kF32, kQuant, kAngle, kString, kAlign, kU64, kKinds };
    struct Item {
        Kind kind;
        u32 bits;
        u64 value;
        f32 f;
        f32 lo, hi;
        char text[32];
        u32 text_len;
        u32 max_len;
    };
    Item items[48];
    u32 count = 0;
    u8 buffer[160];
    BitWriter w(buffer, 1u + ops.u8() % sizeof(buffer));
    while (count < 48 && !ops.empty()) {
        Item& it = items[count++];
        std::memset(&it, 0, sizeof(it));
        it.kind = static_cast<Kind>(ops.u8() % kKinds);
        switch (it.kind) {
            case kBits:
                it.bits = 1u + ops.u8() % 32u;
                it.value = ops.u32();
                w.write_bits(static_cast<u32>(it.value), it.bits);
                break;
            case kSigned:
                it.bits = 1u + ops.u8() % 32u;
                it.value = static_cast<u64>(static_cast<i64>(static_cast<i32>(ops.u32())));
                w.write_signed(static_cast<i32>(it.value), it.bits);
                break;
            case kVarU:
                it.value = ops.u32();
                w.write_var_u32(static_cast<u32>(it.value));
                break;
            case kVarI:
                it.value = ops.u32();
                w.write_var_i32(static_cast<i32>(it.value));
                break;
            case kF32:
                it.f = ops.f32();
                w.write_f32(it.f);
                break;
            case kQuant:
                it.lo = ops.f32();
                it.hi = ops.f32();
                it.f = ops.f32();
                it.bits = 1u + ops.u8() % 31u;
                w.write_quantized(it.f, it.lo, it.hi, it.bits);
                break;
            case kAngle:
                it.f = static_cast<f32>(static_cast<i32>(ops.u32() % 7200u) - 3600) * 0.1f;
                w.write_angle16(it.f);
                break;
            case kString: {
                const std::string_view s = ops.chunk8().substr(0, 31);
                std::memcpy(it.text, s.data(), s.size());
                it.text_len = static_cast<u32>(s.size());
                it.max_len = ops.u8() % 40u;
                w.write_string(std::string_view(it.text, it.text_len), it.max_len);
                break;
            }
            case kAlign: w.align_to_byte(); break;
            default:
                it.value = ops.u64();
                w.write_u64(it.value);
                break;
        }
        if (w.overflowed()) {
            --count;  // this item (and everything after it) is lost
            break;
        }
    }
    check(w.bytes_written() <= sizeof(buffer));

    BitReader r(buffer, w.bytes_written());
    r.set_bit_limit(w.bits_written());
    char text[64];
    for (u32 i = 0; i < count; ++i) {
        const Item& it = items[i];
        switch (it.kind) {
            case kBits: {
                const u32 mask = it.bits == 32 ? 0xFFFFFFFFu : ((1u << it.bits) - 1u);
                check(r.read_bits(it.bits) == (static_cast<u32>(it.value) & mask));
                break;
            }
            case kSigned: {
                const i32 v = r.read_signed(it.bits);
                const u32 shift = 32u - it.bits;
                const i32 want = it.bits == 32 ? static_cast<i32>(it.value)
                                               : static_cast<i32>(static_cast<u32>(it.value) << shift) >> shift;
                check(v == want);
                break;
            }
            case kVarU: check(r.read_var_u32() == static_cast<u32>(it.value)); break;
            case kVarI: check(r.read_var_i32() == static_cast<i32>(it.value)); break;
            case kF32: {
                const f32 v = r.read_f32();
                check(std::bit_cast<u32>(v) == std::bit_cast<u32>(it.f));  // bit-exact, NaN payloads included
                break;
            }
            case kQuant: {
                const u32 q = quantize_range(it.f, it.lo, it.hi, it.bits);
                const f32 v = r.read_quantized(it.lo, it.hi, it.bits);
                const f32 want = dequantize_range(q, it.lo, it.hi, it.bits);
                check(v == want || (v != v && want != want));
                break;
            }
            case kAngle: {
                const f32 v = r.read_angle16();
                check(v == u16_to_angle(angle_to_u16(it.f)));
                break;
            }
            case kString: {
                const u32 len = it.text_len <= it.max_len ? it.text_len : it.max_len;
                check(r.read_string(text, sizeof(text), 255));
                check(std::memcmp(text, it.text, len) == 0 && text[len] == '\0');
                break;
            }
            case kAlign: r.align_to_byte(); break;
            default: check(r.read_u64() == it.value); break;
        }
        check(!r.has_error());
    }
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int* argc, char*** argv) {
    (void)argc;
    (void)argv;
    grim_fuzz::init_logging();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    grim_fuzz::Reader in(data, size);
    const usize n = in.u16();
    const std::string_view stream = in.bytes(n);
    const u8* bytes = reinterpret_cast<const u8*>(stream.data());
    // Ops come after the stream data; each phase consumes from the same op reader.
    phase_bit_reader(bytes, stream.size(), in);
    phase_byte_reader(bytes, stream.size(), in);
    phase_round_trip(in);
    return 0;
}
