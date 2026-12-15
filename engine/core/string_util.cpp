// String helpers, TextBuilder and Tokenizer (see string_util.h).
#include "engine/core/string_util.h"

#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

namespace grim {

// ---------------------------------------------------------------------------
// Fixed-buffer helpers
// ---------------------------------------------------------------------------

usize str_copy(char* dst, usize cap, std::string_view src) {
    if (!dst || cap == 0) return 0;
    const usize n = src.size() < cap - 1 ? src.size() : cap - 1;
    if (n) std::memmove(dst, src.data(), n);
    dst[n] = '\0';
    return n;
}

usize str_append(char* dst, usize cap, std::string_view src) {
    if (!dst || cap == 0) return 0;
    usize len = 0;
    while (len < cap && dst[len]) ++len;
    if (len >= cap) {  // unterminated input: terminate defensively
        dst[cap - 1] = '\0';
        return cap - 1;
    }
    return len + str_copy(dst + len, cap - len, src);
}

usize str_formatv(char* dst, usize cap, const char* fmt, va_list args) {
    if (!dst || cap == 0) return 0;
    const int n = std::vsnprintf(dst, cap, fmt, args);
    if (n < 0) {
        dst[0] = '\0';
        return 0;
    }
    return static_cast<usize>(n) < cap ? static_cast<usize>(n) : cap - 1;
}

usize str_format(char* dst, usize cap, const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    const usize n = str_formatv(dst, cap, fmt, args);
    va_end(args);
    return n;
}

usize str_format_float(char* dst, usize cap, f32 value) {
    if (std::isnan(value)) return str_copy(dst, cap, "nan");
    if (std::isinf(value)) return str_copy(dst, cap, value < 0.0f ? "-inf" : "inf");
    char buffer[48];
    for (int precision = 6; precision <= 9; ++precision) {
        std::snprintf(buffer, sizeof(buffer), "%.*g", precision, static_cast<f64>(value));
        f32 back = 0.0f;
        const auto result = std::from_chars(buffer, buffer + std::strlen(buffer), back);
        if (result.ec == std::errc() && back == value) break;
    }
    return str_copy(dst, cap, buffer);
}

bool str_equal(std::string_view a, std::string_view b) { return a == b; }

bool str_iequal(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (usize i = 0; i < a.size(); ++i) {
        if (to_lower_ascii(a[i]) != to_lower_ascii(b[i])) return false;
    }
    return true;
}

bool str_starts_with(std::string_view s, std::string_view prefix) {
    return s.size() >= prefix.size() && s.substr(0, prefix.size()) == prefix;
}

bool str_istarts_with(std::string_view s, std::string_view prefix) {
    return s.size() >= prefix.size() && str_iequal(s.substr(0, prefix.size()), prefix);
}

bool str_ends_with(std::string_view s, std::string_view suffix) {
    return s.size() >= suffix.size() && s.substr(s.size() - suffix.size()) == suffix;
}

bool str_iends_with(std::string_view s, std::string_view suffix) {
    return s.size() >= suffix.size() && str_iequal(s.substr(s.size() - suffix.size()), suffix);
}

bool str_icontains(std::string_view haystack, std::string_view needle) {
    if (needle.empty()) return true;
    if (needle.size() > haystack.size()) return false;
    for (usize i = 0; i + needle.size() <= haystack.size(); ++i) {
        if (str_iequal(haystack.substr(i, needle.size()), needle)) return true;
    }
    return false;
}

int str_icompare(std::string_view a, std::string_view b) {
    const usize n = a.size() < b.size() ? a.size() : b.size();
    for (usize i = 0; i < n; ++i) {
        const char ca = to_lower_ascii(a[i]);
        const char cb = to_lower_ascii(b[i]);
        if (ca != cb) return static_cast<unsigned char>(ca) < static_cast<unsigned char>(cb) ? -1 : 1;
    }
    if (a.size() == b.size()) return 0;
    return a.size() < b.size() ? -1 : 1;
}

usize str_common_prefix_length(std::string_view a, std::string_view b) {
    usize n = 0;
    while (n < a.size() && n < b.size() && to_lower_ascii(a[n]) == to_lower_ascii(b[n])) ++n;
    return n;
}

void str_to_lower(char* s) {
    if (!s) return;
    for (; *s; ++s) *s = to_lower_ascii(*s);
}

void str_to_lower(char* s, usize length) {
    for (usize i = 0; i < length; ++i) s[i] = to_lower_ascii(s[i]);
}

std::string_view trim_left(std::string_view s) {
    usize i = 0;
    while (i < s.size() && is_space_ascii(s[i])) ++i;
    return s.substr(i);
}

std::string_view trim_right(std::string_view s) {
    usize n = s.size();
    while (n > 0 && is_space_ascii(s[n - 1])) --n;
    return s.substr(0, n);
}

std::string_view trim(std::string_view s) { return trim_right(trim_left(s)); }

// ---------------------------------------------------------------------------
// Number parsing
// ---------------------------------------------------------------------------

namespace {

// Parses an optional sign and a decimal or 0x-hex magnitude.
bool parse_integer(std::string_view s, bool* negative, u64* magnitude) {
    if (s.empty()) return false;
    usize i = 0;
    *negative = false;
    if (s[0] == '+' || s[0] == '-') {
        *negative = s[0] == '-';
        i = 1;
    }
    int base = 10;
    if (s.size() - i > 2 && s[i] == '0' && (s[i + 1] == 'x' || s[i + 1] == 'X')) {
        base = 16;
        i += 2;
    }
    if (i >= s.size()) return false;
    const char* first = s.data() + i;
    const char* last = s.data() + s.size();
    u64 value = 0;
    const auto result = std::from_chars(first, last, value, base);
    if (result.ec != std::errc() || result.ptr != last) return false;
    *magnitude = value;
    return true;
}

template <typename T>
bool parse_signed(std::string_view s, T* out) {
    bool negative = false;
    u64 magnitude = 0;
    if (!parse_integer(s, &negative, &magnitude)) return false;
    const u64 max_positive = static_cast<u64>(std::numeric_limits<T>::max());
    if (negative) {
        if (magnitude > max_positive + 1) return false;
        *out = magnitude == max_positive + 1 ? std::numeric_limits<T>::min() : -static_cast<T>(magnitude);
    } else {
        if (magnitude > max_positive) return false;
        *out = static_cast<T>(magnitude);
    }
    return true;
}

template <typename T>
bool parse_unsigned(std::string_view s, T* out) {
    bool negative = false;
    u64 magnitude = 0;
    if (!parse_integer(s, &negative, &magnitude)) return false;
    if (negative && magnitude != 0) return false;
    if (magnitude > static_cast<u64>(std::numeric_limits<T>::max())) return false;
    *out = static_cast<T>(magnitude);
    return true;
}

template <typename T>
bool parse_floating(std::string_view s, T* out) {
    if (s.empty()) return false;
    if (s[0] == '+') {
        s.remove_prefix(1);
        if (s.empty() || s[0] == '-' || s[0] == '+') return false;
    }
    T value{};
    const char* last = s.data() + s.size();
    const auto result = std::from_chars(s.data(), last, value);
    if (result.ec != std::errc() || result.ptr != last) return false;
    if (!std::isfinite(value)) return false;
    *out = value;
    return true;
}

}  // namespace

bool parse_i32(std::string_view s, i32* out) { return parse_signed(s, out); }
bool parse_i64(std::string_view s, i64* out) { return parse_signed(s, out); }
bool parse_u32(std::string_view s, u32* out) { return parse_unsigned(s, out); }
bool parse_u64(std::string_view s, u64* out) { return parse_unsigned(s, out); }
bool parse_f32(std::string_view s, f32* out) { return parse_floating(s, out); }
bool parse_f64(std::string_view s, f64* out) { return parse_floating(s, out); }

bool parse_bool(std::string_view s, bool* out) {
    if (s == "1" || str_iequal(s, "true") || str_iequal(s, "yes") || str_iequal(s, "on")) {
        *out = true;
        return true;
    }
    if (s == "0" || str_iequal(s, "false") || str_iequal(s, "no") || str_iequal(s, "off")) {
        *out = false;
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// TextBuilder
// ---------------------------------------------------------------------------

void TextBuilder::ensure_terminated() {
    if (chars_.empty()) chars_.push_back('\0');
}

void TextBuilder::append(std::string_view text) {
    ensure_terminated();
    if (text.empty()) return;
    const usize old = size();
    chars_.resize_uninitialized(old + text.size() + 1);
    std::memcpy(chars_.data() + old, text.data(), text.size());
    chars_[old + text.size()] = '\0';
}

void TextBuilder::append_char(char c) { append(std::string_view(&c, 1)); }

void TextBuilder::appendfv(const char* fmt, va_list args) {
    ensure_terminated();
    va_list copy;
    va_copy(copy, args);
    const int n = std::vsnprintf(nullptr, 0, fmt, copy);
    va_end(copy);
    if (n <= 0) return;
    const usize old = size();
    chars_.resize_uninitialized(old + static_cast<usize>(n) + 1);
    std::vsnprintf(chars_.data() + old, static_cast<usize>(n) + 1, fmt, args);
}

void TextBuilder::appendf(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    appendfv(fmt, args);
    va_end(args);
}

void TextBuilder::append_quoted_if_needed(std::string_view text) {
    bool needs_quotes = text.empty();
    for (usize i = 0; i < text.size() && !needs_quotes; ++i) {
        const char c = text[i];
        if (is_space_ascii(c) || c == '"' || c == ';') needs_quotes = true;
        if (c == '/' && i + 1 < text.size() && text[i + 1] == '/') needs_quotes = true;
    }
    if (!needs_quotes) {
        append(text);
        return;
    }
    append_char('"');
    // Quotes would end the argument and a line break the whole command (the
    // command buffer splits at newlines even inside quotes).
    for (char c : text) append_char(c == '"' ? '\'' : (c == '\n' || c == '\r') ? ' ' : c);
    append_char('"');
}

void TextBuilder::clear() { chars_.clear(); }

// ---------------------------------------------------------------------------
// Tokenizer
// ---------------------------------------------------------------------------

Tokenizer::Tokenizer(std::string_view text, const TokenizerConfig& config) : text_(text), config_(config) {
    if (!config_.punctuation) config_.punctuation = "";
}

bool Tokenizer::is_punct(char c) const {
    for (const char* p = config_.punctuation; *p; ++p) {
        if (*p == c) return true;
    }
    return false;
}

void Tokenizer::set_error(u32 line, const char* message) {
    if (has_error()) return;
    error_line_ = line;
    str_copy(error_, sizeof(error_), message);
}

bool Tokenizer::lex(Token* out) {
    if (has_error()) return false;
    bool newline = (pos_ == 0);
    const usize size = text_.size();
    while (pos_ < size) {
        const char c = text_[pos_];
        if (c == '\n') {
            newline = true;
            ++line_;
            ++pos_;
            continue;
        }
        if (is_space_ascii(c)) {
            ++pos_;
            continue;
        }
        if (config_.comments && c == '/' && pos_ + 1 < size) {
            if (text_[pos_ + 1] == '/') {
                while (pos_ < size && text_[pos_] != '\n') ++pos_;
                continue;
            }
            if (text_[pos_ + 1] == '*') {
                const u32 start_line = line_;
                pos_ += 2;
                bool closed = false;
                while (pos_ < size) {
                    if (text_[pos_] == '*' && pos_ + 1 < size && text_[pos_ + 1] == '/') {
                        pos_ += 2;
                        closed = true;
                        break;
                    }
                    if (text_[pos_] == '\n') {
                        newline = true;
                        ++line_;
                    }
                    ++pos_;
                }
                if (!closed) {
                    set_error(start_line, "unterminated /* comment");
                    return false;
                }
                continue;
            }
        }
        break;
    }
    if (pos_ >= size) return false;

    Token token;
    token.line = line_;
    token.newline_before = newline;
    const char c = text_[pos_];
    if (c == '"') {
        ++pos_;
        const usize start = pos_;
        while (pos_ < size && text_[pos_] != '"') {
            if (text_[pos_] == '\n') {
                set_error(token.line, "newline in quoted string");
                return false;
            }
            if (config_.quote_escapes && text_[pos_] == '\\' && pos_ + 1 < size &&
                (text_[pos_ + 1] == '"' || text_[pos_ + 1] == '\\')) {
                token.has_escapes = true;
                pos_ += 2;
                continue;
            }
            ++pos_;
        }
        if (pos_ >= size) {
            set_error(token.line, "unterminated quoted string");
            return false;
        }
        token.text = text_.substr(start, pos_ - start);
        token.quoted = true;
        ++pos_;  // closing quote
    } else if (is_punct(c)) {
        token.text = text_.substr(pos_, 1);
        token.punctuation = true;
        ++pos_;
    } else {
        const usize start = pos_;
        while (pos_ < size) {
            const char d = text_[pos_];
            if (is_space_ascii(d) || d == '"' || is_punct(d)) break;
            if (config_.comments && d == '/' && pos_ + 1 < size && (text_[pos_ + 1] == '/' || text_[pos_ + 1] == '*'))
                break;
            ++pos_;
        }
        token.text = text_.substr(start, pos_ - start);
    }
    *out = token;
    return true;
}

bool Tokenizer::next(Token* out) {
    if (has_peeked_) {
        has_peeked_ = false;
        if (peek_result_ && out) *out = peeked_;
        return peek_result_;
    }
    Token token;
    const bool ok = lex(&token);
    if (ok && out) *out = token;
    return ok;
}

bool Tokenizer::peek(Token* out) {
    if (!has_peeked_) {
        peek_result_ = lex(&peeked_);
        has_peeked_ = true;
    }
    if (peek_result_ && out) *out = peeked_;
    return peek_result_;
}

bool Tokenizer::expect(std::string_view text) {
    Token token;
    if (!next(&token)) {
        if (!has_error()) {
            char message[96];
            str_format(message, sizeof(message), "expected '%.*s', found end of input", static_cast<int>(text.size()),
                       text.data());
            set_error(line_, message);
        }
        return false;
    }
    if (token.quoted || token.text != text) {
        char message[96];
        str_format(message, sizeof(message), "expected '%.*s', found '%.*s'", static_cast<int>(text.size()),
                   text.data(), static_cast<int>(token.text.size() > 32 ? 32 : token.text.size()), token.text.data());
        set_error(token.line, message);
        return false;
    }
    return true;
}

void Tokenizer::skip_line() {
    if (has_peeked_) {
        if (peek_result_ && peeked_.newline_before) return;  // peeked token already starts a new line
        has_peeked_ = false;
    }
    while (pos_ < text_.size() && text_[pos_] != '\n') ++pos_;
}

bool Tokenizer::at_end() { return !peek(nullptr); }

usize token_unescape(std::string_view raw, char* out, usize cap) {
    usize n = 0;
    for (usize i = 0; i < raw.size(); ++i) {
        char c = raw[i];
        if (c == '\\' && i + 1 < raw.size() && (raw[i + 1] == '"' || raw[i + 1] == '\\')) c = raw[++i];
        if (out && n + 1 < cap) out[n] = c;
        ++n;
    }
    if (out && cap > 0) out[n < cap ? n : cap - 1] = '\0';
    return n;
}

}  // namespace grim
