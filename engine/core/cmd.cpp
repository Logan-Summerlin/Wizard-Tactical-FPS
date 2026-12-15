// Commands, aliases and the command buffer (see cmd.h).
//
// Buffer model
//   * The BASE buffer is a FIFO of text appended by cbuf_add_text. It records
//     the CmdSource of each appended chunk.
//   * The SEGMENT STACK holds text inserted at the front (cbuf_insert_text,
//     alias expansion, exec, vstr, cmd_execute_string). The top segment runs
//     first; base text runs only when the stack is empty. Each segment
//     remembers its exec nesting depth, which nested exec inherits + 1.
//   * A segment is popped as soon as its last command has been read (before
//     that command runs), so tail-position alias loops with `wait` do not grow
//     the stack.
// All storage is static: steady-state frames never allocate here (exec reads
// files through the hook and may allocate; it is a load-time operation).
#include "engine/core/cmd.h"

#include <algorithm>
#include <cstring>
#include <new>

#include "engine/core/log.h"
#include "engine/core/name_index.h"
#include "engine/core/string_util.h"

namespace grim {

namespace {

constexpr usize kCommandIndexSize = 2048;  // power of two
constexpr usize kMaxDynamicCommands = 256;
constexpr usize kMaxAliases = 256;
constexpr usize kAliasIndexSize = 512;  // power of two
constexpr usize kAliasValueLength = 1024;
constexpr usize kBaseBufferSize = 64 * 1024;
constexpr usize kStackBufferSize = 256 * 1024;
constexpr usize kMaxSegments = 128;
constexpr usize kMaxBaseChunks = 64;
constexpr u32 kMaxExecDepth = 16;
constexpr u32 kMaxAliasExpansions = 1024;
constexpr u32 kMaxCommandsPerRun = 65536;
constexpr u32 kMaxExecuteNesting = 16;

}  // namespace

// ---------------------------------------------------------------------------
// Command registry
// ---------------------------------------------------------------------------

struct CmdRegistry {
    ConCommand* head;
    ConCommand* tail;
    u32 count;
    detail::NameIndex<ConCommand, kCommandIndexSize> index;

    void add(ConCommand* cmd) {
        if (!cvar_is_valid_name(cmd->name_)) {
            log_error("Command '%s': invalid name, not registered", cmd->name_);
            return;
        }
        cmd->name_hash_ = detail::name_hash(cmd->name_);
        if (index.find(cmd->name_, cmd->name_hash_)) {
            log_error("Command '%s' registered twice; the second definition is ignored", cmd->name_);
            return;
        }
        if (!index.insert(cmd, cmd->name_hash_)) {
            log_error("Command table full; '%s' not registered", cmd->name_);
            return;
        }
        cmd->prev_ = tail;
        cmd->next_ = nullptr;
        if (tail) {
            tail->next_ = cmd;
        } else {
            head = cmd;
        }
        tail = cmd;
        ++count;
        cmd->registered_ = true;
    }

    void remove(ConCommand* cmd) {
        if (!cmd->registered_) return;
        index.remove(cmd, cmd->name_hash_);
        if (cmd->prev_) {
            cmd->prev_->next_ = cmd->next_;
        } else {
            head = cmd->next_;
        }
        if (cmd->next_) {
            cmd->next_->prev_ = cmd->prev_;
        } else {
            tail = cmd->prev_;
        }
        cmd->next_ = cmd->prev_ = nullptr;
        --count;
        cmd->registered_ = false;
    }

    static void set_user(ConCommand* cmd, void* user) { cmd->user_ = user; }
    static ConCommand* next(const ConCommand* cmd) { return cmd->next_; }
};

namespace {

// Zero-initialised aggregates: valid before any static constructor runs.
CmdRegistry g_commands;

struct DynamicCommand {
    alignas(ConCommand) unsigned char storage[sizeof(ConCommand)];
    char name[Cvar::kMaxNameLength];
    char help[256];
    bool used;
};
DynamicCommand g_dynamic_commands[kMaxDynamicCommands];

struct AliasEntry {
    char name_[Cvar::kMaxNameLength];
    char value[kAliasValueLength];
    u64 hash;
    bool used;
    const char* name() const { return name_; }
};
AliasEntry g_aliases[kMaxAliases];
detail::NameIndex<AliasEntry, kAliasIndexSize> g_alias_index;

enum class SegmentKind : u8 { Text, Alias, Exec };

struct Segment {
    u32 begin;
    u32 end;
    u32 cursor;
    u32 exec_depth;
    CmdSource source;
    SegmentKind kind;
};

struct BaseChunk {
    u32 end;
    CmdSource source;
};

struct CbufState {
    char base[kBaseBufferSize];
    u32 base_len;
    u32 base_read;
    BaseChunk chunks[kMaxBaseChunks];
    u32 chunk_count;

    char stack[kStackBufferSize];
    u32 stack_len;
    Segment segments[kMaxSegments];
    u32 segment_count;

    i32 wait_frames;
    u32 alias_expansions;
    u32 commands_run;
    u32 current_depth;  // exec depth of the command being executed
    u32 nesting;        // cmd_execute_string recursion
    bool executing;     // inside cbuf_execute
    bool aborted;       // runaway detected: stop the current run
};
CbufState g_cbuf;

CmdFileReader g_file_reader = nullptr;
void* g_file_reader_user = nullptr;

ConCommand* find_command(std::string_view name) { return g_commands.index.find(name); }
AliasEntry* find_alias(std::string_view name) { return g_alias_index.find(name); }

bool hidden(u32 flags) { return (flags & CVAR_DEVELOPER) != 0 && developer.i() < 1; }

// ---------------------------------------------------------------------------
// Buffer primitives
// ---------------------------------------------------------------------------

bool push_segment(std::string_view text, CmdSource source, u32 exec_depth, SegmentKind kind) {
    CbufState& s = g_cbuf;
    if (s.segment_count >= kMaxSegments || text.size() > kStackBufferSize - s.stack_len) {
        log_error("Command buffer overflow: %zu bytes of %s text dropped", text.size(),
                  kind == SegmentKind::Exec ? "exec" : (kind == SegmentKind::Alias ? "alias" : "inserted"));
        return false;
    }
    Segment& seg = s.segments[s.segment_count++];
    seg.begin = s.stack_len;
    seg.end = s.stack_len + static_cast<u32>(text.size());
    seg.cursor = seg.begin;
    seg.exec_depth = exec_depth;
    seg.source = source;
    seg.kind = kind;
    if (!text.empty()) std::memcpy(s.stack + s.stack_len, text.data(), text.size());
    s.stack_len = seg.end;
    return true;
}

void pop_segment() {
    CbufState& s = g_cbuf;
    if (s.segment_count == 0) return;
    --s.segment_count;
    s.stack_len = s.segments[s.segment_count].begin;
}

// Splits the next command off text[*cursor, end): stops at ';' or newline
// outside quotes; "//" outside quotes comments out the rest of the line.
std::string_view extract_command(const char* text, u32* cursor, u32 end) {
    const u32 start = *cursor;
    bool quoted = false;
    u32 i = start;
    while (i < end) {
        const char c = text[i];
        if (c == '\n') {
            *cursor = i + 1;
            return std::string_view(text + start, i - start);
        }
        if (c == '"') {
            quoted = !quoted;
        } else if (!quoted) {
            if (c == ';') {
                *cursor = i + 1;
                return std::string_view(text + start, i - start);
            }
            if (c == '/' && i + 1 < end && text[i + 1] == '/') {
                const u32 command_end = i;
                while (i < end && text[i] != '\n') ++i;
                *cursor = i < end ? i + 1 : end;
                return std::string_view(text + start, command_end - start);
            }
        }
        ++i;
    }
    *cursor = end;
    return std::string_view(text + start, end - start);
}

CmdSource base_source_at(u32 offset) {
    const CbufState& s = g_cbuf;
    for (u32 i = 0; i < s.chunk_count; ++i) {
        if (offset < s.chunks[i].end) return s.chunks[i].source;
    }
    return CmdSource::Console;
}

void clear_all_buffers() {
    CbufState& s = g_cbuf;
    s.base_len = s.base_read = 0;
    s.chunk_count = 0;
    s.stack_len = 0;
    s.segment_count = 0;
    s.wait_frames = 0;
}

// ---------------------------------------------------------------------------
// Dispatch
// ---------------------------------------------------------------------------

void print_cvar(const Cvar& c) {
    log_info("\"%s\" is \"%s\" (default \"%s\")", c.name(), c.str(), c.default_value());
    if (c.help()[0]) log_info("  %s", c.help());
}

void dispatch(CmdArgs& args, u32 exec_depth) {
    if (args.argc() == 0) return;
    CbufState& s = g_cbuf;
    const char* name = args.argv(0);
    const CmdSource source = args.source();

    if (ConCommand* cmd = find_command(name)) {
        if (source == CmdSource::Server && !(cmd->flags() & CMD_SERVER_CAN_EXECUTE)) {
            log_warn("Server tried to execute '%s'; refused", cmd->name());
            return;
        }
        if ((cmd->flags() & CMD_CHEAT) && source != CmdSource::Code && !cvar_cheats_allowed()) {
            log_warn("%s is cheat protected (requires sv_cheats 1)", cmd->name());
            return;
        }
        args.set_user(cmd->user());
        const u32 saved_depth = s.current_depth;
        s.current_depth = exec_depth;
        cmd->fn()(args);
        s.current_depth = saved_depth;
        return;
    }

    if (source != CmdSource::Server) {
        if (AliasEntry* alias = find_alias(name)) {
            if (++s.alias_expansions > kMaxAliasExpansions) {
                log_error("Alias recursion detected expanding '%s' (more than %u expansions); command buffer cleared",
                          alias->name(), kMaxAliasExpansions);
                clear_all_buffers();
                s.aborted = true;
                return;
            }
            push_segment(alias->value, source, exec_depth, SegmentKind::Alias);
            return;
        }
    }

    if (Cvar* cvar = cvar_find(name)) {
        if (args.argc() == 1) {
            print_cvar(*cvar);
        } else {
            cvar_set(cvar->name(), args.argv(1), source);
        }
        return;
    }

    log_warn("Unknown command \"%s\"", name);
}

// Executes commands until the stack shrinks to `min_segments` (and, when
// base_allowed, the base buffer is empty) or a wait/abort happens.
void run(u32 min_segments, bool base_allowed) {
    CbufState& s = g_cbuf;
    CmdArgs args;  // reused for every command of this run
    while (s.wait_frames == 0 && !s.aborted) {
        std::string_view text;
        CmdSource source = CmdSource::Console;
        u32 depth = 0;
        if (s.segment_count > min_segments) {
            Segment& seg = s.segments[s.segment_count - 1];
            if (seg.cursor >= seg.end) {
                pop_segment();
                continue;
            }
            text = extract_command(s.stack, &seg.cursor, seg.end);
            source = seg.source;
            depth = seg.exec_depth;
            if (!args.tokenize(text, source)) log_warn("Command line truncated: %.40s...", args.argv(0));
            if (seg.cursor >= seg.end) pop_segment();  // eager pop (text already copied)
        } else if (base_allowed && s.base_read < s.base_len) {
            const u32 start = s.base_read;
            text = extract_command(s.base, &s.base_read, s.base_len);
            source = base_source_at(start);
            if (!args.tokenize(text, source)) log_warn("Command line truncated: %.40s...", args.argv(0));
            if (s.base_read >= s.base_len) {
                s.base_len = s.base_read = 0;
                s.chunk_count = 0;
            }
        } else {
            break;
        }
        if (args.argc() == 0) continue;
        if (++s.commands_run > kMaxCommandsPerRun) {
            log_error("More than %u commands in one frame; command buffer cleared (runaway loop?)", kMaxCommandsPerRun);
            clear_all_buffers();
            s.aborted = true;
            break;
        }
        dispatch(args, depth);
    }
}

// ---------------------------------------------------------------------------
// Built-in commands
// ---------------------------------------------------------------------------

void join_args(const CmdArgs& args, u32 first, char* out, usize cap) {
    out[0] = '\0';
    for (u32 i = first; i < args.argc(); ++i) {
        if (i > first) str_append(out, cap, " ");
        str_append(out, cap, args.argv(i));
    }
}

void cmd_echo(const CmdArgs& args) {
    char text[kCmdMaxLineLength];
    join_args(args, 1, text, sizeof(text));
    log_info("%s", text);
}

void cmd_exec(const CmdArgs& args) {
    if (args.argc() < 2) {
        log_info("usage: exec <file>");
        return;
    }
    char path[512];
    str_copy(path, sizeof(path), args.argv(1));
    // Default extension: .cfg when the last path segment has no dot.
    const char* slash = std::strrchr(path, '/');
    const char* last = slash ? slash + 1 : path;
    if (!std::strchr(last, '.')) str_append(path, sizeof(path), ".cfg");

    const u32 depth = g_cbuf.current_depth + 1;
    if (depth > kMaxExecDepth) {
        log_error("exec %s: nesting deeper than %u (recursive exec?)", path, kMaxExecDepth);
        return;
    }
    if (!g_file_reader) {
        log_warn("exec %s: no file reader installed", path);
        return;
    }
    Array<char> text(MemTag::Console);
    if (!g_file_reader(path, text, g_file_reader_user)) {
        log_warn("Couldn't exec %s", path);
        return;
    }
    log_debug("execing %s", path);
    push_segment(std::string_view(text.data(), text.size()), CmdSource::Config, depth, SegmentKind::Exec);
}

void cmd_alias(const CmdArgs& args) {
    if (args.argc() == 1) {
        u32 count = 0;
        for (const AliasEntry& a : g_aliases) {
            if (!a.used) continue;
            log_info("%s : %s", a.name_, a.value);
            ++count;
        }
        log_info("%u alias(es)", count);
        return;
    }
    if (args.argc() == 2) {
        const char* value = cmd_alias_find(args.argv(1));
        if (value) {
            log_info("%s : %s", args.argv(1), value);
        } else {
            log_info("alias '%s' not found", args.argv(1));
        }
        return;
    }
    // `alias name "a; b"` stores the dequoted text; `alias name echo "x y"`
    // keeps the raw remainder so its quoting survives re-tokenisation.
    const std::string_view value = args.argc() == 3 ? std::string_view(args.argv(2)) : args.args_from(2);
    cmd_alias_set(args.argv(1), value);
}

void cmd_unalias(const CmdArgs& args) {
    if (args.argc() != 2) {
        log_info("usage: unalias <name>");
        return;
    }
    if (!cmd_alias_remove(args.argv(1))) log_info("alias '%s' not found", args.argv(1));
}

void cmd_aliaslist(const CmdArgs& args) {
    CmdArgs list_args;
    list_args.tokenize("alias", args.source());
    cmd_alias(list_args);
}

void cmd_wait(const CmdArgs& args) {
    i32 frames = 1;
    if (args.argc() > 1 && (!parse_i32(args.argv(1), &frames) || frames < 1)) frames = 1;
    if (frames > 1000) frames = 1000;
    g_cbuf.wait_frames = frames;
}

bool set_common(const CmdArgs& args, const char* usage) {
    if (args.argc() < 3) {
        log_info("%s", usage);
        return false;
    }
    char value[Cvar::kMaxValueLength];
    join_args(args, 2, value, sizeof(value));
    return cvar_set(args.argv(1), value, args.source());
}

void cmd_set(const CmdArgs& args) { set_common(args, "usage: set <cvar> <value>"); }

void cmd_seta(const CmdArgs& args) {
    if (!set_common(args, "usage: seta <cvar> <value>")) return;
    // Only user-created cvars gain ARCHIVE: engine cvars decide for themselves.
    if (Cvar* c = cvar_find(args.argv(1))) {
        if (c->has_flag(CVAR_USER_CREATED)) c->add_flags(CVAR_ARCHIVE);
    }
}

Cvar* require_cvar(const char* name) {
    Cvar* c = cvar_find(name);
    if (!c) log_info("Unknown cvar '%s'", name);
    return c;
}

void cmd_toggle(const CmdArgs& args) {
    if (args.argc() < 2) {
        log_info("usage: toggle <cvar> [value1 value2 ...]");
        return;
    }
    Cvar* c = require_cvar(args.argv(1));
    if (!c) return;
    if (args.argc() == 2) {
        cvar_set(c->name(), c->b() ? "0" : "1", args.source());
        return;
    }
    // Cycle through the given values; unknown current value -> first.
    const u32 count = args.argc() - 2;
    u32 next = 0;
    for (u32 i = 0; i < count; ++i) {
        const char* candidate = args.argv(2 + i);
        f32 fv = 0.0f;
        const bool same =
            str_iequal(candidate, c->str()) || (c->is_numeric() && parse_f32(candidate, &fv) && fv == c->f());
        if (same) {
            next = (i + 1) % count;
            break;
        }
    }
    cvar_set(c->name(), args.argv(2 + next), args.source());
}

void cmd_incrementvar(const CmdArgs& args) {
    f32 lo = 0.0f, hi = 0.0f, step = 0.0f;
    if (args.argc() != 5 || !parse_f32(args.argv(2), &lo) || !parse_f32(args.argv(3), &hi) ||
        !parse_f32(args.argv(4), &step)) {
        log_info("usage: incrementvar <cvar> <min> <max> <step>");
        return;
    }
    Cvar* c = require_cvar(args.argv(1));
    if (!c) return;
    f32 value = c->f() + step;
    if (value > hi) value = lo;  // wrap around
    if (value < lo) value = hi;
    char text[64];
    str_format_float(text, sizeof(text), value);
    cvar_set(c->name(), text, args.source());
}

void cmd_reset(const CmdArgs& args) {
    if (args.argc() != 2) {
        log_info("usage: reset <cvar>");
        return;
    }
    if (Cvar* c = require_cvar(args.argv(1))) cvar_set(c->name(), c->default_value(), args.source());
}

void flags_string(u32 flags, char out[10]) {
    out[0] = (flags & CVAR_ARCHIVE) ? 'A' : '.';
    out[1] = (flags & CVAR_CHEAT) ? 'C' : '.';
    out[2] = (flags & CVAR_REPLICATED) ? 'R' : '.';
    out[3] = (flags & CVAR_USERINFO) ? 'U' : '.';
    out[4] = (flags & CVAR_COMPETITIVE_LOCKED) ? 'L' : '.';
    out[5] = (flags & CVAR_READONLY) ? 'O' : '.';
    out[6] = (flags & CVAR_DEVELOPER) ? 'D' : '.';
    out[7] = (flags & CVAR_SERVER) ? 'S' : '.';
    out[8] = (flags & CVAR_USER_CREATED) ? '*' : '.';
    out[9] = '\0';
}

void cmd_cvarlist(const CmdArgs& args) {
    static Cvar* sorted[4096];  // main thread only; avoids heap use
    const char* filter = args.argc() > 1 ? args.argv(1) : "";
    u32 n = 0;
    struct Collect {
        Cvar** out;
        u32* n;
        const char* filter;
    } collect{sorted, &n, filter};
    cvar_for_each(
        [](Cvar& c, void* user) {
            Collect& col = *static_cast<Collect*>(user);
            if (*col.n >= 4096 || hidden(c.flags())) return;
            if (col.filter[0] && !str_icontains(c.name(), col.filter)) return;
            col.out[(*col.n)++] = &c;
        },
        &collect);
    std::sort(sorted, sorted + n, [](const Cvar* a, const Cvar* b) { return str_icompare(a->name(), b->name()) < 0; });
    char flags[10];
    for (u32 i = 0; i < n; ++i) {
        flags_string(sorted[i]->flags(), flags);
        log_info("%s %-32s \"%s\"", flags, sorted[i]->name(), sorted[i]->str());
    }
    log_info(
        "%u cvar(s)  [A]rchive [C]heat [R]eplicated [U]serinfo competitive[L]ocked read[O]nly [D]eveloper [S]erver "
        "[*]user",
        n);
}

void cmd_cmdlist(const CmdArgs& args) {
    static ConCommand* sorted[kCommandIndexSize];
    const char* filter = args.argc() > 1 ? args.argv(1) : "";
    u32 n = 0;
    for (ConCommand* c = g_commands.head; c && n < kCommandIndexSize; c = CmdRegistry::next(c)) {
        if (hidden(c->flags())) continue;
        if (filter[0] && !str_icontains(c->name(), filter)) continue;
        sorted[n++] = c;
    }
    std::sort(sorted, sorted + n,
              [](const ConCommand* a, const ConCommand* b) { return str_icompare(a->name(), b->name()) < 0; });
    for (u32 i = 0; i < n; ++i) log_info("%-24s %s", sorted[i]->name(), sorted[i]->help());
    log_info("%u command(s)", n);
}

void cmd_find(const CmdArgs& args) {
    if (args.argc() < 2) {
        log_info("usage: find <text>");
        return;
    }
    const char* needle = args.argv(1);
    u32 matches = 0;
    for (ConCommand* c = g_commands.head; c; c = CmdRegistry::next(c)) {
        if (hidden(c->flags())) continue;
        if (str_icontains(c->name(), needle) || str_icontains(c->help(), needle)) {
            log_info("  %-24s %s", c->name(), c->help());
            ++matches;
        }
    }
    struct FindState {
        const char* needle;
        u32* matches;
    } state{needle, &matches};
    cvar_for_each(
        [](Cvar& c, void* user) {
            FindState& st = *static_cast<FindState*>(user);
            if (hidden(c.flags())) return;
            if (str_icontains(c.name(), st.needle) || str_icontains(c.help(), st.needle)) {
                log_info("  %-24s \"%s\"  %s", c.name(), c.str(), c.help());
                ++*st.matches;
            }
        },
        &state);
    log_info("%u match(es)", matches);
}

void cmd_help(const CmdArgs& args) {
    if (args.argc() < 2) {
        log_info("usage: help <command or cvar>   (see also: cmdlist, cvarlist, find)");
        return;
    }
    const char* name = args.argv(1);
    if (ConCommand* c = find_command(name)) {
        log_info("%s: %s", c->name(), c->help()[0] ? c->help() : "(no help)");
        return;
    }
    if (Cvar* v = cvar_find(name)) {
        print_cvar(*v);
        if (v->has_range())
            log_info("  range [%g, %g]", static_cast<f64>(v->min_value()), static_cast<f64>(v->max_value()));
        char flags[10];
        flags_string(v->flags(), flags);
        log_info("  flags %s", flags);
        return;
    }
    if (const char* alias = cmd_alias_find(name)) {
        log_info("%s is an alias for: %s", name, alias);
        return;
    }
    log_info("No command, cvar or alias named '%s'", name);
}

void cmd_vstr(const CmdArgs& args) {
    if (args.argc() != 2) {
        log_info("usage: vstr <cvar>   (executes the cvar's value as commands)");
        return;
    }
    Cvar* c = require_cvar(args.argv(1));
    if (!c) return;
    CbufState& s = g_cbuf;
    if (++s.alias_expansions > kMaxAliasExpansions) {
        log_error("vstr recursion detected; command buffer cleared");
        clear_all_buffers();
        s.aborted = true;
        return;
    }
    push_segment(c->view(), args.source(), s.current_depth, SegmentKind::Alias);
}

ConCommand g_echo_cmd("echo", cmd_echo, "Prints its arguments to the console");
ConCommand g_exec_cmd("exec", cmd_exec, "Executes a config file: exec <file>[.cfg]");
ConCommand g_alias_cmd("alias", cmd_alias,
                       "Defines a command alias: alias <name> \"<commands>\"; no arguments lists aliases");
ConCommand g_unalias_cmd("unalias", cmd_unalias, "Removes an alias: unalias <name>");
ConCommand g_aliaslist_cmd("aliaslist", cmd_aliaslist, "Lists all aliases");
ConCommand g_wait_cmd("wait", cmd_wait, "Defers the rest of the command buffer to the next frame: wait [frames]");
ConCommand g_set_cmd("set", cmd_set, "Sets a cvar, creating a user cvar if needed: set <cvar> <value>");
ConCommand g_seta_cmd("seta", cmd_seta, "Like set; user-created cvars are also saved to config.cfg");
ConCommand g_toggle_cmd("toggle", cmd_toggle,
                        "Toggles a cvar between 0 and 1, or cycles values: toggle <cvar> [v1 v2 ...]");
ConCommand g_incrementvar_cmd(
    "incrementvar", cmd_incrementvar,
    "Adds step to a cvar, wrapping within [min, max]: incrementvar <cvar> <min> <max> <step>");
ConCommand g_reset_cmd("reset", cmd_reset, "Resets a cvar to its default: reset <cvar>");
ConCommand g_cvarlist_cmd("cvarlist", cmd_cvarlist, "Lists cvars whose name contains the filter: cvarlist [filter]");
ConCommand g_cmdlist_cmd("cmdlist", cmd_cmdlist, "Lists commands whose name contains the filter: cmdlist [filter]");
ConCommand g_find_cmd("find", cmd_find, "Searches command and cvar names and help text: find <text>");
ConCommand g_help_cmd("help", cmd_help, "Shows help for a command, cvar or alias: help <name>");
ConCommand g_vstr_cmd("vstr", cmd_vstr, "Executes the value of a cvar as commands: vstr <cvar>");

}  // namespace

// ---------------------------------------------------------------------------
// CmdArgs
// ---------------------------------------------------------------------------

bool CmdArgs::tokenize(std::string_view line, CmdSource source) {
    source_ = source;
    user_ = nullptr;
    argc_ = 0;
    bool complete = true;
    if (line.size() >= kCmdMaxLineLength) {
        line = line.substr(0, kCmdMaxLineLength - 1);
        complete = false;
    }
    if (!line.empty()) std::memcpy(line_, line.data(), line.size());  // an empty view may hold nullptr
    line_length_ = static_cast<u32>(line.size());
    line_[line_length_] = '\0';

    u32 i = 0;
    u32 out = 0;
    const u32 length = line_length_;
    while (i < length) {
        while (i < length && is_space_ascii(line_[i])) ++i;
        if (i >= length) break;
        if (argc_ == kCmdMaxArgs) {
            complete = false;
            break;
        }
        arg_offsets_[argc_] = i;
        argv_[argc_] = tokens_ + out;
        if (line_[i] == '"') {
            ++i;
            while (i < length && line_[i] != '"') tokens_[out++] = line_[i++];
            if (i < length) ++i;  // closing quote
        } else {
            while (i < length && !is_space_ascii(line_[i]) && line_[i] != '"') tokens_[out++] = line_[i++];
        }
        tokens_[out++] = '\0';
        ++argc_;
    }
    return complete;
}

std::string_view CmdArgs::args_from(u32 index) const {
    if (index >= argc_) return {};
    return trim_right(std::string_view(line_ + arg_offsets_[index], line_length_ - arg_offsets_[index]));
}

// ---------------------------------------------------------------------------
// ConCommand
// ---------------------------------------------------------------------------

ConCommand::ConCommand(const char* name, CmdFn callback, const char* help, u32 flags)
    : name_(name ? name : ""), help_(help ? help : ""), fn_(callback), flags_(flags) {
    g_commands.add(this);
}

ConCommand::~ConCommand() { g_commands.remove(this); }

bool cmd_register(const char* name, CmdFn fn, const char* help, u32 flags, void* user) {
    if (!name || !fn || !cvar_is_valid_name(name)) {
        log_warn("cmd_register: invalid command '%s'", name ? name : "(null)");
        return false;
    }
    if (find_command(name) || cvar_find(name)) {
        log_warn("cmd_register: '%s' already exists", name);
        return false;
    }
    for (DynamicCommand& slot : g_dynamic_commands) {
        if (slot.used) continue;
        str_copy(slot.name, sizeof(slot.name), name);
        str_copy(slot.help, sizeof(slot.help), help ? help : "");
        ConCommand* cmd = new (slot.storage) ConCommand(slot.name, fn, slot.help, flags);
        CmdRegistry::set_user(cmd, user);
        slot.used = true;
        return true;
    }
    log_warn("cmd_register: too many dynamic commands (%zu)", kMaxDynamicCommands);
    return false;
}

bool cmd_unregister(const char* name) {
    if (!name) return false;
    ConCommand* cmd = find_command(name);
    if (!cmd) return false;
    for (DynamicCommand& slot : g_dynamic_commands) {
        if (slot.used && reinterpret_cast<ConCommand*>(slot.storage) == cmd) {
            cmd->~ConCommand();
            slot.used = false;
            return true;
        }
    }
    log_warn("cmd_unregister: '%s' is a static command", name);
    return false;
}

bool cmd_exists(std::string_view name) { return find_command(name) != nullptr; }

// ---------------------------------------------------------------------------
// Command buffer API
// ---------------------------------------------------------------------------

void cbuf_add_text(std::string_view text, CmdSource source) {
    if (text.empty()) return;
    CbufState& s = g_cbuf;
    const bool needs_newline = text.back() != '\n';
    const usize needed = text.size() + (needs_newline ? 1 : 0);
    if (needed > kBaseBufferSize - s.base_len && s.base_read > 0) {
        // Compact: drop consumed text.
        const u32 consumed = s.base_read;
        std::memmove(s.base, s.base + consumed, s.base_len - consumed);
        s.base_len -= consumed;
        s.base_read = 0;
        u32 kept = 0;
        for (u32 i = 0; i < s.chunk_count; ++i) {
            if (s.chunks[i].end <= consumed) continue;
            s.chunks[kept] = s.chunks[i];
            s.chunks[kept].end -= consumed;
            ++kept;
        }
        s.chunk_count = kept;
    }
    if (needed > kBaseBufferSize - s.base_len) {
        log_error("Command buffer overflow: %zu bytes dropped", needed);
        return;
    }
    if (s.chunk_count == 0 || s.chunks[s.chunk_count - 1].source != source) {
        if (s.chunk_count == kMaxBaseChunks) {
            log_error("Command buffer: too many pending text chunks; %zu bytes dropped", needed);
            return;
        }
        s.chunks[s.chunk_count++] = BaseChunk{s.base_len, source};
    }
    std::memcpy(s.base + s.base_len, text.data(), text.size());
    s.base_len += static_cast<u32>(text.size());
    if (needs_newline) s.base[s.base_len++] = '\n';
    s.chunks[s.chunk_count - 1].end = s.base_len;
}

void cbuf_insert_text(std::string_view text, CmdSource source) {
    if (text.empty()) return;
    push_segment(text, source, g_cbuf.current_depth, SegmentKind::Text);
}

void cbuf_execute() {
    CbufState& s = g_cbuf;
    if (s.executing) return;  // re-entrant call from a command: ignored
    if (s.wait_frames > 0) {
        --s.wait_frames;
        if (s.wait_frames > 0) return;
    }
    s.executing = true;
    s.aborted = false;
    s.alias_expansions = 0;
    s.commands_run = 0;
    run(0, true);
    s.aborted = false;
    s.executing = false;
}

void cbuf_clear() { clear_all_buffers(); }

bool cbuf_empty() { return g_cbuf.segment_count == 0 && g_cbuf.base_read >= g_cbuf.base_len; }

void cmd_execute_string(std::string_view text, CmdSource source) {
    CbufState& s = g_cbuf;
    if (s.nesting >= kMaxExecuteNesting) {
        log_error("cmd_execute_string: nesting too deep; '%.*s' ignored",
                  static_cast<int>(text.size() < 40 ? text.size() : 40), text.data());
        return;
    }
    const bool top_level = s.nesting == 0 && !s.executing;
    if (top_level) {
        s.alias_expansions = 0;
        s.commands_run = 0;
        s.aborted = false;
    }
    const u32 entry = s.segment_count;
    if (!push_segment(text, source, s.current_depth, SegmentKind::Text)) return;
    // A pending wait from an earlier frame must not delay fresh text.
    const i32 saved_wait = s.wait_frames;
    s.wait_frames = 0;
    ++s.nesting;
    run(entry, false);
    --s.nesting;
    if (saved_wait > s.wait_frames) s.wait_frames = saved_wait;
    if (top_level) s.aborted = false;
}

void cmd_set_file_reader(CmdFileReader reader, void* user) {
    g_file_reader = reader;
    g_file_reader_user = user;
}

// ---------------------------------------------------------------------------
// Aliases
// ---------------------------------------------------------------------------

bool cmd_alias_set(std::string_view name, std::string_view text) {
    if (!cvar_is_valid_name(name)) {
        log_warn("alias: invalid name '%.*s'", static_cast<int>(name.size()), name.data());
        return false;
    }
    if (find_command(name) || cvar_find(name)) {
        log_warn("alias: '%.*s' is already a command or cvar", static_cast<int>(name.size()), name.data());
        return false;
    }
    if (text.size() >= kAliasValueLength) {
        log_warn("alias: text of '%.*s' is too long (max %zu chars)", static_cast<int>(name.size()), name.data(),
                 kAliasValueLength - 1);
        return false;
    }
    if (AliasEntry* existing = find_alias(name)) {
        str_copy(existing->value, sizeof(existing->value), text);
        return true;
    }
    for (AliasEntry& a : g_aliases) {
        if (a.used) continue;
        str_copy(a.name_, sizeof(a.name_), name);
        str_copy(a.value, sizeof(a.value), text);
        a.hash = detail::name_hash(name);
        if (!g_alias_index.insert(&a, a.hash)) break;
        a.used = true;
        return true;
    }
    log_warn("alias: too many aliases (%zu)", kMaxAliases);
    return false;
}

bool cmd_alias_remove(std::string_view name) {
    AliasEntry* a = find_alias(name);
    if (!a) return false;
    g_alias_index.remove(a, a->hash);
    a->used = false;
    a->name_[0] = '\0';
    return true;
}

const char* cmd_alias_find(std::string_view name) {
    const AliasEntry* a = find_alias(name);
    return a ? a->value : nullptr;
}

void cmd_alias_clear_all() {
    for (AliasEntry& a : g_aliases) {
        if (a.used) cmd_alias_remove(a.name_);
    }
}

// ---------------------------------------------------------------------------
// Completion and introspection
// ---------------------------------------------------------------------------

usize cmd_complete(std::string_view prefix, void (*fn)(const char* match, void* user), void* user) {
    usize count = 0;
    for (ConCommand* c = g_commands.head; c; c = CmdRegistry::next(c)) {
        if (hidden(c->flags()) || !str_istarts_with(c->name(), prefix)) continue;
        if (fn) fn(c->name(), user);
        ++count;
    }
    struct State {
        std::string_view prefix;
        void (*fn)(const char*, void*);
        void* user;
        usize* count;
    } state{prefix, fn, user, &count};
    cvar_for_each(
        [](Cvar& c, void* u) {
            State& st = *static_cast<State*>(u);
            if (hidden(c.flags()) || !str_istarts_with(c.name(), st.prefix)) return;
            if (st.fn) st.fn(c.name(), st.user);
            ++*st.count;
        },
        &state);
    for (const AliasEntry& a : g_aliases) {
        if (!a.used || !str_istarts_with(a.name_, prefix)) continue;
        if (fn) fn(a.name_, user);
        ++count;
    }
    return count;
}

usize cmd_complete_common_prefix(std::string_view prefix, char* out, usize cap) {
    struct State {
        char* out;
        usize cap;
        usize length;
        bool first;
    } state{out, cap, 0, true};
    const usize count = cmd_complete(
        prefix,
        [](const char* match, void* u) {
            State& st = *static_cast<State*>(u);
            if (st.first) {
                st.length = str_copy(st.out, st.cap, match);
                st.first = false;
            } else {
                const usize common = str_common_prefix_length(std::string_view(st.out, st.length), match);
                if (common < st.length) {
                    st.length = common;
                    st.out[common] = '\0';
                }
            }
        },
        &state);
    if (count == 0) str_copy(out, cap, prefix);
    return count;
}

void cmd_for_each(void (*fn)(const char* name, const char* help, u32 flags, void* user), void* user) {
    for (ConCommand* c = g_commands.head; c; c = CmdRegistry::next(c)) fn(c->name(), c->help(), c->flags(), user);
}

const char* cmd_help(std::string_view name) {
    const ConCommand* c = find_command(name);
    return c ? c->help() : nullptr;
}

}  // namespace grim
