// pakc: builds and inspects .gpk packs.
#pragma once

#include <ostream>
#include <string>
#include <vector>

namespace pakc {

inline constexpr int kExitOk = 0;
inline constexpr int kExitError = 1;
inline constexpr int kExitUsage = 2;

struct BuildOptions {
    std::string src_dir;
    std::string out_path;
    std::vector<std::string> store_exts;  // lower-case, without the dot
    int level = 9;                        // LZ4-HC level, 2..12
    bool quiet = false;
};

// Files of a source tree as pack-relative paths ('/' separators, original case), sorted. Throws std::runtime_error when
// the directory cannot be read.
std::vector<std::string> collect_files(const std::string& src_dir, const std::string& exclude = {});

// Parses "ogg.WAV, png" into {"ogg", "wav", "png"}.
std::vector<std::string> parse_ext_list(const std::string& list);

int cmd_build(const BuildOptions& options, std::ostream& out, std::ostream& err);
int cmd_list(const std::string& pak, std::ostream& out, std::ostream& err);
int cmd_extract(const std::string& pak, const std::string& out_dir, std::ostream& out, std::ostream& err);
int cmd_verify(const std::string& pak, std::ostream& out, std::ostream& err);
int cmd_manifest(const std::string& pak, std::ostream& out, std::ostream& err);

void print_usage(std::ostream& out);

// Full command-line entry point (argv[0] is the program name). Never throws.
int run(int argc, const char* const* argv, std::ostream& out, std::ostream& err);

}  // namespace pakc
