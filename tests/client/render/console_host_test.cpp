// ConsoleHost (engine/render/console_host.h): platform events routed onto the
// console model. No window and no render device: without a window the
// platform calls the console makes (text input, relative mouse) do nothing,
// and the "console" render stage is only registered, never drawn. The CTRL
// shortcuts are not covered: key_is_down() follows the real event queue.
#include <doctest.h>

#include <string>

#include "engine/core/cmd.h"
#include "engine/core/log.h"
#include "engine/platform/platform.h"
#include "engine/render/console_host.h"

using namespace grim;

namespace {

int g_opened = 0;
void count_open() { ++g_opened; }

std::string g_ran;  // first argument of the last console_host_test_cmd
int g_ran_count = 0;
void cmd_record(const CmdArgs& args) {
    g_ran = args.argv(1);
    ++g_ran_count;
}

Event key_down(Key key, bool repeat = false) {
    Event e;
    e.type = EventType::KeyDown;
    e.key = key;
    e.repeat = repeat;
    return e;
}

Event key_up(Key key) {
    Event e;
    e.type = EventType::KeyUp;
    e.key = key;
    return e;
}

// One Text event (at most kEventTextCapacity - 1 bytes, as the platform sends them).
Event text(const std::string& s) {
    REQUIRE(s.size() < kEventTextCapacity);
    Event e;
    e.type = EventType::Text;
    s.copy(e.text, s.size());
    return e;
}

// Types `line` the way the platform delivers it: in Text events of bounded size.
void type(ConsoleHost& con, const std::string& line) {
    for (usize at = 0; at < line.size(); at += kEventTextCapacity - 1) {
        CHECK(con.handle_event(text(line.substr(at, kEventTextCapacity - 1))));
    }
}

std::string newest_line(ConsoleHost& con) {
    const u32 n = con.buffer().line_count();
    return n > 0 ? con.buffer().line(n - 1) : "";
}

// A console with scrollback and overlay for one test case; the log stays off
// stdout meanwhile. Everything global it touched is restored at the end.
struct TestConsole {
    TestConsole() {
        log_set_stdout_enabled(false);
        g_opened = 0;
        g_ran.clear();
        g_ran_count = 0;
        cbuf_clear();
        REQUIRE(con.init_buffer());
        con.init_overlay(FontHandle{}, 1.0f, "test");
        REQUIRE(cmd_register("console_host_test_cmd", cmd_record, "Records its first argument"));
    }
    TestConsole(const TestConsole&) = delete;
    TestConsole& operator=(const TestConsole&) = delete;
    ~TestConsole() {
        cmd_unregister("console_host_test_cmd");
        con.shutdown();
        cbuf_clear();
        log_set_stdout_enabled(true);
    }
    ConsoleHost con;
};

}  // namespace

TEST_CASE("ConsoleHost: the toggle key opens and closes and its own text is swallowed") {
    TestConsole t;
    ConsoleHost& con = t.con;
    CHECK_FALSE(con.is_open());
    // Closed: gameplay gets everything.
    CHECK_FALSE(con.handle_event(key_down(static_cast<Key>('w'))));
    CHECK_FALSE(con.handle_event(text("w")));
    CHECK(con.input().empty());

    CHECK(con.handle_event(key_down(KEY_BACKQUOTE)));
    CHECK(con.is_open());
    CHECK(con.handle_event(text("`")));  // produced by the toggle key itself
    CHECK(con.input().empty());
    CHECK(con.handle_event(text("a")));  // only that one event is dropped
    CHECK(std::string(con.input().text()) == "a");

    // Auto-repeat of the toggle key does not toggle again.
    CHECK(con.handle_event(key_down(KEY_BACKQUOTE, true)));
    CHECK(con.is_open());

    CHECK(con.handle_event(key_down(KEY_BACKQUOTE)));
    CHECK_FALSE(con.is_open());
    CHECK(con.handle_event(text("~")));  // swallowed although the console is closed again
    CHECK_FALSE(con.handle_event(text("x")));
    CHECK(std::string(con.input().text()) == "a");  // the line survives closing
}

TEST_CASE("ConsoleHost: a key press after the toggle key ends the swallowing") {
    TestConsole t;
    ConsoleHost& con = t.con;
    // A layout whose toggle key produces no text: the next typed character counts.
    CHECK(con.handle_event(key_down(KEY_BACKQUOTE)));
    CHECK(con.handle_event(key_down(static_cast<Key>('m'))));
    CHECK(con.handle_event(text("m")));
    CHECK(std::string(con.input().text()) == "m");
}

TEST_CASE("ConsoleHost: a typed line is submitted to the command buffer and echoed") {
    TestConsole t;
    ConsoleHost& con = t.con;
    con.set_open(true);
    type(con, "console_host_test_cmd hello_from_the_console");
    CHECK(std::string(con.input().text()) == "console_host_test_cmd hello_from_the_console");

    CHECK(con.handle_event(key_down(KEY_ENTER)));
    CHECK(con.input().empty());
    CHECK(newest_line(con) == "] console_host_test_cmd hello_from_the_console");
    CHECK(g_ran_count == 0);  // queued, not run: the application executes the buffer once per frame
    CHECK_FALSE(cbuf_empty());
    cbuf_execute();
    CHECK(g_ran_count == 1);
    CHECK(g_ran == "hello_from_the_console");

    // An empty line is echoed but queues nothing.
    CHECK(con.handle_event(key_down(KEY_KP_ENTER)));
    CHECK(newest_line(con) == "] ");
    CHECK(cbuf_empty());

    // The submitted line is in the history.
    CHECK(con.handle_event(key_down(KEY_UPARROW)));
    CHECK(std::string(con.input().text()) == "console_host_test_cmd hello_from_the_console");
}

TEST_CASE("ConsoleHost: editing keys and text filtering while open") {
    TestConsole t;
    ConsoleHost& con = t.con;
    con.set_open(true);
    CHECK(con.handle_event(text("a\001b\303\251c")));  // a control byte and a UTF-8 e-acute: printable ASCII only
    CHECK(std::string(con.input().text()) == "abc");
    CHECK(con.handle_event(key_down(KEY_LEFTARROW)));
    CHECK(con.handle_event(key_down(KEY_BACKSPACE)));
    CHECK(std::string(con.input().text()) == "ac");
    CHECK(con.handle_event(key_down(KEY_HOME)));
    CHECK(con.handle_event(key_down(KEY_DEL)));
    CHECK(std::string(con.input().text()) == "c");
    CHECK(con.handle_event(key_down(KEY_END)));
    CHECK(con.input().cursor() == 1);
    // Keys the console has no use for are still kept from gameplay while it is
    // open; releases always pass (a +command held while it opened must end).
    CHECK(con.handle_event(key_down(KEY_F5)));
    CHECK_FALSE(con.handle_event(key_up(KEY_F5)));
    CHECK(std::string(con.input().text()) == "c");
}

TEST_CASE("ConsoleHost: ESCAPE closes the console") {
    TestConsole t;
    ConsoleHost& con = t.con;
    CHECK_FALSE(con.handle_event(key_down(KEY_ESCAPE)));  // closed: the game's key
    con.set_open(true);
    CHECK(con.handle_event(key_down(KEY_ESCAPE)));
    CHECK_FALSE(con.is_open());
    CHECK_FALSE(con.handle_event(key_down(KEY_ESCAPE)));
}

TEST_CASE("ConsoleHost: the on-open hook runs once per opening") {
    TestConsole t;
    ConsoleHost& con = t.con;
    con.set_on_open(count_open);
    CHECK(con.handle_event(key_down(KEY_BACKQUOTE)));
    CHECK(g_opened == 1);
    con.set_open(true);  // already open
    CHECK(g_opened == 1);
    CHECK(con.handle_event(key_down(KEY_ESCAPE)));  // closing does not call it
    CHECK(g_opened == 1);
    con.set_open(true);
    CHECK(g_opened == 2);
    con.toggle();
    CHECK_FALSE(con.is_open());
    CHECK(g_opened == 2);

    con.set_on_open(nullptr);
    con.toggle();
    CHECK(con.is_open());
    CHECK(g_opened == 2);
}

TEST_CASE("ConsoleHost: console_host() and the toggleconsole / clear commands") {
    CHECK(console_host() == nullptr);
    {
        TestConsole t;
        ConsoleHost& con = t.con;
        CHECK(console_host() == &con);
        con.set_on_open(count_open);

        cmd_execute_string("toggleconsole");
        CHECK(con.is_open());
        CHECK(g_opened == 1);
        cmd_execute_string("toggleconsole");
        CHECK_FALSE(con.is_open());

        log_info("a line in the scrollback");
        CHECK(newest_line(con) == "a line in the scrollback");
        cmd_execute_string("clear");
        CHECK(con.buffer().line_count() == 0);
    }
    CHECK(console_host() == nullptr);
    // The commands stay registered; without a console they do nothing.
    cmd_execute_string("toggleconsole");
    cmd_execute_string("clear");
}
