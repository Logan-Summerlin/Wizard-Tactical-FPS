// Key names (engine/platform/keys.h): round trips, aliases, config safety, and the names used by default.cfg.
#include "engine/platform/keys.h"

#include <doctest.h>

#include <set>
#include <string>

#include "engine/core/cmd.h"
#include "test_support.h"

using namespace grim;

TEST_CASE("keys: every named key round-trips through its unique name, one config word") {
    std::set<std::string> names;
    for (u32 k = 1; k < KEY_COUNT; ++k) {
        const char* name = key_name(static_cast<Key>(k));
        if (!name) continue;
        CAPTURE(name);
        CHECK(key_from_name(name) == static_cast<Key>(k));
        CHECK(names.insert(name).second);
        CHECK(std::string(name).find_first_of(" \";") == std::string::npos);
    }
    CHECK(names.size() > 120);
}

TEST_CASE("keys: names, aliases and invalid names") {
    struct Case {
        const char* text;
        int key;
        const char* canonical;
    };
    for (const Case& c :
         {Case{"tab", KEY_TAB, "TAB"}, Case{"f1", KEY_F1, "F1"}, Case{"MWHEELDOWN", KEY_MWHEELDOWN, "MWHEELDOWN"},
          Case{"kp_enter", KEY_KP_ENTER, "KP_ENTER"}, Case{" ", KEY_SPACE, "SPACE"},
          Case{"BACKQUOTE", KEY_BACKQUOTE, "`"}, Case{"tilde", KEY_BACKQUOTE, "`"},
          Case{";", KEY_SEMICOLON, "SEMICOLON"}, Case{"\"", KEY_DOUBLEQUOTE, "DOUBLEQUOTE"}, Case{"A", 'a', "a"},
          Case{"[", KEY_LEFTBRACKET, "["}, Case{"ESC", KEY_ESCAPE, "ESCAPE"}, Case{"RCTRL", KEY_CTRL, "CTRL"},
          Case{"PAGEUP", KEY_PGUP, "PGUP"}}) {
        CAPTURE(c.text);
        CHECK(key_from_name(c.text) == static_cast<Key>(c.key));
        CHECK(std::string(key_name(static_cast<Key>(c.key))) == c.canonical);
    }
    for (const char* bad : {"", "NOTAKEY", "F13", "\t", "\x7f"}) CHECK(key_from_name(bad) == KEY_NONE);
    for (const int bad : {int{KEY_NONE}, int{'A'}, 1, int{KEY_COUNT}})
        CHECK(key_name(static_cast<Key>(bad)) == nullptr);
    CHECK((!key_is_valid(KEY_NONE) && key_is_valid(KEY_MOUSE3)));
    CHECK((key_is_mouse(KEY_MOUSE1) && key_is_mouse(KEY_MWHEELUP) && !key_is_mouse(KEY_SPACE)));
    CHECK((key_from_char('Q') == static_cast<Key>('q') && key_from_char('\n') == KEY_NONE));
}

TEST_CASE("keys: every key bound by default.cfg has a valid name") {
    const std::string cfg = grim_test::read_source_text("content/cfg/default.cfg");
    int binds = 0;
    for (usize at = cfg.find("\nbind "); at != std::string::npos; at = cfg.find("\nbind ", at + 1)) {
        CmdArgs args;
        REQUIRE(args.tokenize(std::string_view(cfg).substr(at + 1, cfg.find('\n', at + 1) - at - 1)));
        CAPTURE(args.argv(1));
        CHECK(key_from_name(args.argv(1)) != KEY_NONE);
        ++binds;
    }
    CHECK(binds > 20);
}
