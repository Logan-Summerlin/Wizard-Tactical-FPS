// Shared helpers for the fuzz targets. Each target is one translation unit tests/fuzz/<name>_fuzz.cpp that defines the
// two libFuzzer entry points below; it checks properties of the code under test with check().
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string_view>
#include <type_traits>

#include "engine/core/log.h"
#include "engine/core/math_vec.h"

extern "C" int LLVMFuzzerInitialize(int* argc, char*** argv);
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size);

namespace grim_fuzz {

// A broken invariant aborts, so libFuzzer records the input.
inline void check(bool ok) {
    if (!ok) std::abort();
}

// Silences the engine log unless GRIM_FUZZ_VERBOSE is set; the return value is LLVMFuzzerInitialize's.
inline int init_logging() {
    const char* verbose = std::getenv("GRIM_FUZZ_VERBOSE");
    grim::log_set_stdout_enabled(verbose && verbose[0] && verbose[0] != '0');
    grim::log_set_colors(false);
    return 0;
}

inline std::string_view as_text(const uint8_t* data, size_t size) {
    return std::string_view(reinterpret_cast<const char*>(data), size);
}

inline bool finite(grim::Vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

// Sequential reader over the fuzz input: every accessor returns zeros / empty views once the data is exhausted, so
// targets can decode a stream of operations without bounds bookkeeping.
class Reader {
public:
    Reader(const uint8_t* data, size_t size) : data_(data), size_(data ? size : 0) {}

    bool empty() const { return pos_ >= size_; }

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
    uint32_t below(uint32_t n) { return u32() % n; }

    // Next `n` bytes (fewer at the end of the input).
    std::string_view bytes(size_t n) {
        if (n > size_ - pos_) n = size_ - pos_;
        const std::string_view v = as_text(data_ + pos_, n);
        pos_ += n;
        return v;
    }
    // Chunks prefixed with their length (one or two bytes).
    std::string_view chunk8() { return bytes(u8()); }
    std::string_view chunk16() { return bytes(u16()); }
    std::string_view rest() { return bytes(size_ - pos_); }

private:
    const uint8_t* data_;
    size_t size_;
    size_t pos_ = 0;
};

// Cuts `text` at the first `sep`: returns the part before it and leaves the part after it in `text`.
inline std::string_view next_part(std::string_view& text, char sep) {
    const size_t at = text.find(sep);
    const std::string_view part = text.substr(0, at);
    text = at == std::string_view::npos ? std::string_view() : text.substr(at + 1);
    return part;
}

// Reads every byte of a result: keeps the optimiser from discarding it and makes ASan/UBSan look at it.
template <typename T>
inline void consume(const T& value) {
    static_assert(std::is_trivially_copyable_v<T>, "consume() reads the object representation");
    unsigned char bytes[sizeof(T)];
    std::memcpy(bytes, &value, sizeof(T));
    volatile unsigned char sink = 0;
    for (const unsigned char b : bytes) sink = static_cast<unsigned char>(sink ^ b);
}

}  // namespace grim_fuzz
