// Fuzz target: bit and byte streams (engine/core/bitstream.h). Input: a length and the stream bytes, then operations for
// three phases (BitReader, ByteReader, BitWriter -> BitReader). Invariants: the position never passes the end, the error
// flag is sticky, failed reads yield zeros / empty strings, written values read back.
#include "engine/core/bitstream.h"

#include <bit>
#include <cstring>

#include "engine/core/array.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using namespace grim;
using namespace grim_fuzz;

void fuzz_bit_reader(std::string_view stream, Reader& ops) {
    BitReader r(stream.data(), stream.size());
    const usize total_bits = stream.size() * 8;
    for (int i = 0; i < 256 && !ops.empty(); ++i) {
        const u8 op = ops.u8() % 16u;
        const bool was_error = r.has_error();
        const usize before = r.bits_read();
        switch (op) {
            case 0: {
                const u32 bits = ops.u8() % 34u;  // includes the invalid 0 and 33
                const u32 v = r.read_bits(bits);
                if (bits >= 1 && bits < 32) check(v < (1u << bits));
                if (bits == 0 || bits > 32) check(v == 0 && r.has_error());
                break;
            }
            case 1: consume(r.read_bool()); break;
            case 2: consume(r.read_u8()); break;
            case 3: consume(r.read_u16()); break;
            case 4: consume(r.read_u64()); break;
            case 6: consume(r.read_var_u32()); break;
            case 7: consume(r.read_var_i32()); break;
            case 8: consume(r.read_f32()); break;
            case 11: {
                u8 bytes[96];
                const usize n = ops.u8() % sizeof(bytes);
                std::memset(bytes, 0xAB, sizeof(bytes));
                const bool ok = r.read_bytes(bytes, n);
                for (usize k = 0; k < n && !ok; ++k) check(bytes[k] == 0);  // zero-filled on error
                break;
            }
            case 12: {
                char str[64];
                const usize cap = 1u + ops.u8() % sizeof(str);
                const u32 max_length = ops.u8();
                const bool ok = r.read_string(str, cap, max_length);
                check(std::strlen(str) < cap && std::strlen(str) <= max_length);
                check(ok || (str[0] == '\0' && r.has_error()));
                break;
            }
            default: consume(r.read_u32()); break;
        }
        check(r.bits_read() + r.bits_remaining() <= total_bits);
        check(!was_error || r.has_error());
        check(r.bits_read() >= before);
    }
    if (r.has_error()) check(r.read_bits(7) == 0 && r.read_u64() == 0 && r.read_var_u32() == 0);
}

void fuzz_byte_reader(std::string_view stream, Reader& ops) {
    ByteReader r(stream.data(), stream.size());
    for (int i = 0; i < 128 && !ops.empty(); ++i) {
        const u8 op = ops.u8();
        const bool was_error = r.has_error();
        switch (op % 10u) {
            case 0: consume(r.read<u8>()); break;
            case 1: consume(r.read<u32>()); break;
            case 2: consume(r.read<u64>()); break;
            case 3: consume(r.skip(ops.u16())); break;
            case 4: consume(r.seek(ops.u16())); break;
            case 5: {
                Array<u32> arr(MemTag::Temp);
                const u64 count = ops.u32();
                const u64 max_count = ops.u16();
                const bool ok = r.read_array(arr, count, max_count);
                check(ok ? arr.size() == count && count <= max_count : arr.empty() && r.has_error());
                break;
            }
            default: {
                u8 buf[32];
                consume(r.read_bytes(buf, ops.u8() % sizeof(buf)));
                break;
            }
        }
        check(r.tell() <= r.size() && r.remaining() == r.size() - r.tell());
        check(!was_error || r.has_error());
    }
}

enum Kind : u8 { kBits, kVarU, kVarI, kF32, kString, kU64, kKinds };

struct Item {
    Kind kind;
    u32 bits;
    u64 value;
    f32 f;
    std::string_view text;
};

// Decodes one value from the op stream and writes it.
Item write_item(Reader& ops, BitWriter& w) {
    Item it{};
    it.kind = static_cast<Kind>(ops.u8() % kKinds);
    switch (it.kind) {
        case kBits:
            it.bits = 1u + ops.u8() % 32u;
            it.value = ops.u32();
            w.write_bits(static_cast<u32>(it.value), it.bits);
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
        case kString: {
            const std::string_view s = ops.chunk8().substr(0, 31);
            const u32 max_length = ops.u8() % 40u;
            w.write_string(s, max_length);
            it.text = s.substr(0, max_length);
            it.text = it.text.substr(0, it.text.find('\0'));
            break;
        }
        default:
            it.value = ops.u64();
            w.write_u64(it.value);
            break;
    }
    return it;
}

void check_item(const Item& it, BitReader& r) {
    switch (it.kind) {
        case kBits: check(r.read_bits(it.bits) == static_cast<u32>(it.value & ((1ull << it.bits) - 1u))); break;
        case kVarU: check(r.read_var_u32() == static_cast<u32>(it.value)); break;
        case kVarI: check(r.read_var_i32() == static_cast<i32>(it.value)); break;
        case kF32: check(std::bit_cast<u32>(r.read_f32()) == std::bit_cast<u32>(it.f)); break;  // NaN payloads too
        case kString: {
            char text[64];
            check(r.read_string(text, sizeof(text), 255) && std::string_view(text) == it.text);
            break;
        }
        default: check(r.read_u64() == it.value); break;
    }
    check(!r.has_error());
}

// Writes values decoded from the op stream until the buffer is full, then reads them back.
void round_trip(Reader& ops) {
    Item items[48];
    u32 count = 0;
    u8 buffer[160];
    BitWriter w(buffer, 1u + ops.u8() % sizeof(buffer));
    while (count < 48 && !ops.empty()) {
        items[count] = write_item(ops, w);
        if (w.overflowed()) break;  // this item is lost
        ++count;
    }
    check(w.bytes_written() <= sizeof(buffer));
    BitReader r(buffer, w.bytes_written());
    for (u32 i = 0; i < count; ++i) check_item(items[i], r);
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***) { return init_logging(); }

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    Reader in(data, size);
    const u16 length = in.u16();
    const std::string_view stream = in.bytes(length);
    fuzz_bit_reader(stream, in);
    fuzz_byte_reader(stream, in);
    round_trip(in);
    return 0;
}
