// Fuzz target: process command line (engine/core/cmdline.h).
//
// Input: NUL-separated argv strings (argv[0] first, at most 256). Exercises
// cmdline_has / cmdline_value / cmdline_int for flags taken from the input
// and cmdline_plus_commands, and checks that the generated command text
// round-trips: every '+command' group becomes exactly one line that starts
// with the command text and whose remaining arguments tokenize (CmdArgs)
// back to the original words, with double quotes turned into single quotes
// and line breaks into spaces (the documented quoting rule).
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include "engine/core/cmd.h"
#include "engine/core/cmdline.h"
#include "engine/core/string_util.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using namespace grim;

void check(bool ok) {
    if (!ok) std::abort();
}

bool is_flag(const char* a) { return a[0] == '-' && !(is_digit_ascii(a[1]) || a[1] == '.'); }
bool is_command_or_flag(const char* a) { return a[0] == '+' || is_flag(a); }

}  // namespace

extern "C" int LLVMFuzzerInitialize(int* argc, char*** argv) {
    (void)argc;
    (void)argv;
    grim_fuzz::init_logging();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    // Build argv (each string NUL-terminated in our own storage).
    std::vector<std::string> storage;
    std::string_view all(reinterpret_cast<const char*>(data), size);
    while (storage.size() < 256) {
        const size_t nul = all.find('\0');
        storage.emplace_back(all.substr(0, nul));
        if (nul == std::string_view::npos) break;
        all = all.substr(nul + 1);
    }
    std::vector<const char*> argv;
    for (const std::string& s : storage) argv.push_back(s.c_str());
    const int argc = static_cast<int>(argv.size());
    cmdline_init(argc, argv.data());
    check(cmdline_argc() == argc);
    check(cmdline_argv(argc) == nullptr && cmdline_argv(-1) == nullptr);

    for (int i = 0; i < argc; ++i) {
        const char* a = argv[static_cast<size_t>(i)];
        grim_fuzz::consume(cmdline_has(a));
        const char* v = cmdline_value(a);
        if (v) check(!is_command_or_flag(v));
        grim_fuzz::consume(cmdline_int(a, -1));
    }
    check(!cmdline_has(nullptr) && cmdline_value(nullptr) == nullptr);

    TextBuilder text(MemTag::Temp);
    cmdline_plus_commands(text);

    // Expected lines: one per '+cmd' group: the command text, then its words.
    struct Line {
        std::string command;
        std::vector<std::string> words;
    };
    std::vector<Line> expected;
    for (int i = 1; i < argc; ++i) {
        const char* a = argv[static_cast<size_t>(i)];
        if (a[0] != '+' || a[1] == '\0') continue;
        Line line;
        line.command = a + 1;
        for (char& c : line.command) {
            if (c == '\n' || c == '\r') c = ' ';
        }
        while (i + 1 < argc && !is_command_or_flag(argv[static_cast<size_t>(i) + 1])) {
            ++i;
            std::string w = argv[static_cast<size_t>(i)];
            for (char& c : w) {
                if (c == '"') c = '\'';
                if (c == '\n' || c == '\r') c = ' ';
            }
            line.words.push_back(std::move(w));
        }
        expected.push_back(std::move(line));
    }

    std::string_view out = text.view();
    size_t line_index = 0;
    while (!out.empty()) {
        const size_t nl = out.find('\n');
        check(nl != std::string_view::npos);  // every line ends in '\n'
        const std::string_view line = out.substr(0, nl);
        out = out.substr(nl + 1);
        check(line_index < expected.size());
        const Line& want = expected[line_index];
        check(line.substr(0, want.command.size()) == want.command);
        CmdArgs args;
        if (args.tokenize(line.substr(want.command.size()))) {
            check(args.argc() == want.words.size());
            for (u32 k = 0; k < args.argc(); ++k) check(want.words[k] == args.argv(k));
        }
        ++line_index;
    }
    check(line_index == expected.size());
    return 0;
}
