// Portable replay driver for the fuzz targets (builds without libFuzzer:
// GCC, MSVC, plain Clang, ASan/UBSan, TSan, coverage).
//
//   grim_fuzz_<name> [-v] <file-or-dir>...
//
// Runs every given file once through LLVMFuzzerTestOneInput; directories are
// walked recursively and their files run in sorted (byte-wise path) order, so
// a replay is deterministic. Prints one summary line:
//
//   grim_fuzz_gdf: 123 inputs, 45678 bytes, 0.012 s (slowest 0.001 s: corpus/gdf/x)
//
// -v prints each input before running it (find the input that crashes).
// Exit status: 0 when every input ran, 1 when a path does not exist or a
// file cannot be read, 2 on usage errors. A crashing input aborts the process
// (sanitizer report or a fatal signal), which ctest reports as a failure.
//
// libFuzzer builds (GRIM_FUZZ=ON, linux-fuzz preset) do not use this file:
// libFuzzer's own main replays with `-runs=0 <dirs>`, and the ctest replay
// tests pass exactly that.
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

extern "C" int LLVMFuzzerInitialize(int* argc, char*** argv);
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size);

namespace {

namespace fs = std::filesystem;

bool read_file(const fs::path& path, std::vector<uint8_t>& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return !f.bad();
}

// Appends every regular file under `path` (or `path` itself); false when the
// path does not exist.
bool collect(const fs::path& path, std::vector<fs::path>& files) {
    std::error_code ec;
    const fs::file_status st = fs::status(path, ec);
    if (ec || !fs::exists(st)) return false;
    if (fs::is_directory(st)) {
        std::vector<fs::path> found;
        for (fs::recursive_directory_iterator it(path, ec), end; !ec && it != end; it.increment(ec)) {
            std::error_code ec2;
            if (it->is_regular_file(ec2)) found.push_back(it->path());
        }
        if (ec) return false;
        std::sort(found.begin(), found.end(),
                  [](const fs::path& a, const fs::path& b) { return a.generic_string() < b.generic_string(); });
        files.insert(files.end(), found.begin(), found.end());
        return true;
    }
    files.push_back(path);
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    const std::string exe = argc > 0 ? fs::path(argv[0]).stem().string() : "grim_fuzz";
    bool verbose = false;
    std::vector<std::string> inputs;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "-v") == 0) {
            verbose = true;
        } else if (std::strcmp(argv[i], "-h") == 0 || std::strcmp(argv[i], "--help") == 0) {
            std::printf("usage: %s [-v] <file-or-dir>...\n", exe.c_str());
            return 0;
        } else if (argv[i][0] == '-' && argv[i][1] != '\0') {
            // libFuzzer flags (-runs=0, -max_len=...) are accepted and ignored so
            // the same command line works with both drivers.
            if (std::strncmp(argv[i], "-runs=", 6) != 0 && std::strncmp(argv[i], "-max_len=", 9) != 0 &&
                std::strncmp(argv[i], "-timeout=", 9) != 0 && std::strncmp(argv[i], "-rss_limit_mb=", 14) != 0) {
                std::fprintf(stderr, "%s: unknown option %s (this is the replay driver, not libFuzzer)\n", exe.c_str(),
                             argv[i]);
                return 2;
            }
        } else {
            inputs.emplace_back(argv[i]);
        }
    }
    if (inputs.empty()) {
        std::fprintf(stderr, "usage: %s [-v] <file-or-dir>...\n", exe.c_str());
        return 2;
    }

    LLVMFuzzerInitialize(&argc, &argv);

    std::vector<fs::path> files;
    int missing = 0;
    for (const std::string& in : inputs) {
        if (!collect(fs::path(in), files)) {
            std::fprintf(stderr, "%s: no such file or directory: %s\n", exe.c_str(), in.c_str());
            ++missing;
        }
    }

    using Clock = std::chrono::steady_clock;
    const Clock::time_point start = Clock::now();
    double slowest = 0.0;
    std::string slowest_path;
    size_t bytes = 0;
    size_t ran = 0;
    std::vector<uint8_t> data;
    for (const fs::path& file : files) {
        if (!read_file(file, data)) {
            std::fprintf(stderr, "%s: cannot read %s\n", exe.c_str(), file.string().c_str());
            ++missing;
            continue;
        }
        if (verbose) {
            std::printf("%s: running %s (%zu bytes)\n", exe.c_str(), file.string().c_str(), data.size());
            std::fflush(stdout);
        }
        // An exact-size heap copy: ASan then catches reads one past the end.
        std::vector<uint8_t> exact(data.begin(), data.end());
        const Clock::time_point t0 = Clock::now();
        LLVMFuzzerTestOneInput(exact.empty() ? nullptr : exact.data(), exact.size());
        const double dt = std::chrono::duration<double>(Clock::now() - t0).count();
        if (dt > slowest) {
            slowest = dt;
            slowest_path = file.generic_string();
        }
        bytes += data.size();
        ++ran;
    }
    const double total = std::chrono::duration<double>(Clock::now() - start).count();
    std::printf("%s: %zu inputs, %zu bytes, %.3f s", exe.c_str(), ran, bytes, total);
    if (ran) std::printf(" (slowest %.3f s: %s)", slowest, slowest_path.c_str());
    std::printf("\n");
    return missing ? 1 : 0;
}
