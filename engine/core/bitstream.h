// Bit- and byte-level serialisation over caller-owned buffers. SECURITY: readers parse untrusted network packets and
// files. Writers never write past their buffer, but a BitWriter may clear bytes in it behind what it wrote; overflow
// sets a sticky flag and further writes are ignored. Callers check has_error()/overflowed() once at the end of a message
// instead of after every field.
#pragma once

#include <bit>
#include <cstring>
#include <span>
#include <string_view>
#include <type_traits>

#include "engine/core/array.h"
#include "engine/core/types.h"

namespace grim {

static_assert(std::endian::native == std::endian::little, "Grimoire targets little-endian hosts only");

// ---- BitWriter / BitReader ----

class BitWriter {
public:
    BitWriter() = default;
    BitWriter(void* buffer, usize capacity_bytes) { reset(buffer, capacity_bytes); }

    void reset(void* buffer, usize capacity_bytes);

    void write_bits(u32 value, u32 bits);
    void write_bool(bool value) { write_bits(value ? 1u : 0u, 1); }
    void write_u8(u8 value) { write_bits(value, 8); }
    void write_u16(u16 value) { write_bits(value, 16); }
    void write_u32(u32 value) { write_bits(value, 32); }
    void write_u64(u64 value) {
        write_bits(static_cast<u32>(value), 32);
        write_bits(static_cast<u32>(value >> 32), 32);
    }
    void write_var_u32(u32 value);
    void write_var_i32(i32 value) { write_var_u32((static_cast<u32>(value) << 1) ^ static_cast<u32>(value >> 31)); }
    void write_f32(f32 value) { write_bits(std::bit_cast<u32>(value), 32); }
    void write_bytes(const void* data, usize size);
    // Returns false when the string was truncated to max_length.
    bool write_string(std::string_view text, u32 max_length);

    usize bits_written() const { return bit_pos_; }
    usize bytes_written() const { return (bit_pos_ + 7) / 8; }
    bool overflowed() const { return overflowed_; }
    const u8* data() const { return data_; }

private:
    u8* data_ = nullptr;
    usize capacity_bits_ = 0;
    usize bit_pos_ = 0;
    bool overflowed_ = false;
};

class BitReader {
public:
    BitReader() = default;
    BitReader(const void* data, usize size_bytes) { reset(data, size_bytes); }

    void reset(const void* data, usize size_bytes);

    u32 read_bits(u32 bits);
    bool read_bool() { return read_bits(1) != 0; }
    u8 read_u8() { return static_cast<u8>(read_bits(8)); }
    u16 read_u16() { return static_cast<u16>(read_bits(16)); }
    u32 read_u32() { return read_bits(32); }
    u64 read_u64() {
        const u64 lo = read_bits(32);
        const u64 hi = read_bits(32);
        // A message cut between the halves yields 0, not the low half alone.
        return error_ ? 0u : (lo | (hi << 32));
    }
    u32 read_var_u32();
    i32 read_var_i32() {
        const u32 z = read_var_u32();
        return static_cast<i32>((z >> 1) ^ (0u - (z & 1u)));
    }
    f32 read_f32() { return std::bit_cast<f32>(read_bits(32)); }
    // Zero-fills `out` on error.
    bool read_bytes(void* out, usize size);
    // Reads a string written with write_string into out (NUL-terminated). Errors (length > max_length, length >= cap,
    // truncated input) set the error flag and leave out empty.
    bool read_string(char* out, usize cap, u32 max_length);

    usize bits_read() const { return bit_pos_; }
    usize bits_remaining() const { return size_bits_ - bit_pos_; }
    bool at_end() const { return bit_pos_ >= size_bits_; }
    bool has_error() const { return error_; }
    // Marks the stream corrupt (for higher-level validation failures).
    void set_error() { error_ = true; }

private:
    const u8* data_ = nullptr;
    usize size_bits_ = 0;
    usize bit_pos_ = 0;
    bool error_ = false;
};

// ---- ByteWriter / ByteReader: little-endian structured files ----

class ByteReader {
public:
    ByteReader() = default;
    ByteReader(const void* data, usize size) : data_(static_cast<const u8*>(data)), size_(data ? size : 0) {}

    template <typename T>
    bool read(T* out) {
        static_assert(std::is_trivially_copyable_v<T>, "ByteReader::read requires trivially copyable T");
        return read_bytes(out, sizeof(T));
    }
    // Returns T{} (zero) and sets the error flag when out of data.
    template <typename T>
    T read() {
        T value{};
        read(&value);
        return value;
    }

    bool read_bytes(void* out, usize size);
    bool skip(usize size);
    // Absolute position; seeking beyond the end sets the error flag.
    bool seek(usize offset);
    usize tell() const { return pos_; }
    usize size() const { return size_; }
    usize remaining() const { return size_ - pos_; }
    bool at_end() const { return pos_ >= size_; }
    bool has_error() const { return error_; }
    void set_error() { error_ = true; }
    const u8* data() const { return data_; }
    const u8* current() const { return data_ + pos_; }

    // Reads `count` items into `out` after validating count <= max_count and that count * sizeof(T) bytes remain
    // (overflow-safe). On failure `out` is cleared and the error flag set.
    template <typename T>
    bool read_array(Array<T>& out, u64 count, u64 max_count) {
        static_assert(std::is_trivially_copyable_v<T>, "read_array requires trivially copyable T");
        out.clear();
        if (!check_array(count, max_count, sizeof(T))) return false;
        out.resize(static_cast<usize>(count));
        return read_bytes(out.data(), static_cast<usize>(count) * sizeof(T));
    }

private:
    bool check_array(u64 count, u64 max_count, usize item_size);

    const u8* data_ = nullptr;
    usize size_ = 0;
    usize pos_ = 0;
    bool error_ = false;
};

class ByteWriter {
public:
    ByteWriter() = default;
    ByteWriter(void* buffer, usize capacity) : data_(static_cast<u8*>(buffer)), capacity_(buffer ? capacity : 0) {}

    template <typename T>
    bool write(const T& value) {
        static_assert(std::is_trivially_copyable_v<T>, "ByteWriter::write requires trivially copyable T");
        return write_bytes(&value, sizeof(T));
    }
    bool write_bytes(const void* data, usize size);
    usize tell() const { return pos_; }
    usize size() const { return size_; }  // high-water mark of written bytes
    usize capacity() const { return capacity_; }
    bool overflowed() const { return overflowed_; }
    u8* data() { return data_; }

private:
    u8* data_ = nullptr;
    usize capacity_ = 0;
    usize pos_ = 0;
    usize size_ = 0;
    bool overflowed_ = false;
};

}  // namespace grim
