// Virtual filesystem: search order, case-insensitive lookups, listing, user-directory writes, exec through the VFS, hot
// reload, corrupt packs, sv_pure checksum, concurrent reads and the project manifest.
#include <doctest.h>

#include <atomic>
#include <chrono>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "engine/core/cmd.h"
#include "engine/core/cvar.h"
#include "engine/core/hash.h"
#include "engine/core/rng.h"
#include "engine/formats/gpk.h"
#include "engine/fs/fs.h"
#include "engine/fs/fs_project.h"
#include "engine/fs/gpk_reader.h"
#include "unit/fs/fs_test_util.h"

using namespace fs_test;
using grim::ErrorCode;
using grim_test::LogCapture;

namespace {

using Strings = std::vector<std::string>;

// Standard layout used by most tests; the VFS is shut down with it.
struct World {
    FsGuard guard;
    TempDir root{"world"};
    std::string base = root.sub("base");
    std::string user = root.sub("user");

    World() {
        write_file(base + "/readme.txt", "base readme");
        write_file(base + "/shared.txt", "loose");
        write_file(base + "/Textures/Mixed_Case.TXT", "mixed");
        write_file(base + "/textures/sub/deep.txt", "loose deep");
        write_pack(base + "/pak0.gpk", {{"shared.txt", "pak0", true},
                                        {"only0.txt", "0", true},
                                        {"override.txt", repetitive(3000, "pak0 "), true},
                                        {"textures/packed.txt", "packed", false},
                                        {"cfg/packed.cfg", "set fs_test_exec_packed 99\n", true}});
        write_pack(base + "/pak1.gpk", {{"override.txt", repetitive(3000, "pak1 "), true},
                                        {"only1.txt", "1", false},
                                        {"textures/sub/deep.txt", "packed deep", true}});
        write_file(user + "/readme.txt", "user readme");
        write_file(user + "/user.txt", "user only");
    }

    grim::Status init(bool dev_mode = false, bool with_user = true) {
        grim::FsConfig config;
        config.base_dir = base.c_str();
        config.user_dir = with_user ? user.c_str() : nullptr;
        config.dev_mode = dev_mode;
        return grim::fs_init(config);
    }
};

Strings list(const char* dir, const char* ext, grim::u32 flags = grim::FS_LIST_NONE) {
    Strings out;
    const auto collect = [](const char* path, void* user) { static_cast<Strings*>(user)->push_back(path); };
    const grim::usize listed = grim::fs_list(dir, ext, collect, &out, flags);
    CHECK(listed == out.size());
    return out;
}

// Rewrites a file with a modification time `seconds` ahead of its previous one.
void touch(const std::string& path, const std::string& content, int seconds) {
    const auto t = stdfs::last_write_time(path);
    write_file(path, content);
    stdfs::last_write_time(path, t + std::chrono::seconds(seconds));
}

// The contents a watched file had at each change.
struct WatchLog {
    Strings changes;
    static void fn(const char* path, void* user) {
        static_cast<WatchLog*>(user)->changes.push_back(vfs_string(path));  // callbacks may read through the VFS
    }
    // The changes one poll reports.
    Strings poll(bool force = true) {
        changes.clear();
        grim::fs_poll_watches(force);
        return changes;
    }
};

}  // namespace

TEST_CASE("vfs: fs_init mounts base, its packs and the user directory") {
    World w;
    REQUIRE(w.init().ok());
    CHECK(std::string(grim::fs_base_dir()) == w.base);
    CHECK(std::string(grim::fs_user_dir()) == w.user);
    CHECK(grim::fs_pack_count() == 2);

    const char* const cases[][2] = {
        {"only0.txt", "0"},
        {"only1.txt", "1"},
        {"shared.txt", "loose"},  // loose beats packs of the same game dir
        {"textures/sub/deep.txt", "loose deep"},
        {"readme.txt", "user readme"},  // the user dir beats base
        {"user.txt", "user only"},
        // Case-insensitive and normalised.
        {"textures/mixed_case.txt", "mixed"},  // real name Textures/Mixed_Case.TXT
        {"TEXTURES\\MIXED_CASE.TXT", "mixed"},
        {"./Textures//Mixed_Case.txt", "mixed"},
        {"/textures/mixed_case.txt", "mixed"},
        {"Textures/Packed.TXT", "packed"},
    };
    for (const auto& [path, content] : cases) CHECK_MESSAGE(vfs_string(path) == content, path);
    CHECK(vfs_string("override.txt") == repetitive(3000, "pak1 "));  // the later pack wins
    CHECK(grim::fs_exists("README.TXT"));
    CHECK_FALSE(grim::fs_exists("readme.txt.bak"));
    CHECK(grim::fs_read("nothing/here.txt").code() == ErrorCode::NotFound);
    for (const char* bad : {"../escape.txt", "", "c:/windows/win.ini"}) {
        CHECK_MESSAGE(grim::fs_read(bad).code() == ErrorCode::InvalidArgument, bad);
    }

    grim::FsFileInfo info;
    REQUIRE(grim::fs_stat("override.txt", &info).ok());
    CHECK(info.in_pack);
    CHECK(info.compressed);
    CHECK(info.size == 3000);
    CHECK(info.stored_size < info.size);
    CHECK(std::string_view(info.source).ends_with("/pak1.gpk"));
    REQUIRE(grim::fs_stat("shared.txt", &info).ok());
    CHECK_FALSE(info.in_pack);
    CHECK(std::string(info.source) == w.base + "/shared.txt");
    CHECK(grim::fs_stat("missing.txt", &info).code() == ErrorCode::NotFound);
}

TEST_CASE("vfs: files renamed or added after their directory was cached are found") {
    World w;
    REQUIRE(w.init().ok());
    CHECK(vfs_string("textures/mixed_case.txt") == "mixed");
    // A cached name that went stale without a newer directory mtime: the retry after a failed stat.
    stdfs::rename(w.base + "/Textures/Mixed_Case.TXT", w.base + "/Textures/MIXED_case.txt");
    CHECK(vfs_string("textures/mixed_case.txt") == "mixed");
    write_file(w.base + "/Textures/Late_Arrival.TXT", "late");
    const auto t = stdfs::last_write_time(w.base + "/Textures");
    stdfs::last_write_time(w.base + "/Textures", t + std::chrono::seconds(5));
    CHECK(vfs_string("textures/late_arrival.txt") == "late");
}

TEST_CASE("vfs: sv_pure checksum combines pack manifests in mount order") {
    World w;
    grim::Hasher64 h;
    for (const char* pack : {"/pak0.gpk", "/pak1.gpk"}) {
        grim::GpkReader reader;
        REQUIRE(reader.open((w.base + pack).c_str()).ok());
        const grim::u64 manifest = reader.manifest_checksum();
        h.update(&manifest, 8);
    }
    REQUIRE(w.init().ok());
    CHECK(grim::fs_pure_checksum() == h.digest());
    grim::fs_shutdown();
    CHECK(grim::fs_pure_checksum() == 0);
    write_pack(w.base + "/pak1.gpk", {{"override.txt", "modified", true}});
    REQUIRE(w.init().ok());
    CHECK(grim::fs_pure_checksum() != h.digest());
}

TEST_CASE("vfs: text reads are NUL-terminated and blobs own their memory") {
    World w;
    REQUIRE(w.init().ok());
    const grim::Result<grim::Blob> packed = grim::fs_read_text("only1.txt", grim::MemTag::Game);
    REQUIRE(packed.ok());
    CHECK(std::string(packed.value().c_str()) == "1");
    CHECK(packed.value().tag() == grim::MemTag::Game);
    grim::Result<grim::Blob> loose = grim::fs_read_text("user.txt");
    REQUIRE(loose.ok());
    CHECK(std::string(loose.value().c_str()) == "user only");
    grim::Blob moved = std::move(loose.value());
    CHECK(moved.size() == 9);
    grim::u8* raw = moved.release();
    CHECK_FALSE(moved.valid());
    grim::mem_free(raw);
}

TEST_CASE("vfs: later game directories override earlier ones, the user dir stays on top") {
    World w;
    REQUIRE(w.init().ok());
    const std::string mod = w.root.sub("mod");
    write_file(mod + "/override.txt", "mod loose");
    write_file(mod + "/readme.txt", "mod readme");
    REQUIRE(grim::fs_mount_dir(mod.c_str()).ok());
    CHECK(vfs_string("override.txt") == "mod loose");
    CHECK(vfs_string("readme.txt") == "user readme");
    CHECK(vfs_string("only0.txt") == "0");

    // A pack joins the newest game directory: below its loose files.
    const std::string pack = w.root.sub("modpak.gpk");
    write_pack(pack, {{"override.txt", "mod pack", true}, {"modonly.txt", "from mod pack", true}});
    REQUIRE(grim::fs_mount_pack(pack.c_str()).ok());
    CHECK(vfs_string("override.txt") == "mod loose");
    CHECK(vfs_string("modonly.txt") == "from mod pack");
    CHECK(grim::fs_mount_dir(w.root.sub("missing").c_str()).code() == ErrorCode::NotFound);
    CHECK(grim::fs_mount_pack(w.root.sub("missing.gpk").c_str()).code() == ErrorCode::NotFound);

    // Explicit mounts without fs_init: a pack alone starts game dir 0.
    grim::fs_shutdown();
    REQUIRE(grim::fs_mount_pack((w.base + "/pak0.gpk").c_str()).ok());
    CHECK(vfs_string("shared.txt") == "pak0");
    REQUIRE(grim::fs_mount_game_dir(w.base.c_str()).ok());
    CHECK(vfs_string("shared.txt") == "loose");
    CHECK(vfs_string("override.txt") == repetitive(3000, "pak1 "));
}

TEST_CASE("vfs: fs_list merges all mounts without duplicates") {
    World w;
    REQUIRE(w.init().ok());
    CHECK(list("", "") == Strings{"only0.txt", "only1.txt", "override.txt", "pak0.gpk", "pak1.gpk", "readme.txt",
                                  "shared.txt", "user.txt"});
    CHECK(list("/", "txt") == list("", ".TXT"));
    CHECK(list("", "gpk") == Strings{"pak0.gpk", "pak1.gpk"});
    CHECK(list("textures", "") == Strings{"textures/mixed_case.txt", "textures/packed.txt"});
    CHECK(list("TEXTURES", "txt", grim::FS_LIST_RECURSIVE) ==
          Strings{"textures/mixed_case.txt", "textures/packed.txt", "textures/sub/deep.txt"});
    CHECK(list("", "cfg", grim::FS_LIST_RECURSIVE) == Strings{"cfg/packed.cfg"});
    CHECK(list("nothing", "").empty());
    CHECK(list("../up", "").empty());
    CHECK(grim::fs_list("", "txt", nullptr, nullptr) == 6);  // count only
}

TEST_CASE("vfs: exec reads configs through the VFS") {
    World w;
    write_file(w.base + "/cfg/fstest_exec.cfg", "set fs_test_exec_a 7\n");
    write_file(w.base + "/fstest_root.cfg", "set fs_test_exec_b hello\n");
    write_file(w.base + "/fstest_other.txt", "set fs_test_exec_c 3\n");
    REQUIRE(w.init().ok());
    grim::fs_install_cmd_file_reader();
    const char* const cases[][3] = {{"exec fstest_exec", "fs_test_exec_a", "7"},  // found as cfg/fstest_exec.cfg
                                    {"exec fstest_root.cfg", "fs_test_exec_b", "hello"},
                                    {"exec FSTEST_OTHER.TXT", "fs_test_exec_c", "3"},  // explicit extension, any case
                                    {"exec packed", "fs_test_exec_packed", "99"}};     // in cfg/ of pak0.gpk
    for (const auto& [command, cvar, value] : cases) {
        grim::cmd_execute_string(command);
        REQUIRE_MESSAGE(grim::cvar_find(cvar), command);
        CHECK(std::string(grim::cvar_find(cvar)->str()) == value);
    }
    LogCapture log;
    grim::cmd_execute_string("exec does_not_exist");
    CHECK(log.contains("does_not_exist"));
}

TEST_CASE("vfs: user directory writes are atomic and create directories") {
    World w;
    REQUIRE(w.init().ok());
    const std::string payload = repetitive(10000, "save ");
    REQUIRE(grim::fs_write_user("Saves/Slot1/Data.BIN", payload.data(), payload.size()).ok());
    const std::string dir = w.user + "/saves/slot1";
    CHECK(read_file(dir + "/data.bin") == payload);
    CHECK(vfs_string("saves/slot1/data.bin") == payload);  // the user dir is mounted

    // Overwrite with smaller content: no stale tail, no temporary files left.
    REQUIRE(grim::fs_write_user("saves/slot1/data.bin", "short", 5).ok());
    CHECK(read_file(dir + "/data.bin") == "short");
    CHECK(std::distance(stdfs::directory_iterator(dir), stdfs::directory_iterator()) == 1);

    // A user file overrides the base copy immediately.
    REQUIRE(grim::fs_write_user("shared.txt", "user override", 13).ok());
    CHECK(vfs_string("shared.txt") == "user override");
    REQUIRE(grim::fs_write_user("empty.txt", nullptr, 0).ok());
    CHECK(vfs_string("empty.txt").empty());

    char path[grim::kFsMaxRealPath];
    REQUIRE(grim::fs_user_path("Screenshots/Shot0001.png", path, sizeof(path), true));
    CHECK(std::string(path) == w.user + "/screenshots/shot0001.png");
    CHECK(stdfs::is_directory(w.user + "/screenshots"));
    CHECK_FALSE(grim::fs_user_path("../outside.txt", path, sizeof(path)));
    CHECK_FALSE(grim::fs_user_path("config.cfg", path, 8));  // does not fit
    CHECK(grim::fs_write_user("../outside.txt", "x", 1).code() == ErrorCode::InvalidArgument);

    REQUIRE(w.init(false, false).ok());  // without a user directory
    CHECK(grim::fs_write_user("config.cfg", "x", 1).code() == ErrorCode::NotFound);
    CHECK_FALSE(grim::fs_user_path("config.cfg", path, sizeof(path)));
}

TEST_CASE("vfs: hot reload fires after a watched file changes, in dev mode only") {
    World w;
    const std::string file = w.base + "/hot/a.txt";
    write_file(file, "one");
    REQUIRE(w.init(true).ok());
    WatchLog a, packed;
    const grim::FsWatchId id = grim::fs_watch("HOT/A.TXT", &WatchLog::fn, &a);
    REQUIRE(id != 0);
    CHECK(grim::fs_watch("../bad", &WatchLog::fn, &a) == 0);
    CHECK(a.poll().empty());
    touch(file, "two!", 2);
    CHECK(a.poll() == Strings{"two!"});
    CHECK(a.poll().empty());

    touch(file, "three", 2);
    CHECK(a.poll(false).empty());  // unforced polls are at least 0.5 s apart
    std::this_thread::sleep_for(std::chrono::milliseconds(600));
    CHECK(a.poll(false) == Strings{"three"});

    // A loose file appearing over a packed one is a change, and so is its removal.
    REQUIRE(grim::fs_watch("only0.txt", &WatchLog::fn, &packed) != 0);
    write_file(w.base + "/only0.txt", "loose now");
    CHECK(packed.poll() == Strings{"loose now"});
    stdfs::remove(w.base + "/only0.txt");
    CHECK(packed.poll() == Strings{"0"});

    grim::fs_hotreload.set("0");
    touch(file, "four!!", 2);
    CHECK(a.poll().empty());
    grim::fs_hotreload.reset();
    CHECK(a.poll() == Strings{"four!!"});
    grim::fs_unwatch(id);
    touch(file, "five!!!", 2);
    CHECK(a.poll().empty());

    REQUIRE(w.init(false).ok());
    REQUIRE(grim::fs_watch("hot/a.txt", &WatchLog::fn, &a) != 0);
    touch(file, "release", 2);
    CHECK(a.poll().empty());
}

TEST_CASE("vfs: corrupt packs are skipped at init; a damaged entry is an error, not a fallback") {
    World w;
    write_file(w.base + "/pak5_garbage.gpk", repetitive(4096));
    write_file(w.base + "/pak7_empty.gpk", "");
    // pak3 has a good dup.txt; the copy in pak4 is damaged in a way open() cannot see (LZ4 payload bytes).
    write_pack(w.base + "/pak3.gpk", {{"dup.txt", "good copy", true}});
    std::vector<unsigned char> damaged = build_pack({{"dup.txt", repetitive(2000, "bad! "), true}});
    grim::GpkReader reader;
    REQUIRE(reader.open_memory(damaged.data(), damaged.size(), true).ok());
    const grim::gpk::TocEntry e = reader.entry(0);
    for (grim::u32 k = 4; k < e.stored_size; k += 7) damaged[e.data_offset + k] ^= 0x5A;
    write_bytes(w.base + "/pak4.gpk", damaged);

    LogCapture log;
    REQUIRE(w.init().ok());
    CHECK(grim::fs_pack_count() == 4);  // pak0, pak1, pak3, pak4
    CHECK(log.contains("pak5_garbage.gpk"));
    CHECK(log.contains("pak7_empty.gpk"));
    CHECK(vfs_string("only0.txt") == "0");
    CHECK(grim::fs_mount_pack((w.base + "/pak5_garbage.gpk").c_str()).code() == ErrorCode::Corrupt);

    grim::fs_verify_packs.set("1");
    const grim::Result<grim::Blob> r = grim::fs_read("dup.txt");
    REQUIRE(r.code() == ErrorCode::Corrupt);
    CHECK(std::string(r.error().message).find("pak4.gpk") != std::string::npos);
    grim::fs_verify_packs.reset();
}

TEST_CASE("vfs: the base directory: errors, clean-up and the default next to the executable") {
    FsGuard guard;
    TempDir dir("base_dir");
    grim::FsConfig config;
    const std::string missing = dir.sub("no_such_base");
    config.base_dir = missing.c_str();
    CHECK(grim::fs_init(config).code() == ErrorCode::NotFound);
    CHECK_FALSE(grim::fs_initialized());

    // <root>/pkg/<exe> with <root>/base (a build tree) and then <root>/pkg/base (a package extracted in it, which must
    // use its own data). When neither exists, the last candidate is what fs_init reports as missing.
    const std::string exe_dir = dir.sub("pkg");
    char out[grim::kFsMaxRealPath];
    stdfs::create_directories(exe_dir);
    REQUIRE(grim::fs_find_base_dir(exe_dir.c_str(), out, sizeof(out)));
    CHECK(std::string(out) == dir.sub("base"));
    stdfs::create_directories(dir.sub("base"));
    REQUIRE(grim::fs_find_base_dir(exe_dir.c_str(), out, sizeof(out)));
    CHECK(std::string(out) == dir.sub("base"));
    stdfs::create_directories(exe_dir + "/base");
    REQUIRE(grim::fs_find_base_dir(exe_dir.c_str(), out, sizeof(out)));
    CHECK(std::string(out) == exe_dir + "/base");
    CHECK_FALSE(grim::fs_base_dir_candidate("/opt/game", grim::kFsBaseDirCandidates, out, sizeof(out)));
    CHECK_FALSE(grim::fs_base_dir_candidate("/opt/game", 0, out, 8));  // does not fit

    const std::string messy = dir.str() + "/pkg/./x/../base//";
    config.base_dir = messy.c_str();
    REQUIRE(grim::fs_init(config).ok());
    CHECK(std::string(grim::fs_base_dir()) == exe_dir + "/base");
    REQUIRE(grim::fs_default_base_dir(out, sizeof(out)));
    CHECK(std::string_view(out).ends_with("/base"));
}

TEST_CASE("vfs: console commands") {
    World w;
    REQUIRE(w.init().ok());
    LogCapture log;
    const char* const cases[][2] = {{"path", "pak1.gpk"},
                                    {"path", "Pure checksum"},
                                    {"dir textures txt", "textures/sub/deep.txt"},
                                    {"dir textures txt", "3 file(s)"},
                                    {"fs_stat override.txt", "lz4"},
                                    {"fs_stat shared.txt", "loose file"},
                                    {"fs_stat nope.txt", "not found"}};
    for (const auto& [command, output] : cases) {
        log.clear();
        grim::cmd_execute_string(command);
        CHECK_MESSAGE(log.contains(output), command);
    }
}

TEST_CASE("vfs: concurrent reads from worker threads") {
    World w;
    REQUIRE(w.init().ok());
    const std::vector<std::pair<const char*, std::string>> expected = {{"only0.txt", "0"},
                                                                       {"override.txt", repetitive(3000, "pak1 ")},
                                                                       {"shared.txt", "loose"},
                                                                       {"textures/mixed_case.txt", "mixed"},
                                                                       {"readme.txt", "user readme"}};
    std::atomic<int> failures{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t) {
        threads.emplace_back([&, t] {
            grim::Rng rng(static_cast<grim::u64>(t) + 1);
            for (int i = 0; i < 200; ++i) {
                const auto& [path, content] = expected[rng.next_below(static_cast<grim::u32>(expected.size()))];
                if (vfs_string(path) != content || !grim::fs_exists(path)) failures.fetch_add(1);
            }
        });
    }
    for (std::thread& t : threads) t.join();
    CHECK(failures.load() == 0);
}

TEST_CASE("fs_project: game.gdf comes from the search path and is checked against the host") {
    World w;
    REQUIRE(w.init().ok());
    const auto manifest = [](const char* name) {
        return std::string("manifest 1\nproject demo {\n name \"") + name +
               "\"\n version \"3\"\n engine_api 1\n tick_rate 32\n}\n";
    };
    grim::ProjectHost host;
    host.expected_id = "demo";
    host.tick_rate = 0;  // any rate
    CHECK(grim::fs_load_project_manifest(host).code() == ErrorCode::NotFound);
    const grim::Result<grim::ProjectManifest> fallback = grim::fs_load_project_manifest_or_fallback(host, "Demo");
    REQUIRE(fallback.ok());
    CHECK(fallback->id.view() == "demo");

    write_file(w.base + "/game.gdf", manifest("Demo"));
    REQUIRE(grim::fs_load_project_manifest(host).ok());
    CHECK(grim::fs_load_project_manifest(host)->name.view() == "Demo");
    grim::ProjectHost fixed_rate = host;
    fixed_rate.tick_rate = 64;
    CHECK(grim::fs_load_project_manifest(fixed_rate).code() == ErrorCode::Unsupported);
    grim::ProjectHost other = host;
    other.expected_id = "spellstrike";  // another project's data: refused, no fallback
    CHECK(grim::fs_load_project_manifest_or_fallback(other, "X").code() == ErrorCode::Unsupported);

    // A later game directory overrides the manifest like any other file.
    write_file(w.root.sub("mod/game.gdf"), manifest("Demo Mod"));
    REQUIRE(grim::fs_mount_dir(w.root.sub("mod").c_str()).ok());
    REQUIRE(grim::fs_load_project_manifest(host).ok());
    CHECK(grim::fs_load_project_manifest(host)->name.view() == "Demo Mod");

    write_file(w.root.sub("mod/game.gdf"), "manifest 1\nproject demo {\n    nmae \"x\"\n}\n");
    const grim::Result<grim::ProjectManifest> bad = grim::fs_load_project_manifest_or_fallback(host, "Demo");
    REQUIRE_FALSE(bad.ok());
    CHECK(std::string(bad.error().message).find("game.gdf:3: nmae: unknown key") != std::string::npos);
}
