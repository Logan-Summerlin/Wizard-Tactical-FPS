// Fuzz target: process command line (engine/core/cmdline.h). Input: NUL-separated argv strings (argv[0] first, at most
// 256). The text of the "+command" arguments must tokenize back into the original words.
#include "engine/core/cmdline.h"

#include <string>
#include <vector>

#include "engine/core/cmd.h"
#include "engine/core/string_util.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using namespace grim;
using namespace grim_fuzz;

bool is_command_or_flag(const std::string& a) {
    return a[0] == '+' || (a[0] == '-' && !(is_digit_ascii(a[1]) || a[1] == '.'));
}

// One '+cmd' group: the command text, then its words.
struct Line {
    std::string command;
    std::vector<std::string> words;
};

std::string clean(std::string s, bool quotes) {
    for (char& c : s) {
        if (c == '\n' || c == '\r') c = ' ';
        if (quotes && c == '"') c = '\'';
    }
    return s;
}

std::vector<Line> expected_lines(const std::vector<std::string>& args) {
    std::vector<Line> lines;
    bool open = false;  // words belong to the last line
    for (size_t i = 1; i < args.size(); ++i) {
        const std::string& a = args[i];
        if (!is_command_or_flag(a)) {
            if (open) lines.back().words.push_back(clean(a, true));
            continue;
        }
        open = a[0] == '+' && a.size() > 1;
        if (open) lines.push_back(Line{clean(a.substr(1), false), {}});
    }
    return lines;
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***) { return init_logging(); }

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    std::vector<std::string> args;
    std::string_view all = as_text(data, size);
    for (bool more = true; more && args.size() < 256;) {
        more = all.find('\0') != std::string_view::npos;
        args.emplace_back(next_part(all, '\0'));
    }
    std::vector<const char*> argv;
    for (const std::string& s : args) argv.push_back(s.c_str());
    const int argc = static_cast<int>(argv.size());
    cmdline_init(argc, argv.data());
    check(cmdline_argc() == argc && cmdline_argv(argc) == nullptr && cmdline_argv(-1) == nullptr);
    for (const char* a : argv) {
        consume(cmdline_has(a));
        const char* v = cmdline_value(a);
        check(!v || !is_command_or_flag(v));
        consume(cmdline_int(a, -1));
    }

    TextBuilder text(MemTag::Temp);
    cmdline_plus_commands(text);
    std::string_view out = text.view();
    check(out.empty() || out.back() == '\n');
    for (const Line& want : expected_lines(args)) {
        const std::string_view line = next_part(out, '\n');
        check(line.starts_with(want.command));
        CmdArgs parsed;
        if (!parsed.tokenize(line.substr(want.command.size()))) continue;
        check(parsed.argc() == want.words.size());
        for (u32 k = 0; k < parsed.argc(); ++k) check(want.words[k] == parsed.argv(k));
    }
    check(out.empty());
    return 0;
}
