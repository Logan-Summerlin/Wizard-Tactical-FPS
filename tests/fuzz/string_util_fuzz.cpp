// Fuzz target: string helpers that parse untrusted text
// (engine/core/string_util.h, normalize_path in engine/core/hash.h).
//
// Input: byte 0 = capacity for the fixed-buffer helpers (1..256), byte 1 =
// tokenizer configuration; the rest is split at the first NUL into strings A
// and B (the whole rest is also tokenized). Checks:
//   * parse_i32/i64/u32/u64 agree with each other where the ranges overlap and
//     print back to the same value; parse_f32/f64 only return finite values;
//     str_format_float output parses back to exactly the same float;
//   * str_copy/str_append never overflow and always terminate;
//   * case-insensitive comparisons are consistent (antisymmetric compare,
//     iequal <=> compare == 0, icontains / istarts_with / common prefix agree
//     with a lower-case reference);
//   * trim results are sub-views without surrounding whitespace;
//   * the Tokenizer terminates, returns views inside the text (or unescapes
//     to at most the raw length), keeps lines monotonic, and peek() equals
//     the following next();
//   * normalize_path output is canonical: idempotent, lower case, no '\',
//     no leading '/', no "." / ".." / empty segments, no ':', and hash_path
//     equals hash_bytes of it.
#include <cctype>
#include <cinttypes>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>

#include "engine/core/hash.h"
#include "engine/core/string_util.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using namespace grim;

void check(bool ok) {
    if (!ok) std::abort();
}

int sign(int v) { return v < 0 ? -1 : (v > 0 ? 1 : 0); }

std::string lower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = to_lower_ascii(c);
    return out;
}

void numbers(std::string_view s) {
    i32 i32v = 0;
    i64 i64v = 0;
    u32 u32v = 0;
    u64 u64v = 0;
    const bool ok_i32 = parse_i32(s, &i32v);
    const bool ok_i64 = parse_i64(s, &i64v);
    const bool ok_u32 = parse_u32(s, &u32v);
    const bool ok_u64 = parse_u64(s, &u64v);
    if (ok_i32) check(ok_i64 && i64v == i32v);
    if (ok_i64 && i64v >= INT32_MIN && i64v <= INT32_MAX) check(ok_i32 && i32v == i64v);
    if (ok_u32) check(ok_u64 && u64v == u32v);
    if (ok_u64 && u64v <= UINT32_MAX) check(ok_u32 && u32v == u64v);
    if (ok_u64 && ok_i64) check(static_cast<u64>(i64v) == u64v);
    if (ok_i64) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%" PRId64, static_cast<int64_t>(i64v));
        i64 back = 0;
        check(parse_i64(buf, &back) && back == i64v);
    }

    f32 f = 0.0f;
    f64 d = 0.0;
    if (parse_f32(s, &f)) check(std::isfinite(f));
    if (parse_f64(s, &d)) check(std::isfinite(d));
    bool b = false;
    if (parse_bool(s, &b)) grim_fuzz::consume(b);
}

void float_format(f32 value) {
    char buf[64];
    const usize n = str_format_float(buf, sizeof(buf), value);
    check(n == std::strlen(buf));
    if (!std::isfinite(value)) return;
    f32 back = 0.0f;
    check(parse_f32(buf, &back));
    check(back == value);
    // Truncating capacities still terminate.
    char small[5];
    check(str_format_float(small, sizeof(small), value) < sizeof(small));
}

void buffers(std::string_view a, std::string_view b, usize cap) {
    char buf[257];
    std::memset(buf, 0x5A, sizeof(buf));
    const usize n = str_copy(buf, cap, a);
    check(n < cap && buf[n] == '\0' && buf[cap] == 0x5A);
    const usize m = str_append(buf, cap, b);
    check(m < cap && buf[m] == '\0' && buf[cap] == 0x5A);
    check(m >= std::strlen(buf));
}

void compare(std::string_view a, std::string_view b) {
    const std::string la = lower(a);
    const std::string lb = lower(b);
    const int ab = str_icompare(a, b);
    const int ba = str_icompare(b, a);
    check(sign(ab) == -sign(ba));
    check(str_iequal(a, b) == (ab == 0));
    check(str_iequal(a, b) == (la == lb));
    check(str_equal(a, b) == (a == b));
    check(str_icontains(a, b) == (la.find(lb) != std::string::npos));
    check(str_istarts_with(a, b) == (la.compare(0, lb.size(), lb) == 0 && la.size() >= lb.size()));
    check(str_starts_with(a, b) == (a.substr(0, b.size()) == b && a.size() >= b.size()));
    check(str_ends_with(a, b) == (a.size() >= b.size() && a.substr(a.size() - b.size()) == b));
    check(str_iends_with(a, b) == (la.size() >= lb.size() && la.substr(la.size() - lb.size()) == lb));
    const usize common = str_common_prefix_length(a, b);
    check(common <= a.size() && common <= b.size());
    check(la.compare(0, common, lb, 0, common) == 0);
    if (common < a.size() && common < b.size()) check(la[common] != lb[common]);
}

void trims(std::string_view s) {
    for (std::string_view t : {trim(s), trim_left(s), trim_right(s)}) {
        check(t.data() >= s.data() && t.data() + t.size() <= s.data() + s.size());
    }
    const std::string_view t = trim(s);
    if (!t.empty()) check(!is_space_ascii(t.front()) && !is_space_ascii(t.back()));
    if (!trim_left(s).empty()) check(!is_space_ascii(trim_left(s).front()));
    if (!trim_right(s).empty()) check(!is_space_ascii(trim_right(s).back()));
}

void tokenize(std::string_view text, u8 cfg_bits) {
    static const char* const kPunct[] = {"{}()[]", "{}[]", "", "{}()':;,"};
    TokenizerConfig cfg;
    cfg.punctuation = kPunct[cfg_bits & 3u];
    cfg.comments = (cfg_bits & 4u) != 0;
    cfg.quote_escapes = (cfg_bits & 8u) != 0;
    Tokenizer tok(text, cfg);
    Token t;
    Token peeked;
    u32 last_line = 1;
    usize count = 0;
    char unescaped[64];
    for (;;) {
        const bool has_peek = (count % 3u) == 1u ? tok.peek(&peeked) : false;
        if (!tok.next(&t)) break;
        if (has_peek) check(peeked.text == t.text && peeked.line == t.line && peeked.quoted == t.quoted);
        check(++count <= text.size() + 1);  // every token consumes input
        check(t.line >= last_line);
        last_line = t.line;
        check(t.text.data() >= text.data() && t.text.data() + t.text.size() <= text.data() + text.size());
        if (t.punctuation) check(t.text.size() == 1 && std::strchr(cfg.punctuation, t.text[0]) != nullptr);
        if (!t.quoted && !t.punctuation) check(!t.text.empty());
        if (t.has_escapes) {
            const usize n = token_unescape(t.text, unescaped, sizeof(unescaped));
            check(n <= t.text.size());
            check(std::strlen(unescaped) <= n);
        }
    }
    if (tok.has_error()) check(tok.error()[0] != '\0' && tok.error_line() >= 1);
    check(tok.at_end() || tok.has_error());
}

void paths(std::string_view in) {
    char out[128];
    if (!normalize_path(in, out, sizeof(out))) {
        if (in.size() < 1000) check(hash_path(in) == 0 || in.size() >= sizeof(out));
        return;
    }
    const std::string_view p(out);
    check(!p.empty() && p.size() < sizeof(out));
    check(p.front() != '/' && p.back() != '/');
    check(p.find('\\') == std::string_view::npos && p.find(':') == std::string_view::npos);
    check(p.find("//") == std::string_view::npos);
    for (char c : p) check(!(c >= 'A' && c <= 'Z') && static_cast<unsigned char>(c) >= 32);
    // No "." or ".." segments.
    std::string_view rest = p;
    while (!rest.empty()) {
        const usize slash = rest.find('/');
        const std::string_view seg = rest.substr(0, slash);
        check(!seg.empty() && seg != "." && seg != "..");
        rest = slash == std::string_view::npos ? std::string_view() : rest.substr(slash + 1);
    }
    char again[128];
    check(normalize_path(p, again, sizeof(again)) && p == again);
    check(hash_path(in) == hash_bytes(p.data(), p.size()));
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
    const usize cap = 1u + in.u8();
    const u8 cfg = in.u8();
    const std::string_view all = in.rest();
    std::string_view a = all;
    std::string_view b;
    if (const usize nul = all.find('\0'); nul != std::string_view::npos) {
        a = all.substr(0, nul);
        b = all.substr(nul + 1);
    }

    numbers(a);
    numbers(trim(a));
    float_format(grim_fuzz::Reader(reinterpret_cast<const uint8_t*>(all.data()), all.size()).f32());
    f32 parsed = 0.0f;
    if (parse_f32(trim(a), &parsed)) float_format(parsed);
    buffers(a, b, cap);
    compare(a, b);
    trims(all);
    tokenize(all, cfg);
    paths(a);
    paths(b);
    return 0;
}
