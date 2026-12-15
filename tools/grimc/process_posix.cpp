// POSIX child processes: fork + execve with a pipe for stdout/stderr.
#include <fcntl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <system_error>

#include "tools/grimc/process.h"

extern char** environ;  // NOLINT(readability-redundant-declaration): macOS unistd.h does not declare environ

namespace grimc {

std::string executable_name(const std::string& tool) { return tool; }

ProcessResult run_process(const std::vector<std::string>& argv, const fs::path& cwd,
                          const std::vector<std::pair<std::string, std::string>>& env) {
    ProcessResult result;
    if (argv.empty()) {
        result.error = "empty command";
        return result;
    }

    // Everything the child needs is prepared before fork(): after fork only
    // async-signal-safe calls are made.
    std::vector<std::string> env_strings;
    for (char** e = environ; e && *e; ++e) {
        const std::string entry(*e);
        bool overridden = false;
        for (const auto& kv : env) {
            if (entry.size() > kv.first.size() && entry.compare(0, kv.first.size(), kv.first) == 0 &&
                entry[kv.first.size()] == '=') {
                overridden = true;
                break;
            }
        }
        if (!overridden) env_strings.push_back(entry);
    }
    for (const auto& kv : env) env_strings.push_back(kv.first + "=" + kv.second);
    std::vector<char*> envp;
    for (std::string& s : env_strings) envp.push_back(s.data());
    envp.push_back(nullptr);
    std::vector<std::string> args = argv;
    std::vector<char*> argp;
    for (std::string& s : args) argp.push_back(s.data());
    argp.push_back(nullptr);
    const std::string dir = cwd.string();

    int fds[2];
    if (pipe(fds) != 0) {
        result.error = std::string("pipe() failed: ") + std::generic_category().message(errno);
        return result;
    }
    // Lets the parent detect exec failure: the write end closes on exec.
    int exec_fds[2];
    if (pipe(exec_fds) != 0) {
        close(fds[0]);
        close(fds[1]);
        result.error = std::string("pipe() failed: ") + std::generic_category().message(errno);
        return result;
    }
    fcntl(exec_fds[1], F_SETFD, FD_CLOEXEC);

    const pid_t pid = fork();
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        close(exec_fds[0]);
        close(exec_fds[1]);
        result.error = std::string("fork() failed: ") + std::generic_category().message(errno);
        return result;
    }
    if (pid == 0) {
        close(fds[0]);
        close(exec_fds[0]);
        if (!dir.empty() && chdir(dir.c_str()) != 0) {
            const int err = errno;
            (void)!write(exec_fds[1], &err, sizeof(err));
            _exit(127);
        }
        dup2(fds[1], STDOUT_FILENO);
        dup2(fds[1], STDERR_FILENO);
        if (fds[1] > STDERR_FILENO) close(fds[1]);
        const int devnull = open("/dev/null", O_RDONLY);
        if (devnull >= 0) {
            dup2(devnull, STDIN_FILENO);
            if (devnull > STDERR_FILENO) close(devnull);
        }
        execve(argp[0], argp.data(), envp.data());
        const int err = errno;
        (void)!write(exec_fds[1], &err, sizeof(err));
        _exit(127);
    }

    close(fds[1]);
    close(exec_fds[1]);
    char buf[4096];
    for (;;) {
        const ssize_t n = read(fds[0], buf, sizeof(buf));
        if (n > 0) {
            result.output.append(buf, static_cast<size_t>(n));
        } else if (n == 0 || errno != EINTR) {
            break;  // end of output, or a read error other than an interrupted call
        }
    }
    close(fds[0]);
    int exec_errno = 0;
    ssize_t got;
    do {
        got = read(exec_fds[0], &exec_errno, sizeof(exec_errno));
    } while (got < 0 && errno == EINTR);
    close(exec_fds[0]);

    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) break;
    }
    if (got == static_cast<ssize_t>(sizeof(exec_errno))) {
        result.error = "cannot run '" + argv[0] + "': " + std::generic_category().message(exec_errno);
        return result;
    }
    result.started = true;
    if (WIFEXITED(status)) {
        result.exit_code = WEXITSTATUS(status);
    } else if (WIFSIGNALED(status)) {
        result.exit_code = 128 + WTERMSIG(status);
    }
    return result;
}

}  // namespace grimc
