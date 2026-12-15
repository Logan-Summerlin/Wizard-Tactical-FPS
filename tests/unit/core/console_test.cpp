// Tests for engine/core/console.h.
#include <doctest.h>

#include <string>

#include "core_test_util.h"
#include "engine/core/cmd.h"
#include "engine/core/console.h"
#include "engine/core/cvar.h"

using namespace grim;

namespace {
Cvar con_test_alpha("con_test_alpha", "1", CVAR_NONE, "Completion test cvar");
Cvar con_test_beta("con_test_beta", "2", CVAR_NONE, "Completion test cvar");
Cvar con_test_unique_zz("con_test_unique_zz", "3", CVAR_NONE, "Completion test cvar");
}  // namespace

TEST_CASE("ConsoleBuffer keeps the newest lines in a ring") {
    ConsoleBuffer buffer;
    REQUIRE(buffer.init(4));
    CHECK(buffer.line_count() == 0);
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
}

TEST_CASE("ConsoleBuffer wraps long lines and attaches to the log") {
    ConsoleBuffer buffer;
    REQUIRE(buffer.init(16));
    buffer.add(LogLevel::Info, std::string(600, 'x'));
    CHECK(buffer.line_count() == 3);  // 255 + 255 + 90
    CHECK(std::string(buffer.line(0)).size() == ConsoleBuffer::kLineLength - 1);
    CHECK(std::string(buffer.line(2)).size() == 90);

    buffer.clear();
    grim_test::LogCapture quiet;  // keep stdout clean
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
    CHECK(std::string(in.text()) == "map gb_sandbox");
    CHECK(in.cursor() == 14);
    in.home();
    in.insert_char('x');
    CHECK(std::string(in.text()) == "xmap gb_sandbox");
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
    in.set_text("first");
    CHECK(std::string(in.submit()) == "first");
    CHECK(in.empty());
    in.set_text("second");
    in.submit();
    in.set_text("second");
    in.submit();  // duplicate of the newest entry: not stored again
    in.submit();  // empty: not stored
    CHECK(in.history_count() == 2);
    CHECK(std::string(in.history_entry(0)) == "second");

    in.set_text("draft");
    in.history_prev();
    CHECK(std::string(in.text()) == "second");
    in.history_prev();
    CHECK(std::string(in.text()) == "first");
    in.history_prev();  // oldest: stays
    CHECK(std::string(in.text()) == "first");
    in.history_next();
    CHECK(std::string(in.text()) == "second");
    in.history_next();
    CHECK(std::string(in.text()) == "draft");  // edited line restored
    in.history_next();
    CHECK(std::string(in.text()) == "draft");

    ConsoleInput ring;
    for (int i = 0; i < 100; ++i) {
        ring.set_text(std::to_string(i));
        ring.submit();
    }
    CHECK(ring.history_count() == ConsoleInput::kHistorySize);
    CHECK(std::string(ring.history_entry(0)) == "99");
}

TEST_CASE("ConsoleInput tab completion") {
    grim_test::LogCapture log;
    ConsoleInput in;
    in.set_text("con_test_un");
    CHECK(in.complete() == 1);
    CHECK(std::string(in.text()) == "con_test_unique_zz ");
    CHECK(in.cursor() == in.length());

    in.set_text("CON_TEST_");
    CHECK(in.complete() == 3);
    CHECK(std::string(in.text()) == "con_test_");
    CHECK(log.contains("con_test_alpha \"1\""));
    CHECK(log.contains("con_test_beta \"2\""));

    // Completes the command after the last ';', keeping the rest.
    in.set_text("echo hi; con_test_al");
    CHECK(in.complete() == 1);
    CHECK(std::string(in.text()) == "echo hi; con_test_alpha ");

    // Cursor inside arguments: nothing to complete.
    in.set_text("echo con_test_al");
    CHECK(in.complete() == 0);
    CHECK(std::string(in.text()) == "echo con_test_al");

    in.set_text("zzz_no_match");
    CHECK(in.complete() == 0);
}
