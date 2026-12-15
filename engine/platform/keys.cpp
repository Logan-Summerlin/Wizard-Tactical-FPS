// Key names (no SDL dependency; see keys.h).
#include "engine/platform/keys.h"

#include "engine/core/string_util.h"

namespace grim {
namespace {

struct NamedKey {
    Key key;
    const char* name;
};

// Canonical names (key_name returns these).
constexpr NamedKey kNamedKeys[] = {
    {KEY_TAB, "TAB"},
    {KEY_ENTER, "ENTER"},
    {KEY_ESCAPE, "ESCAPE"},
    {KEY_SPACE, "SPACE"},
    {KEY_BACKSPACE, "BACKSPACE"},
    {KEY_SEMICOLON, "SEMICOLON"},
    {KEY_DOUBLEQUOTE, "DOUBLEQUOTE"},
    {KEY_UPARROW, "UPARROW"},
    {KEY_DOWNARROW, "DOWNARROW"},
    {KEY_LEFTARROW, "LEFTARROW"},
    {KEY_RIGHTARROW, "RIGHTARROW"},
    {KEY_ALT, "ALT"},
    {KEY_CTRL, "CTRL"},
    {KEY_SHIFT, "SHIFT"},
    {KEY_F1, "F1"},
    {KEY_F2, "F2"},
    {KEY_F3, "F3"},
    {KEY_F4, "F4"},
    {KEY_F5, "F5"},
    {KEY_F6, "F6"},
    {KEY_F7, "F7"},
    {KEY_F8, "F8"},
    {KEY_F9, "F9"},
    {KEY_F10, "F10"},
    {KEY_F11, "F11"},
    {KEY_F12, "F12"},
    {KEY_INS, "INS"},
    {KEY_DEL, "DEL"},
    {KEY_PGDN, "PGDN"},
    {KEY_PGUP, "PGUP"},
    {KEY_HOME, "HOME"},
    {KEY_END, "END"},
    {KEY_PAUSE, "PAUSE"},
    {KEY_CAPSLOCK, "CAPSLOCK"},
    {KEY_NUMLOCK, "NUMLOCK"},
    {KEY_SCROLLLOCK, "SCROLLLOCK"},
    {KEY_PRINTSCREEN, "PRINTSCREEN"},
    {KEY_MENU, "MENU"},
    {KEY_KP_HOME, "KP_HOME"},
    {KEY_KP_UPARROW, "KP_UPARROW"},
    {KEY_KP_PGUP, "KP_PGUP"},
    {KEY_KP_LEFTARROW, "KP_LEFTARROW"},
    {KEY_KP_5, "KP_5"},
    {KEY_KP_RIGHTARROW, "KP_RIGHTARROW"},
    {KEY_KP_END, "KP_END"},
    {KEY_KP_DOWNARROW, "KP_DOWNARROW"},
    {KEY_KP_PGDN, "KP_PGDN"},
    {KEY_KP_ENTER, "KP_ENTER"},
    {KEY_KP_INS, "KP_INS"},
    {KEY_KP_DEL, "KP_DEL"},
    {KEY_KP_SLASH, "KP_SLASH"},
    {KEY_KP_MINUS, "KP_MINUS"},
    {KEY_KP_PLUS, "KP_PLUS"},
    {KEY_KP_MULTIPLY, "KP_MULTIPLY"},
    {KEY_KP_EQUALS, "KP_EQUALS"},
    {KEY_MOUSE1, "MOUSE1"},
    {KEY_MOUSE2, "MOUSE2"},
    {KEY_MOUSE3, "MOUSE3"},
    {KEY_MOUSE4, "MOUSE4"},
    {KEY_MOUSE5, "MOUSE5"},
    {KEY_MWHEELUP, "MWHEELUP"},
    {KEY_MWHEELDOWN, "MWHEELDOWN"},
};

// Aliases accepted by key_from_name only (never returned by key_name).
constexpr NamedKey kAliases[] = {
    {KEY_BACKQUOTE, "BACKQUOTE"}, {KEY_BACKQUOTE, "TILDE"}, {KEY_ENTER, "RETURN"},
    {KEY_ESCAPE, "ESC"},          {KEY_ALT, "LALT"},        {KEY_ALT, "RALT"},
    {KEY_CTRL, "LCTRL"},          {KEY_CTRL, "RCTRL"},      {KEY_SHIFT, "LSHIFT"},
    {KEY_SHIFT, "RSHIFT"},        {KEY_INS, "INSERT"},      {KEY_DEL, "DELETE"},
    {KEY_PGUP, "PAGEUP"},         {KEY_PGDN, "PAGEDOWN"},   {KEY_KP_MULTIPLY, "KP_STAR"},
};

// Storage for the one-character names of printable keys ("a", "`", ...).
struct CharNames {
    char text[128][2];
    constexpr CharNames() : text() {
        for (int c = 0; c < 128; ++c) {
            text[c][0] = static_cast<char>(c);
            text[c][1] = '\0';
        }
    }
};
constexpr CharNames kCharNames{};

}  // namespace

const char* key_name(Key key) {
    for (const NamedKey& k : kNamedKeys) {
        if (k.key == key) return k.name;
    }
    // Printable ASCII except upper-case letters (keys are always lower case);
    // ' ', ';' and '"' have names above.
    if (key > 32 && key < 127 && !(key >= 'A' && key <= 'Z')) return kCharNames.text[key];
    return nullptr;
}

Key key_from_name(std::string_view name) {
    if (name.empty()) return KEY_NONE;
    if (name.size() == 1) {
        const char c = name[0];
        if (c == ' ') return KEY_SPACE;
        return key_from_char(c);
    }
    for (const NamedKey& k : kNamedKeys) {
        if (str_iequal(name, k.name)) return k.key;
    }
    for (const NamedKey& k : kAliases) {
        if (str_iequal(name, k.name)) return k.key;
    }
    return KEY_NONE;
}

}  // namespace grim
