// Key names: round trips, aliases, case-insensitivity, config safety, and
// every key name used by content/cfg/default.cfg.
#include <doctest.h>

#include <cstring>
#include <fstream>
#include <set>
#include <string>

#include "engine/platform/keys.h"
#include "test_support.h"

using namespace grim;

TEST_CASE("every named key round-trips through its name") {
    std::set<std::string> names;
    u32 named = 0;
    for (u32 k = 1; k < KEY_COUNT; ++k) {
        const Key key = static_cast<Key>(k);
        const char* name = key_name(key);
        if (!name) continue;
        ++named;
        CAPTURE(k);
        CAPTURE(name);
        CHECK(key_from_name(name) == key);
        CHECK(names.insert(name).second);  // canonical names are unique
        // Names are safe as one config word: no whitespace, quotes or ';'.
        for (const char* p = name; *p; ++p) {
            CHECK(*p != ' ');
            CHECK(*p != '"');
            CHECK(*p != ';');
        }
    }
    CHECK(named > 120);
}

TEST_CASE("named keys and aliases") {
    CHECK(key_from_name("TAB") == KEY_TAB);
    CHECK(key_from_name("tab") == KEY_TAB);
    CHECK(key_from_name("Tab") == KEY_TAB);
    CHECK(key_from_name("f1") == KEY_F1);
    CHECK(key_from_name("F12") == KEY_F12);
    CHECK(key_from_name("mouse1") == KEY_MOUSE1);
    CHECK(key_from_name("MWHEELDOWN") == KEY_MWHEELDOWN);
    CHECK(key_from_name("kp_enter") == KEY_KP_ENTER);
    CHECK(key_from_name("SPACE") == KEY_SPACE);
    CHECK(key_from_name(" ") == KEY_SPACE);
    CHECK(key_from_name("`") == KEY_BACKQUOTE);
    CHECK(key_from_name("BACKQUOTE") == KEY_BACKQUOTE);
    CHECK(key_from_name("tilde") == KEY_BACKQUOTE);
    CHECK(key_from_name(";") == KEY_SEMICOLON);
    CHECK(key_from_name("SEMICOLON") == KEY_SEMICOLON);
    CHECK(key_from_name("\"") == KEY_DOUBLEQUOTE);
    CHECK(key_from_name("DOUBLEQUOTE") == KEY_DOUBLEQUOTE);
    CHECK(key_from_name("a") == static_cast<Key>('a'));
    CHECK(key_from_name("A") == static_cast<Key>('a'));
    CHECK(key_from_name("5") == static_cast<Key>('5'));
    CHECK(key_from_name("[") == KEY_LEFTBRACKET);
    CHECK(key_from_name("ESC") == KEY_ESCAPE);
    CHECK(key_from_name("ctrl") == KEY_CTRL);
    CHECK(key_from_name("RCTRL") == KEY_CTRL);
    CHECK(key_from_name("PAGEUP") == KEY_PGUP);
}

TEST_CASE("canonical names") {
    CHECK(std::strcmp(key_name(KEY_SPACE), "SPACE") == 0);
    CHECK(std::strcmp(key_name(KEY_SEMICOLON), "SEMICOLON") == 0);
    CHECK(std::strcmp(key_name(KEY_BACKQUOTE), "`") == 0);
    CHECK(std::strcmp(key_name(KEY_ENTER), "ENTER") == 0);
    CHECK(std::strcmp(key_name(KEY_ESCAPE), "ESCAPE") == 0);
    CHECK(std::strcmp(key_name(KEY_CTRL), "CTRL") == 0);
    CHECK(std::strcmp(key_name(static_cast<Key>('w')), "w") == 0);
    CHECK(std::strcmp(key_name(KEY_KP_MULTIPLY), "KP_MULTIPLY") == 0);
}

TEST_CASE("invalid names and codes") {
    CHECK(key_from_name("") == KEY_NONE);
    CHECK(key_from_name("NOTAKEY") == KEY_NONE);
    CHECK(key_from_name("F13") == KEY_NONE);
    CHECK(key_from_name("\t") == KEY_NONE);
    CHECK(key_from_name("\x7f") == KEY_NONE);
    CHECK(key_name(KEY_NONE) == nullptr);
    CHECK(key_name(static_cast<Key>('A')) == nullptr);  // keys are lower case
    CHECK(key_name(static_cast<Key>(1)) == nullptr);
    CHECK(key_name(KEY_COUNT) == nullptr);
    CHECK_FALSE(key_is_valid(KEY_NONE));
    CHECK(key_is_valid(KEY_MOUSE3));
}

TEST_CASE("key helpers") {
    CHECK(key_is_mouse(KEY_MOUSE1));
    CHECK(key_is_mouse(KEY_MWHEELUP));
    CHECK_FALSE(key_is_mouse(KEY_SPACE));
    CHECK(key_from_char('Q') == static_cast<Key>('q'));
    CHECK(key_from_char('\n') == KEY_NONE);
    static_assert(key_from_char('z') == static_cast<Key>('z'));
}

TEST_CASE("every key bound by default.cfg has a valid name") {
    std::ifstream f(grim_test::source_path("content/cfg/default.cfg"));
    if (!f) {
        MESSAGE("content/cfg/default.cfg missing; skipped");
        return;
    }
    std::string line;
    int binds = 0;
    while (std::getline(f, line)) {
        if (line.rfind("bind ", 0) != 0) continue;
        // bind "KEY" "command"
        const usize q0 = line.find('"');
        const usize q1 = line.find('"', q0 + 1);
        REQUIRE(q0 != std::string::npos);
        REQUIRE(q1 != std::string::npos);
        const std::string key = line.substr(q0 + 1, q1 - q0 - 1);
        CAPTURE(key);
        CHECK(key_from_name(key) != KEY_NONE);
        ++binds;
    }
    CHECK(binds > 20);
}
