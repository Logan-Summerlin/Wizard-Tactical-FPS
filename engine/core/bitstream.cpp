// Bit and byte streams (see bitstream.h). Every path is bounds-checked:
// these functions parse untrusted network and file data.
#include "engine/core/bitstream.h"

#include <cstring>

#include "engine/core/math_scalar.h"

namespace grim {

// ---------------------------------------------------------------------------
// BitWriter
// ---------------------------------------------------------------------------

void BitWriter::reset(void* buffer, usize capacity_bytes) {
    data_ = static_cast<u8*>(buffer);
    capacity_bits_ = buffer ? capacity_bytes * 8 : 0;
    bit_pos_ = 0;
    overflowed_ = false;
}

void BitWriter::write_bits(u32 value, u32 bits) {
    GRIM_ASSERTF(bits >= 1 && bits <= 32, "write_bits: bit count %u out of range", bits);
    if (bits == 0 || bits > 32) {
        overflowed_ = true;  // programming error: poison the message
        return;
    }
    if (overflowed_) return;
    if (bits > capacity_bits_ - bit_pos_) {
        overflowed_ = true;
        return;
    }
    if (bits < 32) value &= (1u << bits) - 1u;
    u32 remaining = bits;
    while (remaining > 0) {
        const usize byte = bit_pos_ >> 3;
        const u32 offset = static_cast<u32>(bit_pos_ & 7);
        const u32 n = (8 - offset) < remaining ? (8 - offset) : remaining;
        if (offset == 0) data_[byte] = 0;  // first bits of a fresh byte
        data_[byte] = static_cast<u8>(data_[byte] | ((value & ((1u << n) - 1u)) << offset));
        value = n < 32 ? value >> n : 0;
        remaining -= n;
        bit_pos_ += n;
    }
}

void BitWriter::write_var_u32(u32 value) {
    do {
        u32 group = value & 0x7Fu;
        value >>= 7;
        if (value) group |= 0x80u;
        write_bits(group, 8);
    } while (value);
}

void BitWriter::write_quantized(f32 value, f32 min, f32 max, u32 bits) {
    write_bits(quantize_range(value, min, max, bits), bits);
}

void BitWriter::write_angle16(f32 degrees) { write_bits(angle_to_u16(degrees), 16); }

void BitWriter::write_bytes(const void* data, usize size) {
    if (overflowed_ || size == 0) return;
    if (size > (capacity_bits_ - bit_pos_) / 8) {
        overflowed_ = true;
        return;
    }
    const u8* src = static_cast<const u8*>(data);
    if ((bit_pos_ & 7) == 0) {
        std::memcpy(data_ + (bit_pos_ >> 3), src, size);
        bit_pos_ += size * 8;
        return;
    }
    for (usize i = 0; i < size; ++i) write_bits(src[i], 8);
}

bool BitWriter::write_string(std::string_view text, u32 max_length) {
    const bool fits = text.size() <= max_length;
    const u32 length = fits ? static_cast<u32>(text.size()) : max_length;
    write_var_u32(length);
    write_bytes(text.data(), length);
    return fits;
}

void BitWriter::align_to_byte() {
    const u32 pad = static_cast<u32>((8 - (bit_pos_ & 7)) & 7);
    if (pad) write_bits(0, pad);
}

// ---------------------------------------------------------------------------
// BitReader
// ---------------------------------------------------------------------------

void BitReader::reset(const void* data, usize size_bytes) {
    data_ = static_cast<const u8*>(data);
    size_bits_ = data ? size_bytes * 8 : 0;
    bit_pos_ = 0;
    error_ = false;
}

void BitReader::set_bit_limit(usize bit_count) {
    if (bit_count < size_bits_) size_bits_ = bit_count;
    if (bit_pos_ > size_bits_) bit_pos_ = size_bits_;
}

u32 BitReader::read_bits(u32 bits) {
    if (bits == 0 || bits > 32) {
        error_ = true;
        return 0;
    }
    if (error_) return 0;
    if (bits > size_bits_ - bit_pos_) {
        error_ = true;
        bit_pos_ = size_bits_;
        return 0;
    }
    u32 result = 0;
    u32 shift = 0;
    u32 remaining = bits;
    while (remaining > 0) {
        const usize byte = bit_pos_ >> 3;
        const u32 offset = static_cast<u32>(bit_pos_ & 7);
        const u32 n = (8 - offset) < remaining ? (8 - offset) : remaining;
        const u32 chunk = (static_cast<u32>(data_[byte]) >> offset) & ((1u << n) - 1u);
        result |= chunk << shift;
        shift += n;
        remaining -= n;
        bit_pos_ += n;
    }
    return result;
}

i32 BitReader::read_signed(u32 bits) {
    const u32 v = read_bits(bits);
    if (bits >= 32 || bits == 0) return static_cast<i32>(v);
    const u32 shift = 32 - bits;
    return static_cast<i32>(v << shift) >> shift;  // sign-extend (arithmetic shift, C++20)
}

u32 BitReader::read_var_u32() {
    u32 result = 0;
    for (u32 i = 0; i < 5; ++i) {
        const u32 group = read_bits(8);
        if (error_) return 0;
        if (i == 4 && (group & 0xF0u) != 0) {  // more than 32 significant bits
            error_ = true;
            return 0;
        }
        result |= (group & 0x7Fu) << (7 * i);
        if ((group & 0x80u) == 0) return result;
    }
    error_ = true;
    return 0;
}

f32 BitReader::read_quantized(f32 min, f32 max, u32 bits) { return dequantize_range(read_bits(bits), min, max, bits); }

f32 BitReader::read_angle16() { return u16_to_angle(static_cast<u16>(read_bits(16))); }

bool BitReader::read_bytes(void* out, usize size) {
    u8* dst = static_cast<u8*>(out);
    if (size == 0) return !error_;
    if (error_ || size > (size_bits_ - bit_pos_) / 8) {
        error_ = true;
        bit_pos_ = size_bits_;
        if (dst) std::memset(dst, 0, size);
        return false;
    }
    if ((bit_pos_ & 7) == 0) {
        std::memcpy(dst, data_ + (bit_pos_ >> 3), size);
        bit_pos_ += size * 8;
        return true;
    }
    for (usize i = 0; i < size; ++i) dst[i] = static_cast<u8>(read_bits(8));
    return !error_;
}

bool BitReader::read_string(char* out, usize cap, u32 max_length) {
    if (out && cap > 0) out[0] = '\0';
    const u32 length = read_var_u32();
    if (error_ || !out || length > max_length || length >= cap || length > (size_bits_ - bit_pos_) / 8) {
        error_ = true;
        return false;
    }
    if (!read_bytes(out, length)) {
        out[0] = '\0';
        return false;
    }
    out[length] = '\0';
    return true;
}

void BitReader::align_to_byte() {
    const usize aligned = (bit_pos_ + 7) & ~static_cast<usize>(7);
    bit_pos_ = aligned < size_bits_ ? aligned : size_bits_;
}

// ---------------------------------------------------------------------------
// ByteReader
// ---------------------------------------------------------------------------

bool ByteReader::read_bytes(void* out, usize size) {
    if (size == 0) return !error_;
    if (error_ || size > size_ - pos_) {
        error_ = true;
        if (out) std::memset(out, 0, size);
        return false;
    }
    std::memcpy(out, data_ + pos_, size);
    pos_ += size;
    return true;
}

bool ByteReader::skip(usize size) {
    if (error_ || size > size_ - pos_) {
        error_ = true;
        pos_ = size_;
        return false;
    }
    pos_ += size;
    return true;
}

bool ByteReader::seek(usize offset) {
    if (offset > size_) {
        error_ = true;
        return false;
    }
    pos_ = offset;
    return !error_;
}

bool ByteReader::check_array(u64 count, u64 max_count, usize item_size) {
    if (error_) return false;
    if (count > max_count || (item_size != 0 && count > static_cast<u64>(size_ - pos_) / item_size)) {
        error_ = true;
        return false;
    }
    return true;
}

std::string_view ByteReader::read_cstring() {
    if (error_) return {};
    // No data left (also a reader over nullptr): memchr must not see a null pointer.
    const void* end = pos_ < size_ ? std::memchr(data_ + pos_, 0, size_ - pos_) : nullptr;
    if (!end) {
        error_ = true;
        pos_ = size_;
        return {};
    }
    const usize length = static_cast<usize>(static_cast<const u8*>(end) - (data_ + pos_));
    std::string_view text(reinterpret_cast<const char*>(data_ + pos_), length);
    pos_ += length + 1;
    return text;
}

// ---------------------------------------------------------------------------
// ByteWriter
// ---------------------------------------------------------------------------

bool ByteWriter::write_bytes(const void* data, usize size) {
    if (overflowed_) return false;
    if (size > capacity_ - pos_) {
        overflowed_ = true;
        return false;
    }
    if (size) std::memcpy(data_ + pos_, data, size);
    pos_ += size;
    if (pos_ > size_) size_ = pos_;
    return true;
}

bool ByteWriter::write_zeros(usize size) {
    if (overflowed_) return false;
    if (size > capacity_ - pos_) {
        overflowed_ = true;
        return false;
    }
    if (size) std::memset(data_ + pos_, 0, size);
    pos_ += size;
    if (pos_ > size_) size_ = pos_;
    return true;
}

bool ByteWriter::align(usize alignment) {
    if (alignment <= 1) return !overflowed_;
    const usize aligned = (pos_ + alignment - 1) & ~(alignment - 1);
    return write_zeros(aligned - pos_);
}

bool ByteWriter::seek(usize offset) {
    if (overflowed_) return false;
    if (offset > capacity_) {
        overflowed_ = true;
        return false;
    }
    if (offset > size_) {
        std::memset(data_ + size_, 0, offset - size_);  // no uninitialised gaps
        size_ = offset;
    }
    pos_ = offset;
    return true;
}

// ---------------------------------------------------------------------------
// ArrayByteWriter
// ---------------------------------------------------------------------------

void ArrayByteWriter::write_bytes(const void* data, usize size) {
    if (size == 0) return;
    out_.append(Span<const u8>(static_cast<const u8*>(data), size));
}

void ArrayByteWriter::write_zeros(usize size) { out_.resize(out_.size() + size, 0); }

void ArrayByteWriter::align(usize alignment) {
    if (alignment <= 1) return;
    const usize size = out_.size();
    const usize aligned = (size + alignment - 1) & ~(alignment - 1);
    write_zeros(aligned - size);
}

bool ArrayByteWriter::patch_bytes(usize offset, const void* data, usize size) {
    if (offset > out_.size() || size > out_.size() - offset) return false;
    if (size) std::memcpy(out_.data() + offset, data, size);
    return true;
}

}  // namespace grim
