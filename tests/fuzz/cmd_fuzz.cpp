// Fuzz target: command buffer, command-line tokenizer, aliases and cfg text execution (engine/core/cmd.h, cvar.h).
// Input: a mode byte (low 3 bits: how the text runs; next bits: its source), the command text, then NUL-separated files
// ("path\ntext") that `exec` can read.
#include "engine/core/cmd.h"

#include <cstring>
#include <string_view>

#include "engine/core/array.h"
#include "engine/core/cvar.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using namespace grim;
using namespace grim_fuzz;

struct File {
    std::string_view path;
    std::string_view text;
};
constexpr usize kMaxFiles = 16;
File g_files[kMaxFiles];
usize g_file_count = 0;

bool read_file(const char* path, Array<char>& out, void*) {
    for (usize i = 0; i < g_file_count; ++i) {
        if (g_files[i].path != path) continue;
        out.clear();
        out.append(Span<const char>(g_files[i].text.data(), g_files[i].text.size()));
        return true;
    }
    return false;
}

// Invariants of the arguments every command receives.
void check_args(const CmdArgs& args) {
    const std::string_view line = args.line();
    check(args.argc() <= kCmdMaxArgs && line.size() < kCmdMaxLineLength);
    usize total = 0;
    for (u32 i = 0; i < args.argc(); ++i) {
        check(std::strchr(args.argv(i), '"') == nullptr);  // quotes are never part of an argument
        total += std::strlen(args.argv(i));
        const std::string_view from = args.args_from(i);
        check(from.data() >= line.data() && from.data() + from.size() <= line.data() + line.size());
    }
    check(total <= line.size());
    check(args.argv(args.argc())[0] == '\0' && args.args_from(args.argc()).empty());
}

void cmd_fuzz_nested(const CmdArgs& args) {
    check_args(args);
    cmd_execute_string(args.args_from(1), args.source());
}
void cmd_fuzz_insert(const CmdArgs& args) { cbuf_insert_text(args.args_from(1), args.source()); }
void cmd_fuzz_add(const CmdArgs& args) { cbuf_add_text(args.args_from(1), args.source()); }

// `wait N` defers up to 1000 frames: run a bounded number, reset_state() drops what is left.
void run_frames() {
    for (int frame = 0; frame < 16 && !cbuf_empty(); ++frame) cbuf_execute();
}

void reset_state() {
    cbuf_clear();
    cmd_alias_clear_all();
    cvar_destroy_user_cvars();
    cvar_set_cheats_allowed(false);
    cvar_set_replicated_locked(false);
    cvar_reset_all();
    check(cbuf_empty());
}

void check_tokenizer(std::string_view text) {
    CmdArgs args;
    const bool complete = args.tokenize(text, CmdSource::Console);
    check_args(args);
    check(!complete || args.line() == text.substr(0, args.line().size()));
    char prefix[64];
    cmd_complete_common_prefix(args.argv(0), prefix, sizeof(prefix));
    check(std::strlen(prefix) < sizeof(prefix));
}

void run_text(std::string_view text, u8 mode) {
    static constexpr CmdSource kSources[] = {CmdSource::Console, CmdSource::Config, CmdSource::CommandLine,
                                             CmdSource::Server, CmdSource::Code};
    const CmdSource source = kSources[(mode >> 3) % 5];
    switch (mode & 7u) {
        case 0:
        case 1: cbuf_add_text(text, source); break;
        case 2: cbuf_insert_text(text, source); break;
        case 3:
        case 4: cmd_execute_string(text, source); break;
        case 5:  // line by line with rotating sources, executing between lines
            for (u32 i = 0; !text.empty(); ++i) {
                cbuf_add_text(next_part(text, '\n'), kSources[i % 5]);
                cbuf_execute();
            }
            break;
        default:  // added twice (buffer compaction, chunk bookkeeping), cleared mid-way
            cbuf_add_text(text, source);
            cbuf_add_text(text, CmdSource::Config);
            cbuf_execute();
            cbuf_clear();
            break;
    }
    run_frames();
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    cmd_set_file_reader(&read_file, nullptr);
    cmd_register("fuzz_nested", &cmd_fuzz_nested, "fuzz: runs its arguments with cmd_execute_string");
    cmd_register("fuzz_insert", &cmd_fuzz_insert, "fuzz: inserts its arguments at the front of the buffer");
    cmd_register("fuzz_add", &cmd_fuzz_add, "fuzz: appends its arguments to the buffer");
    return init_logging();
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    Reader in(data, size);
    const u8 mode = in.u8();
    std::string_view rest = in.rest();
    const std::string_view text = next_part(rest, '\0');
    g_file_count = 0;
    while (!rest.empty() && g_file_count < kMaxFiles) {
        std::string_view part = next_part(rest, '\0');
        if (part.find('\n') == std::string_view::npos) continue;
        const std::string_view path = next_part(part, '\n');
        g_files[g_file_count++] = File{path, part};
    }
    check_tokenizer(text);
    run_text(text, mode);
    reset_state();
    return 0;
}
