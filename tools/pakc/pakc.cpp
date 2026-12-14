// pakc command implementations (see pakc.h).
#include "tools/pakc/pakc.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <system_error>

#include "engine/core/hash.h"
#include "engine/core/string_util.h"
#include "engine/fs/gpk_reader.h"
#include "engine/fs/gpk_writer.h"

namespace fs = std::filesystem;

namespace pakc {
namespace {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string hex64(unsigned long long v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%016llx", v);
    return buf;
}

std::string percent(unsigned long long part, unsigned long long whole) {
    char buf[32];
    if (whole == 0) {
        std::snprintf(buf, sizeof(buf), "%s", "-");
    } else {
        std::snprintf(buf, sizeof(buf), "%.1f%%", 100.0 * static_cast<double>(part) / static_cast<double>(whole));
    }
    return buf;
}

std::vector<unsigned char> read_file(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open '" + path.string() + "'");
    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (in.bad()) throw std::runtime_error("read error in '" + path.string() + "'");
    return bytes;
}

bool open_pack(const std::string& pak, grim::GpkReader& reader, std::ostream& err) {
    grim::Status st = reader.open(pak.c_str());
    if (!st) {
        err << "pakc: " << st.error().message << "\n";
        return false;
    }
    return true;
}

// Entry indices sorted by path, for readable output.
std::vector<grim::u32> sorted_entries(const grim::GpkReader& reader) {
    std::vector<grim::u32> order(reader.file_count());
    for (grim::u32 i = 0; i < reader.file_count(); ++i) order[i] = i;
    std::sort(order.begin(), order.end(),
              [&reader](grim::u32 a, grim::u32 b) { return std::strcmp(reader.name(a), reader.name(b)) < 0; });
    return order;
}

bool is_option(const std::string& arg, const char* a, const char* b = nullptr) {
    return arg == a || (b && arg == b);
}

}  // namespace

std::vector<std::string> parse_ext_list(const std::string& list) {
    std::vector<std::string> out;
    std::string cur;
    auto flush = [&]() {
        std::string e = lower(cur);
        cur.clear();
        // trim
        while (!e.empty() && std::isspace(static_cast<unsigned char>(e.back()))) e.pop_back();
        size_t start = 0;
        while (start < e.size() && std::isspace(static_cast<unsigned char>(e[start]))) ++start;
        e = e.substr(start);
        if (!e.empty() && e[0] == '.') e.erase(0, 1);
        if (!e.empty() && std::find(out.begin(), out.end(), e) == out.end()) out.push_back(e);
    };
    for (char c : list) {
        if (c == ',') {
            flush();
        } else {
            cur.push_back(c);
        }
    }
    flush();
    return out;
}

std::vector<std::string> collect_files(const std::string& src_dir, const std::string& exclude) {
    std::error_code ec;
    const fs::path root = fs::path(src_dir);
    if (!fs::is_directory(root, ec)) throw std::runtime_error("source directory '" + src_dir + "' not found");
    fs::path exclude_abs;
    if (!exclude.empty()) exclude_abs = fs::weakly_canonical(fs::absolute(exclude, ec), ec);

    std::vector<std::string> files;
    fs::recursive_directory_iterator it(root, fs::directory_options::none, ec);
    if (ec) throw std::runtime_error("cannot read '" + src_dir + "': " + ec.message());
    const fs::recursive_directory_iterator end;
    while (it != end) {
        const fs::directory_entry& entry = *it;
        const std::string name = entry.path().filename().string();
        const bool hidden = !name.empty() && name[0] == '.';
        std::error_code type_ec;
        const bool is_dir = entry.is_directory(type_ec);
        if (is_dir) {
            if (hidden) it.disable_recursion_pending();
        } else if (!hidden && entry.is_regular_file(type_ec) && lower(entry.path().extension().string()) != ".gpk") {
            bool skip = false;
            if (!exclude_abs.empty()) {
                std::error_code cec;
                skip = fs::weakly_canonical(fs::absolute(entry.path(), cec), cec) == exclude_abs;
            }
            if (!skip) files.push_back(entry.path().lexically_relative(root).generic_string());
        }
        it.increment(ec);
        if (ec) throw std::runtime_error("cannot read '" + src_dir + "': " + ec.message());
    }
    std::sort(files.begin(), files.end());
    return files;
}

int cmd_build(const BuildOptions& options, std::ostream& out, std::ostream& err) {
    if (options.level < 2 || options.level > 12) {
        err << "pakc: --level must be 2..12\n";
        return kExitUsage;
    }
    std::vector<std::string> files;
    try {
        files = collect_files(options.src_dir, options.out_path);
    } catch (const std::exception& e) {
        err << "pakc: " << e.what() << "\n";
        return kExitError;
    }

    grim::GpkWriter writer;
    writer.set_level(options.level);
    const fs::path root(options.src_dir);
    for (const std::string& rel : files) {
        std::vector<unsigned char> bytes;
        try {
            bytes = read_file(root / fs::path(rel));
        } catch (const std::exception& e) {
            err << "pakc: " << e.what() << "\n";
            return kExitError;
        }
        std::string ext = lower(fs::path(rel).extension().string());
        if (!ext.empty()) ext.erase(0, 1);
        const bool store =
            std::find(options.store_exts.begin(), options.store_exts.end(), ext) != options.store_exts.end();
        grim::Status st = writer.add_file(rel, bytes.data(), bytes.size(), !store);
        if (!st) {
            err << "pakc: " << rel << ": " << st.error().message << "\n";
            return kExitError;
        }
    }

    std::error_code ec;
    const fs::path out_parent = fs::path(options.out_path).parent_path();
    if (!out_parent.empty()) fs::create_directories(out_parent, ec);

    grim::GpkWriteStats stats;
    grim::Status st = writer.write(options.out_path.c_str(), &stats);
    if (!st) {
        err << "pakc: " << st.error().message << "\n";
        return kExitError;
    }
    if (!options.quiet) {
        out << "pakc: wrote " << options.out_path << ": " << stats.file_count << " files ("
            << stats.compressed_count << " compressed), " << stats.total_size << " -> " << stats.total_stored
            << " bytes (" << percent(stats.total_stored, stats.total_size) << "), pack " << stats.pack_size
            << " bytes, manifest " << hex64(stats.manifest_checksum) << "\n";
    }
    return kExitOk;
}

int cmd_list(const std::string& pak, std::ostream& out, std::ostream& err) {
    grim::GpkReader reader;
    if (!open_pack(pak, reader, err)) return kExitError;
    char line[256];
    std::snprintf(line, sizeof(line), "%12s %12s %7s  %-5s  %s\n", "size", "stored", "ratio", "flags", "path");
    out << line;
    unsigned long long total = 0;
    unsigned long long stored = 0;
    for (grim::u32 i : sorted_entries(reader)) {
        const grim::gpk::TocEntry& e = reader.entry(i);
        total += e.size;
        stored += e.stored_size;
        std::snprintf(line, sizeof(line), "%12u %12u %7s  %-5s  ", e.size, e.stored_size,
                      percent(e.stored_size, e.size).c_str(), (e.flags & grim::gpk::kEntryLz4) ? "lz4" : "store");
        out << line << reader.name(i) << "\n";
    }
    out << reader.file_count() << " files, " << total << " bytes, stored " << stored << " ("
        << percent(stored, total) << "), manifest " << hex64(reader.manifest_checksum()) << "\n";
    return kExitOk;
}

int cmd_extract(const std::string& pak, const std::string& out_dir, std::ostream& out, std::ostream& err) {
    grim::GpkReader reader;
    if (!open_pack(pak, reader, err)) return kExitError;
    int failures = 0;
    for (grim::u32 i : sorted_entries(reader)) {
        // Names were validated as normalised paths (no "..", no ':', no
        // leading '/'), so they cannot escape out_dir.
        const fs::path target = fs::path(out_dir) / fs::path(reader.name(i));
        grim::Result<grim::Blob> data = reader.read(i, grim::MemTag::Tools, true);
        if (!data) {
            err << "pakc: " << data.error().message << "\n";
            ++failures;
            continue;
        }
        std::error_code ec;
        fs::create_directories(target.parent_path(), ec);
        std::ofstream file(target, std::ios::binary | std::ios::trunc);
        const grim::Blob& blob = data.value();
        if (file && blob.size() > 0) {
            file.write(reinterpret_cast<const char*>(blob.data()), static_cast<std::streamsize>(blob.size()));
        }
        file.close();
        if (!file) {
            err << "pakc: cannot write '" << target.string() << "'\n";
            ++failures;
        }
    }
    out << "pakc: extracted " << (reader.file_count() - static_cast<grim::u32>(failures)) << " of "
        << reader.file_count() << " files to " << out_dir << "\n";
    return failures == 0 ? kExitOk : kExitError;
}

int cmd_verify(const std::string& pak, std::ostream& out, std::ostream& err) {
    grim::GpkReader reader;
    if (!open_pack(pak, reader, err)) return kExitError;
    int failures = 0;
    for (grim::u32 i : sorted_entries(reader)) {
        grim::Result<grim::Blob> data = reader.read(i, grim::MemTag::Tools, true);
        if (!data) {
            err << "pakc: FAILED " << reader.name(i) << ": " << data.error().message << "\n";
            ++failures;
        }
    }
    if (failures > 0) {
        err << "pakc: " << pak << ": " << failures << " of " << reader.file_count() << " files failed verification\n";
        return kExitError;
    }
    out << "pakc: " << pak << ": OK, " << reader.file_count() << " files verified, manifest "
        << hex64(reader.manifest_checksum()) << "\n";
    return kExitOk;
}

int cmd_manifest(const std::string& pak, std::ostream& out, std::ostream& err) {
    grim::GpkReader reader;
    if (!open_pack(pak, reader, err)) return kExitError;
    out << hex64(reader.manifest_checksum()) << "\n";
    return kExitOk;
}

void print_usage(std::ostream& out) {
    out << "usage: pakc <command> [arguments]\n"
           "\n"
           "  build <src_dir> -o <out.gpk> [--store <ext,ext>] [--level N] [-q]\n"
           "        pack every file under src_dir (paths relative to it); skips names\n"
           "        starting with '.' and *.gpk. --store: extensions kept uncompressed\n"
           "        (e.g. ogg,png). --level: LZ4-HC level 2..12 (default 9).\n"
           "  list <pak>                 path, size, stored size, ratio and flags\n"
           "  extract <pak> <out_dir>    write every file (content hashes verified)\n"
           "  verify <pak>               re-hash every entry; exit 1 on any mismatch\n"
           "  manifest <pak>             print the manifest checksum (sv_pure)\n"
           "\n"
           "exit codes: 0 ok, 1 error, 2 bad arguments\n";
}

int run(int argc, const char* const* argv, std::ostream& out, std::ostream& err) {
    try {
        if (argc < 2) {
            print_usage(err);
            return kExitUsage;
        }
        const std::string command = argv[1];
        std::vector<std::string> args;
        for (int i = 2; i < argc; ++i) args.emplace_back(argv[i] ? argv[i] : "");

        if (command == "-h" || command == "--help" || command == "help") {
            print_usage(out);
            return kExitOk;
        }
        if (command == "build") {
            BuildOptions options;
            for (size_t i = 0; i < args.size(); ++i) {
                const std::string& a = args[i];
                const bool has_value = i + 1 < args.size();
                if (is_option(a, "-o", "--output")) {
                    if (!has_value) {
                        err << "pakc: " << a << " needs a value\n";
                        print_usage(err);
                        return kExitUsage;
                    }
                    options.out_path = args[++i];
                } else if (a == "--store") {
                    if (!has_value) {
                        err << "pakc: --store needs a value\n";
                        print_usage(err);
                        return kExitUsage;
                    }
                    const std::vector<std::string> exts = parse_ext_list(args[++i]);
                    options.store_exts.insert(options.store_exts.end(), exts.begin(), exts.end());
                } else if (a == "--level") {
                    grim::i32 level = 0;
                    if (!has_value || !grim::parse_i32(args[i + 1], &level)) {
                        err << "pakc: --level needs a number\n";
                        print_usage(err);
                        return kExitUsage;
                    }
                    ++i;
                    options.level = level;
                } else if (is_option(a, "-q", "--quiet")) {
                    options.quiet = true;
                } else if (!a.empty() && a[0] == '-') {
                    err << "pakc: unknown option '" << a << "'\n";
                    print_usage(err);
                    return kExitUsage;
                } else if (options.src_dir.empty()) {
                    options.src_dir = a;
                } else {
                    err << "pakc: unexpected argument '" << a << "'\n";
                    print_usage(err);
                    return kExitUsage;
                }
            }
            if (options.src_dir.empty() || options.out_path.empty()) {
                err << "pakc: build needs <src_dir> and -o <out.gpk>\n";
                print_usage(err);
                return kExitUsage;
            }
            return cmd_build(options, out, err);
        }
        const size_t needed = command == "extract" ? 2 : 1;
        if (command == "list" || command == "extract" || command == "verify" || command == "manifest") {
            if (args.size() != needed) {
                err << "pakc: " << command << " takes " << needed << " argument(s)\n";
                print_usage(err);
                return kExitUsage;
            }
            if (command == "list") return cmd_list(args[0], out, err);
            if (command == "extract") return cmd_extract(args[0], args[1], out, err);
            if (command == "verify") return cmd_verify(args[0], out, err);
            return cmd_manifest(args[0], out, err);
        }
        err << "pakc: unknown command '" << command << "'\n";
        print_usage(err);
        return kExitUsage;
    } catch (const std::exception& e) {
        err << "pakc: " << e.what() << "\n";
        return kExitError;
    }
}

}  // namespace pakc
