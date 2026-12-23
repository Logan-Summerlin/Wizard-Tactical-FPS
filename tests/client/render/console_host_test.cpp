// ConsoleHost (engine/render/console_host.h): platform events routed onto the console model. No window and no render
// device: the platform calls the console makes do nothing and its render stage is never drawn.
#include "engine/render/console_host.h"

#include <doctest.h>

#include <string>

#include "engine/core/cmd.h"
#include "engine/core/log.h"
#include "engine/platform/platform.h"

using namespace grim;

namespace {

int g_opened = 0;
std::string g_echoed;  // arguments of every console_host_test_cmd

// A console with scrollback and overlay; the log stays off stdout meanwhile.
struct TestConsole {
    ConsoleHost con;

    TestConsole() {
        log_set_stdout_enabled(false);
        g_opened = 0;
        g_echoed.clear();
        cbuf_clear();
        REQUIRE(con.init_buffer());
        con.init_overlay(FontHandle{}, 1.0f, "test");
        con.set_on_open([] { ++g_opened; });
        static const bool registered = cmd_register(
            "console_host_test_cmd", [](const CmdArgs& args) { g_echoed += args.argv(1); }, "Records its argument");
        REQUIRE(registered);
    }
    ~TestConsole() {
        con.shutdown();
        cbuf_clear();
        log_set_stdout_enabled(true);
    }
    TestConsole(const TestConsole&) = delete;
    TestConsole& operator=(const TestConsole&) = delete;

    // The handlers return whether the console took the event (gameplay gets the rest).
    bool key(int k, EventType type = EventType::KeyDown, bool repeat = false) {
        Event e;
        e.type = type;
        e.key = static_cast<Key>(k);
        e.repeat = repeat;
        return con.handle_event(e);
    }
    bool text(const std::string& s) {
        REQUIRE(s.size() < kEventTextCapacity);
        Event e;
        e.type = EventType::Text;
        s.copy(e.text, s.size());
        return con.handle_event(e);
    }
    std::string line() { return con.input().text(); }
    std::string newest() { return con.buffer().line(con.buffer().line_count() - 1); }
};

}  // namespace

TEST_CASE("ConsoleHost: the toggle key opens and closes and its own text is swallowed") {
    TestConsole t;
    CHECK_FALSE(t.key('w'));  // closed: gameplay gets everything
    CHECK_FALSE(t.text("w"));
    CHECK_FALSE(t.key(KEY_ESCAPE));
    CHECK(t.line().empty());

    CHECK(t.key(KEY_BACKQUOTE));
    CHECK((t.con.is_open() && g_opened == 1));
    CHECK(t.text("`"));  // produced by the toggle key itself: only this one event is dropped
    CHECK(t.text("a"));
    CHECK(t.line() == "a");
    CHECK(t.key(KEY_BACKQUOTE, EventType::KeyDown, true));  // auto-repeat does not toggle
    CHECK(t.con.is_open());

    CHECK(t.key(KEY_BACKQUOTE));
    CHECK_FALSE(t.con.is_open());
    CHECK(t.text("~"));  // swallowed although the console is closed again
    CHECK_FALSE(t.text("x"));
    CHECK(t.line() == "a");  // the line survives closing

    // A layout whose toggle key produces no text: the next typed character counts.
    CHECK(t.key(KEY_BACKQUOTE));
    CHECK(t.key('m'));
    CHECK(t.text("m"));
    CHECK(t.line() == "am");
    CHECK(t.key(KEY_ESCAPE));
    CHECK_FALSE(t.con.is_open());
}

TEST_CASE("ConsoleHost: a typed line is echoed, queued and kept in the history") {
    TestConsole t;
    const std::string command = "console_host_test_cmd hello";
    t.con.set_open(true);
    for (const char c : command) CHECK(t.text(std::string(1, c)));
    CHECK(t.line() == command);
    CHECK(t.key(KEY_ENTER));
    CHECK(t.line().empty());
    CHECK(t.newest() == "] " + command);
    CHECK(g_echoed.empty());  // queued: the application executes the buffer once per frame
    cbuf_execute();
    CHECK(g_echoed == "hello");
    CHECK(t.key(KEY_KP_ENTER));  // an empty line is echoed but queues nothing
    CHECK((t.newest() == "] " && cbuf_empty()));
    CHECK(t.key(KEY_UPARROW));
    CHECK(t.line() == command);
}

TEST_CASE("ConsoleHost: editing keys and text filtering while open") {
    TestConsole t;
    t.con.set_open(true);
    CHECK(t.text("a\001b\303\251c"));  // a control byte and UTF-8: printable ASCII only
    CHECK(t.line() == "abc");
    CHECK((t.key(KEY_LEFTARROW) && t.key(KEY_BACKSPACE)));
    CHECK(t.line() == "ac");
    CHECK((t.key(KEY_HOME) && t.key(KEY_DEL)));
    CHECK(t.line() == "c");
    CHECK(t.key(KEY_END));
    CHECK(t.con.input().cursor() == 1);
    // Unused keys are still kept from gameplay; releases always pass (a +command held while it opened must end).
    CHECK(t.key(KEY_F5));
    CHECK_FALSE(t.key(KEY_F5, EventType::KeyUp));
}

TEST_CASE("ConsoleHost: the on-open hook, console_host() and the console commands") {
    CHECK(console_host() == nullptr);
    {
        TestConsole t;
        CHECK(console_host() == &t.con);
        cmd_execute_string("toggleconsole");
        CHECK((t.con.is_open() && g_opened == 1));
        t.con.set_open(true);  // already open
        CHECK(g_opened == 1);
        cmd_execute_string("toggleconsole");
        CHECK((!t.con.is_open() && g_opened == 1));  // closing does not call it
        t.con.set_on_open(nullptr);
        t.con.toggle();
        CHECK((t.con.is_open() && g_opened == 1));
        log_info("a line in the scrollback");
        CHECK(t.newest() == "a line in the scrollback");
        cmd_execute_string("clear");
        CHECK(t.con.buffer().line_count() == 0);
    }
    CHECK(console_host() == nullptr);
    cmd_execute_string("toggleconsole");  // without a console they do nothing
    cmd_execute_string("clear");
}
