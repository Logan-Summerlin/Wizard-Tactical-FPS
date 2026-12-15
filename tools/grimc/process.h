// Running external programs (ericw-tools) as child processes.
//
// The program's stdout and stderr are captured together. Implementations:
// process_posix.cpp (fork + execve, pipe) and process_win32.cpp
// (CreateProcess with an inherited pipe). GPL tools are only ever run as
// separate programs (PROJECT_PLAN §22).
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "tools/grimc/grimc_common.h"

namespace grimc {

struct ProcessResult {
    bool started = false;     // false: the program could not be started (see error)
    int exit_code = -1;       // exit status; 128 + signal number when killed (POSIX)
    std::string output;       // stdout + stderr, interleaved as written
    std::string error;        // why it could not be started
};

// Runs argv[0] (a path) with arguments argv[1..] in directory `cwd`, with the
// current environment plus `env` (name, value) overrides.
ProcessResult run_process(const std::vector<std::string>& argv, const fs::path& cwd,
                          const std::vector<std::pair<std::string, std::string>>& env);

// Executable file name for a tool on this platform ("qbsp" / "qbsp.exe").
std::string executable_name(const std::string& tool);

}  // namespace grimc
