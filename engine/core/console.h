// Console model (no rendering): scrollback buffer and the editable input line.
//
// ConsoleBuffer keeps the most recent lines (default 1024 x 255 chars) with
// their log level. Attach it to the log with attach_to_log(); lines arriving
// from the log are split at embedded newlines and hard-wrapped at 255 chars.
// Renderers read lines with line(i): index 0 is the OLDEST retained line,
// line_count() - 1 the newest. total_lines() increases monotonically and lets
// a renderer keep its scroll position stable as lines arrive. Writers may be
// any thread (the log calls sinks from workers); readers on another thread
// should hold the buffer's lock (lock()/unlock(), BasicLockable) while they
// iterate.
//
// ConsoleInput is the line editor: cursor movement, word jumps, history
// (up = older) and tab completion over commands, cvars and aliases:
//   one match       -> completed, followed by a space
//   several matches -> printed to the log, input extended to their common
//                      prefix
#pragma once

#include <mutex>
#include <string_view>

#include "engine/core/log.h"
#include "engine/core/types.h"

namespace grim {

class ConsoleBuffer {
public:
    static constexpr usize kLineLength = 256;  // including the terminator

    ConsoleBuffer() = default;
    ~ConsoleBuffer();
    ConsoleBuffer(const ConsoleBuffer&) = delete;
    ConsoleBuffer& operator=(const ConsoleBuffer&) = delete;

    // Allocates storage for `max_lines` lines (MemTag::Console).
    bool init(u32 max_lines = 1024);
    void shutdown();

    // Registers/unregisters this buffer as a log sink.
    bool attach_to_log();
    void detach_from_log();

    // Adds text (split at newlines, wrapped at kLineLength - 1).
    void add(LogLevel level, std::string_view text);
    void clear();

    u32 line_count() const { return count_; }
    u32 capacity() const { return capacity_; }
    u64 total_lines() const { return total_; }
    // Line i (0 = oldest retained). "" when out of range.
    const char* line(u32 i) const;
    LogLevel level(u32 i) const;

    void lock() const { mutex_.lock(); }
    void unlock() const { mutex_.unlock(); }

private:
    static void log_sink(LogLevel level, const char* line, void* user);
    void add_line(LogLevel level, const char* text, usize length);

    char* text_ = nullptr;  // capacity_ * kLineLength
    LogLevel* levels_ = nullptr;
    u32 capacity_ = 0;
    u32 head_ = 0;  // index of the oldest line
    u32 count_ = 0;
    u64 total_ = 0;
    bool attached_ = false;
    mutable std::recursive_mutex mutex_;
};

bool console_sensitive(std::string_view line);
class ConsoleInput {
public:
    static constexpr usize kMaxLength = 255;
    static constexpr usize kHistorySize = 64;

    ConsoleInput() = default;

    const char* text() const { return text_; }
    std::string_view view() const { return std::string_view(text_, length_); }
    usize length() const { return length_; }
    usize cursor() const { return cursor_; }
    bool empty() const { return length_ == 0; }

    void clear();
    void set_text(std::string_view text);  // cursor moves to the end
    void set_cursor(usize position);

    // Editing (all clamp and ignore impossible operations).
    void insert_char(char c);  // printable ASCII only
    void insert_text(std::string_view text);
    void backspace();
    void delete_char();
    void delete_word_left();
    void move_left();
    void move_right();
    void move_word_left();
    void move_word_right();
    void home();
    void end();

    // History navigation: older/newer entries; moving past the newest entry
    // restores the line that was being edited.
    void history_prev();
    void history_next();
    usize history_count() const { return history_count_; }
    const char* history_entry(usize i) const;  // 0 = newest

    // Returns the current line and resets the input. Non-empty lines that
    // differ from the newest history entry are pushed to the history. The
    // returned pointer stays valid until the next submit().
    const char* submit();

    // Completes the command name under the cursor (the first word after the
    // last ';'). Returns the number of matches.
    usize complete();

private:
    void load_history_entry(isize index);

    char text_[kMaxLength + 1] = {};
    usize length_ = 0;
    usize cursor_ = 0;

    char history_[kHistorySize][kMaxLength + 1] = {};
    usize history_head_ = 0;  // next write slot
    usize history_count_ = 0;
    isize history_pos_ = -1;  // -1 = editing a fresh line
    char saved_line_[kMaxLength + 1] = {};
    char submitted_[kMaxLength + 1] = {};
};

}  // namespace grim
