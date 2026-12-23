// pakc: build / list / extract / verify / manifest through pakc::run, with argument errors and corruption detection.
#include <doctest.h>

#include <cstdio>
#include <string>
#include <vector>

#include "engine/core/rng.h"
#include "engine/fs/gpk_reader.h"
#include "tools/pakc/pakc.h"
#include "unit/fs/fs_test_util.h"

using namespace fs_test;
using grim_test::contains;

namespace {

grim_test::ToolResult run(const std::vector<std::string>& args) { return grim_test::run_tool(pakc::run, args); }

struct Source {
    TempDir dir{"pakc"};
    std::string src = dir.sub("src");
    std::string pak = dir.sub("out/pak0.gpk");
    std::string random_bytes;

    Source() {
        grim::Rng rng(99);
        for (int i = 0; i < 5000; ++i) random_bytes.push_back(static_cast<char>(rng.next_u32()));
        write_file(src + "/Textures/Floor.TXT", repetitive(8000, "floor "));
        write_file(src + "/maps/m.bin", random_bytes);
        write_file(src + "/empty.cfg", "");
        write_file(src + "/sounds/loop.ogg", repetitive(4000, "ogg "));
        write_file(src + "/a/b/c/deep.gdf", "item x { }\n");
        write_file(src + "/.git/config", "[core]\n");     // hidden directory: skipped
        write_file(src + "/.hidden_file", "secret");      // hidden file: skipped
        write_file(src + "/old/pak9.gpk", "not packed");  // *.gpk: skipped
    }
};

}  // namespace

TEST_CASE("pakc: build, list, manifest, verify and extract") {
    Source s;
    auto r = run({"build", s.src, "-o", s.pak, "--store", "ogg,.WAV", "--level", "12"});
    REQUIRE_MESSAGE(r.code == pakc::kExitOk, r.err);
    CHECK(contains(r.out, "5 files"));

    grim::GpkReader reader;
    REQUIRE(reader.open(s.pak.c_str()).ok());
    CHECK(reader.file_count() == 5);
    char manifest[32];
    std::snprintf(manifest, sizeof(manifest), "%016llx\n", static_cast<unsigned long long>(reader.manifest_checksum()));
    reader.close();
    CHECK(run({"manifest", s.pak}).out == manifest);

    r = run({"list", s.pak});
    REQUIRE(r.code == pakc::kExitOk);
    CHECK(contains(r.out, "5 files"));
    CHECK(r.out.find("a/b/c/deep.gdf") < r.out.find("textures/floor.txt"));  // sorted by path
    const auto line_of = [&](const char* name) {
        const size_t at = r.out.find(name);
        REQUIRE(at != std::string::npos);
        const size_t begin = r.out.rfind('\n', at) + 1;
        return r.out.substr(begin, r.out.find('\n', at) - begin);
    };
    CHECK(contains(line_of("textures/floor.txt"), "lz4"));
    CHECK(contains(line_of("sounds/loop.ogg"), "store"));  // --store
    CHECK(contains(line_of("maps/m.bin"), "store"));       // incompressible

    CHECK(contains(run({"verify", s.pak}).out, "OK"));

    const std::string out_dir = s.dir.sub("extracted");
    r = run({"extract", s.pak, out_dir});
    REQUIRE_MESSAGE(r.code == pakc::kExitOk, r.err);
    CHECK(read_file(out_dir + "/textures/floor.txt") == repetitive(8000, "floor "));
    CHECK(read_file(out_dir + "/maps/m.bin") == s.random_bytes);
    CHECK(read_file(out_dir + "/sounds/loop.ogg") == repetitive(4000, "ogg "));
    CHECK(read_file(out_dir + "/a/b/c/deep.gdf") == "item x { }\n");
    CHECK(stdfs::file_size(out_dir + "/empty.cfg") == 0);

    // Rebuilding the same tree gives the same bytes.
    const std::string again = s.dir.sub("out/again.gpk");
    REQUIRE(run({"build", s.src, "-o", again, "--store", "ogg", "--level", "12", "-q"}).code == pakc::kExitOk);
    CHECK(read_file(s.pak) == read_file(again));
}

TEST_CASE("pakc: verify, extract, list and manifest detect corruption") {
    Source s;
    REQUIRE(run({"build", s.src, "-o", s.pak, "-q"}).code == pakc::kExitOk);
    const std::string bytes = read_file(s.pak);
    const auto flip = [&](size_t at) {
        std::string damaged = bytes;
        damaged[at] = static_cast<char>(damaged[at] ^ 0x20);
        write_file(s.pak, damaged);
    };
    flip(bytes.find(s.random_bytes.substr(0, 64)) + 100);
    auto r = run({"verify", s.pak});
    CHECK(r.code == pakc::kExitError);
    CHECK(contains(r.err, "FAILED maps/m.bin"));
    CHECK(run({"extract", s.pak, s.dir.sub("x")}).code == pakc::kExitError);

    flip(sizeof(grim::gpk::Header) + 3);  // the table of contents: the pack no longer opens
    for (const char* command : {"verify", "list", "manifest"}) {
        CHECK(run({command, s.pak}).code == pakc::kExitError);
        CHECK(run({command, s.dir.sub("missing.gpk")}).code == pakc::kExitError);
    }
    write_file(s.pak, "hello");
    CHECK(contains(run({"verify", s.pak}).err, "truncated"));
}

TEST_CASE("pakc: command-line errors") {
    Source s;
    CHECK(run({"help"}).code == pakc::kExitOk);
    CHECK(run({"--help"}).code == pakc::kExitOk);
    CHECK(contains(run({"frobnicate"}).err, "usage"));
    const std::vector<std::vector<std::string>> bad = {{},
                                                       {"frobnicate"},
                                                       {"build"},
                                                       {"build", s.src},
                                                       {"build", s.src, "-o"},
                                                       {"build", s.src, "-o", "x.gpk", "--level"},
                                                       {"build", s.src, "-o", "x.gpk", "--level", "abc"},
                                                       {"build", s.src, "-o", "x.gpk", "--level", "99"},
                                                       {"build", s.src, "-o", "x.gpk", "--bogus"},
                                                       {"build", s.src, "extra", "-o", "x.gpk"},
                                                       {"list"},
                                                       {"list", "a", "b"},
                                                       {"extract", "a"},
                                                       {"verify"},
                                                       {"manifest"}};
    for (const std::vector<std::string>& args : bad) CHECK(run(args).code == pakc::kExitUsage);
    const auto r = run({"build", s.dir.sub("no_such_dir"), "-o", s.pak});
    CHECK(r.code == pakc::kExitError);
    CHECK(contains(r.err, "not found"));
}

TEST_CASE("pakc: names that collide after normalisation are refused") {
    TempDir dir("pakc_collide");
    write_file(dir.sub("src/Readme.txt"), "one");
    write_file(dir.sub("src/readme.TXT"), "two");
    if (read_file(dir.sub("src/Readme.txt")) != "one") return;  // a host that ignores case has one file
    const auto r = run({"build", dir.sub("src"), "-o", dir.sub("out.gpk")});
    CHECK(r.code == pakc::kExitError);
    CHECK(contains(r.err, "duplicate"));
    CHECK_FALSE(stdfs::exists(dir.sub("out.gpk")));
}

TEST_CASE("pakc: collected files, extension lists and an empty source directory") {
    Source s;
    write_file(s.src + "/output.pak", "an output that is not a .gpk");
    CHECK(
        pakc::collect_files(s.src, s.src + "/output.pak") ==
        std::vector<std::string>{"Textures/Floor.TXT", "a/b/c/deep.gdf", "empty.cfg", "maps/m.bin", "sounds/loop.ogg"});
    CHECK(pakc::parse_ext_list("ogg,.WAV, png ,,ogg") == std::vector<std::string>{"ogg", "wav", "png"});
    CHECK(pakc::parse_ext_list("").empty());

    stdfs::create_directories(s.dir.sub("none"));
    REQUIRE(run({"build", s.dir.sub("none"), "-o", s.pak, "-q"}).code == pakc::kExitOk);
    CHECK(contains(run({"verify", s.pak}).out, "0 files"));
}
