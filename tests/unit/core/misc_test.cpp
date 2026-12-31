// Tests for rng, time, string_util, result, cmdline, log and profile.
#include <doctest.h>

#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "core_test_util.h"
#include "engine/core/cmd.h"
#include "engine/core/cmdline.h"
#include "engine/core/log.h"
#include "engine/core/os.h"
#include "engine/core/profile.h"
#include "engine/core/result.h"
#include "engine/core/rng.h"
#include "engine/core/string_util.h"
#include "engine/core/time.h"

using namespace grim;

// ---- RNG ----

TEST_CASE("PCG32 and SplitMix64 match their reference sequences") {
    Pcg32 pcg(42u, 54u);  // the PCG32 demo's seed and stream
    const u32 expected[6] = {0xa15c02b7u, 0x7b47f409u, 0xba1d3330u, 0x83d2f293u, 0xbfa4784bu, 0xcbed606eu};
    for (const u32 e : expected) CHECK(pcg.next() == e);
    SplitMix64 sm(0);
    CHECK(sm.next() == 0xe220a8397b1dcdafull);
}

TEST_CASE("Rng streams and ranges") {
    Rng base = rng_stream(1234, 7, 99);
    Rng others[] = {rng_stream(1234, 7, 99), rng_stream(1234, 7, 100), rng_stream(1234, 8, 99),
                    rng_stream(1235, 7, 99)};
    int same[4] = {};
    for (int i = 0; i < 1000; ++i) {
        const u32 v = base.next_u32();
        for (int k = 0; k < 4; ++k) same[k] += others[k].next_u32() == v;
    }
    CHECK(same[0] == 1000);  // the same key gives the same stream, every other key another one
    for (int k = 1; k < 4; ++k) CHECK(same[k] < 3);

    Rng r(5);
    bool hit_lo = false, hit_hi = false;
    f64 sum = 0;
    for (int i = 0; i < 20000; ++i) {
        const i32 v = r.range_i32(-3, 3);
        REQUIRE(std::abs(v) <= 3);
        hit_lo |= v == -3;
        hit_hi |= v == 3;
        const f32 f = r.next_f32();
        REQUIRE((f >= 0.0f && f < 1.0f));
        sum += f;
        const f32 g = r.range_f32(10.0f, 20.0f);
        REQUIRE((g >= 10.0f && g < 20.0f));
    }
    CHECK((hit_lo && hit_hi));
    CHECK(sum / 20000.0 == doctest::Approx(0.5).epsilon(0.02));
    CHECK(r.range_i32(5, 5) == 5);
    CHECK(r.range_i32(5, 1) == 5);
    (void)r.range_i32(-2147483647 - 1, 2147483647);  // the full range does not overflow
}

// ---- Time ----

TEST_CASE("the system's random numbers differ from call to call") {
    u64 seen[4] = {};
    for (u64& n : seen) REQUIRE(os_random_u64(&n));
    for (u32 i = 0; i < 4; ++i) {
        for (u32 k = 0; k < i; ++k) CHECK(seen[i] != seen[k]);
    }
}

TEST_CASE("monotonic clock, stopwatch and sleeping") {
    Stopwatch sw;
    sleep_ms(2);
    CHECK(sw.elapsed_ms() >= 1.5);
    CHECK(sw.restart() > 0.0);
    for (const f64 spin : {0.0, 0.001, 0.01}) {
        sw.start();
        sleep_precise(0.003, spin);
        CHECK(sw.elapsed_seconds() >= 0.003);
    }
}

TEST_CASE("FixedTimestep accumulates, steps and clamps") {
    const auto steps = [](FixedTimestep& ts) {
        int n = 0;
        while (ts.step()) ++n;
        return n;
    };
    FixedTimestep ts;
    ts.accumulate(kTickSeconds * 2.5);
    CHECK(steps(ts) == 2);
    CHECK(ts.alpha() == doctest::Approx(0.5f));
    CHECK(ts.tick() == 2);
    ts.accumulate(-1.0);  // ignored
    ts.accumulate(std::nan(""));
    CHECK(ts.alpha() == doctest::Approx(0.5f));
    ts.reset();
    CHECK(ts.tick() == 0);
    CHECK(steps(ts) == 0);
    ts.accumulate(10.0);  // hitch: clamped to 0.25 s = 16 ticks
    CHECK(steps(ts) == 16);

    FixedTimestep fast(1.0 / 128.0);
    fast.accumulate(1.0 / 64.0);
    CHECK(steps(fast) == 2);
}

// Regression: a listen server that consumes at most 8 ticks per frame fast-forwarded its backlog later.
TEST_CASE("FixedTimestep drops a backlog but keeps the partial step") {
    FixedTimestep ts;
    CHECK(ts.drop_whole_steps() == 0);
    ts.accumulate(kTickSeconds * 10.25);
    CHECK(ts.step());
    CHECK(ts.drop_whole_steps() == 9);
    CHECK_FALSE(ts.step());
    CHECK(ts.alpha() == doctest::Approx(0.25f));
    CHECK(ts.tick() == 1);  // dropped steps are not ticks
}

// ---- String utilities ----

TEST_CASE("fixed-buffer string helpers") {
    char buf[8];
    CHECK(str_copy(buf, sizeof(buf), "hello world") == 7);
    CHECK(std::string(buf) == "hello w");
    CHECK(str_copy(buf, sizeof(buf), "hi") == 2);
    CHECK(str_append(buf, sizeof(buf), " there") == 7);
    CHECK(std::string(buf) == "hi ther");
    CHECK(str_format(buf, sizeof(buf), "%d-%s", 42, "abcdef") == 7);
    CHECK(std::string(buf) == "42-abcd");
    CHECK(str_copy(nullptr, 0, "x") == 0);

    char f[32];
    str_format_float(f, sizeof(f), 0.1f);
    CHECK(std::string(f) == "0.1");
    str_format_float(f, sizeof(f), 1.0f / 3.0f);
    f32 back = 0;
    REQUIRE(parse_f32(f, &back));
    CHECK(back == 1.0f / 3.0f);

    CHECK(str_equal("sv_gravity", "sv_gravity"));
    CHECK_FALSE(str_equal("Sv_Gravity", "sv_gravity"));
    CHECK(str_iequal("Sv_Gravity", "sv_gravity"));
    CHECK_FALSE(str_iequal("sv_gravity", "sv_gravit"));
    CHECK(str_starts_with("developer", "dev"));
    CHECK_FALSE(str_starts_with("dev", "developer"));
    CHECK(str_istarts_with("Developer", "dev"));
    CHECK(str_iends_with("MAP.GBSP", ".gbsp"));
    CHECK(str_icontains("Prints MEMORY usage", "memory"));
    CHECK(str_icompare("abc", "ABD") < 0);
    CHECK(str_icompare("b", "A") > 0);
    CHECK(str_icompare("ab", "AB") == 0);
    CHECK(str_icompare("ab", "ABC") < 0);
    CHECK(str_common_prefix_length("cmd_test_var", "CMD_TEST_mode") == 9);
    char lower[] = "MiXeD";
    str_to_lower(lower);
    CHECK(std::string(lower) == "mixed");
    CHECK(trim("  \t x y \n") == "x y");
    CHECK(trim("") == "");
}

TEST_CASE("strict number parsing") {
    const struct {
        const char* text;
        bool ok;
        i32 value;
    } ints[] = {{"42", true, 42},         {"-2147483648", true, -2147483647 - 1},
                {"+7", true, 7},          {"0x1F", true, 31},
                {"2147483648", false, 0}, {"12abc", false, 0},
                {" 1", false, 0},         {"", false, 0},
                {"-", false, 0}};
    for (const auto& c : ints) {
        CAPTURE(c.text);
        i32 i = 0;
        CHECK(parse_i32(c.text, &i) == c.ok);
        if (c.ok) CHECK(i == c.value);
    }
    u32 u = 0;
    CHECK(parse_u32("4294967295", &u));
    CHECK_FALSE(parse_u32("-1", &u));
    u64 big = 0;
    CHECK(parse_u64("18446744073709551615", &big));
    CHECK(big == ~u64{0});

    const struct {
        const char* text;
        bool ok;
        f32 value;
    } floats[] = {{"3.5", true, 3.5f}, {"-1e3", true, -1000.0f}, {"+.25", true, 0.25f},
                  {"5", true, 5.0f},   {"inf", false, 0},        {"nan", false, 0},
                  {"1e999", false, 0}, {"1.0f", false, 0},       {"+-1", false, 0}};
    for (const auto& c : floats) {
        CAPTURE(c.text);
        f32 f = 0;
        CHECK(parse_f32(c.text, &f) == c.ok);
        if (c.ok) CHECK(f == c.value);
    }
    f64 d = 0;
    CHECK(parse_f64("0.1", &d));
    CHECK(d == 0.1);

    bool b = false;
    CHECK((parse_bool("TRUE", &b) && b));
    CHECK((parse_bool("off", &b) && !b));
    CHECK_FALSE(parse_bool("maybe", &b));
}

TEST_CASE("TextBuilder") {
    TextBuilder text;
    CHECK(std::string(text.c_str()).empty());
    text.append("seta ");
    text.appendf("%s %d", "x", 5);
    text.append_char('\n');
    CHECK(std::string(text.c_str()) == "seta x 5\n");
    text.clear();
    for (const char* word : {"plain", "two words", "", "a;b", "line1\nline2\r"}) {
        text.append_quoted_if_needed(word);
        text.append_char(' ');
    }
    CHECK(text.view() == "plain \"two words\" \"\" \"a;b\" \"line1 line2 \" ");
    const std::string long_text(10000, 'q');
    text.appendf("%s", long_text.c_str());
    CHECK(text.size() > 10000);
}

TEST_CASE("Tokenizer lexes punctuation, quotes, comments and lines") {
    Tokenizer tok("key { \"quoted value\" 12 }// comment\n/* multi\nline */ next[1]");
    const struct {
        const char* text;
        u32 line;
        bool newline_before;
    } tokens[] = {{"key", 1, true}, {"{", 1, false}, {"quoted value", 1, false},
                  {"12", 1, false}, {"}", 1, false}, {"next", 3, true},
                  {"[", 3, false},  {"1", 3, false}, {"]", 3, false}};
    Token t;
    for (const auto& expected : tokens) {
        CAPTURE(expected.text);
        REQUIRE(tok.peek(&t));
        CHECK(t.text == expected.text);
        REQUIRE(tok.next(&t));
        CHECK(t.text == expected.text);
        CHECK(t.line == expected.line);
        CHECK(t.newline_before == expected.newline_before);
        CHECK(t.quoted == (t.text == "quoted value"));
    }
    CHECK(t.is_punct(']'));
    CHECK_FALSE(tok.next(&t));
    CHECK(tok.at_end());
    CHECK_FALSE(tok.has_error());

    Tokenizer bad("x \"unterminated");
    REQUIRE(bad.next(&t));
    CHECK_FALSE(bad.next(&t));
    CHECK(bad.has_error());

    Tokenizer glued("word/*c*/next//end");  // a comment ends a word
    for (const char* expected : {"word", "next"}) {
        REQUIRE(glued.next(&t));
        CHECK(t.text == expected);
    }
    CHECK_FALSE(glued.next(&t));

    TokenizerConfig escapes;
    escapes.quote_escapes = true;
    Tokenizer esc("\"say \\\"hi\\\" \\\\ ok\"", escapes);
    REQUIRE(esc.next(&t));
    CHECK(t.has_escapes);
    char out[32];
    CHECK(token_unescape(t.text, out, sizeof(out)) == 13);
    CHECK(std::string(out) == "say \"hi\" \\ ok");

    TokenizerConfig plain;
    plain.punctuation = "";
    plain.comments = false;
    Tokenizer raw("a{b}//c", plain);
    REQUIRE(raw.next(&t));
    CHECK(t.text == "a{b}//c");
}

// ---- Result / Status ----

namespace {
Result<int> parse_positive(int v) {
    if (v <= 0) return make_error(ErrorCode::InvalidArgument, "value %d is not positive", v);
    return v * 2;
}
Status check_twice(int v) {
    GRIM_TRY(parse_positive(v));
    GRIM_TRY(parse_positive(v - 1));
    return {};
}
}  // namespace

TEST_CASE("Result and Status") {
    const Result<int> ok = parse_positive(4);
    CHECK(ok.ok());
    CHECK(*ok == 8);
    CHECK(ok.code() == ErrorCode::None);
    const Result<int> bad = parse_positive(-1);
    CHECK_FALSE(bad.ok());
    CHECK(bad.error().code == ErrorCode::InvalidArgument);
    CHECK(std::string(bad.error().message) == "value -1 is not positive");

    CHECK(check_twice(5).ok());
    const Status s = check_twice(1);
    REQUIRE_FALSE(s.ok());
    const Error ctx = error_with_context(s.error(), "loading items.gdf");
    CHECK(std::string(ctx.message) == "loading items.gdf: value 0 is not positive");
    CHECK(make_error(ErrorCode::None, "x").code == ErrorCode::Internal);  // never reads as success

    Result<std::string> str = std::string("grimoire");
    const Result<std::string> copy = str;
    CHECK(copy.value() == "grimoire");
    CHECK(std::move(str).value() == "grimoire");

    const std::string long_message(400, 'm');
    const Error truncated = make_error(ErrorCode::Io, "%s", long_message.c_str());
    CHECK(std::strlen(truncated.message) == sizeof(truncated.message) - 1);

    grim_test::AssertCapture asserts;
    grim_test::LogCapture log;
    (void)bad.value();
    CHECK(asserts.failures() >= 1);
    CHECK(log.contains("value -1 is not positive"));
}

// ---- Command line ----

TEST_CASE("command line flags, values and +commands") {
    // The last commands hold characters that would split or end them in the command buffer.
    const char* argv[] = {"spellstrike", "-dev", "-basedir", "../base",      "+map",  "gb_sandbox", "-width",
                          "1280",        "+set", "name",     "Two Words",    "+bind", "x",          "-5",
                          "+set",        "name", "x\nquit",  "+echo\r\nmap", "a\"b"};
    cmdline_init(static_cast<int>(std::size(argv)), argv);
    CHECK(cmdline_has("-DEV"));
    CHECK_FALSE(cmdline_has("-nosound"));
    CHECK(std::string(cmdline_value("-basedir")) == "../base");
    CHECK(cmdline_value("-dev") == nullptr);  // followed by another flag
    CHECK(cmdline_int("-width", 0) == 1280);
    CHECK(cmdline_int("-height", 720) == 720);

    TextBuilder text;
    cmdline_plus_commands(text);
    CHECK(text.view() == "map gb_sandbox\nset name \"Two Words\"\nbind x -5\nset name \"x quit\"\necho  map \"a'b\"\n");
    cmdline_init(0, nullptr);
    CHECK_FALSE(cmdline_has("-dev"));
}

// ---- Logging and profiling ----

TEST_CASE("log levels, developer gating and truncation") {
    grim_test::LogCapture log;
    log_info("info %d\n", 1);
    log_debug("debug hidden");
    CHECK(log.lines == std::vector<std::string>{"info 1"});  // without the trailing newline
    CHECK_FALSE(log_enabled(LogLevel::Debug));
    cmd_execute_string("developer 1");
    log_debug("debug shown");
    CHECK(log.contains("debug shown"));
    cmd_execute_string("developer 0");

    log_set_min_level(LogLevel::Warn);
    log_info("suppressed info");
    log_warn("kept warning");
    CHECK_FALSE(log.contains("suppressed info"));
    CHECK(log.contains("kept warning"));
    log_set_min_level(LogLevel::Info);

    const std::string huge(kLogMaxMessage * 2, 'z');
    log.clear();
    log_info("%s", huge.c_str());
    REQUIRE(log.lines.size() == 1);
    CHECK(log.lines[0].size() == kLogMaxMessage - 1);
    CHECK(log.lines[0].ends_with("z..."));
}

TEST_CASE("log file sink and duplicate sinks") {
    grim_test::LogCapture log;
    const std::filesystem::path path =
        std::filesystem::temp_directory_path() / ("grim_core_log_test_" + std::to_string(time_nanoseconds()) + ".txt");
    REQUIRE(log_open_file(path.string().c_str()));
    log_warn("to the file");
    log_close_file();
    std::ifstream in(path);
    const std::string content{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    in.close();
    std::filesystem::remove(path);
    CHECK(content.find("W: to the file") != std::string::npos);
    CHECK_FALSE(log_open_file("/nonexistent_dir_grim/x/y.txt"));

    const auto sink = [](LogLevel, const char*, void*) {};
    CHECK(log_add_sink(sink, nullptr));
    CHECK_FALSE(log_add_sink(sink, nullptr));
    log_remove_sink(sink, nullptr);
}

TEST_CASE("profile counters accumulate per frame") {
    static ProfileCounter counter("test_counter");
    { GRIM_PROFILE_COUNTER(counter); }
    counter.add_nanoseconds(2'000'000);
    profile_counters_end_frame();
    CHECK(counter.last_calls() == 2);
    CHECK(counter.last_ms() >= 2.0);
    CHECK(counter.average_ms() > 0.0);
    profile_counters_end_frame();
    CHECK(counter.last_ms() == 0.0);
    CHECK(counter.last_calls() == 0);

    grim_test::LogCapture log;
    cmd_execute_string("profile_counters");
    CHECK(log.contains("test_counter"));
}
