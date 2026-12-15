// Fuzz target: cvar value parsing and flag enforcement (engine/core/cvar.h).
//
// Input: a sequence of operations on a set of test cvars (plain, ranged,
// cheat, read-only, replicated, integer-ranged) and on user-created cvars:
// direct set/set_f/set_i/reset, cvar_set with every CvarSource,
// cvar_create_user, the cheat / replicated-lock switches, and
// cvar_write_archive. After every operation each test cvar must satisfy the
// documented value model:
//   * the text is NUL-terminated, shorter than kMaxValueLength, view() matches;
//   * numeric values (parse_f32 of the trimmed text) equal f(); ranged numeric
//     values lie inside the range; b() == (f() != 0) for numeric values;
//   * i() is the exact integer for integral text, else f() truncated and
//     saturated;
//   * READONLY cvars never change except from CvarSource::Code.
// cvar_write_archive output must tokenize back to `seta <name> <value>`.
// User cvars are destroyed and every cvar reset after each input.
#include <cfloat>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string_view>

#include "engine/core/cmd.h"
#include "engine/core/cvar.h"
#include "engine/core/string_util.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using namespace grim;

void check(bool ok) {
    if (!ok) std::abort();
}

Cvar fz_plain("fz_plain", "0", CVAR_NONE, "fuzz: plain");
Cvar fz_range("fz_range", "5", CVAR_ARCHIVE, "fuzz: ranged", -10.0f, 10.0f);
Cvar fz_tiny("fz_tiny", "0.5", CVAR_ARCHIVE, "fuzz: narrow range", 0.25f, 0.75f);
Cvar fz_big("fz_big", "1e30", CVAR_NONE, "fuzz: huge range", -FLT_MAX, 3.0e38f);
Cvar fz_int("fz_int", "100", CVAR_NONE, "fuzz: integer range", -2147483648.0f, 2147483520.0f);
Cvar fz_cheat("fz_cheat", "1", CVAR_CHEAT | CVAR_ARCHIVE, "fuzz: cheat");
Cvar fz_ro("fz_ro", "fixed", CVAR_READONLY, "fuzz: read-only");
Cvar fz_repl("fz_repl", "800", CVAR_REPLICATED, "fuzz: replicated", 0.0f, 10000.0f);
Cvar fz_text("fz_text", "hello world", CVAR_ARCHIVE | CVAR_USERINFO, "fuzz: text");

Cvar* const kCvars[] = {&fz_plain, &fz_range, &fz_tiny, &fz_big, &fz_int, &fz_cheat, &fz_ro, &fz_repl, &fz_text};
constexpr u32 kCvarCount = sizeof(kCvars) / sizeof(kCvars[0]);

void check_cvar(const Cvar& c) {
    const char* s = c.str();
    const usize n = std::strlen(s);
    check(n < Cvar::kMaxValueLength);
    check(c.view().size() == n);
    f32 parsed = 0.0f;
    const bool numeric = parse_f32(trim(std::string_view(s, n)), &parsed);
    check(numeric == c.is_numeric());
    if (numeric) {
        check(std::isfinite(c.f()));
        check(parsed == c.f() || (std::isnan(parsed) && std::isnan(c.f())));
        if (c.has_range()) check(c.f() >= c.min_value() && c.f() <= c.max_value());
        check(c.b() == (c.f() != 0.0f));
        i32 exact = 0;
        if (parse_i32(trim(std::string_view(s, n)), &exact)) {
            check(c.i() == exact);
        } else if (c.f() >= 2147483520.0f) {
            check(c.i() == INT_MAX);
        } else if (c.f() <= -2147483648.0f) {
            check(c.i() == INT_MIN);
        } else {
            check(c.i() == static_cast<i32>(c.f()));
        }
    } else {
        check(c.f() == 0.0f && c.i() == 0);
    }
    grim_fuzz::consume(c.is_default());
}

void check_archive() {
    TextBuilder out(MemTag::Temp);
    cvar_write_archive(out);
    std::string_view text = out.view();
    while (!text.empty()) {
        const usize nl = text.find('\n');
        check(nl != std::string_view::npos);
        const std::string_view line = text.substr(0, nl);
        text = text.substr(nl + 1);
        CmdArgs args;
        check(args.tokenize(line));
        check(args.argc() == 3);
        check(std::strcmp(args.argv(0), "seta") == 0);
        const Cvar* c = cvar_find(args.argv(1));
        check(c != nullptr);
        // Quotes become single quotes, newlines spaces; anything else verbatim.
        char want[Cvar::kMaxValueLength];
        str_copy(want, sizeof(want), c->view());
        for (char* p = want; *p; ++p) {
            if (*p == '"') *p = '\'';
            if (*p == '\n' || *p == '\r') *p = ' ';
        }
        check(std::strcmp(want, args.argv(2)) == 0);
    }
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
    static constexpr CvarSource kSources[] = {CvarSource::Code, CvarSource::Console, CvarSource::Config,
                                              CvarSource::CommandLine, CvarSource::Server};
    for (int ops = 0; ops < 1024 && !in.empty(); ++ops) {
        const u8 op = in.u8();
        Cvar& c = *kCvars[in.below(kCvarCount)];
        char saved[Cvar::kMaxValueLength];
        str_copy(saved, sizeof(saved), fz_ro.view());
        bool code_source = true;
        switch (op % 12u) {
            case 0: c.set(in.chunk8()); break;
            case 1: c.set_f(in.f32()); break;
            case 2: c.set_i(static_cast<i32>(in.u32())); break;
            case 3: c.reset(); break;
            case 4:
            case 5: {
                const CvarSource src = kSources[in.below(5)];
                code_source = src == CvarSource::Code;
                grim_fuzz::consume(cvar_set(c.name(), in.chunk8(), src));
                break;
            }
            case 6: {
                // Name and value both from the input (unknown names may create user cvars).
                const std::string_view name = in.chunk8();
                const CvarSource src = kSources[in.below(5)];
                code_source = src == CvarSource::Code;
                grim_fuzz::consume(cvar_set(name, in.chunk8(), src));
                break;
            }
            case 7: {
                const std::string_view name = in.chunk8();
                Cvar* user = cvar_create_user(name, in.chunk8(), in.boolean() ? CVAR_ARCHIVE : 0u);
                if (user) {
                    check(cvar_find(name) == user);
                    check_cvar(*user);
                }
                break;
            }
            case 8: cvar_set_cheats_allowed(in.boolean()); break;
            case 9: cvar_set_replicated_locked(in.boolean()); break;
            case 10: check_archive(); break;
            default: {
                // Setting the current text again is not a change.
                const u32 before = c.modified_count();
                char copy[Cvar::kMaxValueLength];
                str_copy(copy, sizeof(copy), c.view());
                c.set(copy);
                check(c.modified_count() == before);
                break;
            }
        }
        for (const Cvar* v : kCvars) check_cvar(*v);
        if (!code_source) check(fz_ro.view() == saved);
    }
    check_archive();

    cvar_destroy_user_cvars();
    cvar_set_cheats_allowed(false);
    cvar_set_replicated_locked(false);
    cvar_reset_all();
    return 0;
}
