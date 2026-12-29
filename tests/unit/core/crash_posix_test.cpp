// The crash handler (engine/core/crash.h), in a child process that really crashes.
#include <doctest.h>
#include <signal.h>  // NOLINT(modernize-deprecated-headers): raise() and SIGSEGV with the POSIX wait macros
#include <sys/wait.h>
#include <unistd.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "engine/core/crash.h"
#include "engine/core/log.h"
#include "engine/core/time.h"

namespace {

std::string read_and_remove(const std::filesystem::path& path) {
    std::ifstream in(path);
    std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    in.close();
    std::filesystem::remove(path);
    return text;
}

}  // namespace

TEST_CASE("crash: the log keeps its last lines and gets the call stack, the previous log is kept") {
    const std::filesystem::path path = std::filesystem::temp_directory_path() /
                                       ("grim_crash_test_" + std::to_string(grim::time_nanoseconds()) + ".log");
    std::ofstream(path) << "the run before\n";
    const pid_t child = ::fork();
    REQUIRE(child >= 0);
    if (child == 0) {
        grim::log_set_stdout_enabled(false);
        [[maybe_unused]] const bool open = grim::log_open_file(path.string().c_str());
        grim::log_info("not flushed yet");
        grim::crash_handler_install();
        [[maybe_unused]] const FILE* quiet = std::freopen("/dev/null", "w", stderr);
        ::raise(SIGSEGV);
        ::_exit(0);
    }
    int status = 0;
    REQUIRE(::waitpid(child, &status, 0) == child);
    const std::string log = read_and_remove(path);
    CHECK(read_and_remove(path.string() + ".prev") == "the run before\n");
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
    // The sanitizer's own handler reports the crash.
    CHECK_FALSE((WIFEXITED(status) && WEXITSTATUS(status) == 0));
#else
    CHECK(WIFSIGNALED(status));
    CHECK(WTERMSIG(status) == SIGSEGV);
    CHECK(log.find("not flushed yet") != std::string::npos);
    CHECK(log.find("CRASH: segmentation fault, call stack:") > log.find("not flushed yet"));
    CHECK(log.find("grim_tests_core") != std::string::npos);
#endif
}
