// Fuzz target: string helpers that parse untrusted text (engine/core/string_util.h, normalize_path in
// engine/core/hash.h). Input: a buffer capacity, tokenizer options, then two strings separated by a NUL.
#include "engine/core/string_util.h"

#include <cinttypes>
#include <cstdio>
#include <string>

#include "engine/core/hash.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using namespace grim;
using namespace grim_fuzz;

int sign(int v) { return v < 0 ? -1 : (v > 0 ? 1 : 0); }

std::string lower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = to_lower_ascii(c);
    return out;
}

// The integer parsers agree on every value they share; the float parsers only deliver finite values.
void check_numbers(std::string_view s) {
    i32 i32v = 0;
    i64 i64v = 0;
    u32 u32v = 0;
    u64 u64v = 0;
    const bool ok_i64 = parse_i64(s, &i64v);
    const bool ok_u64 = parse_u64(s, &u64v);
    const bool ok_i32 = parse_i32(s, &i32v);
    const bool ok_u32 = parse_u32(s, &u32v);
    check(ok_i32 == (ok_i64 && i64v >= INT32_MIN && i64v <= INT32_MAX) && (!ok_i32 || i32v == i64v));
    check(ok_u32 == (ok_u64 && u64v <= UINT32_MAX) && (!ok_u32 || u32v == u64v));
    check(!ok_u64 || !ok_i64 || static_cast<u64>(i64v) == u64v);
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
    if (parse_bool(s, &b)) consume(b);
}

void check_float_format(f32 value) {
    char buf[64];
    check(str_format_float(buf, sizeof(buf), value) == std::strlen(buf));
    f32 back = 0.0f;
    if (std::isfinite(value)) check(parse_f32(buf, &back) && back == value);
    char small[5];  // truncating capacities still terminate
    check(str_format_float(small, sizeof(small), value) < sizeof(small));
}

void check_buffers(std::string_view a, std::string_view b, usize cap) {
    char buf[257];
    std::memset(buf, 0x5A, sizeof(buf));
    const usize n = str_copy(buf, cap, a);
    check(n < cap && buf[n] == '\0' && buf[cap] == 0x5A);
    const usize m = str_append(buf, cap, b);
    check(m < cap && buf[m] == '\0' && buf[cap] == 0x5A);
}

void check_compare(std::string_view a, std::string_view b) {
    const std::string la = lower(a);
    const std::string lb = lower(b);
    const int ab = str_icompare(a, b);
    check(sign(ab) == -sign(str_icompare(b, a)));
    check(str_iequal(a, b) == (ab == 0) && str_iequal(a, b) == (la == lb));
    check(str_equal(a, b) == (a == b));
    check(str_icontains(a, b) == (la.find(lb) != std::string::npos));
    check(str_istarts_with(a, b) == la.starts_with(lb) && str_starts_with(a, b) == a.starts_with(b));
    check(str_iends_with(a, b) == la.ends_with(lb));
    const usize common = str_common_prefix_length(a, b);
    check(common <= a.size() && common <= b.size() && la.compare(0, common, lb, 0, common) == 0);
    if (common < a.size() && common < b.size()) check(la[common] != lb[common]);
}

void check_trim(std::string_view s) {
    const std::string_view t = trim(s);
    check(t.data() >= s.data() && t.data() + t.size() <= s.data() + s.size());
    check(trim_left(trim_right(s)) == t && trim_right(trim_left(s)) == t);
    if (!t.empty()) check(!is_space_ascii(t.front()) && !is_space_ascii(t.back()));
}

void check_tokenizer(std::string_view text, u8 options) {
    static const char* const kPunct[] = {"{}()[]", "{}[]", "", "{}()':;,"};
    TokenizerConfig cfg;
    cfg.punctuation = kPunct[options & 3u];
    cfg.comments = (options & 4u) != 0;
    cfg.quote_escapes = (options & 8u) != 0;
    Tokenizer tok(text, cfg);
    Token t;
    Token peeked;
    u32 last_line = 1;
    usize count = 0;
    char unescaped[64];
    for (;;) {
        const bool has_peek = (count % 3u) == 1u && tok.peek(&peeked);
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
            check(n <= t.text.size() && std::strlen(unescaped) <= n);
        }
    }
    check(tok.has_error() ? tok.error()[0] != '\0' && tok.error_line() >= 1 : tok.at_end());
}

// An accepted path is relative, lower case, '/'-separated, without "." segments, and already normal.
void check_path(std::string_view in) {
    char out[128];
    if (!normalize_path(in, out, sizeof(out))) {
        check(hash_path(in) == 0 || in.size() >= sizeof(out));
        return;
    }
    const std::string_view p(out);
    check(!p.empty() && p.size() < sizeof(out) && p.back() != '/');
    for (const char c : p) check(!(c >= 'A' && c <= 'Z') && c != '\\' && c != ':' && static_cast<u8>(c) >= 32);
    for (std::string_view rest = p; !rest.empty();) {
        const std::string_view segment = next_part(rest, '/');
        check(!segment.empty() && segment != "." && segment != "..");
    }
    char again[128];
    check(normalize_path(p, again, sizeof(again)) && p == again);
    check(hash_path(in) == hash_bytes(p.data(), p.size()));
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***) { return init_logging(); }

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    Reader in(data, size);
    const usize cap = 1u + in.u8();
    const u8 options = in.u8();
    const std::string_view all = in.rest();
    std::string_view b = all;
    const std::string_view a = next_part(b, '\0');

    check_numbers(a);
    check_numbers(trim(a));
    check_float_format(Reader(reinterpret_cast<const uint8_t*>(all.data()), all.size()).f32());
    f32 parsed = 0.0f;
    if (parse_f32(trim(a), &parsed)) check_float_format(parsed);
    check_buffers(a, b, cap);
    check_compare(a, b);
    check_trim(all);
    check_tokenizer(all, options);
    check_path(a);
    check_path(b);
    return 0;
}
