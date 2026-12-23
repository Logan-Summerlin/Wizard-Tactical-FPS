// Tests for engine/core/console.h.
#include <doctest.h>

#include <string>

#include "core_test_util.h"
#include "engine/core/console.h"
#include "engine/core/cvar.h"

using namespace grim;

namespace {
Cvar con_test_alpha("con_test_alpha", "1", CVAR_NONE, "Completion test cvar");
Cvar con_test_beta("con_test_beta", "2", CVAR_NONE, "Completion test cvar");
Cvar con_test_unique_zz("con_test_unique_zz", "3", CVAR_NONE, "Completion test cvar");
}  // namespace

TEST_CASE("ConsoleBuffer keeps the newest lines in a ring and wraps long ones") {
    ConsoleBuffer buffer;
    REQUIRE(buffer.init(4));
    CHECK(std::string(buffer.line(0)).empty());
    for (int i = 0; i < 6; ++i) buffer.add(LogLevel::Info, std::string("line ") + std::to_string(i));
    CHECK(buffer.line_count() == 4);
    CHECK(buffer.total_lines() == 6);
    CHECK(std::string(buffer.line(0)) == "line 2");  // oldest retained
    CHECK(std::string(buffer.line(3)) == "line 5");  // newest
    buffer.add(LogLevel::Warn, "multi\nline\r\ntext\n");
    CHECK(std::string(buffer.line(1)) == "multi");
    CHECK(std::string(buffer.line(2)) == "line");
    CHECK(std::string(buffer.line(3)) == "text");
    CHECK(buffer.level(3) == LogLevel::Warn);

    buffer.clear();
    CHECK(buffer.line_count() == 0);
    buffer.add(LogLevel::Info, std::string(600, 'x'));
    CHECK(buffer.line_count() == 3);  // 255 + 255 + 90
    CHECK(std::string(buffer.line(0)).size() == ConsoleBuffer::kLineLength - 1);
    CHECK(std::string(buffer.line(2)).size() == 90);
}

TEST_CASE("ConsoleBuffer attaches to the log") {
    grim_test::LogCapture quiet;
    ConsoleBuffer buffer;
    REQUIRE(buffer.init(16));
    REQUIRE(buffer.attach_to_log());
    log_warn("console sink test %d", 42);
    buffer.detach_from_log();
    log_info("not captured");
    REQUIRE(buffer.line_count() == 1);
    CHECK(std::string(buffer.line(0)) == "console sink test 42");
    CHECK(buffer.level(0) == LogLevel::Warn);
}

TEST_CASE("ConsoleInput editing") {
    ConsoleInput in;
    in.insert_text("map gb_sandbox");
    CHECK(in.cursor() == 14);
    in.home();
    in.insert_char('x');
    in.delete_char();
    CHECK(std::string(in.text()) == "xap gb_sandbox");
    in.backspace();
    CHECK(std::string(in.text()) == "ap gb_sandbox");
    in.backspace();  // at start: no-op
    in.end();
    in.move_word_left();
    CHECK(in.cursor() == 3);
    in.move_word_left();
    CHECK(in.cursor() == 0);
    in.move_word_right();
    CHECK(in.cursor() == 3);
    in.end();
    in.delete_word_left();
    CHECK(std::string(in.text()) == "ap ");
    in.move_left();
    in.move_right();
    in.move_right();  // clamped
    CHECK(in.cursor() == 3);
    in.insert_char('\x07');  // non-printable ignored
    CHECK(in.length() == 3);
    in.clear();
    CHECK(in.empty());

    for (usize i = 0; i < ConsoleInput::kMaxLength + 10; ++i) in.insert_char('a');
    CHECK(in.length() == ConsoleInput::kMaxLength);
}

TEST_CASE("ConsoleInput history") {
    ConsoleInput in;
    const auto submit = [&in](const std::string& text) {
        in.set_text(text);
        return std::string(in.submit());
    };
    const auto after = [&in](void (ConsoleInput::*move)()) {
        (in.*move)();
        return std::string(in.text());
    };
    CHECK(submit("first") == "first");
    CHECK(in.empty());
    submit("second");
    submit("second");  // duplicate of the newest entry: not stored again
    submit("");        // not stored
    CHECK(in.history_count() == 2);

    in.set_text("draft");
    CHECK(after(&ConsoleInput::history_prev) == "second");
    CHECK(after(&ConsoleInput::history_prev) == "first");
    CHECK(after(&ConsoleInput::history_prev) == "first");  // oldest: stays
    CHECK(after(&ConsoleInput::history_next) == "second");
    CHECK(after(&ConsoleInput::history_next) == "draft");  // edited line restored
    CHECK(after(&ConsoleInput::history_next) == "draft");

    for (int i = 0; i < 100; ++i) submit(std::to_string(i));
    CHECK(in.history_count() == ConsoleInput::kHistorySize);
    CHECK(std::string(in.history_entry(0)) == "99");
}

TEST_CASE("ConsoleInput tab completion") {
    grim_test::LogCapture log;
    const struct {
        const char* text;
        usize matches;
        const char* completed;
    } cases[] = {{"con_test_un", 1, "con_test_unique_zz "},
                 {"CON_TEST_", 3, "con_test_"},
                 {"echo hi; con_test_al", 1, "echo hi; con_test_alpha "},  // the command after the last ';'
                 {"echo con_test_al", 0, "echo con_test_al"},              // inside arguments: nothing to complete
                 {"zzz_no_match", 0, "zzz_no_match"}};
    for (const auto& c : cases) {
        CAPTURE(c.text);
        ConsoleInput in;
        in.set_text(c.text);
        CHECK(in.complete() == c.matches);
        CHECK(std::string(in.text()) == c.completed);
        CHECK(in.cursor() == in.length());
    }
    CHECK(log.contains("con_test_alpha \"1\""));
    CHECK(log.contains("con_test_beta \"2\""));
}
