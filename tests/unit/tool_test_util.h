// Helpers shared by the tests of the command-line tools and of the code that reads files: a temporary directory, access
// to whole files and one run of a tool's command line.
#pragma once

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace grim_test {

namespace stdfs = std::filesystem;

// Unique empty directory below the system temp dir, removed on destruction.
class TempDir {
public:
    explicit TempDir(const char* tag) {
        static std::atomic<unsigned> counter{0};
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = stdfs::temp_directory_path() /
                ("grim_" + std::string(tag) + "_" + std::to_string(stamp) + "_" + std::to_string(counter++));
        stdfs::create_directories(path_);
    }
    ~TempDir() {
        std::error_code ec;
        stdfs::remove_all(path_, ec);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;

    const stdfs::path& path() const { return path_; }
    std::string str() const { return path_.generic_string(); }
    std::string sub(const std::string& rel) const { return (path_ / rel).generic_string(); }

private:
    stdfs::path path_;
};

inline void write_file(const stdfs::path& path, const std::string& content) {
    stdfs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << content;
    out.close();
    // Fail loudly: Windows cannot replace a file that is still open or mapped.
    if (!out) throw std::runtime_error("write_file: cannot write " + path.string());
}

inline void write_bytes(const stdfs::path& path, const std::vector<unsigned char>& bytes) {
    write_file(path, std::string(bytes.begin(), bytes.end()));
}

inline std::string read_file(const stdfs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

inline bool contains(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

struct ToolResult {
    int code;
    std::string out;
    std::string err;
};

// Runs a tool's `int run(int argc, const char* const* argv, std::ostream& out, std::ostream& err)`.
template <typename Run>
ToolResult run_tool(Run&& run, const std::vector<std::string>& args) {
    std::vector<const char*> argv{"tool"};
    for (const std::string& a : args) argv.push_back(a.c_str());
    std::ostringstream out, err;
    const int code = run(static_cast<int>(argv.size()), argv.data(), out, err);
    return {code, out.str(), err.str()};
}

}  // namespace grim_test
