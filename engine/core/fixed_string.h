// FixedString<N>: NUL-terminated string in an inline char[N] (N-1 usable
// characters). Mutators return false when the result had to be truncated.
#pragma once

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string_view>

#include "engine/core/types.h"

namespace grim {

template <usize N>
class FixedString {
    static_assert(N >= 2, "FixedString needs room for at least one character");

public:
    FixedString() { data_[0] = '\0'; }
    // NOLINTBEGIN(google-explicit-constructor,hicpp-explicit-conversions): implicit by design (text converts)
    FixedString(std::string_view text) { assign(text); }
    FixedString(const char* text) { assign(text ? std::string_view(text) : std::string_view()); }
    // NOLINTEND(google-explicit-constructor,hicpp-explicit-conversions)

    static constexpr usize capacity() { return N - 1; }
    usize size() const { return length_; }
    usize length() const { return length_; }
    bool empty() const { return length_ == 0; }
    const char* c_str() const { return data_; }
    char* data() { return data_; }
    std::string_view view() const { return std::string_view(data_, length_); }
    // NOLINTNEXTLINE(google-explicit-constructor,hicpp-explicit-conversions): implicit by design (text converts)
    operator std::string_view() const { return view(); }

    char operator[](usize i) const {
        GRIM_ASSERT(i < length_);
        return data_[i];
    }

    void clear() {
        length_ = 0;
        data_[0] = '\0';
    }

    // `text` may view this string's own buffer (e.g. a trimmed view of it):
    // nothing is written before append() moves it into place.
    bool assign(std::string_view text) {
        length_ = 0;
        return append(text);
    }

    bool append(std::string_view text) {
        const usize room = capacity() - length_;
        const usize n = text.size() < room ? text.size() : room;
        if (n) std::memmove(data_ + length_, text.data(), n);
        length_ += n;
        data_[length_] = '\0';
        return n == text.size();
    }

    bool append_char(char c) {
        if (length_ >= capacity()) return false;
        data_[length_++] = c;
        data_[length_] = '\0';
        return true;
    }

    bool format(const char* fmt, ...) GRIM_PRINTF_FMT(2, 3) {
        va_list args;
        va_start(args, fmt);
        length_ = 0;
        data_[0] = '\0';
        const bool ok = append_formatv(fmt, args);
        va_end(args);
        return ok;
    }

    bool append_format(const char* fmt, ...) GRIM_PRINTF_FMT(2, 3) {
        va_list args;
        va_start(args, fmt);
        const bool ok = append_formatv(fmt, args);
        va_end(args);
        return ok;
    }

    bool append_formatv(const char* fmt, va_list args) GRIM_PRINTF_FMT(2, 0) {
        const usize room = N - length_;
        const int written = std::vsnprintf(data_ + length_, room, fmt, args);
        if (written < 0) {
            data_[length_] = '\0';
            return false;
        }
        if (static_cast<usize>(written) >= room) {
            length_ = N - 1;
            return false;
        }
        length_ += static_cast<usize>(written);
        return true;
    }

    // Shortens to `new_length` characters (no-op if already shorter).
    void truncate(usize new_length) {
        if (new_length < length_) {
            length_ = new_length;
            data_[length_] = '\0';
        }
    }

    bool operator==(std::string_view other) const { return view() == other; }
    bool operator==(const char* other) const { return view() == std::string_view(other ? other : ""); }
    bool operator==(const FixedString& other) const { return view() == other.view(); }

private:
    char data_[N];
    usize length_ = 0;
};

}  // namespace grim
