// Process command line (see cmdline.h).
#include "engine/core/cmdline.h"

#include "engine/core/string_util.h"

namespace grim {
namespace {

int g_argc = 0;
const char* const* g_argv = nullptr;

// '-' followed by a digit or '.' is a negative number, not a flag.
bool is_flag(const char* arg) {
    if (!arg || arg[0] != '-') return false;
    const char c = arg[1];
    return !(is_digit_ascii(c) || c == '.');
}

bool is_command_or_flag(const char* arg) { return arg && (arg[0] == '+' || is_flag(arg)); }

int find_flag(const char* flag) {
    if (!flag) return -1;
    for (int i = 1; i < g_argc; ++i) {
        if (g_argv[i] && str_iequal(g_argv[i], flag)) return i;
    }
    return -1;
}

}  // namespace

void cmdline_init(int argc, const char* const* argv) {
    g_argc = argv ? argc : 0;
    g_argv = argv;
}

int cmdline_argc() { return g_argc; }

const char* cmdline_argv(int index) { return (index >= 0 && index < g_argc) ? g_argv[index] : nullptr; }

bool cmdline_has(const char* flag) { return find_flag(flag) >= 0; }

const char* cmdline_value(const char* flag) {
    const int i = find_flag(flag);
    if (i < 0 || i + 1 >= g_argc) return nullptr;
    const char* value = g_argv[i + 1];
    return is_command_or_flag(value) ? nullptr : value;
}

i32 cmdline_int(const char* flag, i32 fallback) {
    const char* value = cmdline_value(flag);
    i32 result = 0;
    return (value && parse_i32(value, &result)) ? result : fallback;
}

void cmdline_plus_commands(TextBuilder& out) {
    for (int i = 1; i < g_argc; ++i) {
        const char* arg = g_argv[i];
        if (!arg || arg[0] != '+' || arg[1] == '\0') continue;
        // Line breaks become spaces: one '+command' is always one command line.
        for (const char* c = arg + 1; *c; ++c) out.append_char(*c == '\n' || *c == '\r' ? ' ' : *c);
        while (i + 1 < g_argc && !is_command_or_flag(g_argv[i + 1])) {
            ++i;
            out.append_char(' ');
            out.append_quoted_if_needed(g_argv[i] ? g_argv[i] : "");
        }
        out.append_char('\n');
    }
}

}  // namespace grim
