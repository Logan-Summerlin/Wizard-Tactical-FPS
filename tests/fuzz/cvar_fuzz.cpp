// Fuzz target: cvar value parsing and flag enforcement (engine/core/cvar.h). Input: a sequence of operations. READONLY
// cvars never change except from CvarSource::Code.
#include "engine/core/cvar.h"

#include <algorithm>
#include <cfloat>
#include <climits>

#include "engine/core/cmd.h"
#include "engine/core/string_util.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using namespace grim;
using namespace grim_fuzz;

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

// The text and its numeric views agree.
void check_cvar(const Cvar& c) {
    const std::string_view s = c.view();
    check(s.size() == std::strlen(c.str()) && s.size() < Cvar::kMaxValueLength);
    f32 parsed = 0.0f;
    check(parse_f32(trim(s), &parsed) == c.is_numeric());
    if (!c.is_numeric()) {
        check(c.f() == 0.0f && c.i() == 0);
        return;
    }
    check(std::isfinite(c.f()) && parsed == c.f() && c.b() == (c.f() != 0.0f));
    if (c.has_range()) check(c.f() >= c.min_value() && c.f() <= c.max_value());
    i32 want = 0;
    if (!parse_i32(trim(s), &want)) {
        want = c.f() >= 2147483520.0f ? INT_MAX : (c.f() <= -2147483648.0f ? INT_MIN : static_cast<i32>(c.f()));
    }
    check(c.i() == want);
}

// Every archived line is `seta name "value"`: quotes become single quotes, newlines spaces, anything else verbatim.
void check_archive() {
    TextBuilder out(MemTag::Temp);
    cvar_write_archive(out);
    std::string_view text = out.view();
    check(text.empty() || text.back() == '\n');
    while (!text.empty()) {
        CmdArgs args;
        check(args.tokenize(next_part(text, '\n')) && args.argc() == 3 && std::strcmp(args.argv(0), "seta") == 0);
        const Cvar* c = cvar_find(args.argv(1));
        check(c != nullptr);
        char want[Cvar::kMaxValueLength] = {};
        str_copy(want, sizeof(want), c->view());
        for (char& ch : want) {
            if (ch == '"') ch = '\'';
            if (ch == '\n' || ch == '\r') ch = ' ';
        }
        check(std::strcmp(want, args.argv(2)) == 0);
    }
}

// Runs one operation; returns whether it may change a READONLY cvar.
bool run_operation(Reader& in) {
    static constexpr CvarSource kSources[] = {CvarSource::Code, CvarSource::Console, CvarSource::Config,
                                              CvarSource::CommandLine, CvarSource::Server};
    const u8 op = in.u8();
    Cvar& c = *kCvars[in.below(std::size(kCvars))];
    switch (op % 12u) {
        case 0: c.set(in.chunk8()); break;
        case 1: c.set_f(in.f32()); break;
        case 2: c.set_i(static_cast<i32>(in.u32())); break;
        case 3: c.reset(); break;
        case 4:
        case 5:
        case 6: {  // 6: the name comes from the input too (unknown names may create user cvars)
            const std::string_view name = op % 12u == 6 ? in.chunk8() : std::string_view(c.name());
            const CvarSource source = kSources[in.below(5)];
            consume(cvar_set(name, in.chunk8(), source));
            return source == CvarSource::Code;
        }
        case 7: {
            const std::string_view name = in.chunk8();
            const std::string_view value = in.chunk8();
            Cvar* user = cvar_create_user(name, value, in.boolean() ? CVAR_ARCHIVE : 0u);
            if (!user) break;
            check(cvar_find(name) == user);
            check_cvar(*user);
            break;
        }
        case 8: cvar_set_cheats_allowed(in.boolean()); break;
        case 9: cvar_set_replicated_locked(in.boolean()); break;
        case 10: check_archive(); break;
        default: {  // setting the current text again is not a change
            const u32 before = c.modified_count();
            char copy[Cvar::kMaxValueLength];
            str_copy(copy, sizeof(copy), c.view());
            c.set(copy);
            check(c.modified_count() == before);
            break;
        }
    }
    return true;
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***) { return init_logging(); }

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    Reader in(data, size);
    for (int ops = 0; ops < 1024 && !in.empty(); ++ops) {
        char saved[Cvar::kMaxValueLength];
        str_copy(saved, sizeof(saved), fz_ro.view());
        const bool may_change = run_operation(in);
        for (const Cvar* v : kCvars) check_cvar(*v);
        check(may_change || fz_ro.view() == saved);
    }
    check_archive();
    cvar_destroy_user_cvars();
    cvar_set_cheats_allowed(false);
    cvar_set_replicated_locked(false);
    cvar_reset_all();
    return 0;
}
