// Win32 child processes: CreateProcessA with an inherited pipe for stdout/stderr.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstring>

#include "tools/grimc/process.h"

namespace grimc {

namespace {

// Quotes one argument following the MSVC runtime command line rules.
std::string quote_arg(const std::string& arg) {
    if (!arg.empty() && arg.find_first_of(" \t\n\v\"") == std::string::npos) return arg;
    std::string out = "\"";
    size_t backslashes = 0;
    for (char c : arg) {
        if (c == '\\') {
            ++backslashes;
        } else if (c == '"') {
            out.append(backslashes * 2 + 1, '\\');
            out.push_back('"');
            backslashes = 0;
            continue;
        } else {
            backslashes = 0;
        }
        out.push_back(c);
    }
    out.append(backslashes, '\\');
    out.push_back('"');
    return out;
}

bool iequal_prefix(const char* entry, const std::string& name) {
    for (size_t i = 0; i < name.size(); ++i) {
        const char a = entry[i];
        if (a == '\0') return false;
        const char la = (a >= 'A' && a <= 'Z') ? static_cast<char>(a - 'A' + 'a') : a;
        const char lb = (name[i] >= 'A' && name[i] <= 'Z') ? static_cast<char>(name[i] - 'A' + 'a') : name[i];
        if (la != lb) return false;
    }
    return entry[name.size()] == '=';
}

}  // namespace

std::string executable_name(const std::string& tool) { return tool + ".exe"; }

ProcessResult run_process(const std::vector<std::string>& argv, const fs::path& cwd,
                          const std::vector<std::pair<std::string, std::string>>& env) {
    ProcessResult result;
    if (argv.empty()) {
        result.error = "empty command";
        return result;
    }
    std::string cmdline;
    for (size_t i = 0; i < argv.size(); ++i) {
        if (i) cmdline.push_back(' ');
        cmdline += quote_arg(argv[i]);
    }

    // Environment block: current variables minus overridden ones, plus overrides.
    std::string block;
    if (char* strings = GetEnvironmentStringsA()) {
        for (const char* e = strings; *e; e += std::strlen(e) + 1) {
            bool overridden = false;
            for (const auto& kv : env) overridden = overridden || iequal_prefix(e, kv.first);
            if (!overridden) {
                block.append(e);
                block.push_back('\0');
            }
        }
        FreeEnvironmentStringsA(strings);
    }
    for (const auto& kv : env) {
        block += kv.first + "=" + kv.second;
        block.push_back('\0');
    }
    block.push_back('\0');

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    HANDLE read_end = nullptr, write_end = nullptr;
    if (!CreatePipe(&read_end, &write_end, &sa, 0)) {
        result.error = "CreatePipe failed";
        return result;
    }
    SetHandleInformation(read_end, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = write_end;
    si.hStdError = write_end;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    PROCESS_INFORMATION pi{};
    std::vector<char> cmd(cmdline.begin(), cmdline.end());
    cmd.push_back('\0');
    const std::string dir = cwd.string();
    const BOOL ok = CreateProcessA(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, block.data(),
                                   dir.empty() ? nullptr : dir.c_str(), &si, &pi);
    CloseHandle(write_end);
    if (!ok) {
        CloseHandle(read_end);
        result.error = "cannot run '" + argv[0] + "' (CreateProcess error " + std::to_string(GetLastError()) + ")";
        return result;
    }
    char buf[4096];
    DWORD n = 0;
    while (ReadFile(read_end, buf, sizeof(buf), &n, nullptr) && n > 0) result.output.append(buf, n);
    CloseHandle(read_end);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    result.started = true;
    result.exit_code = static_cast<int>(code);
    return result;
}

}  // namespace grimc
