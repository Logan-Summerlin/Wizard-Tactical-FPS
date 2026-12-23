// Key codes (Quake-style) and key names for binds and configs.
#pragma once

#include <string_view>

#include "engine/core/types.h"

namespace grim {

enum Key : u16 {
    KEY_NONE = 0,

    KEY_TAB = 9,
    KEY_ENTER = 13,
    KEY_ESCAPE = 27,
    KEY_SPACE = 32,
    KEY_DOUBLEQUOTE = '"',
    KEY_APOSTROPHE = '\'',
    KEY_COMMA = ',',
    KEY_MINUS = '-',
    KEY_PERIOD = '.',
    KEY_SLASH = '/',
    KEY_SEMICOLON = ';',
    KEY_EQUALS = '=',
    KEY_LEFTBRACKET = '[',
    KEY_BACKSLASH = '\\',
    KEY_RIGHTBRACKET = ']',
    KEY_BACKQUOTE = '`',
    KEY_BACKSPACE = 127,

    KEY_UPARROW = 128,
    KEY_DOWNARROW,
    KEY_LEFTARROW,
    KEY_RIGHTARROW,

    KEY_ALT,
    KEY_CTRL,
    KEY_SHIFT,

    KEY_F1,
    KEY_F2,
    KEY_F3,
    KEY_F4,
    KEY_F5,
    KEY_F6,
    KEY_F7,
    KEY_F8,
    KEY_F9,
    KEY_F10,
    KEY_F11,
    KEY_F12,

    KEY_INS,
    KEY_DEL,
    KEY_PGDN,
    KEY_PGUP,
    KEY_HOME,
    KEY_END,
    KEY_PAUSE,
    KEY_CAPSLOCK,
    KEY_NUMLOCK,
    KEY_SCROLLLOCK,
    KEY_PRINTSCREEN,
    KEY_MENU,

    // Keypad (named after the navigation function of each key, as in Quake).
    KEY_KP_HOME,        // 7
    KEY_KP_UPARROW,     // 8
    KEY_KP_PGUP,        // 9
    KEY_KP_LEFTARROW,   // 4
    KEY_KP_5,           // 5
    KEY_KP_RIGHTARROW,  // 6
    KEY_KP_END,         // 1
    KEY_KP_DOWNARROW,   // 2
    KEY_KP_PGDN,        // 3
    KEY_KP_ENTER,
    KEY_KP_INS,  // 0
    KEY_KP_DEL,  // .
    KEY_KP_SLASH,
    KEY_KP_MINUS,
    KEY_KP_PLUS,
    KEY_KP_MULTIPLY,
    KEY_KP_EQUALS,

    KEY_MOUSE1,
    KEY_MOUSE2,
    KEY_MOUSE3,
    KEY_MOUSE4,
    KEY_MOUSE5,
    KEY_MWHEELUP,
    KEY_MWHEELDOWN,

    KEY_COUNT  // number of key codes (array size for key state tables)
};

static_assert(KEY_COUNT <= 256, "key codes must fit a 256-entry table");

// Canonical name of a key ("a", "TAB", "F1", "SEMICOLON", "`"), or nullptr
// for codes that have no name (unused control characters, KEY_NONE).
const char* key_name(Key key);

// Key for a name (see the top of this file), or KEY_NONE when unknown.
Key key_from_name(std::string_view name);

// True for keys with a name (i.e. valid bind targets).
inline bool key_is_valid(Key key) { return key_name(key) != nullptr; }

// True for MOUSE1..MOUSE5 and the wheel.
constexpr bool key_is_mouse(Key key) { return key >= KEY_MOUSE1 && key <= KEY_MWHEELDOWN; }

// Key for a printable ASCII character: letters are folded to lower case;
// KEY_NONE for anything outside 32..126.
constexpr Key key_from_char(char c) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return (c >= 32 && c <= 126) ? static_cast<Key>(c) : KEY_NONE;
}

}  // namespace grim
