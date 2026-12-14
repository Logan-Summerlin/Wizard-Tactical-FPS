// Console commands, aliases and the command buffer (Quake semantics,
// PROJECT_PLAN 5.9).
//
// Declaring commands
//   static void cmd_map(const grim::CmdArgs& args) { ... args.argv(1) ... }
//   static grim::ConCommand map_cmd("map", cmd_map, "Loads a map: map <name>");
// or at runtime (fixed pool of 256): grim::cmd_register("name", fn, "help").
// '+name' / '-name' button commands are ordinary commands.
//
// Text syntax (cbuf, configs, console line)
//   * commands are separated by ';' or newlines outside double quotes;
//   * "//" outside quotes starts a comment that runs to the end of the line;
//   * a command line is split into whitespace-separated arguments; double
//     quotes group (quotes are removed; there are no escape sequences).
//
// Execution of one command: argv(0) is looked up (case-insensitive) as
//   1. a command          -> its function runs
//   2. an alias           -> its text is inserted at the front of the buffer
//   3. a cvar             -> no arguments: prints value and help;
//                            otherwise cvar_set(name, argv(1), source)
//   4. otherwise          -> "Unknown command" warning
//
// Command buffer
//   cbuf_add_text appends, cbuf_insert_text prepends; cbuf_execute runs
//   commands until the buffer is empty or a `wait` is executed (the rest runs
//   on a later cbuf_execute, i.e. the next frame). cmd_execute_string runs
//   text immediately, including any alias/exec text it produces, unless it
//   hits a `wait`, which defers the remainder to the next cbuf_execute.
//   Text inserted by exec counts toward the nesting limit (16); alias
//   expansion is limited to 1024 per cbuf_execute/cmd_execute_string (a
//   runaway alias loop clears the buffer and logs an error).
//
// Sources: the CmdSource of the text is visible to commands (args.source())
// and is used for cvar changes. Server-sourced text may only run commands
// flagged CMD_SERVER_CAN_EXECUTE and set REPLICATED cvars (anti-abuse); it
// never expands aliases.
//
// Built-in commands: echo, exec, alias, unalias, wait, set, seta, toggle,
// incrementvar, reset, cvarlist, cmdlist, aliaslist, find, help, vstr.
//
// The command system is main-thread only.
#pragma once

#include <string_view>

#include "engine/core/array.h"
#include "engine/core/cvar.h"
#include "engine/core/types.h"

namespace grim {

using CmdSource = CvarSource;

enum CmdFlags : u32 {
    CMD_NONE = 0,
    CMD_CHEAT = CVAR_CHEAT,                 // needs cheats unless the source is Code
    CMD_DEVELOPER = CVAR_DEVELOPER,         // hidden from lists/completion unless developer >= 1
    CMD_SERVER_CAN_EXECUTE = 1u << 16,      // may be run by server-sourced text
};

inline constexpr usize kCmdMaxArgs = 80;
inline constexpr usize kCmdMaxLineLength = 4096;

// Arguments of one command (fixed storage, lives on the stack).
class CmdArgs {
public:
    CmdArgs() = default;

    // Tokenises one command line (no ';' splitting). Returns false if the
    // line was truncated (too long or too many arguments).
    bool tokenize(std::string_view line, CmdSource source = CmdSource::Code);

    u32 argc() const { return argc_; }
    // "" when out of range.
    const char* argv(u32 index) const { return index < argc_ ? argv_[index] : ""; }
    // Raw text of the line from argument `index` to the end (original
    // quoting kept, trailing whitespace trimmed). "" when out of range.
    std::string_view args_from(u32 index) const;
    // The full original line.
    std::string_view line() const { return std::string_view(line_, line_length_); }
    CmdSource source() const { return source_; }
    // User pointer given to cmd_register (nullptr for ConCommand).
    void* user() const { return user_; }
    void set_user(void* user) { user_ = user; }

private:
    char line_[kCmdMaxLineLength] = {};
    char tokens_[kCmdMaxLineLength + kCmdMaxArgs] = {};
    const char* argv_[kCmdMaxArgs] = {};
    u32 arg_offsets_[kCmdMaxArgs] = {};  // start of each argument in line_
    u32 argc_ = 0;
    u32 line_length_ = 0;
    CmdSource source_ = CmdSource::Code;
    void* user_ = nullptr;
};

using CmdFn = void (*)(const CmdArgs& args);

// Statically registered command. `name` and `help` must have static storage.
class ConCommand {
public:
    ConCommand(const char* name, CmdFn callback, const char* help, u32 flags = 0);
    ~ConCommand();
    ConCommand(const ConCommand&) = delete;
    ConCommand& operator=(const ConCommand&) = delete;

    const char* name() const { return name_; }
    const char* help() const { return help_; }
    u32 flags() const { return flags_; }
    CmdFn fn() const { return fn_; }
    void* user() const { return user_; }

private:
    friend struct CmdRegistry;
    const char* name_;
    const char* help_;
    CmdFn fn_;
    u32 flags_;
    void* user_ = nullptr;
    u64 name_hash_ = 0;
    bool registered_ = false;
    ConCommand* next_ = nullptr;
    ConCommand* prev_ = nullptr;
};

// Dynamic registration (name and help are copied). Returns false if the name
// is invalid, already used by a command/cvar, or the pool is full.
bool cmd_register(const char* name, CmdFn fn, const char* help, u32 flags = 0, void* user = nullptr);
bool cmd_unregister(const char* name);
bool cmd_exists(std::string_view name);

// -- Command buffer ------------------------------------------------------------
void cbuf_add_text(std::string_view text, CmdSource source = CmdSource::Console);
void cbuf_insert_text(std::string_view text, CmdSource source = CmdSource::Console);
void cbuf_execute();
void cbuf_clear();
bool cbuf_empty();
// Runs text now (see top of file). Safe to call from inside a command.
void cmd_execute_string(std::string_view text, CmdSource source = CmdSource::Code);

// exec reads files through this hook so core does not depend on the VFS.
// The reader fills `out` with the file bytes and returns true on success.
using CmdFileReader = bool (*)(const char* path, Array<char>& out, void* user);
void cmd_set_file_reader(CmdFileReader reader, void* user);

// -- Aliases ---------------------------------------------------------------------
bool cmd_alias_set(std::string_view name, std::string_view text);
bool cmd_alias_remove(std::string_view name);
// Alias text or nullptr.
const char* cmd_alias_find(std::string_view name);
void cmd_alias_clear_all();

// -- Completion ------------------------------------------------------------------
// Calls fn for every command, cvar and alias whose name starts with `prefix`
// (case-insensitive; hidden developer entries skipped unless developer >= 1).
// Returns the number of matches.
usize cmd_complete(std::string_view prefix, void (*fn)(const char* match, void* user), void* user);
// Longest common (case-insensitive) prefix of all matches, written to out
// using the spelling of the first match. Returns the number of matches.
usize cmd_complete_common_prefix(std::string_view prefix, char* out, usize cap);

// -- Introspection --------------------------------------------------------------
void cmd_for_each(void (*fn)(const char* name, const char* help, u32 flags, void* user), void* user);
// Help text of a command, or nullptr.
const char* cmd_help(std::string_view name);

}  // namespace grim
