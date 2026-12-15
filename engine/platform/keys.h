// Key codes (Quake-style) and key names for binds and configs.
//
//   * Printable ASCII keys use their lower-case character code: 'a'..'z',
//     '0'..'9', and punctuation such as ';', '[', '`'. KEY_SPACE is ' '.
//   * Named keys use codes >= 128 (KEY_UPARROW, KEY_F1, KEY_MOUSE1, ...);
//     TAB, ENTER, ESCAPE and BACKSPACE keep their ASCII control codes.
//   * Mouse buttons and the wheel are keys too: MOUSE1 (left), MOUSE2
//     (right), MOUSE3 (middle), MOUSE4/5 (side buttons), MWHEELUP and
//     MWHEELDOWN (each wheel notch is reported as a down + up pair).
//   * Codes are layout-aware for printable characters (an AZERTY 'a' key
//     reports 'a'), except that the key below Escape (SDL scancode GRAVE) is
//     always KEY_BACKQUOTE so the console toggle works on every layout.
//
// Names (key_name / key_from_name) are what binds and configs use:
//   "a", "5", "[", "`"         single printable characters (lower case)
//   "SEMICOLON"                ';' (key_name returns this so a config line
//                              `bind SEMICOLON ...` never splits commands;
//                              ";" is accepted as input too)
//   "DOUBLEQUOTE"              '"' (unshifted on some layouts, e.g. AZERTY 3;
//                              it cannot appear inside a quoted config word)
//   "SPACE" "TAB" "ENTER" "ESCAPE" "BACKSPACE" "UPARROW" ... "F1".."F12",
//   "KP_HOME" ... "MOUSE1".."MOUSE5", "MWHEELUP", "MWHEELDOWN"
//   "BACKQUOTE" / "TILDE"      aliases for '`'
// Lookup is case-insensitive ("Tab", "f1", "A" all work).
//
// This header has no SDL dependency: game code and tests use it freely.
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
    KEY_KP_INS,         // 0
    KEY_KP_DEL,         // .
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
