// Regression tests for engine/core defects found by the fuzz targets in
// tests/fuzz (the minimised crashing inputs are in tests/fuzz/regressions/;
// these tests state the fixed behaviour directly).
#include <doctest.h>

#include <cstring>
#include <string>

#include <limits>

#include "engine/core/bitstream.h"
#include "engine/core/cmd.h"
#include "engine/core/cmdline.h"
#include "engine/core/cvar.h"
#include "engine/core/math_scalar.h"
#include "engine/core/string_util.h"

using namespace grim;

// grim_fuzz_bitstream: ByteReader(nullptr, 0).read_cstring() passed a null
// pointer to memchr (UB; UBSan nonnull-attribute). A reader over a missing or
// empty file must simply fail.
TEST_CASE("fuzz regression: read_cstring on an empty or exhausted ByteReader") {
    ByteReader none(nullptr, 0);
    CHECK(none.read_cstring().empty());
    CHECK(none.has_error());
    CHECK(none.tell() == 0);

    const char text[] = {'a', 'b', '\0'};
    ByteReader r(text, sizeof(text));
    CHECK(r.read_cstring() == "ab");
    CHECK_FALSE(r.has_error());
    CHECK(r.at_end());
    CHECK(r.read_cstring().empty());  // nothing left: error, no read past the end
    CHECK(r.has_error());
    CHECK(r.tell() == r.size());
}

// grim_fuzz_cmdline: a line break inside a '+command' word or argument split
// one command into several when the text reached the command buffer (which
// splits at newlines even inside quotes), e.g. `+set name "x<LF>quit"`.
TEST_CASE("fuzz regression: +command text never contains line breaks inside a command") {
    const char* argv[] = {"spellstrike", "+set", "name", "x\nquit", "+echo\r\nmap", "a\"b", "+say", "two words"};
    cmdline_init(static_cast<int>(sizeof(argv) / sizeof(argv[0])), argv);
    TextBuilder text;
    cmdline_plus_commands(text);
    CHECK(text.view() == "set name \"x quit\"\necho  map \"a'b\"\nsay \"two words\"\n");
    cmdline_init(0, nullptr);

    TextBuilder q;
    q.append_quoted_if_needed("line1\nline2\r");
    CHECK(q.view() == "\"line1 line2 \"");
}

// Fuzz targets reset user-created cvars between inputs; the pool must be
// reusable and the names gone afterwards.
TEST_CASE("cvar_destroy_user_cvars empties the user cvar pool") {
    cvar_destroy_user_cvars();  // whatever earlier tests left in the pool (256 slots)
    for (int round = 0; round < 3; ++round) {
        for (int i = 0; i < 200; ++i) {
            const std::string name = "fuzzreg_user_" + std::to_string(i);
            REQUIRE(cvar_create_user(name, "1") != nullptr);
        }
        CHECK(cvar_find("fuzzreg_user_0") != nullptr);
        cvar_destroy_user_cvars();
        CHECK(cvar_find("fuzzreg_user_0") == nullptr);
        CHECK(cvar_find("fuzzreg_user_199") == nullptr);
    }
    CHECK(cvar_find("developer") != nullptr);  // engine cvars stay
    // `set` creates user cvars again after a reset.
    cmd_execute_string("set fuzzreg_again 5", CmdSource::Console);
    REQUIRE(cvar_find("fuzzreg_again") != nullptr);
    CHECK(cvar_find("fuzzreg_again")->i() == 5);
    cvar_destroy_user_cvars();
    CHECK(cvar_find("fuzzreg_again") == nullptr);
}

// grim_fuzz_bitstream: quantize_range with an infinite bound computed t = inf /
// inf = NaN and converted it to an integer (UB; Clang UBSan float-cast-overflow).
// Infinite ranges now quantise to 0; finite results are unchanged.
TEST_CASE("fuzz regression: quantize_range with infinite bounds") {
    const f32 inf = std::numeric_limits<f32>::infinity();
    CHECK(quantize_range(1.0f, -inf, inf, 8) == 0);
    CHECK(quantize_range(-inf, -inf, 0.0f, 16) == 0);
    CHECK(quantize_range(5.0f, 0.0f, inf, 31) == 0);
    CHECK(quantize_range(0.5f, 0.0f, 1.0f, 8) == 128);  // finite ranges as before
    CHECK(quantize_range(-3.0f, 0.0f, 1.0f, 8) == 0);
    CHECK(quantize_range(3.0f, 0.0f, 1.0f, 8) == 255);

    u8 buffer[8] = {};
    BitWriter w(buffer, sizeof(buffer));
    w.write_quantized(2.0f, -inf, inf, 12);
    CHECK_FALSE(w.overflowed());
    BitReader r(buffer, w.bytes_written());
    CHECK(r.read_bits(12) == 0);
}

// fuzz_replay_cmd (portable driver, GCC UBSan): CmdArgs::tokenize of an empty
// view holding nullptr called memcpy(dst, nullptr, 0) (UB, nonnull-attribute).
TEST_CASE("fuzz regression: tokenize an empty null view") {
    CmdArgs args;
    CHECK(args.tokenize(std::string_view()));
    CHECK(args.argc() == 0);
    CHECK(args.line().empty());
    cmd_execute_string(std::string_view(), CmdSource::Console);  // nothing to run, no UB
}
