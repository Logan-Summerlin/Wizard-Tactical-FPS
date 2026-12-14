// Fuzz target: command buffer, command-line tokenizer, aliases and cfg text
// execution (engine/core/cmd.h, cvar.h).
//
// Input layout (NUL-separated parts):
//   byte 0         mode: which API runs the text and with which CmdSource
//   part 0         command text (the rest up to the first NUL)
//   parts 1..N     in-memory files for `exec`: "<path>\n<contents>"
//
// Only grim_core is linked, so the reachable commands are the harmless
// built-ins (echo, exec, alias, unalias, aliaslist, wait, set, seta, toggle,
// incrementvar, reset, cvarlist, cmdlist, find, help, vstr, mem_report,
// profile_counters) plus three test-only commands registered here that
// re-enter the buffer (fuzz_nested, fuzz_insert, fuzz_add). `exec` reads
// through cmd_set_file_reader from the input's files only: the real
// filesystem is never touched. There is no quit and nothing writes files.
//
// State reset after every input: command buffer, aliases, user-created cvars
// (cvar_destroy_user_cvars) and every cvar's value.
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string_view>

#include "engine/core/array.h"
#include "engine/core/cmd.h"
#include "engine/core/cvar.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using namespace grim;

void check(bool ok) {
    if (!ok) std::abort();
}

constexpr usize kMaxFiles = 16;
struct File {
    std::string_view path;
    std::string_view text;
};
File g_files[kMaxFiles];
usize g_file_count = 0;
u32 g_reads = 0;

bool read_file(const char* path, Array<char>& out, void* user) {
    (void)user;
    ++g_reads;
    for (usize i = 0; i < g_file_count; ++i) {
        if (g_files[i].path == path) {
            out.clear();
            out.append(Span<const char>(g_files[i].text.data(), g_files[i].text.size()));
            return true;
        }
    }
    return false;
}

// Invariants of the arguments every command receives.
void check_args(const CmdArgs& args) {
    check(args.argc() <= kCmdMaxArgs);
    check(args.line().size() < kCmdMaxLineLength);
    usize total = 0;
    for (u32 i = 0; i < args.argc(); ++i) {
        const char* a = args.argv(i);
        check(a != nullptr);
        check(std::strchr(a, '"') == nullptr);  // quotes are never part of an argument
        total += std::strlen(a);
        const std::string_view from = args.args_from(i);
        check(from.data() >= args.line().data() &&
              from.data() + from.size() <= args.line().data() + args.line().size());
    }
    check(total <= args.line().size());
    check(args.argv(args.argc())[0] == '\0');
    check(args.args_from(args.argc()).empty());
}

void cmd_fuzz_nested(const CmdArgs& args) {
    check_args(args);
    cmd_execute_string(args.args_from(1), args.source());
}
void cmd_fuzz_insert(const CmdArgs& args) {
    check_args(args);
    cbuf_insert_text(args.args_from(1), args.source());
}
void cmd_fuzz_add(const CmdArgs& args) {
    check_args(args);
    cbuf_add_text(args.args_from(1), args.source());
}

void reset_state() {
    cbuf_clear();
    cmd_alias_clear_all();
    cvar_destroy_user_cvars();
    cvar_set_cheats_allowed(false);
    cvar_set_replicated_locked(false);
    cvar_reset_all();
}

void run_frames() {
    // `wait N` defers up to 1000 frames; give the buffer a bounded number of
    // frames, then drop what is left (the next input starts clean anyway).
    // 16 frames: an alias loop may run kMaxCommandsPerRun (65536) commands in
    // every frame, so more frames only make such inputs slower.
    for (int frame = 0; frame < 16 && !cbuf_empty(); ++frame) cbuf_execute();
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int* argc, char*** argv) {
    (void)argc;
    (void)argv;
    grim_fuzz::init_logging();
    cmd_set_file_reader(&read_file, nullptr);
    cmd_register("fuzz_nested", &cmd_fuzz_nested, "fuzz: runs its arguments with cmd_execute_string");
    cmd_register("fuzz_insert", &cmd_fuzz_insert, "fuzz: inserts its arguments at the front of the buffer");
    cmd_register("fuzz_add", &cmd_fuzz_add, "fuzz: appends its arguments to the buffer");
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    grim_fuzz::Reader in(data, size);
    const u8 mode = in.u8();
    const std::string_view all = in.rest();

    // Part 0: the command text; parts 1..: files.
    std::string_view rest = all;
    std::string_view text = rest;
    g_file_count = 0;
    if (const usize nul = rest.find('\0'); nul != std::string_view::npos) {
        text = rest.substr(0, nul);
        rest = rest.substr(nul + 1);
        while (!rest.empty() && g_file_count < kMaxFiles) {
            std::string_view part = rest;
            const usize next = rest.find('\0');
            if (next != std::string_view::npos) {
                part = rest.substr(0, next);
                rest = rest.substr(next + 1);
            } else {
                rest = {};
            }
            const usize nl = part.find('\n');
            if (nl == std::string_view::npos) continue;
            g_files[g_file_count++] = File{part.substr(0, nl), part.substr(nl + 1)};
        }
    }

    // The tokenizer on its own.
    {
        CmdArgs args;
        const bool complete = args.tokenize(text, CmdSource::Console);
        check_args(args);
        if (complete) check(args.line() == text.substr(0, args.line().size()));
        char prefix[64];
        cmd_complete_common_prefix(args.argv(0), prefix, sizeof(prefix));
        check(std::strlen(prefix) < sizeof(prefix));
    }

    static constexpr CmdSource kSources[] = {CmdSource::Console, CmdSource::Config, CmdSource::CommandLine,
                                             CmdSource::Server, CmdSource::Code};
    const CmdSource source = kSources[(mode >> 3) % 5];
    switch (mode & 7u) {
        case 0:
        case 1:
            cbuf_add_text(text, source);
            run_frames();
            break;
        case 2:
            cbuf_insert_text(text, source);
            run_frames();
            break;
        case 3:
        case 4:
            cmd_execute_string(text, source);
            run_frames();  // text after a `wait`
            break;
        case 5: {
            // Line by line with rotating sources, executing between lines.
            std::string_view t = text;
            u32 i = 0;
            while (!t.empty()) {
                const usize nl = t.find('\n');
                const std::string_view line = t.substr(0, nl);
                t = nl == std::string_view::npos ? std::string_view() : t.substr(nl + 1);
                cbuf_add_text(line, kSources[i++ % 5]);
                cbuf_execute();
            }
            run_frames();
            break;
        }
        default:
            // Text added twice (buffer compaction, chunk bookkeeping) and then cleared mid-way.
            cbuf_add_text(text, source);
            cbuf_add_text(text, CmdSource::Config);
            cbuf_execute();
            cbuf_clear();
            check(cbuf_empty());
            break;
    }

    reset_state();
    check(cbuf_empty());
    return 0;
}
