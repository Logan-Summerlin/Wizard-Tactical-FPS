// Virtual filesystem: search order, case-insensitive lookups, listing,
// user-directory writes, exec through the VFS, hot reload, corrupt packs,
// sv_pure checksum and concurrent reads.
#include <doctest.h>

#include <atomic>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

#include "engine/core/cmd.h"
#include "engine/core/cvar.h"
#include "engine/core/hash.h"
#include "engine/core/rng.h"
#include "engine/fs/fs.h"
#include "engine/fs/gpk_reader.h"
#include "unit/fs/fs_test_util.h"

using namespace fs_test;

namespace {

// Standard layout used by most tests:
//   base/  readme.txt shared.txt Textures/Mixed_Case.TXT textures/sub/deep.txt
//          pak0.gpk: shared.txt only0.txt override.txt textures/packed.txt cfg/packed.cfg
//          pak1.gpk: override.txt only1.txt textures/sub/deep.txt
//   user/  readme.txt user.txt
struct World {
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

void collect_path(const char* path, void* user) { static_cast<std::vector<std::string>*>(user)->push_back(path); }

std::vector<std::string> list(const char* dir, const char* ext, grim::u32 flags = grim::FS_LIST_NONE) {
    std::vector<std::string> out;
    const grim::usize n = grim::fs_list(dir, ext, &collect_path, &out, flags);
    CHECK(n == out.size());
    return out;
}

bool ends_with(const std::string& s, const std::string& suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

void bump_mtime(const std::string& path, int seconds) {
    std::error_code ec;
    const auto t = stdfs::last_write_time(path, ec);
    stdfs::last_write_time(path, t + std::chrono::seconds(seconds), ec);
}

struct WatchLog {
    int count = 0;
    std::string last_path;
    std::string last_content;
};

void on_change(const char* path, void* user) {
    auto* log = static_cast<WatchLog*>(user);
    ++log->count;
    log->last_path = path;
    log->last_content = vfs_string(path);  // callbacks may read through the VFS
}

}  // namespace

TEST_CASE("vfs: fs_init mounts base, its packs and the user directory") {
    FsGuard guard;
    World w;
    REQUIRE(w.init().ok());
    CHECK(grim::fs_initialized());
    CHECK(std::string(grim::fs_base_dir()) == w.base);
    CHECK(std::string(grim::fs_user_dir()) == w.user);
    CHECK(grim::fs_mount_count() == 4);  // base dir, pak0, pak1, user dir
    CHECK(grim::fs_pack_count() == 2);

    CHECK(vfs_string("only0.txt") == "0");
    CHECK(vfs_string("only1.txt") == "1");
    CHECK(vfs_string("override.txt") == repetitive(3000, "pak1 "));  // later pack wins
    CHECK(vfs_string("shared.txt") == "loose");                      // loose beats packs of the same game dir
    CHECK(vfs_string("textures/sub/deep.txt") == "loose deep");
    CHECK(vfs_string("readme.txt") == "user readme");  // user dir beats base
    CHECK(vfs_string("user.txt") == "user only");
    CHECK(grim::fs_read("nothing/here.txt").code() == grim::ErrorCode::NotFound);

    grim::FsFileInfo info;
    REQUIRE(grim::fs_stat("override.txt", &info).ok());
    CHECK(info.in_pack);
    CHECK(info.compressed);
    CHECK(info.size == 3000);
    CHECK(info.stored_size < info.size);
    CHECK(ends_with(info.source, "/pak1.gpk"));
    REQUIRE(grim::fs_stat("only1.txt", &info).ok());
    CHECK_FALSE(info.compressed);
    REQUIRE(grim::fs_stat("shared.txt", &info).ok());
    CHECK_FALSE(info.in_pack);
    CHECK(std::string(info.source) == w.base + "/shared.txt");
    REQUIRE(grim::fs_stat("readme.txt", &info).ok());
    CHECK(info.mount_index == 0);
    CHECK(grim::fs_stat("missing.txt", &info).code() == grim::ErrorCode::NotFound);

    grim::FsPackInfo pack;
    REQUIRE(grim::fs_pack_info(0, &pack));
    CHECK(ends_with(pack.path, "/pak0.gpk"));
    CHECK(pack.file_count == 5);
    CHECK(pack.mapped);
    CHECK_FALSE(grim::fs_pack_info(2, &pack));
}

TEST_CASE("vfs: sv_pure checksum combines pack manifests in mount order") {
    FsGuard guard;
    World w;
    grim::GpkReader p0;
    grim::GpkReader p1;
    REQUIRE(p0.open((w.base + "/pak0.gpk").c_str()).ok());
    REQUIRE(p1.open((w.base + "/pak1.gpk").c_str()).ok());
    grim::Hasher64 h;
    const grim::u64 m0 = p0.manifest_checksum();
    const grim::u64 m1 = p1.manifest_checksum();
    h.update(&m0, 8);
    h.update(&m1, 8);

    REQUIRE(w.init().ok());
    CHECK(grim::fs_pure_checksum() == h.digest());
    grim::fs_unmount_all();
    CHECK(grim::fs_pure_checksum() == 0);
    // Changing a pack changes the checksum. Release our own handles first:
    // Windows cannot replace a file that is open or mapped.
    p0.close();
    p1.close();
    write_pack(w.base + "/pak1.gpk", {{"override.txt", "modified", true}});
    REQUIRE(w.init().ok());
    CHECK(grim::fs_pure_checksum() != h.digest());
}

TEST_CASE("vfs: lookups are case-insensitive and paths are normalised") {
    FsGuard guard;
    World w;
    REQUIRE(w.init().ok());
    CHECK(vfs_string("textures/mixed_case.txt") == "mixed");  // real name Textures/Mixed_Case.TXT
    CHECK(vfs_string("TEXTURES\\MIXED_CASE.TXT") == "mixed");
    CHECK(vfs_string("./Textures//Mixed_Case.txt") == "mixed");
    CHECK(vfs_string("/textures/mixed_case.txt") == "mixed");
    CHECK(vfs_string("ONLY0.TXT") == "0");
    CHECK(vfs_string("Textures/Packed.TXT") == "packed");
    CHECK(grim::fs_exists("README.TXT"));
    CHECK_FALSE(grim::fs_exists("readme.txt.bak"));

    CHECK(grim::fs_read("../escape.txt").code() == grim::ErrorCode::InvalidArgument);
    CHECK(grim::fs_read("").code() == grim::ErrorCode::InvalidArgument);
    CHECK(grim::fs_read("c:/windows/win.ini").code() == grim::ErrorCode::InvalidArgument);
    CHECK_FALSE(grim::fs_exists("../escape.txt"));

    // A differently-cased file created after the directory was cached is found
    // (the directory's mtime changed, so it is rescanned).
    write_file(w.base + "/Textures/Late_Arrival.TXT", "late");
    bump_mtime(w.base + "/Textures", 5);
    CHECK(vfs_string("textures/late_arrival.txt") == "late");
    // A cached name that went stale (renamed with the same directory mtime) is
    // handled by the retry after a failed stat.
    stdfs::rename(w.base + "/Textures/Mixed_Case.TXT", w.base + "/Textures/MIXED_case.txt");
    CHECK(vfs_string("textures/mixed_case.txt") == "mixed");
}

TEST_CASE("vfs: size, text reads and NUL termination") {
    FsGuard guard;
    World w;
    REQUIRE(w.init().ok());
    grim::Result<grim::u64> size = grim::fs_size("override.txt");
    REQUIRE(size.ok());
    CHECK(size.value() == 3000);
    CHECK(grim::fs_size("user.txt").value() == 9);
    CHECK(grim::fs_size("nope").code() == grim::ErrorCode::NotFound);

    grim::Result<grim::Blob> text = grim::fs_read_text("only1.txt", grim::MemTag::Game);
    REQUIRE(text.ok());
    CHECK(text.value().size() == 1);
    CHECK(text.value().c_str()[1] == '\0');
    CHECK(text.value().tag() == grim::MemTag::Game);
    grim::Result<grim::Blob> loose = grim::fs_read_text("user.txt");
    REQUIRE(loose.ok());
    CHECK(std::string(loose.value().c_str()) == "user only");

    // Blob ownership.
    grim::Blob moved = std::move(loose.value());
    CHECK(moved.size() == 9);
    grim::u8* raw = moved.release();
    CHECK(moved.empty());
    CHECK_FALSE(moved.valid());
    grim::mem_free(raw);
}

TEST_CASE("vfs: later game directories override earlier ones, the user dir stays on top") {
    FsGuard guard;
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
    write_pack(w.root.sub("modpak.gpk"), {{"override.txt", "mod pack", true}, {"modonly.txt", "from mod pack", true}});
    REQUIRE(grim::fs_mount_pack(w.root.sub("modpak.gpk").c_str()).ok());
    CHECK(vfs_string("override.txt") == "mod loose");
    CHECK(vfs_string("modonly.txt") == "from mod pack");
    CHECK(grim::fs_pack_count() == 3);

    CHECK(grim::fs_mount_dir(w.root.sub("missing").c_str()).code() == grim::ErrorCode::NotFound);
    CHECK(grim::fs_mount_pack(w.root.sub("missing.gpk").c_str()).code() == grim::ErrorCode::NotFound);

    grim::fs_unmount_all();
    CHECK(grim::fs_mount_count() == 0);
    CHECK(grim::fs_read("only0.txt").code() == grim::ErrorCode::NotFound);

    // Explicit mounts without fs_init: a pack alone starts game dir 0.
    REQUIRE(grim::fs_mount_pack((w.base + "/pak0.gpk").c_str()).ok());
    CHECK(vfs_string("shared.txt") == "pak0");
    REQUIRE(grim::fs_mount_game_dir(w.base.c_str()).ok());
    CHECK(vfs_string("shared.txt") == "loose");
    CHECK(vfs_string("override.txt") == repetitive(3000, "pak1 "));
}

TEST_CASE("vfs: fs_list merges all mounts without duplicates") {
    FsGuard guard;
    World w;
    REQUIRE(w.init().ok());
    // Loose .gpk files are ordinary files of the base directory.
    CHECK(list("", "") == std::vector<std::string>{"only0.txt", "only1.txt", "override.txt", "pak0.gpk", "pak1.gpk",
                                                   "readme.txt", "shared.txt", "user.txt"});
    CHECK(list("/", "txt") == list("", ".TXT"));
    CHECK(list("/", "txt").size() == 6);
    CHECK(list("", "gpk") == std::vector<std::string>{"pak0.gpk", "pak1.gpk"});
    CHECK(list("textures", "") == std::vector<std::string>{"textures/mixed_case.txt", "textures/packed.txt"});
    CHECK(list("TEXTURES", "txt", grim::FS_LIST_RECURSIVE) ==
          std::vector<std::string>{"textures/mixed_case.txt", "textures/packed.txt", "textures/sub/deep.txt"});
    CHECK(list("", "cfg", grim::FS_LIST_RECURSIVE) == std::vector<std::string>{"cfg/packed.cfg"});
    CHECK(list("nothing", "").empty());
    CHECK(list("../up", "").empty());
    CHECK(grim::fs_list("", "txt", nullptr, nullptr) == 6);  // count only
}

TEST_CASE("vfs: exec reads configs through the VFS") {
    FsGuard guard;
    World w;
    write_file(w.base + "/cfg/fstest_exec.cfg", "set fs_test_exec_a 7\n");
    write_file(w.base + "/fstest_root.cfg", "set fs_test_exec_b hello\n");
    write_file(w.base + "/fstest_other.txt", "set fs_test_exec_c 3\n");
    REQUIRE(w.init().ok());
    grim::fs_install_cmd_file_reader();

    grim::cmd_execute_string("exec fstest_exec");  // found as cfg/fstest_exec.cfg
    grim::Cvar* a = grim::cvar_find("fs_test_exec_a");
    REQUIRE(a != nullptr);
    CHECK(std::string(a->str()) == "7");

    grim::cmd_execute_string("exec fstest_root.cfg");
    grim::Cvar* b = grim::cvar_find("fs_test_exec_b");
    REQUIRE(b != nullptr);
    CHECK(std::string(b->str()) == "hello");

    grim::cmd_execute_string("exec FSTEST_OTHER.TXT");  // explicit extension, any case
    grim::Cvar* c = grim::cvar_find("fs_test_exec_c");
    REQUIRE(c != nullptr);
    CHECK(std::string(c->str()) == "3");

    grim::cmd_execute_string("exec packed");  // cfg/packed.cfg inside pak0.gpk
    grim::Cvar* p = grim::cvar_find("fs_test_exec_packed");
    REQUIRE(p != nullptr);
    CHECK(std::string(p->str()) == "99");

    QuietLog quiet;
    grim::cmd_execute_string("exec does_not_exist");
    CHECK(quiet.contains("does_not_exist"));
}

TEST_CASE("vfs: user directory writes are atomic and create directories") {
    FsGuard guard;
    World w;
    REQUIRE(w.init().ok());
    const std::string payload = repetitive(10000, "save ");
    REQUIRE(grim::fs_write_user("Saves/Slot1/Data.BIN", payload.data(), payload.size()).ok());
    const std::string real = w.user + "/saves/slot1/data.bin";
    CHECK(read_file(real) == payload);
    CHECK(vfs_string("saves/slot1/data.bin") == payload);  // the user dir is mounted

    // Overwrite with smaller content: no stale tail, no temporary files left.
    REQUIRE(grim::fs_write_user("saves/slot1/data.bin", "short", 5).ok());
    CHECK(read_file(real) == "short");
    int files = 0;
    for (const auto& e : stdfs::directory_iterator(w.user + "/saves/slot1")) {
        CHECK(e.path().filename().string() == "data.bin");
        ++files;
    }
    CHECK(files == 1);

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
    char tiny[8];
    CHECK_FALSE(grim::fs_user_path("config.cfg", tiny, sizeof(tiny)));
    CHECK(grim::fs_write_user("../outside.txt", "x", 1).code() == grim::ErrorCode::InvalidArgument);

    // Without a user directory writes fail cleanly.
    REQUIRE(w.init(false, false).ok());
    CHECK(std::string(grim::fs_user_dir()).empty());
    CHECK(grim::fs_write_user("config.cfg", "x", 1).code() == grim::ErrorCode::NotFound);
    CHECK_FALSE(grim::fs_user_path("config.cfg", path, sizeof(path)));
}

TEST_CASE("vfs: hot reload fires after a watched file changes") {
    FsGuard guard;
    World w;
    write_file(w.base + "/hot/a.txt", "one");
    REQUIRE(w.init(true).ok());
    REQUIRE(grim::fs_hotreload.b());

    WatchLog log;
    const grim::FsWatchId id = grim::fs_watch("HOT/A.TXT", &on_change, &log);
    REQUIRE(id != 0);
    CHECK(grim::fs_watch_count() == 1);
    grim::fs_poll_watches(true);
    CHECK(log.count == 0);

    write_file(w.base + "/hot/a.txt", "two!");
    bump_mtime(w.base + "/hot/a.txt", 2);
    grim::fs_poll_watches(true);
    CHECK(log.count == 1);
    CHECK(log.last_path == "hot/a.txt");
    CHECK(log.last_content == "two!");
    grim::fs_poll_watches(true);
    CHECK(log.count == 1);  // no further change

    // The 0.5 s throttle: an unforced poll right after a poll does nothing.
    write_file(w.base + "/hot/a.txt", "three");
    bump_mtime(w.base + "/hot/a.txt", 4);
    grim::fs_poll_watches(false);
    CHECK(log.count == 1);
    std::this_thread::sleep_for(std::chrono::milliseconds(600));
    grim::fs_poll_watches(false);
    CHECK(log.count == 2);
    CHECK(log.last_content == "three");

    // A loose file appearing over a packed one counts as a change, and so
    // does its removal.
    WatchLog packed;
    const grim::FsWatchId id2 = grim::fs_watch("only0.txt", &on_change, &packed);
    write_file(w.base + "/only0.txt", "loose now");
    grim::fs_poll_watches(true);
    CHECK(packed.count == 1);
    CHECK(packed.last_content == "loose now");
    stdfs::remove(w.base + "/only0.txt");
    grim::fs_poll_watches(true);
    CHECK(packed.count == 2);
    CHECK(packed.last_content == "0");

    // Disabled by the cvar.
    grim::fs_hotreload.set("0");
    write_file(w.base + "/hot/a.txt", "four!!");
    bump_mtime(w.base + "/hot/a.txt", 6);
    grim::fs_poll_watches(true);
    CHECK(log.count == 2);
    grim::fs_hotreload.reset();
    grim::fs_poll_watches(true);
    CHECK(log.count == 3);

    // Unwatched callbacks never fire again.
    grim::fs_unwatch(id);
    grim::fs_unwatch(id2);
    CHECK(grim::fs_watch_count() == 0);
    write_file(w.base + "/hot/a.txt", "five!!!");
    bump_mtime(w.base + "/hot/a.txt", 8);
    grim::fs_poll_watches(true);
    CHECK(log.count == 3);
    CHECK(grim::fs_watch("../bad", &on_change, &log) == 0);
}

TEST_CASE("vfs: hot reload is inert outside dev mode") {
    FsGuard guard;
    World w;
    write_file(w.base + "/hot/b.txt", "one");
    REQUIRE(w.init(false).ok());
    WatchLog log;
    REQUIRE(grim::fs_watch("hot/b.txt", &on_change, &log) != 0);
    write_file(w.base + "/hot/b.txt", "changed");
    bump_mtime(w.base + "/hot/b.txt", 3);
    grim::fs_poll_watches(true);
    CHECK(log.count == 0);
}

TEST_CASE("vfs: corrupt packs are skipped at init; a damaged entry is an error, not a fallback") {
    FsGuard guard;
    World w;
    // Garbage, truncated and empty packs next to the good ones.
    std::vector<unsigned char> garbage(4096);
    grim::Rng rng(77);
    for (auto& b : garbage) b = static_cast<unsigned char>(rng.next_u32());
    write_bytes(w.base + "/pak5_garbage.gpk", garbage);
    std::vector<unsigned char> good = build_pack({{"dup.txt", repetitive(2000, "bad! "), true}});
    std::vector<unsigned char> cut(good.begin(), good.begin() + static_cast<long>(good.size() - 7));
    write_bytes(w.base + "/pak6_truncated.gpk", cut);
    write_bytes(w.base + "/pak7_empty.gpk", {});

    // pak3 has a good dup.txt; pak4's (higher priority) copy is damaged in a
    // way open() cannot see (LZ4 payload bytes).
    write_pack(w.base + "/pak3.gpk", {{"dup.txt", "good copy", true}});
    std::vector<unsigned char> damaged = good;
    const grim::gpk::TocEntry e = read_entry(damaged, 0);
    for (grim::u32 k = 4; k < e.stored_size; k += 7) damaged[e.data_offset + k] ^= 0x5A;
    write_bytes(w.base + "/pak4.gpk", damaged);

    QuietLog quiet;
    REQUIRE(w.init().ok());
    CHECK(grim::fs_pack_count() == 4);  // pak0, pak1, pak3, pak4
    CHECK(quiet.contains("pak5_garbage.gpk"));
    CHECK(quiet.contains("pak6_truncated.gpk"));
    CHECK(quiet.contains("pak7_empty.gpk"));
    CHECK(vfs_string("only0.txt") == "0");

    grim::fs_verify_packs.set("1");
    grim::Result<grim::Blob> r = grim::fs_read("dup.txt");
    CHECK(r.code() == grim::ErrorCode::Corrupt);
    if (!r.ok()) CHECK(std::string(r.error().message).find("pak4.gpk") != std::string::npos);
    grim::fs_verify_packs.reset();

    CHECK(grim::fs_mount_pack((w.base + "/pak5_garbage.gpk").c_str()).code() == grim::ErrorCode::Corrupt);
    CHECK(grim::fs_mount_pack((w.base + "/pak7_empty.gpk").c_str()).code() == grim::ErrorCode::Corrupt);
}

TEST_CASE("vfs: init errors") {
    FsGuard guard;
    TempDir dir("init_err");
    grim::FsConfig config;
    const std::string missing = dir.sub("no_such_base");
    config.base_dir = missing.c_str();
    CHECK(grim::fs_init(config).code() == grim::ErrorCode::NotFound);
    CHECK_FALSE(grim::fs_initialized());
    CHECK(grim::fs_mount_count() == 0);

    // Base dir given with redundant separators and "." / ".." segments.
    stdfs::create_directories(dir.path() / "a" / "base");
    const std::string messy = dir.str() + "/a/./x/../base//";
    config.base_dir = messy.c_str();
    REQUIRE(grim::fs_init(config).ok());
    CHECK(std::string(grim::fs_base_dir()) == dir.str() + "/a/base");
}

TEST_CASE("vfs: default base directory is derived from the executable") {
    char exe_dir[grim::kFsMaxRealPath];
    REQUIRE(grim::fs_executable_dir(exe_dir, sizeof(exe_dir)));
    CHECK(stdfs::is_directory(exe_dir));
    char base[grim::kFsMaxRealPath];
    REQUIRE(grim::fs_default_base_dir(base, sizeof(base)));
    CHECK(ends_with(base, "/base"));
    CHECK(std::string(base).find("..") == std::string::npos);
    char tiny[4];
    CHECK_FALSE(grim::fs_default_base_dir(tiny, sizeof(tiny)));
}

TEST_CASE("vfs: base directory candidates: next to the executable, then the build tree") {
    char out[grim::kFsMaxRealPath];
    REQUIRE(grim::fs_base_dir_candidate("/opt/game", 0, out, sizeof(out)));
    CHECK(std::string(out) == "/opt/game/base");
    REQUIRE(grim::fs_base_dir_candidate("/opt/game/", 1, out, sizeof(out)));
    CHECK(std::string(out) == "/opt/base");
    CHECK_FALSE(grim::fs_base_dir_candidate("/opt/game", grim::kFsBaseDirCandidates, out, sizeof(out)));
    char tiny[8];
    CHECK_FALSE(grim::fs_base_dir_candidate("/opt/game", 0, tiny, sizeof(tiny)));
}

TEST_CASE("vfs: the base directory next to the executable wins over the build tree's") {
    // <root>/pkg/<exe> with <root>/pkg/base (a package) and <root>/base (a
    // build tree's base one level up): a package extracted inside a build
    // tree, or next to an older one, must use its own data.
    TempDir dir("base_order");
    const std::string exe_dir = dir.sub("pkg");
    stdfs::create_directories(dir.path() / "pkg");
    char out[grim::kFsMaxRealPath];

    // Neither exists: the last candidate, which fs_init reports as missing.
    REQUIRE(grim::fs_find_base_dir(exe_dir.c_str(), out, sizeof(out)));
    CHECK(std::string(out) == dir.str() + "/base");

    stdfs::create_directories(dir.path() / "base");
    REQUIRE(grim::fs_find_base_dir(exe_dir.c_str(), out, sizeof(out)));
    CHECK(std::string(out) == dir.str() + "/base");

    stdfs::create_directories(dir.path() / "pkg" / "base");
    REQUIRE(grim::fs_find_base_dir(exe_dir.c_str(), out, sizeof(out)));
    CHECK(std::string(out) == exe_dir + "/base");
}

TEST_CASE("vfs: console commands") {
    FsGuard guard;
    World w;
    REQUIRE(w.init().ok());
    QuietLog quiet;
    grim::cmd_execute_string("path");
    CHECK(quiet.contains("pak1.gpk"));
    CHECK(quiet.contains("Pure checksum"));
    grim::cmd_execute_string("dir textures txt");
    CHECK(quiet.contains("textures/sub/deep.txt"));
    CHECK(quiet.contains("3 file(s)"));
    grim::cmd_execute_string("fs_stat override.txt");
    CHECK(quiet.contains("lz4"));
    grim::cmd_execute_string("fs_stat shared.txt");
    CHECK(quiet.contains("loose file"));
    grim::cmd_execute_string("fs_stat nope.txt");
    CHECK(quiet.contains("not found"));
}

TEST_CASE("vfs: concurrent reads from worker threads") {
    FsGuard guard;
    World w;
    REQUIRE(w.init().ok());
    struct Expect {
        const char* path;
        std::string content;
    };
    const std::vector<Expect> expect = {
        {"only0.txt", "0"},
        {"override.txt", repetitive(3000, "pak1 ")},
        {"shared.txt", "loose"},
        {"textures/mixed_case.txt", "mixed"},
        {"readme.txt", "user readme"},
        {"textures/packed.txt", "packed"},
    };
    std::atomic<int> failures{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t) {
        threads.emplace_back([&, t]() {
            grim::Rng rng(static_cast<grim::u64>(t) + 1);
            for (int i = 0; i < 200; ++i) {
                const Expect& e = expect[rng.next_below(static_cast<grim::u32>(expect.size()))];
                grim::Result<grim::Blob> r = grim::fs_read(e.path);
                if (!r.ok() || blob_string(r.value()) != e.content) failures.fetch_add(1);
                if (!grim::fs_exists(e.path)) failures.fetch_add(1);
            }
        });
    }
    for (std::thread& t : threads) t.join();
    CHECK(failures.load() == 0);
}
