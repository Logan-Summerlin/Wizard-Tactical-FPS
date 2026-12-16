// Key bindings of the game client (see cl_binds.h).
#include "game/client/cl_binds.h"

#include <cstring>

#include "engine/core/cmd.h"
#include "engine/core/log.h"

namespace game {
namespace {

using namespace grim;

constexpr usize kMaxBindLength = 256;

struct BindState {
    char commands[KEY_COUNT][kMaxBindLength] = {};
    // "-command" to run on release for keys whose press ran a +command.
    char release[KEY_COUNT][kMaxBindLength] = {};
};

BindState& bs() {
    static BindState s;
    return s;
}

Key parse_key(const char* name) {
    const Key key = key_from_name(name);
    if (key == KEY_NONE) log_warn("\"%s\" is not a valid key name", name);
    return key;
}

void cmd_bind(const CmdArgs& args) {
    if (args.argc() < 2) {
        log_info("usage: bind <key> [command]");
        return;
    }
    const Key key = parse_key(args.argv(1));
    if (key == KEY_NONE) return;
    if (args.argc() == 2) {
        const char* cmd = binds_get(key);
        if (cmd) {
            log_info("\"%s\" = \"%s\"", key_name(key), cmd);
        } else {
            log_info("\"%s\" is not bound", key_name(key));
        }
        return;
    }
    // Quoted single argument, or the raw rest of the line.
    const std::string_view rest = args.argc() == 3 ? std::string_view(args.argv(2)) : args.args_from(2);
    char text[kMaxBindLength];
    str_copy(text, sizeof(text), rest);
    binds_set(key, text);
}

void cmd_unbind(const CmdArgs& args) {
    if (args.argc() != 2) {
        log_info("usage: unbind <key>");
        return;
    }
    const Key key = parse_key(args.argv(1));
    if (key != KEY_NONE) binds_set(key, nullptr);
}

void cmd_unbindall(const CmdArgs& args) {
    GRIM_UNUSED(args);
    binds_clear();
}

void cmd_bindlist(const CmdArgs& args) {
    GRIM_UNUSED(args);
    u32 n = 0;
    for (u32 k = 1; k < KEY_COUNT; ++k) {
        const char* cmd = binds_get(static_cast<Key>(k));
        if (!cmd) continue;
        log_info("%-12s \"%s\"", key_name(static_cast<Key>(k)), cmd);
        ++n;
    }
    log_info("%u bindings", n);
}

}  // namespace

void binds_init() {
    static bool registered = false;
    if (registered) return;
    registered = true;
    cmd_register("bind", cmd_bind, "Binds a key to a command: bind <key> [command]");
    cmd_register("unbind", cmd_unbind, "Removes a key binding: unbind <key>");
    cmd_register("unbindall", cmd_unbindall, "Removes every key binding");
    cmd_register("bindlist", cmd_bindlist, "Lists the key bindings");
}

bool binds_set(Key key, const char* command) {
    if (key == KEY_NONE || key >= KEY_COUNT || !key_is_valid(key)) return false;
    str_copy(bs().commands[key], kMaxBindLength, command ? command : "");
    return true;
}

const char* binds_get(Key key) {
    if (key >= KEY_COUNT) return nullptr;
    const char* cmd = bs().commands[key];
    return cmd[0] ? cmd : nullptr;
}

u32 binds_find(std::string_view command, Key* out, u32 capacity) {
    u32 n = 0;
    for (u32 k = 1; k < KEY_COUNT; ++k) {
        const char* cmd = binds_get(static_cast<Key>(k));
        if (!cmd || !str_iequal(cmd, command)) continue;
        if (n < capacity) out[n] = static_cast<Key>(k);
        ++n;
    }
    return n;
}

void binds_clear() {
    for (auto& c : bs().commands) c[0] = '\0';
}

bool binds_key_event(Key key, bool down) {
    if (key == KEY_NONE || key >= KEY_COUNT) return false;
    BindState& s = bs();
    if (!down) {
        if (!s.release[key][0]) return false;
        cbuf_add_text(s.release[key], CmdSource::Console);
        cbuf_add_text("\n", CmdSource::Console);
        s.release[key][0] = '\0';
        return true;
    }
    const char* cmd = s.commands[key];
    if (!cmd[0]) return false;
    cbuf_add_text(cmd, CmdSource::Console);
    cbuf_add_text("\n", CmdSource::Console);
    if (cmd[0] == '+') {
        // "-name" of the first command word, run when the key is released.
        usize len = 0;
        while (cmd[len] && cmd[len] != ' ' && cmd[len] != ';' && cmd[len] != '\t') ++len;
        s.release[key][0] = '-';
        str_copy(s.release[key] + 1, kMaxBindLength - 1, std::string_view(cmd + 1, len - 1));
    }
    return true;
}

void binds_release_all() {
    for (u32 k = 1; k < KEY_COUNT; ++k) binds_key_event(static_cast<Key>(k), false);
}

void binds_write(TextBuilder& out) {
    out.append("unbindall\n");
    for (u32 k = 1; k < KEY_COUNT; ++k) {
        const Key key = static_cast<Key>(k);
        const char* cmd = binds_get(key);
        if (!cmd) continue;
        out.append("bind ");
        out.append_quoted_if_needed(key_name(key));
        out.append(" \"");
        // Double quotes cannot be escaped in config syntax.
        for (const char* p = cmd; *p; ++p) out.append_char(*p == '"' ? '\'' : *p);
        out.append("\"\n");
    }
}

}  // namespace game
