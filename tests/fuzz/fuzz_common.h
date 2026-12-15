// Shared helpers for the fuzz targets in tests/fuzz (see README.md).
//
// Every target is one translation unit tests/fuzz/<name>_fuzz.cpp defining
//
//   extern "C" int LLVMFuzzerInitialize(int* argc, char*** argv);   // once
//   extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size);
//
// Both are always defined (fuzz_main.cpp, the portable replay driver used by
// GCC/MSVC/non-fuzz builds, calls both; MSVC has no weak symbols). Targets
// must be deterministic, must not keep state from one input to the next
// (reset every global registry they touch), must not touch the real
// filesystem outside fuzz_temp_dir(), and must stay fast (< 10 ms for a
// typical input).
//
// Logging is silenced (the engine logs every rejected input); set
// GRIM_FUZZ_VERBOSE=1 to see it while debugging a crasher.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string_view>
#include <type_traits>

#include "engine/core/log.h"

// The libFuzzer entry points every target defines (declared here so the
// definitions have a prior declaration: -Wmissing-declarations).
extern "C" int LLVMFuzzerInitialize(int* argc, char*** argv);
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size);

namespace grim_fuzz {

// Call from LLVMFuzzerInitialize.
inline void init_logging() {
    const char* verbose = std::getenv("GRIM_FUZZ_VERBOSE");
    const bool on = verbose && verbose[0] && verbose[0] != '0';
    grim::log_set_stdout_enabled(on);
    grim::log_set_colors(false);
}

// Sequential reader over the fuzz input: every accessor returns zeros / empty
// views once the data is exhausted, so targets can decode a stream of
// operations without bounds bookkeeping.
class Reader {
public:
    Reader(const uint8_t* data, size_t size) : data_(data), size_(data ? size : 0) {}

    bool empty() const { return pos_ >= size_; }
    size_t remaining() const { return size_ - pos_; }

    uint8_t u8() { return pos_ < size_ ? data_[pos_++] : 0; }
    uint16_t u16() { return static_cast<uint16_t>(u8() | (u8() << 8)); }
    uint32_t u32() { return static_cast<uint32_t>(u16()) | (static_cast<uint32_t>(u16()) << 16); }
    uint64_t u64() { return static_cast<uint64_t>(u32()) | (static_cast<uint64_t>(u32()) << 32); }
    bool boolean() { return (u8() & 1u) != 0; }
    float f32() {
        const uint32_t bits = u32();
        float v;
        std::memcpy(&v, &bits, sizeof(v));
        return v;
    }
    // Value in [0, n) (n > 0).
    uint32_t below(uint32_t n) { return n ? u32() % n : 0; }

    // Next `n` bytes (fewer at the end of the input).
    std::string_view bytes(size_t n) {
        if (n > remaining()) n = remaining();
        std::string_view v(reinterpret_cast<const char*>(data_ + pos_), n);
        pos_ += n;
        return v;
    }
    // Length-prefixed chunk: one byte length (0..255).
    std::string_view chunk8() { return bytes(u8()); }
    // Length-prefixed chunk: two bytes length (0..65535).
    std::string_view chunk16() { return bytes(u16()); }
    // Bytes up to (not including) the next `sep` (consumed) or the end.
    std::string_view until(char sep) {
        const size_t start = pos_;
        while (pos_ < size_ && data_[pos_] != static_cast<uint8_t>(sep)) ++pos_;
        std::string_view v(reinterpret_cast<const char*>(data_ + start), pos_ - start);
        if (pos_ < size_) ++pos_;
        return v;
    }
    std::string_view rest() { return bytes(remaining()); }
    const uint8_t* cursor() const { return data_ + pos_; }

private:
    const uint8_t* data_;
    size_t size_;
    size_t pos_ = 0;
};

// Splits the input at the first occurrence of `marker` (multi-byte). Returns
// false (and leaves the outputs untouched) when the marker is absent.
inline bool split_at(std::string_view all, std::string_view marker, std::string_view* head, std::string_view* tail) {
    const size_t at = all.find(marker);
    if (at == std::string_view::npos) return false;
    *head = all.substr(0, at);
    *tail = all.substr(at + marker.size());
    return true;
}

// Keeps the optimiser from discarding results computed only for coverage
// (and makes ASan/UBSan look at every value). The bytes are copied out with
// memcpy rather than read through an unsigned char pointer: the Clang static
// analyzer cannot follow byte reads of a value it stored as one wider scalar
// and reported them as garbage (clang-analyzer-core.UndefinedBinaryOperatorResult).
template <typename T>
inline void consume(const T& value) {
    static_assert(std::is_trivially_copyable_v<T>, "consume() reads the object representation");
    unsigned char bytes[sizeof(T)];
    std::memcpy(bytes, &value, sizeof(T));
    volatile unsigned char sink = 0;
    for (const unsigned char b : bytes) sink = static_cast<unsigned char>(sink ^ b);
    (void)sink;
}

}  // namespace grim_fuzz
