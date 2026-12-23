// Helpers shared by the engine/core unit tests.
#pragma once

#include <doctest.h>

#include <initializer_list>
#include <string>
#include <vector>

#include "engine/core/log.h"
#include "engine/core/types.h"

namespace grim_test {

// Captures log lines (and silences stdout) for the lifetime of the object.
class LogCapture {
public:
    LogCapture() {
        grim::log_set_stdout_enabled(false);
        grim::log_add_sink(&LogCapture::sink, this);
    }
    ~LogCapture() {
        grim::log_remove_sink(&LogCapture::sink, this);
        grim::log_set_stdout_enabled(true);
    }
    LogCapture(const LogCapture&) = delete;
    LogCapture& operator=(const LogCapture&) = delete;

    bool contains(const std::string& needle) const {
        for (const auto& l : lines) {
            if (l.find(needle) != std::string::npos) return true;
        }
        return false;
    }
    int count_level(grim::LogLevel level) const {
        int n = 0;
        for (auto lv : levels) n += (lv == level) ? 1 : 0;
        return n;
    }
    void clear() {
        lines.clear();
        levels.clear();
    }

    std::vector<std::string> lines;
    std::vector<grim::LogLevel> levels;

private:
    static void sink(grim::LogLevel level, const char* line, void* user) {
        auto* self = static_cast<LogCapture*>(user);
        self->lines.emplace_back(line);
        self->levels.push_back(level);
    }
};

// Records assertion failures instead of aborting while alive.
class AssertCapture {
public:
    AssertCapture() {
        count() = 0;
        previous_ = grim::set_assert_handler(&AssertCapture::handler);
    }
    ~AssertCapture() { grim::set_assert_handler(previous_); }
    AssertCapture(const AssertCapture&) = delete;
    AssertCapture& operator=(const AssertCapture&) = delete;

    int failures() const { return count(); }

private:
    static int& count() {
        static int n = 0;
        return n;
    }
    static void handler(const char*, int, const char*, const char*) { ++count(); }
    grim::AssertHandler previous_;
};

// A text and a part of the error message it must give ("" = none).
struct ErrorCase {
    std::string text;
    const char* expected;
};

// Checks error_of(text), a function that returns the message of a parser ("" on success), for every case.
template <typename ErrorOf>
void check_errors(ErrorOf&& error_of, std::initializer_list<ErrorCase> cases) {
    for (const ErrorCase& c : cases) {
        const std::string message = error_of(c.text);
        CAPTURE(c.text);
        CAPTURE(message);
        CAPTURE(c.expected);
        CHECK(message.empty() == (c.expected[0] == '\0'));
        CHECK(message.find(c.expected) != std::string::npos);
    }
}

}  // namespace grim_test
