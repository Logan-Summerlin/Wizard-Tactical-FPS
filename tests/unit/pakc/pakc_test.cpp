// pakc: build / list / extract / verify / manifest through pakc::run, with
// argument errors and corruption detection.
#include <doctest.h>

#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

#include "engine/core/rng.h"
#include "engine/fs/gpk_reader.h"
#include "tools/pakc/pakc.h"
#include "unit/fs/fs_test_util.h"

using namespace fs_test;

namespace {

struct RunResult {
    int code;
    std::string out;
    std::string err;
};

RunResult run(std::vector<std::string> args) {
    args.insert(args.begin(), "pakc");
    std::vector<const char*> argv;
    for (const std::string& a : args) argv.push_back(a.c_str());
    std::ostringstream out;
    std::ostringstream err;
    const int code = pakc::run(static_cast<int>(argv.size()), argv.data(), out, err);
    return {code, out.str(), err.str()};
}

bool contains(const std::string& haystack, const std::string& needle) { return haystack.find(needle) != std::string::npos; }

std::string hex(unsigned long long v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%016llx", v);
    return buf;
}

// Source tree used by most tests.
struct Source {
    TempDir dir{"pakc"};
    std::string src = dir.sub("src");
    std::string random_bytes;

    Source() {
        grim::Rng rng(99);
        for (int i = 0; i < 5000; ++i) random_bytes.push_back(static_cast<char>(rng.next_u32()));
        write_file(src + "/Textures/Floor.TXT", repetitive(8000, "floor "));
        write_file(src + "/maps/m.bin", random_bytes);
        write_file(src + "/empty.cfg", "");
        write_file(src + "/sounds/loop.ogg", repetitive(4000, "ogg "));
        write_file(src + "/a/b/c/deep.gdf", "item x { }\n");
        write_file(src + "/.git/config", "[core]\n");      // hidden directory: skipped
        write_file(src + "/.hidden_file", "secret");        // hidden file: skipped
        write_file(src + "/old/pak9.gpk", "not packed");    // *.gpk: skipped
    }
};

}  // namespace

TEST_CASE("pakc: build, list, manifest, verify and extract") {
    Source s;
    const std::string pak = s.dir.sub("out/pak0.gpk");
    RunResult r = run({"build", s.src, "-o", pak, "--store", "ogg,.WAV", "--level", "12"});
    REQUIRE_MESSAGE(r.code == pakc::kExitOk, r.err);
    CHECK(contains(r.out, "5 files"));

    grim::GpkReader reader;
    REQUIRE(reader.open(pak.c_str()).ok());
    CHECK(reader.file_count() == 5);
    const grim::i32 floor = reader.find("textures/floor.txt");
    const grim::i32 ogg = reader.find("sounds/loop.ogg");
    const grim::i32 bin = reader.find("maps/m.bin");
    REQUIRE(floor >= 0);
    REQUIRE(ogg >= 0);
    REQUIRE(bin >= 0);
    CHECK(reader.is_compressed(static_cast<grim::u32>(floor)));
    CHECK_FALSE(reader.is_compressed(static_cast<grim::u32>(ogg)));  // --store
    CHECK_FALSE(reader.is_compressed(static_cast<grim::u32>(bin)));  // incompressible
    CHECK(reader.find("empty.cfg") >= 0);
    CHECK(reader.find("a/b/c/deep.gdf") >= 0);
    CHECK(reader.find(".git/config") == -1);
    CHECK(reader.find(".hidden_file") == -1);
    CHECK(reader.find("old/pak9.gpk") == -1);
    const unsigned long long manifest = reader.manifest_checksum();
    reader.close();

    r = run({"list", pak});
    REQUIRE(r.code == pakc::kExitOk);
    CHECK(contains(r.out, "textures/floor.txt"));
    CHECK(contains(r.out, "a/b/c/deep.gdf"));
    CHECK(contains(r.out, "lz4"));
    CHECK(contains(r.out, "store"));
    CHECK(contains(r.out, "5 files"));
    CHECK(r.out.find("a/b/c/deep.gdf") < r.out.find("textures/floor.txt"));  // sorted by path

    r = run({"manifest", pak});
    REQUIRE(r.code == pakc::kExitOk);
    CHECK(r.out == hex(manifest) + "\n");

    r = run({"verify", pak});
    CHECK(r.code == pakc::kExitOk);
    CHECK(contains(r.out, "OK"));

    const std::string out_dir = s.dir.sub("extracted");
    r = run({"extract", pak, out_dir});
    REQUIRE_MESSAGE(r.code == pakc::kExitOk, r.err);
    CHECK(read_file(out_dir + "/textures/floor.txt") == repetitive(8000, "floor "));
    CHECK(read_file(out_dir + "/maps/m.bin") == s.random_bytes);
    CHECK(read_file(out_dir + "/sounds/loop.ogg") == repetitive(4000, "ogg "));
    CHECK(read_file(out_dir + "/a/b/c/deep.gdf") == "item x { }\n");
    CHECK(stdfs::exists(out_dir + "/empty.cfg"));
    CHECK(stdfs::file_size(out_dir + "/empty.cfg") == 0);

    // Rebuilding the same tree gives the same bytes (and manifest).
    const std::string pak2 = s.dir.sub("out/again.gpk");
    REQUIRE(run({"build", s.src, "-o", pak2, "--store", "ogg", "--level", "12", "-q"}).code == pakc::kExitOk);
    CHECK(read_file(pak) == read_file(pak2));
}

TEST_CASE("pakc: verify and list detect corruption") {
    Source s;
    const std::string pak = s.dir.sub("pak0.gpk");
    REQUIRE(run({"build", s.src, "-o", pak, "-q"}).code == pakc::kExitOk);
    std::string bytes = read_file(pak);

    // Flip a byte inside the stored (uncompressed) random file.
    grim::GpkReader reader;
    REQUIRE(reader.open(pak.c_str()).ok());
    const grim::i32 bin = reader.find("maps/m.bin");
    REQUIRE(bin >= 0);
    const grim::u64 offset = reader.entry(static_cast<grim::u32>(bin)).data_offset;
    reader.close();
    std::string damaged = bytes;
    damaged[offset + 100] = static_cast<char>(damaged[offset + 100] ^ 0x20);
    write_file(pak, damaged);
    RunResult r = run({"verify", pak});
    CHECK(r.code == pakc::kExitError);
    CHECK(contains(r.err, "FAILED maps/m.bin"));
    r = run({"extract", pak, s.dir.sub("x")});
    CHECK(r.code == pakc::kExitError);

    // Damage the TOC: the pack no longer opens at all.
    damaged = bytes;
    damaged[sizeof(grim::gpk::Header) + 3] = static_cast<char>(damaged[sizeof(grim::gpk::Header) + 3] ^ 0x01);
    write_file(pak, damaged);
    CHECK(run({"verify", pak}).code == pakc::kExitError);
    CHECK(run({"list", pak}).code == pakc::kExitError);
    CHECK(run({"manifest", pak}).code == pakc::kExitError);

    // Not a pack.
    write_file(pak, "hello");
    r = run({"verify", pak});
    CHECK(r.code == pakc::kExitError);
    CHECK(contains(r.err, "truncated"));
    CHECK(run({"list", s.dir.sub("missing.gpk")}).code == pakc::kExitError);
}

TEST_CASE("pakc: command-line errors") {
    Source s;
    CHECK(run({}).code == pakc::kExitUsage);
    RunResult r = run({"frobnicate"});
    CHECK(r.code == pakc::kExitUsage);
    CHECK(contains(r.err, "usage"));
    CHECK(run({"help"}).code == pakc::kExitOk);
    CHECK(run({"--help"}).code == pakc::kExitOk);
    CHECK(run({"build"}).code == pakc::kExitUsage);
    CHECK(run({"build", s.src}).code == pakc::kExitUsage);                       // no -o
    CHECK(run({"build", s.src, "-o"}).code == pakc::kExitUsage);                 // -o without value
    CHECK(run({"build", s.src, "-o", "x.gpk", "--level"}).code == pakc::kExitUsage);
    CHECK(run({"build", s.src, "-o", "x.gpk", "--level", "abc"}).code == pakc::kExitUsage);
    CHECK(run({"build", s.src, "-o", "x.gpk", "--level", "99"}).code == pakc::kExitUsage);
    CHECK(run({"build", s.src, "-o", "x.gpk", "--bogus"}).code == pakc::kExitUsage);
    CHECK(run({"build", s.src, "extra", "-o", "x.gpk"}).code == pakc::kExitUsage);
    CHECK(run({"list"}).code == pakc::kExitUsage);
    CHECK(run({"list", "a", "b"}).code == pakc::kExitUsage);
    CHECK(run({"extract", "a"}).code == pakc::kExitUsage);
    CHECK(run({"verify"}).code == pakc::kExitUsage);
    CHECK(run({"manifest"}).code == pakc::kExitUsage);
    r = run({"build", s.dir.sub("no_such_dir"), "-o", s.dir.sub("x.gpk")});
    CHECK(r.code == pakc::kExitError);
    CHECK(contains(r.err, "not found"));
}

TEST_CASE("pakc: names that collide after normalisation are refused") {
    TempDir dir("pakc_collide");
    write_file(dir.sub("src/Readme.txt"), "one");
    write_file(dir.sub("src/readme.TXT"), "two");
    if (stdfs::exists(dir.sub("src/readme.TXT")) && stdfs::exists(dir.sub("src/Readme.txt")) &&
        read_file(dir.sub("src/Readme.txt")) == "one") {  // case-sensitive host
        RunResult r = run({"build", dir.sub("src"), "-o", dir.sub("out.gpk")});
        CHECK(r.code == pakc::kExitError);
        CHECK(contains(r.err, "duplicate"));
        CHECK_FALSE(stdfs::exists(dir.sub("out.gpk")));
    }
}

TEST_CASE("pakc: collect_files and parse_ext_list") {
    Source s;
    write_file(s.src + "/output.pak", "an output that is not a .gpk");
    const std::vector<std::string> files = pakc::collect_files(s.src, s.src + "/output.pak");
    CHECK(files == std::vector<std::string>{"Textures/Floor.TXT", "a/b/c/deep.gdf", "empty.cfg", "maps/m.bin",
                                            "sounds/loop.ogg"});
    CHECK(pakc::collect_files(s.src).size() == 6);
    CHECK_THROWS(pakc::collect_files(s.dir.sub("missing")));

    CHECK(pakc::parse_ext_list("ogg,.WAV, png ,,ogg") == std::vector<std::string>{"ogg", "wav", "png"});
    CHECK(pakc::parse_ext_list("").empty());
}

TEST_CASE("pakc: empty source directory gives a valid empty pack") {
    TempDir dir("pakc_empty");
    stdfs::create_directories(dir.sub("src"));
    REQUIRE(run({"build", dir.sub("src"), "-o", dir.sub("empty.gpk"), "-q"}).code == pakc::kExitOk);
    RunResult r = run({"verify", dir.sub("empty.gpk")});
    CHECK(r.code == pakc::kExitOk);
    CHECK(contains(r.out, "0 files"));
}
