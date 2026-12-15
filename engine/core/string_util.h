// String helpers for fixed buffers, text building and a Quake-style lexer.
//
// Buffer functions never overflow and always NUL-terminate when cap > 0.
// "Case-insensitive" means ASCII only throughout the engine.
#pragma once

#include <cstdarg>
#include <string_view>

#include "engine/core/array.h"
#include "engine/core/types.h"

namespace grim {

// ---------------------------------------------------------------------------
// Fixed-buffer helpers
// ---------------------------------------------------------------------------

// Copies src (truncated to cap-1 chars). Returns the number of chars copied.
usize str_copy(char* dst, usize cap, std::string_view src);
// Appends src to the NUL-terminated dst. Returns the new length.
usize str_append(char* dst, usize cap, std::string_view src);
// printf into dst. Returns the number of chars written (excluding the
// terminator; truncated output returns cap-1).
usize str_format(char* dst, usize cap, const char* fmt, ...) GRIM_PRINTF_FMT(3, 4);
usize str_formatv(char* dst, usize cap, const char* fmt, va_list args) GRIM_PRINTF_FMT(3, 0);
// Shortest "%g"-style text that parses back to exactly `value` ("0.1", "800",
// "1e+30"). Returns the length.
usize str_format_float(char* dst, usize cap, f32 value);

constexpr char to_lower_ascii(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }
constexpr char to_upper_ascii(char c) { return (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c; }
constexpr bool is_space_ascii(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f';
}
constexpr bool is_digit_ascii(char c) { return c >= '0' && c <= '9'; }
constexpr bool is_alpha_ascii(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
constexpr bool is_ident_start(char c) { return is_alpha_ascii(c) || c == '_'; }

bool str_equal(std::string_view a, std::string_view b);
bool str_iequal(std::string_view a, std::string_view b);
bool str_starts_with(std::string_view s, std::string_view prefix);
bool str_istarts_with(std::string_view s, std::string_view prefix);
bool str_ends_with(std::string_view s, std::string_view suffix);
bool str_iends_with(std::string_view s, std::string_view suffix);
// Case-insensitive substring search.
bool str_icontains(std::string_view haystack, std::string_view needle);
// Three-way case-insensitive comparison (<0, 0, >0).
int str_icompare(std::string_view a, std::string_view b);
// Length of the case-insensitive common prefix.
usize str_common_prefix_length(std::string_view a, std::string_view b);
// Lower-cases a NUL-terminated string in place.
void str_to_lower(char* s);
void str_to_lower(char* s, usize length);

std::string_view trim(std::string_view s);
std::string_view trim_left(std::string_view s);
std::string_view trim_right(std::string_view s);

// Strict parsers: the whole (untrimmed) string must be a valid number.
// Integers accept an optional sign and decimal digits, or a 0x hex prefix.
// Floats accept an optional sign, decimal or exponent notation; non-finite
// values ("inf", "nan") are rejected. Return false (out untouched) on error
// or overflow.
bool parse_i32(std::string_view s, i32* out);
bool parse_u32(std::string_view s, u32* out);
bool parse_i64(std::string_view s, i64* out);
bool parse_u64(std::string_view s, u64* out);
bool parse_f32(std::string_view s, f32* out);
bool parse_f64(std::string_view s, f64* out);
// Accepts 1/0, true/false, yes/no, on/off (case-insensitive).
bool parse_bool(std::string_view s, bool* out);

// ---------------------------------------------------------------------------
// TextBuilder: growable NUL-terminated text (load-time / tool code)
// ---------------------------------------------------------------------------

class TextBuilder {
public:
    explicit TextBuilder(MemTag tag = MemTag::Core) : chars_(tag) {}

    void append(std::string_view text);
    void append_char(char c);
    void appendf(const char* fmt, ...) GRIM_PRINTF_FMT(2, 3);
    void appendfv(const char* fmt, va_list args) GRIM_PRINTF_FMT(2, 0);
    // Appends text surrounded by double quotes when it is empty or contains
    // whitespace, quotes, ';' or "//" (inner quotes become single quotes and
    // line breaks spaces, so the text stays one command argument).
    void append_quoted_if_needed(std::string_view text);
    void clear();
    void reserve(usize capacity) { chars_.reserve(capacity + 1); }

    const char* c_str() const { return chars_.empty() ? "" : chars_.data(); }
    std::string_view view() const { return std::string_view(c_str(), size()); }
    usize size() const { return chars_.empty() ? 0 : chars_.size() - 1; }
    bool empty() const { return size() == 0; }
    // Underlying storage (size includes the terminator once anything was added).
    Array<char>& array() { return chars_; }

private:
    void ensure_terminated();
    Array<char> chars_;
};

// ---------------------------------------------------------------------------
// Tokenizer: Quake-style lexer shared by cmd, GDF and the .map/.ent parsers
// ---------------------------------------------------------------------------
//
//   * whitespace separates tokens;
//   * every character of `punctuation` is a single-character token;
//   * "double quoted" strings are one token (quotes removed); with
//     quote_escapes enabled, \" and \\ do not end the string (the raw text is
//     returned; use token_unescape to resolve them);
//   * with comments enabled, // to end of line and /* ... */ are skipped,
//     also directly after a token ("1// x" is "1" then a comment);
//   * an unquoted token ends at whitespace, punctuation, '"' or a comment;
//   * each token records its 1-based line and whether a newline (or the start
//     of the text) precedes it.

struct TokenizerConfig {
    const char* punctuation = "{}()[]";
    bool comments = true;
    bool quote_escapes = false;
};

struct Token {
    std::string_view text;     // raw text (without quotes)
    u32 line = 0;              // 1-based line of the first character
    bool quoted = false;       // came from "..."
    bool punctuation = false;  // a single punctuation character
    bool newline_before = false;
    bool has_escapes = false;  // quoted with \" or \\ inside (quote_escapes)

    bool is(std::string_view s) const { return !quoted && text == s; }
    bool is_punct(char c) const { return punctuation && text.size() == 1 && text[0] == c; }
};

class Tokenizer {
public:
    explicit Tokenizer(std::string_view text, const TokenizerConfig& config = TokenizerConfig{});

    // Reads the next token. Returns false at the end of input or on error
    // (check has_error()).
    bool next(Token* out);
    // Reads without consuming.
    bool peek(Token* out);
    // Consumes the next token if it equals `text` (unquoted); otherwise sets
    // an error naming what was expected.
    bool expect(std::string_view text);
    // Skips the remainder of the current line.
    void skip_line();
    bool at_end();

    bool has_error() const { return error_[0] != '\0'; }
    const char* error() const { return error_; }
    u32 error_line() const { return error_line_; }
    u32 line() const { return line_; }

private:
    bool lex(Token* out);
    bool is_punct(char c) const;
    void set_error(u32 line, const char* message);

    std::string_view text_;
    TokenizerConfig config_;
    usize pos_ = 0;
    u32 line_ = 1;
    bool has_peeked_ = false;
    bool peek_result_ = false;
    Token peeked_;
    u32 error_line_ = 0;
    char error_[96] = {};
};

// Resolves \" and \\ in a raw quoted token. Returns the unescaped length;
// output is truncated to cap-1 and NUL-terminated.
usize token_unescape(std::string_view raw, char* out, usize cap);

}  // namespace grim
