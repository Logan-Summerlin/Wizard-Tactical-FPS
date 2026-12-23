// Replay driver for the fuzz targets in builds without libFuzzer (GCC, MSVC, sanitizer and coverage builds): runs every
// file of the given files and directories once. libFuzzer options ("-runs=0") are ignored; -v names each input.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

#include "tests/fuzz/fuzz_common.h"

namespace fs = std::filesystem;

namespace {

// Exits when `path` does not exist or cannot be read: a replay must not pass because it ran nothing.
[[noreturn]] void fail(const char* what, const fs::path& path) {
    std::fprintf(stderr, "%s: %s\n", what, path.string().c_str());
    std::_Exit(1);
}

void collect(const fs::path& path, std::vector<fs::path>& files) {
    std::error_code ec;
    if (!fs::is_directory(path, ec)) {
        if (!fs::exists(path, ec)) fail("no such file or directory", path);
        files.push_back(path);
        return;
    }
    const size_t first = files.size();
    for (const fs::directory_entry& e : fs::recursive_directory_iterator(path)) {
        if (e.is_regular_file()) files.push_back(e.path());
    }
    std::sort(files.begin() + static_cast<std::ptrdiff_t>(first), files.end());
}

}  // namespace

int main(int argc, char** argv) {
    bool verbose = false;
    std::vector<fs::path> files;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "-v") == 0) {
            verbose = true;
        } else if (argv[i][0] != '-') {
            collect(argv[i], files);
        }
    }
    if (files.empty()) {
        std::fprintf(stderr, "usage: %s [-v] <file-or-dir>...\n", argv[0]);
        return 2;
    }
    LLVMFuzzerInitialize(&argc, &argv);
    for (const fs::path& file : files) {
        std::ifstream f(file, std::ios::binary);
        if (!f) fail("cannot read", file);
        // A buffer of the exact size, so that ASan catches reads one past the end.
        std::vector<uint8_t> data(fs::file_size(file));
        f.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()));
        if (verbose) {
            std::printf("%s (%zu bytes)\n", file.string().c_str(), data.size());
            std::fflush(stdout);
        }
        LLVMFuzzerTestOneInput(data.data(), data.size());
    }
    std::printf("%zu inputs\n", files.size());
    return 0;
}
