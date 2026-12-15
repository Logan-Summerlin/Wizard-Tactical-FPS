// Tests for rng, time, jobs, string_util, result, cmdline, log and profile.
#include <doctest.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "core_test_util.h"
#include "engine/core/cmd.h"
#include "engine/core/cmdline.h"
#include "engine/core/jobs.h"
#include "engine/core/log.h"
#include "engine/core/profile.h"
#include "engine/core/result.h"
#include "engine/core/rng.h"
#include "engine/core/string_util.h"
#include "engine/core/time.h"

using namespace grim;

// ---------------------------------------------------------------------------
// RNG
// ---------------------------------------------------------------------------

TEST_CASE("PCG32 matches the reference sequence") {
    // Reference output of the PCG32 demo (seed 42, stream 54).
    Pcg32 pcg(42u, 54u);
    const u32 expected[6] = {0xa15c02b7u, 0x7b47f409u, 0xba1d3330u, 0x83d2f293u, 0xbfa4784bu, 0xcbed606eu};
    for (u32 e : expected) CHECK(pcg.next() == e);
}

TEST_CASE("Rng ranges and determinism") {
    Rng a = rng_stream(1234, 7, 99);
    Rng b = rng_stream(1234, 7, 99);
    for (int i = 0; i < 1000; ++i) REQUIRE(a.next_u32() == b.next_u32());

    // Different keys give different streams.
    Rng c = rng_stream(1234, 7, 100);
    Rng d = rng_stream(1234, 8, 99);
    Rng e = rng_stream(1235, 7, 99);
    Rng base = rng_stream(1234, 7, 99);
    int same_c = 0, same_d = 0, same_e = 0;
    for (int i = 0; i < 100; ++i) {
        const u32 v = base.next_u32();
        same_c += c.next_u32() == v;
        same_d += d.next_u32() == v;
        same_e += e.next_u32() == v;
    }
    CHECK(same_c < 3);
    CHECK(same_d < 3);
    CHECK(same_e < 3);

    Rng r(5);
    bool hit_lo = false, hit_hi = false;
    double sum = 0;
    for (int i = 0; i < 20000; ++i) {
        const i32 v = r.range_i32(-3, 3);
        REQUIRE(v >= -3);
        REQUIRE(v <= 3);
        hit_lo |= v == -3;
        hit_hi |= v == 3;
        const f32 f = r.next_f32();
        REQUIRE(f >= 0.0f);
        REQUIRE(f < 1.0f);
        sum += f;
        const f32 g = r.range_f32(10.0f, 20.0f);
        REQUIRE(g >= 10.0f);
        REQUIRE(g < 20.0f);
    }
    CHECK(hit_lo);
    CHECK(hit_hi);
    CHECK(sum / 20000.0 == doctest::Approx(0.5).epsilon(0.02));
    CHECK(r.range_i32(5, 5) == 5);
    CHECK(r.range_i32(5, 1) == 5);
    const i32 full = r.range_i32(-2147483647 - 1, 2147483647);
    GRIM_UNUSED(full);
    SplitMix64 sm(0);
    CHECK(sm.next() == 0xe220a8397b1dcdafull);  // SplitMix64 reference, seed 0
}

// ---------------------------------------------------------------------------
// Time
// ---------------------------------------------------------------------------

TEST_CASE("monotonic clock and stopwatch") {
    const f64 t0 = time_seconds();
    const u64 n0 = time_nanoseconds();
    Stopwatch sw;
    sleep_ms(2);
    CHECK(time_seconds() >= t0);
    CHECK(time_nanoseconds() > n0);
    CHECK(sw.elapsed_ms() >= 1.5);
    const f64 lap = sw.restart();
    CHECK(lap > 0.0);
    CHECK(sw.elapsed_seconds() < lap + 1.0);
    const u64 before = time_nanoseconds();
    sleep_precise(0.003);
    CHECK(time_nanoseconds() - before >= 3'000'000u);
}

TEST_CASE("FixedTimestep accumulates, steps and clamps") {
    FixedTimestep ts;
    CHECK(ts.step_seconds() == kTickSeconds);
    ts.accumulate(kTickSeconds * 2.5);
    int steps = 0;
    while (ts.step()) ++steps;
    CHECK(steps == 2);
    CHECK(ts.alpha() == doctest::Approx(0.5f));
    CHECK(ts.tick() == 2);

    ts.accumulate(10.0);  // hitch: clamped to 0.25 s = 16 ticks
    steps = 0;
    while (ts.step()) ++steps;
    CHECK(steps == 16);
    ts.accumulate(-1.0);  // ignored
    ts.accumulate(std::nan(""));
    CHECK(ts.alpha() >= 0.0f);
    CHECK(ts.alpha() < 1.0f);
    ts.reset();
    CHECK(ts.tick() == 0);
    CHECK_FALSE(ts.step());

    FixedTimestep fast(1.0 / 128.0);
    fast.accumulate(1.0 / 64.0);
    CHECK(fast.step());
    CHECK(fast.step());
    CHECK_FALSE(fast.step());
}

// Regression (review of the game client): the listen server consumes at most
// 8 ticks per frame of up to 0.25 s, so below ~8 FPS the backlog grew without
// bound and was fast-forwarded later. drop_whole_steps() discards it.
TEST_CASE("FixedTimestep drops a backlog but keeps the partial step") {
    FixedTimestep ts;
    CHECK(ts.drop_whole_steps() == 0);
    for (int frame = 0; frame < 4; ++frame) {
        ts.accumulate(0.25);  // 16 ticks per frame, 8 consumed
        for (int i = 0; i < 8; ++i) (void)ts.step();
    }
    CHECK(ts.accumulator() >= 32 * kTickSeconds - 1e-9);  // the backlog the client had
    ts.accumulate(kTickSeconds * 0.25);
    CHECK(ts.drop_whole_steps() == 32);
    CHECK_FALSE(ts.step());
    CHECK(ts.alpha() == doctest::Approx(0.25f));
    CHECK(ts.tick() == 32);  // dropped steps are not ticks
}

// ---------------------------------------------------------------------------
// Jobs
// ---------------------------------------------------------------------------

namespace {
void add_one(void* user) { static_cast<std::atomic<int>*>(user)->fetch_add(1); }
}  // namespace

TEST_CASE("jobs run inline without workers") {
    jobs_init(0);
    CHECK(jobs_worker_count() == 0);
    std::atomic<int> value{0};
    JobCounter counter;
    jobs_submit(add_one, &value, &counter);
    CHECK(value.load() == 1);  // already ran
    CHECK(counter.done());
    jobs_wait(&counter);
    std::vector<int> data(1000, 1);
    jobs_parallel_for(
        static_cast<u32>(data.size()), 64,
        [](u32 begin, u32 end, void* user) {
            auto& d = *static_cast<std::vector<int>*>(user);
            for (u32 i = begin; i < end; ++i) d[i] *= 2;
        },
        &data);
    for (int v : data) REQUIRE(v == 2);
}

TEST_CASE("jobs with workers: submit, wait and parallel_for") {
    jobs_init(3);
    CHECK(jobs_worker_count() == 3);
    std::atomic<int> value{0};
    JobCounter counter;
    for (int i = 0; i < 500; ++i) jobs_submit(add_one, &value, &counter);
    jobs_wait(&counter);
    CHECK(value.load() == 500);
    CHECK(counter.done());

    // Every index is visited exactly once.
    const u32 count = 100003;
    std::vector<std::atomic<u8>> visits(count);
    for (auto& v : visits) v.store(0);
    jobs_parallel_for(
        count, 0,
        [](u32 begin, u32 end, void* user) {
            auto& vis = *static_cast<std::vector<std::atomic<u8>>*>(user);
            for (u32 i = begin; i < end; ++i) vis[i].fetch_add(1);
        },
        &visits);
    bool all_once = true;
    for (auto& v : visits) all_once &= v.load() == 1;
    CHECK(all_once);

    // Sum reduction with uneven batches.
    std::atomic<u64> sum{0};
    jobs_parallel_for(
        1000, 7,
        [](u32 begin, u32 end, void* user) {
            u64 local = 0;
            for (u32 i = begin; i < end; ++i) local += i;
            static_cast<std::atomic<u64>*>(user)->fetch_add(local);
        },
        &sum);
    CHECK(sum.load() == 999u * 1000u / 2u);

    // Nested submission from a job.
    struct Nested {
        std::atomic<int> value{0};
        JobCounter inner;
    } nested;
    JobCounter outer;
    jobs_submit(
        [](void* user) {
            auto& n = *static_cast<Nested*>(user);
            for (int i = 0; i < 10; ++i) jobs_submit(add_one, &n.value, &n.inner);
            jobs_wait(&n.inner);
        },
        &nested, &outer);
    jobs_wait(&outer);
    CHECK(nested.value.load() == 10);

    CHECK(jobs_thread_index() == 0);
    jobs_shutdown();
    CHECK(jobs_worker_count() == 0);
    CHECK(jobs_default_worker_count() >= 0);
}

// ---------------------------------------------------------------------------
// String utilities
// ---------------------------------------------------------------------------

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
    str_format_float(f, sizeof(f), 800.0f);
    CHECK(std::string(f) == "800");
    str_format_float(f, sizeof(f), 1.0f / 3.0f);
    f32 back = 0;
    REQUIRE(parse_f32(f, &back));
    CHECK(back == 1.0f / 3.0f);

    CHECK(str_iequal("Sv_Gravity", "sv_gravity"));
    CHECK_FALSE(str_iequal("sv_gravity", "sv_gravit"));
    CHECK(str_istarts_with("Developer", "dev"));
    CHECK(str_ends_with("map.gbsp", ".gbsp"));
    CHECK(str_iends_with("MAP.GBSP", ".gbsp"));
    CHECK(str_icontains("Prints MEMORY usage", "memory"));
    CHECK(str_icompare("abc", "ABD") < 0);
    CHECK(str_icompare("b", "A") > 0);
    CHECK(str_icompare("ab", "AB") == 0);
    CHECK(str_common_prefix_length("cmd_test_var", "CMD_TEST_mode") == 9);
    char lower[] = "MiXeD";
    str_to_lower(lower);
    CHECK(std::string(lower) == "mixed");
    CHECK(trim("  \t x y \n") == "x y");
    CHECK(trim("") == "");
}

TEST_CASE("strict number parsing") {
    i32 i = 0;
    CHECK(parse_i32("42", &i));
    CHECK(i == 42);
    CHECK(parse_i32("-2147483648", &i));
    CHECK(i == -2147483647 - 1);
    CHECK(parse_i32("+7", &i));
    CHECK(i == 7);
    CHECK(parse_i32("0x1F", &i));
    CHECK(i == 31);
    CHECK_FALSE(parse_i32("2147483648", &i));
    CHECK_FALSE(parse_i32("12abc", &i));
    CHECK_FALSE(parse_i32(" 1", &i));
    CHECK_FALSE(parse_i32("", &i));
    CHECK_FALSE(parse_i32("-", &i));
    u32 u = 0;
    CHECK(parse_u32("4294967295", &u));
    CHECK_FALSE(parse_u32("-1", &u));
    u64 big = 0;
    CHECK(parse_u64("18446744073709551615", &big));
    i64 sbig = 0;
    CHECK(parse_i64("-9223372036854775808", &sbig));

    f32 f = 0;
    CHECK(parse_f32("3.5", &f));
    CHECK(f == 3.5f);
    CHECK(parse_f32("-1e3", &f));
    CHECK(f == -1000.0f);
    CHECK(parse_f32("+.25", &f));
    CHECK(f == 0.25f);
    CHECK(parse_f32("5", &f));
    CHECK_FALSE(parse_f32("inf", &f));
    CHECK_FALSE(parse_f32("nan", &f));
    CHECK_FALSE(parse_f32("1e999", &f));
    CHECK_FALSE(parse_f32("1.0f", &f));
    CHECK_FALSE(parse_f32("+-1", &f));
    f64 d = 0;
    CHECK(parse_f64("0.1", &d));
    CHECK(d == 0.1);

    bool b = false;
    CHECK(parse_bool("TRUE", &b));
    CHECK(b);
    CHECK(parse_bool("off", &b));
    CHECK_FALSE(b);
    CHECK_FALSE(parse_bool("maybe", &b));
}

TEST_CASE("TextBuilder") {
    TextBuilder text;
    CHECK(text.empty());
    CHECK(std::string(text.c_str()).empty());
    text.append("seta ");
    text.appendf("%s %d", "x", 5);
    text.append_char('\n');
    CHECK(std::string(text.c_str()) == "seta x 5\n");
    CHECK(text.size() == 9);
    text.clear();
    text.append_quoted_if_needed("plain");
    text.append_char(' ');
    text.append_quoted_if_needed("two words");
    text.append_char(' ');
    text.append_quoted_if_needed("");
    text.append_char(' ');
    text.append_quoted_if_needed("a;b");
    CHECK(text.view() == "plain \"two words\" \"\" \"a;b\"");
    std::string long_text(10000, 'q');
    text.appendf("%s", long_text.c_str());
    CHECK(text.size() > 10000);
}

TEST_CASE("Tokenizer lexes punctuation, quotes, comments and lines") {
    const char* src = "key { \"quoted value\" 12 }// comment\n/* multi\nline */ next[1]\nlast";
    Tokenizer tok(src);
    Token t;
    REQUIRE(tok.next(&t));
    CHECK(t.text == "key");
    CHECK(t.newline_before);  // start of text counts as a new line
    CHECK(t.line == 1);
    REQUIRE(tok.next(&t));
    CHECK(t.is_punct('{'));
    REQUIRE(tok.next(&t));
    CHECK(t.quoted);
    CHECK(t.text == "quoted value");
    REQUIRE(tok.peek(&t));
    CHECK(t.text == "12");
    REQUIRE(tok.next(&t));
    CHECK(t.text == "12");
    CHECK_FALSE(t.newline_before);
    CHECK(tok.expect("}"));
    REQUIRE(tok.next(&t));
    CHECK(t.text == "next");
    CHECK(t.line == 3);
    CHECK(t.newline_before);
    REQUIRE(tok.next(&t));
    CHECK(t.is_punct('['));
    REQUIRE(tok.next(&t));
    CHECK(t.text == "1");
    tok.skip_line();
    REQUIRE(tok.next(&t));
    CHECK(t.text == "last");
    CHECK(t.line == 4);
    CHECK_FALSE(tok.next(&t));
    CHECK(tok.at_end());
    CHECK_FALSE(tok.has_error());

    Tokenizer bad("x \"unterminated");
    REQUIRE(bad.next(&t));
    CHECK_FALSE(bad.next(&t));
    CHECK(bad.has_error());
    Tokenizer wrong("a b");
    CHECK_FALSE(wrong.expect("b"));
    CHECK(std::string(wrong.error()).find("expected 'b'") != std::string::npos);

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

// ---------------------------------------------------------------------------
// Result / Status
// ---------------------------------------------------------------------------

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
    Result<int> ok = parse_positive(4);
    CHECK(ok.ok());
    CHECK(static_cast<bool>(ok));
    CHECK(ok.value() == 8);
    CHECK(*ok == 8);
    CHECK(ok.code() == ErrorCode::None);
    Result<int> bad = parse_positive(-1);
    CHECK_FALSE(bad.ok());
    CHECK(bad.error().code == ErrorCode::InvalidArgument);
    CHECK(std::string(bad.error().message) == "value -1 is not positive");
    CHECK(bad.value_or(7) == 7);

    CHECK(check_twice(5).ok());
    const Status s = check_twice(1);
    CHECK_FALSE(s.ok());
    CHECK(std::string(s.error().message) == "value 0 is not positive");
    CHECK(Status::success().ok());
    CHECK(make_error(ErrorCode::None, "x").code == ErrorCode::Internal);  // never reads as success
    const Error ctx = error_with_context(s.error(), "loading items.gdf");
    CHECK(std::string(ctx.message) == "loading items.gdf: value 0 is not positive");
    CHECK(std::string(error_code_name(ErrorCode::Corrupt)) == "corrupt data");

    Result<std::string> str = std::string("grimoire");
    Result<std::string> copy = str;
    CHECK(copy.value() == "grimoire");
    std::string taken = std::move(str).value();
    CHECK(taken == "grimoire");

    std::string long_message(400, 'm');
    const Error truncated = make_error(ErrorCode::Io, "%s", long_message.c_str());
    CHECK(std::strlen(truncated.message) == sizeof(truncated.message) - 1);
}

TEST_CASE("Result::value on an error asserts") {
    grim_test::AssertCapture asserts;
    grim_test::LogCapture log;
    Result<int> bad = make_error(ErrorCode::NotFound, "missing");
    (void)bad.value();
    CHECK(asserts.failures() >= 1);
    CHECK(log.contains("missing"));
}

// ---------------------------------------------------------------------------
// Command line
// ---------------------------------------------------------------------------

TEST_CASE("command line flags, values and +commands") {
    const char* argv[] = {"spellstrike", "-dev", "-basedir",  "../base", "+map", "gb_sandbox", "-width", "1280",
                          "+set",        "name", "Two Words", "+bind",   "x",    "-5",         "+quit"};
    cmdline_init(static_cast<int>(GRIM_ARRAY_COUNT(argv)), argv);
    CHECK(cmdline_argc() == 15);
    CHECK(cmdline_has("-dev"));
    CHECK(cmdline_has("-DEV"));
    CHECK_FALSE(cmdline_has("-nosound"));
    CHECK(std::string(cmdline_value("-basedir")) == "../base");
    CHECK(cmdline_value("-dev") == nullptr);  // followed by another flag
    CHECK(cmdline_int("-width", 0) == 1280);
    CHECK(cmdline_int("-height", 720) == 720);
    CHECK(cmdline_argv(99) == nullptr);

    TextBuilder text;
    cmdline_plus_commands(text);
    CHECK(text.view() == "map gb_sandbox\nset name \"Two Words\"\nbind x -5\nquit\n");
    cmdline_init(0, nullptr);
    CHECK_FALSE(cmdline_has("-dev"));
}

// ---------------------------------------------------------------------------
// Logging and profiling
// ---------------------------------------------------------------------------

TEST_CASE("log levels, developer gating and truncation") {
    grim_test::LogCapture log;
    log_info("info %d", 1);
    log_debug("debug hidden");
    log_trace("trace hidden");
    CHECK(log.contains("info 1"));
    CHECK_FALSE(log.contains("debug hidden"));
    CHECK_FALSE(log_enabled(LogLevel::Debug));

    cmd_execute_string("developer 1");
    log_debug("debug shown");
    log_trace("trace still hidden");
    CHECK(log.contains("debug shown"));
    CHECK_FALSE(log.contains("trace still hidden"));
    cmd_execute_string("developer 2");
    log_trace("trace shown");
    CHECK(log.contains("trace shown"));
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
    CHECK(log.lines[0].substr(log.lines[0].size() - 3) == "...");

    log.clear();
    log_info("trailing newline\n");
    CHECK(log.lines[0] == "trailing newline");
    CHECK(std::string(log_level_name(LogLevel::Error)) == "error");
}

TEST_CASE("log file sink and sink registration limits") {
    grim_test::LogCapture log;
    const std::filesystem::path path =
        std::filesystem::temp_directory_path() / ("grim_core_log_test_" + std::to_string(time_nanoseconds()) + ".txt");
    REQUIRE(log_open_file(path.string().c_str()));
    log_warn("to the file");
    log_close_file();
    std::FILE* f = std::fopen(path.string().c_str(), "r");
    REQUIRE(f);
    char content[512] = {};
    const size_t n = std::fread(content, 1, sizeof(content) - 1, f);
    std::fclose(f);
    std::filesystem::remove(path);
    CHECK(n > 0);
    CHECK(std::string(content).find("W: to the file") != std::string::npos);
    CHECK_FALSE(log_open_file("/nonexistent_dir_grim/x/y.txt"));

    auto sink = [](LogLevel, const char*, void*) {};
    CHECK(log_add_sink(sink, nullptr));
    CHECK_FALSE(log_add_sink(sink, nullptr));  // duplicate
    log_remove_sink(sink, nullptr);
}

TEST_CASE("profile counters accumulate per frame") {
    static ProfileCounter counter("test_counter");
    CHECK(profile_counter_find("test_counter") == &counter);
    {
        GRIM_PROFILE_COUNTER(counter);
        sleep_ms(1);
    }
    counter.begin();
    counter.end();
    counter.add_nanoseconds(2'000'000);
    profile_counters_end_frame();
    CHECK(counter.last_calls() == 3);
    CHECK(counter.last_ms() >= 2.0);
    CHECK(counter.peak_ms() >= counter.last_ms());
    CHECK(counter.average_ms() > 0.0);
    profile_counters_end_frame();
    CHECK(counter.last_ms() == 0.0);
    CHECK(counter.last_calls() == 0);
    {
        GRIM_PROFILE_SCOPE("noop");  // at most one zone macro per C++ scope
    }
    { GRIM_PROFILE_FUNCTION(); }
    GRIM_PROFILE_FRAME_MARK();

    grim_test::LogCapture log;
    cmd_execute_string("profile_counters");
    CHECK(log.contains("test_counter"));
}
