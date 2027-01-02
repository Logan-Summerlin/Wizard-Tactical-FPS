// Bit and byte streams (see bitstream.h). Every path is bounds-checked:
// these functions parse untrusted network and file data.
#include "engine/core/bitstream.h"

#include <cstring>

#include "engine/core/math_scalar.h"

namespace grim {

// ---- BitWriter ----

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
    // The bits of the byte that is begun, with the new ones behind them. Eight bytes at a time; the last seven of the
    // buffer one by one.
    const usize byte = bit_pos_ >> 3;
    const u32 offset = static_cast<u32>(bit_pos_ & 7);
    u64 word = static_cast<u64>(value) << offset;
    if (offset) word |= data_[byte];
    if (byte + sizeof(word) <= capacity_bits_ >> 3) {
        std::memcpy(data_ + byte, &word, sizeof(word));
    } else {
        for (usize at = byte; at <= (bit_pos_ + bits - 1) >> 3; ++at, word >>= 8) data_[at] = static_cast<u8>(word);
    }
    bit_pos_ += bits;
}

void BitWriter::write_var_u32(u32 value) {
    do {
        u32 group = value & 0x7Fu;
        value >>= 7;
        if (value) group |= 0x80u;
        write_bits(group, 8);
    } while (value);
}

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

// ---- BitReader ----

void BitReader::reset(const void* data, usize size_bytes) {
    data_ = static_cast<const u8*>(data);
    size_bits_ = data ? size_bytes * 8 : 0;
    bit_pos_ = 0;
    error_ = false;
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

// ---- ByteReader ----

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

// ---- ByteWriter ----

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

}  // namespace grim
