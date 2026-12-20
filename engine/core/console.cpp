// Console scrollback and line editor (see console.h).
#include "engine/core/console.h"

#include <algorithm>
#include <cstring>

#include "engine/core/cmd.h"
#include "engine/core/cvar.h"
#include "engine/core/memory.h"
#include "engine/core/string_util.h"

namespace grim {

// ---------------------------------------------------------------------------
// ConsoleBuffer
// ---------------------------------------------------------------------------

ConsoleBuffer::~ConsoleBuffer() { shutdown(); }

bool ConsoleBuffer::init(u32 max_lines) {
    shutdown();
    if (max_lines == 0) return false;
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    text_ = static_cast<char*>(mem_alloc(static_cast<usize>(max_lines) * kLineLength, 16, MemTag::Console));
    levels_ = static_cast<LogLevel*>(mem_alloc(max_lines * sizeof(LogLevel), 16, MemTag::Console));
    if (!text_ || !levels_) {
        mem_free(text_);
        mem_free(levels_);
        text_ = nullptr;
        levels_ = nullptr;
        return false;
    }
    capacity_ = max_lines;
    head_ = count_ = 0;
    total_ = 0;
    return true;
}

void ConsoleBuffer::shutdown() {
    detach_from_log();
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    mem_free(text_);
    mem_free(levels_);
    text_ = nullptr;
    levels_ = nullptr;
    capacity_ = head_ = count_ = 0;
}

bool ConsoleBuffer::attach_to_log() {
    if (attached_) return true;
    attached_ = log_add_sink(log_sink, this);
    return attached_;
}

void ConsoleBuffer::detach_from_log() {
    if (!attached_) return;
    log_remove_sink(log_sink, this);
    attached_ = false;
}

void ConsoleBuffer::log_sink(LogLevel level, const char* line, void* user) {
    static_cast<ConsoleBuffer*>(user)->add(level, line ? std::string_view(line) : std::string_view());
}

void ConsoleBuffer::add(LogLevel level, std::string_view text) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (capacity_ == 0) return;
    usize start = 0;
    for (;;) {
        usize end = text.find('\n', start);
        const bool last = end == std::string_view::npos;
        if (last) end = text.size();
        std::string_view line = text.substr(start, end - start);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        // Hard-wrap long lines; an empty line is still a line.
        do {
            const usize n = line.size() < kLineLength - 1 ? line.size() : kLineLength - 1;
            add_line(level, line.data(), n);
            line.remove_prefix(n);
        } while (!line.empty());
        if (last) break;
        start = end + 1;
        if (start >= text.size()) break;  // trailing newline: no extra empty line
    }
}

void ConsoleBuffer::add_line(LogLevel level, const char* text, usize length) {
    u32 slot;
    if (count_ < capacity_) {
        slot = (head_ + count_) % capacity_;
        ++count_;
    } else {
        slot = head_;  // overwrite the oldest line
        head_ = (head_ + 1) % capacity_;
    }
    char* dst = text_ + static_cast<usize>(slot) * kLineLength;
    if (length) std::memcpy(dst, text, length);
    dst[length] = '\0';
    levels_[slot] = level;
    ++total_;
}

void ConsoleBuffer::clear() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    head_ = count_ = 0;
}

const char* ConsoleBuffer::line(u32 i) const {
    if (i >= count_ || capacity_ == 0) return "";
    return text_ + static_cast<usize>((head_ + i) % capacity_) * kLineLength;
}

LogLevel ConsoleBuffer::level(u32 i) const {
    if (i >= count_ || capacity_ == 0) return LogLevel::Info;
    return levels_[(head_ + i) % capacity_];
}

// ---------------------------------------------------------------------------
// ConsoleInput
// ---------------------------------------------------------------------------

void ConsoleInput::clear() {
    length_ = cursor_ = 0;
    text_[0] = '\0';
}

void ConsoleInput::set_text(std::string_view text) {
    length_ = str_copy(text_, sizeof(text_), text);
    cursor_ = length_;
}

void ConsoleInput::set_cursor(usize position) { cursor_ = position > length_ ? length_ : position; }

void ConsoleInput::insert_char(char c) {
    if (c < 32 || c > 126 || length_ >= kMaxLength) return;
    std::memmove(text_ + cursor_ + 1, text_ + cursor_, length_ - cursor_ + 1);  // includes terminator
    text_[cursor_] = c;
    ++cursor_;
    ++length_;
}

void ConsoleInput::insert_text(std::string_view text) {
    for (char c : text) insert_char(c == '\t' || c == '\n' || c == '\r' ? ' ' : c);
}

void ConsoleInput::backspace() {
    if (cursor_ == 0) return;
    std::memmove(text_ + cursor_ - 1, text_ + cursor_, length_ - cursor_ + 1);
    --cursor_;
    --length_;
}

void ConsoleInput::delete_char() {
    if (cursor_ >= length_) return;
    std::memmove(text_ + cursor_, text_ + cursor_ + 1, length_ - cursor_);
    --length_;
}

void ConsoleInput::delete_word_left() {
    const usize end = cursor_;
    move_word_left();
    const usize start = cursor_;
    if (start == end) return;
    std::memmove(text_ + start, text_ + end, length_ - end + 1);
    length_ -= end - start;
}

void ConsoleInput::move_left() {
    if (cursor_ > 0) --cursor_;
}

void ConsoleInput::move_right() {
    if (cursor_ < length_) ++cursor_;
}

void ConsoleInput::move_word_left() {
    while (cursor_ > 0 && text_[cursor_ - 1] == ' ') --cursor_;
    while (cursor_ > 0 && text_[cursor_ - 1] != ' ') --cursor_;
}

void ConsoleInput::move_word_right() {
    while (cursor_ < length_ && text_[cursor_] != ' ') ++cursor_;
    while (cursor_ < length_ && text_[cursor_] == ' ') ++cursor_;
}

void ConsoleInput::home() { cursor_ = 0; }
void ConsoleInput::end() { cursor_ = length_; }

const char* ConsoleInput::history_entry(usize i) const {
    if (i >= history_count_) return "";
    return history_[(history_head_ + kHistorySize - 1 - i) % kHistorySize];
}

void ConsoleInput::load_history_entry(isize index) {
    set_text(index < 0 ? std::string_view(saved_line_) : std::string_view(history_entry(static_cast<usize>(index))));
}

void ConsoleInput::history_prev() {
    if (history_count_ == 0) return;
    if (history_pos_ < 0) {
        str_copy(saved_line_, sizeof(saved_line_), view());
        history_pos_ = 0;
    } else if (static_cast<usize>(history_pos_) + 1 < history_count_) {
        ++history_pos_;
    } else {
        return;
    }
    load_history_entry(history_pos_);
}

void ConsoleInput::history_next() {
    if (history_pos_ < 0) return;
    --history_pos_;
    load_history_entry(history_pos_);
}

bool console_sensitive(std::string_view line) {
    return str_icontains(line, "password") || str_icontains(line, "connect ") || str_icontains(line, "connect\t") ||
           str_icontains(line, "rcon");
}

const char* ConsoleInput::submit() {
    str_copy(submitted_, sizeof(submitted_), view());
    if (!console_sensitive(view()) && length_ > 0 &&
        (history_count_ == 0 || std::strcmp(history_entry(0), text_) != 0)) {
        str_copy(history_[history_head_], sizeof(history_[0]), view());
        history_head_ = (history_head_ + 1) % kHistorySize;
        if (history_count_ < kHistorySize) ++history_count_;
    }
    clear();
    history_pos_ = -1;
    saved_line_[0] = '\0';
    return submitted_;
}

usize ConsoleInput::complete() {
    // The word to complete: first word of the command the cursor is in.
    usize command_start = 0;
    for (usize i = 0; i < cursor_; ++i) {
        if (text_[i] == ';') command_start = i + 1;
    }
    usize word_start = command_start;
    while (word_start < length_ && text_[word_start] == ' ') ++word_start;
    usize word_end = word_start;
    while (word_end < length_ && text_[word_end] != ' ' && text_[word_end] != ';') ++word_end;
    if (cursor_ < word_start || cursor_ > word_end || word_end == word_start) return 0;

    const std::string_view prefix(text_ + word_start, word_end - word_start);
    char common[ConsoleInput::kMaxLength + 1];
    const usize count = cmd_complete_common_prefix(prefix, common, sizeof(common));
    if (count == 0) return 0;

    if (count > 1) {
        // List the matches (sorted, capped) so the player sees the options.
        constexpr usize kMaxListed = 64;
        struct Collect {
            const char* names[kMaxListed];
            usize n;
        } collect{};
        cmd_complete(
            prefix,
            [](const char* match, void* user) {
                Collect& c = *static_cast<Collect*>(user);
                if (c.n < kMaxListed) c.names[c.n++] = match;
            },
            &collect);
        std::sort(collect.names, collect.names + collect.n,
                  [](const char* a, const char* b) { return str_icompare(a, b) < 0; });
        log_info("]%s", text_);
        for (usize i = 0; i < collect.n; ++i) {
            if (const Cvar* cvar = cvar_find(collect.names[i])) {
                log_info("  %s \"%s\"", collect.names[i], cvar->has_flag(CVAR_SECRET) ? "***" : cvar->str());
            } else {
                log_info("  %s", collect.names[i]);
            }
        }
        if (count > kMaxListed) log_info("  ... %zu more", count - kMaxListed);
    }

    // Rebuild the line: before + replacement (+ space for a unique match) + after.
    char rebuilt[kMaxLength + 1];
    str_copy(rebuilt, sizeof(rebuilt), std::string_view(text_, word_start));
    usize n = str_append(rebuilt, sizeof(rebuilt), common);
    const bool add_space = count == 1 && (word_end >= length_ || text_[word_end] != ' ');
    if (add_space) n = str_append(rebuilt, sizeof(rebuilt), " ");
    const usize new_cursor = n + (count == 1 && !add_space ? 1 : 0);
    str_append(rebuilt, sizeof(rebuilt), std::string_view(text_ + word_end, length_ - word_end));
    set_text(rebuilt);
    set_cursor(new_cursor);
    return count;
}

}  // namespace grim
