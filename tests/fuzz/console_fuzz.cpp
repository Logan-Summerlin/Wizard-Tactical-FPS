// Fuzz target: console model (engine/core/console.h): the scrollback buffer
// fed with arbitrary text (line splitting, hard wrapping, ring overwrite) and
// the line editor driven by a sequence of edit operations (cursor movement,
// word jumps, history, submit, tab completion against the real command and
// cvar registry). Nothing is executed: submit() only returns the line.
//
// Input: byte 0 = scrollback capacity (1..64 lines); then operations, each an
// opcode byte followed by its operands (see the switch).
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string_view>

#include "engine/core/console.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using namespace grim;

void check(bool ok) {
    if (!ok) std::abort();
}

void check_input(const ConsoleInput& in) {
    check(in.length() <= ConsoleInput::kMaxLength);
    check(in.cursor() <= in.length());
    check(in.text()[in.length()] == '\0');
    check(in.view().size() == in.length());
    check(in.history_count() <= ConsoleInput::kHistorySize);
    for (usize i = 0; i < in.history_count(); ++i) check(std::strlen(in.history_entry(i)) <= ConsoleInput::kMaxLength);
}

void check_buffer(const ConsoleBuffer& buf, u64 total_before, u64 added_lines_min) {
    check(buf.line_count() <= buf.capacity());
    check(buf.total_lines() >= total_before + added_lines_min);
    for (u32 i = 0; i < buf.line_count(); ++i) {
        const char* line = buf.line(i);
        const usize n = std::strlen(line);
        check(n < ConsoleBuffer::kLineLength);
        check(std::strchr(line, '\n') == nullptr);
        grim_fuzz::consume(buf.level(i));
    }
    check(buf.line(buf.line_count())[0] == '\0');
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int* argc, char*** argv) {
    (void)argc;
    (void)argv;
    grim_fuzz::init_logging();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    grim_fuzz::Reader in(data, size);
    ConsoleBuffer buffer;
    check(buffer.init(1u + in.u8() % 64u));
    ConsoleInput input;

    for (int ops = 0; ops < 4096 && !in.empty(); ++ops) {
        const u8 op = in.u8();
        switch (op % 20u) {
            case 0: {
                const std::string_view text = in.chunk16();
                const u64 before = buffer.total_lines();
                buffer.add(static_cast<LogLevel>(in.u8() % 6u), text);
                check_buffer(buffer, before, 1);
                break;
            }
            case 1:
                buffer.clear();
                check(buffer.line_count() == 0);
                break;
            case 2: input.insert_char(static_cast<char>(in.u8())); break;
            case 3: input.insert_text(in.chunk8()); break;
            case 4: input.backspace(); break;
            case 5: input.delete_char(); break;
            case 6: input.delete_word_left(); break;
            case 7: input.move_left(); break;
            case 8: input.move_right(); break;
            case 9: input.move_word_left(); break;
            case 10: input.move_word_right(); break;
            case 11: input.home(); break;
            case 12: input.end(); break;
            case 13: input.history_prev(); break;
            case 14: input.history_next(); break;
            case 15: {
                const usize before = input.length();
                const char* line = input.submit();
                check(std::strlen(line) <= before);
                check(input.empty() && input.cursor() == 0);
                break;
            }
            case 16: grim_fuzz::consume(input.complete()); break;
            case 17: input.set_cursor(in.u16()); break;
            case 18: input.set_text(in.chunk16()); break;
            default: input.clear(); break;
        }
        check_input(input);
    }
    buffer.shutdown();
    return 0;
}
