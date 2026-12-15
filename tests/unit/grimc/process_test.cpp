// grimc: child processes (POSIX build; the Win32 path is syntax-checked with MinGW).
#include <doctest.h>

#include "tools/grimc/process.h"

using namespace grimc;

#if !defined(_WIN32)
TEST_CASE("process: output, exit codes, environment and working directory") {
    const fs::path tmp = fs::temp_directory_path();
    ProcessResult r = run_process({"/bin/sh", "-c", "echo out; echo err 1>&2; pwd; echo \"$GRIMC_TEST_VAR\"; exit 3"},
                                  tmp, {{"GRIMC_TEST_VAR", "hello"}});
    REQUIRE(r.started);
    CHECK(r.exit_code == 3);
    CHECK(r.output.find("out\n") != std::string::npos);
    CHECK(r.output.find("err\n") != std::string::npos);
    CHECK(r.output.find("hello") != std::string::npos);
    CHECK(r.output.find(fs::canonical(tmp).string()) != std::string::npos);

    r = run_process({"/bin/sh", "-c", "kill -9 $$"}, {}, {});
    REQUIRE(r.started);
    CHECK(r.exit_code == 128 + 9);

    r = run_process({"/nonexistent/grimc_no_such_tool"}, {}, {});
    CHECK_FALSE(r.started);
    CHECK(r.error.find("cannot run") != std::string::npos);

    r = run_process({"/bin/true"}, "/nonexistent_dir_for_grimc", {});
    CHECK_FALSE(r.started);
    CHECK(executable_name("qbsp") == "qbsp");
}
#endif
