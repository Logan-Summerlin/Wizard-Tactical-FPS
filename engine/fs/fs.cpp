// Grimoire virtual filesystem: mount table, search path, case-insensitive
// loose-file lookup, reading, listing, user-directory writes, hot reload and
// console commands. See fs.h and docs/design/fs.md.
#include "engine/fs/fs.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <mutex>
#include <shared_mutex>

#include "engine/core/array.h"
#include "engine/core/cmd.h"
#include "engine/core/hash.h"
#include "engine/core/hash_map.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "engine/core/time.h"
#include "engine/fs/gpk_reader.h"

namespace grim {

Cvar fs_verify_packs("fs_verify_packs", "0", CVAR_NONE,
                     "Verify the xxh64 content hash of every file read from a .gpk pack (0/1)", 0.0f, 1.0f);
Cvar fs_hotreload("fs_hotreload", "1", CVAR_NONE, "Poll watched files for changes every 0.5 s (0/1; only in dev mode)",
                  0.0f, 1.0f);

namespace {

// Windows filesystems are case-insensitive, so the exact-path probe already
// finds differently-cased names there. Elsewhere we scan directories.
constexpr bool kCaseSensitiveHost = !GRIM_PLATFORM_WINDOWS;
constexpr u32 kUserGroup = 0xFFFFFFFFu;
constexpr f64 kPollIntervalSeconds = 0.5;
constexpr u32 kMaxListDepth = 32;
constexpr usize kMaxSegments = 256;
constexpr u32 kMaxCaseVariants = 4;   // real spellings tried per virtual segment
constexpr usize kMaxNameBytes = 256;  // longest host file name considered (NAME_MAX)
constexpr u32 kMaxCiDepth = 64;       // segments resolved case-insensitively

enum class MountKind : u8 { Dir, Pack };

struct Mount {
    MountKind kind = MountKind::Dir;
    u32 group = 0;                   // game directory index, or kUserGroup
    u32 serial = 0;                  // unique per mount (watch signatures)
    GpkReader* pack = nullptr;       // MountKind::Pack
    char root[kFsMaxRealPath] = {};  // directory, or pack file
};

// Real entry names of one host directory, for case-insensitive lookups.
struct DirCache {
    struct Entry {
        u64 lower_hash;  // hash of the lower-cased name
        u32 offset;      // into names
        bool is_dir;
    };
    i64 mtime_ns = 0;
    Array<char> path{MemTag::Core};
    Array<char> names{MemTag::Core};
    Array<Entry> entries{MemTag::Core};
};

struct Signature {
    u32 serial = 0;
    bool exists = false;
    u64 size = 0;
    i64 mtime_ns = 0;
    u64 content_hash = 0;

    bool operator==(const Signature& o) const {
        return serial == o.serial && exists == o.exists && size == o.size && mtime_ns == o.mtime_ns &&
               content_hash == o.content_hash;
    }
};

struct Watch {
    FsWatchId id = 0;  // 0 = removed (compacted after polling)
    FsWatchFn fn = nullptr;
    void* user = nullptr;
    bool pending = false;
    Signature sig;
    char path[kFsMaxPath] = {};
};

struct FsState {
    // Mount table (reader-writer lock: reads shared, mount changes exclusive).
    std::shared_mutex mounts_mutex;
    Mount* mounts[kFsMaxMounts] = {};  // mount order
    u32 mount_count = 0;
    u32 search[kFsMaxMounts] = {};  // indices into mounts, highest priority first
    u32 search_count = 0;
    u32 group_count = 0;  // game directories created so far
    u32 next_serial = 1;
    char base_dir[kFsMaxRealPath] = {};
    char user_dir[kFsMaxRealPath] = {};

    // Case-insensitive directory cache (own lock, taken inside mounts_mutex).
    std::mutex cache_mutex;
    HashMap<u64, DirCache*> dir_cache{MemTag::Core};

    // Main-thread state.
    bool initialized = false;
    bool dev_mode = false;
    bool reader_installed = false;
    Array<Watch> watches{MemTag::Core};
    FsWatchId next_watch_id = 1;
    bool polling = false;
    f64 last_poll = -1.0e9;

    std::atomic<u32> temp_counter{0};

    FsState() = default;
    FsState(const FsState&) = delete;
    FsState& operator=(const FsState&) = delete;
    ~FsState();
};

void free_mounts_locked(FsState& s);
void clear_dir_cache(FsState& s);

FsState::~FsState() {
    // Process exit without fs_shutdown(): release everything so leak checkers
    // stay quiet. No logging here (the log may already be gone).
    free_mounts_locked(*this);
    clear_dir_cache(*this);
    watches.reset();
}

FsState& state() {
    static FsState s;
    return s;
}

// ---------------------------------------------------------------------------
// Path helpers
// ---------------------------------------------------------------------------

bool is_real_sep(char c) { return c == '/' || (GRIM_PLATFORM_WINDOWS && c == '\\'); }

// Lexically cleans a host path: unifies separators to '/', removes "." and
// empty segments and trailing separators, folds "a/.." pairs. Keeps the root
// ("/", "C:/", "//" UNC) and leading ".." of relative paths. "" becomes ".".
bool clean_real_path(std::string_view in, char* out, usize cap) {
    if (!out || cap < 4) return false;
    usize n = 0;
    usize i = 0;
    usize root_len = 0;
    const usize size = in.size();
    if (GRIM_PLATFORM_WINDOWS && size >= 2 && is_alpha_ascii(in[0]) && in[1] == ':') {
        out[n++] = in[0];
        out[n++] = ':';
        i = 2;
        if (i < size && is_real_sep(in[i])) out[n++] = '/';
        root_len = n;
    } else if (GRIM_PLATFORM_WINDOWS && size >= 2 && is_real_sep(in[0]) && is_real_sep(in[1])) {
        out[n++] = '/';
        out[n++] = '/';
        i = 2;
        root_len = n;
    } else if (size >= 1 && is_real_sep(in[0])) {
        out[n++] = '/';
        root_len = n;
    }
    usize stack[kMaxSegments];
    usize depth = 0;
    while (i < size) {
        while (i < size && is_real_sep(in[i])) ++i;
        if (i >= size) break;
        const usize start = i;
        while (i < size && !is_real_sep(in[i])) ++i;
        const std::string_view seg = in.substr(start, i - start);
        if (seg == ".") continue;
        if (seg == ".." && depth > 0) {
            n = stack[--depth];
            continue;
        }
        if (seg == ".." && root_len > 0) continue;  // cannot go above the root
        const bool keep_as_updir = seg == "..";     // leading ".." of a relative path
        if (!keep_as_updir) {
            if (depth >= kMaxSegments) return false;
            stack[depth++] = n;
        }
        if (n > root_len) {
            if (n + 1 >= cap) return false;
            out[n++] = '/';
        }
        if (n + seg.size() >= cap) return false;
        std::memcpy(out + n, seg.data(), seg.size());
        n += seg.size();
    }
    if (n == 0) out[n++] = '.';
    out[n] = '\0';
    return true;
}

// out = a + "/" + b (no doubled separator). false if it does not fit.
bool join_path(char* out, usize cap, const char* a, std::string_view b) {
    const usize la = std::strlen(a);
    const bool sep = la > 0 && a[la - 1] != '/' && !b.empty();
    const usize total = la + (sep ? 1 : 0) + b.size();
    if (total + 1 > cap) return false;
    std::memmove(out, a, la);
    usize n = la;
    if (sep) out[n++] = '/';
    std::memcpy(out + n, b.data(), b.size());
    out[total] = '\0';
    return true;
}

// Creates every directory of `path` (mkdir -p). Intermediate failures are
// ignored (e.g. drive or share roots); the final level decides.
bool make_dirs(const char* path) {
    char buf[kFsMaxRealPath];
    if (str_copy(buf, sizeof(buf), path) >= sizeof(buf) - 1) return false;
    const usize len = std::strlen(buf);
    for (usize i = 1; i < len; ++i) {
        if (buf[i] != '/') continue;
        if (buf[i - 1] == '/' || buf[i - 1] == ':') continue;  // "//" UNC prefix or "C:/"
        buf[i] = '\0';
        fs_os::make_dir(buf);
        buf[i] = '/';
    }
    return fs_os::make_dir(buf);
}

// Normalises a virtual path. Returns its length, or 0 when invalid.
usize normalize_virtual(std::string_view in, char* out, usize cap) {
    if (!normalize_path(in, out, cap)) return 0;
    return std::strlen(out);
}

// Directory argument of fs_list: "", "/" and "." mean the root.
bool normalize_dir(std::string_view in, char* out, usize cap) {
    const std::string_view t = trim(in);
    if (t.empty() || t == "/" || t == "." || t == "./" || t == "\\") {
        out[0] = '\0';
        return true;
    }
    return normalize_path(t, out, cap);
}

// ---------------------------------------------------------------------------
// Case-insensitive directory cache
// ---------------------------------------------------------------------------

u64 lower_hash(std::string_view name) {
    Hasher64 h;
    char chunk[64];
    usize i = 0;
    while (i < name.size()) {
        usize n = 0;
        while (n < sizeof(chunk) && i < name.size()) chunk[n++] = to_lower_ascii(name[i++]);
        h.update(chunk, n);
    }
    return h.digest();
}

bool dir_cache_scan_entry(const char* name, bool is_dir, void* user) {
    auto* dc = static_cast<DirCache*>(user);
    const usize len = std::strlen(name);
    if (dc->names.size() + len + 1 > 0xFFFFFFFFull) return false;
    DirCache::Entry e;
    e.lower_hash = lower_hash(std::string_view(name, len));
    e.offset = static_cast<u32>(dc->names.size());
    e.is_dir = is_dir;
    dc->names.append(Span<const char>(name, len + 1));
    dc->entries.push_back(e);
    return true;
}

// (Re)reads the entries of dc->path. false if it is no longer a directory.
bool dir_cache_scan(DirCache* dc) {
    dc->names.clear();
    dc->entries.clear();
    fs_os::FileStat st;
    if (!fs_os::stat(dc->path.data(), &st) || !st.is_dir) return false;
    dc->mtime_ns = st.mtime_ns;
    if (!fs_os::list_dir(dc->path.data(), &dir_cache_scan_entry, dc)) return false;
    // Deterministic choice when names differ only in case: smallest first.
    const char* names = dc->names.data();
    std::sort(dc->entries.begin(), dc->entries.end(), [names](const DirCache::Entry& a, const DirCache::Entry& b) {
        return std::strcmp(names + a.offset, names + b.offset) < 0;
    });
    return true;
}

// Up to kMaxCaseVariants real names that equal a virtual segment ignoring
// case ("Textures" and "textures" may both exist on case-sensitive hosts).
struct CaseMatches {
    u32 count = 0;
    char names[kMaxCaseVariants][kMaxNameBytes];
};

bool name_matches(const char* real, std::string_view seg) {
    return std::strlen(real) == seg.size() && str_iequal(std::string_view(real, seg.size()), seg);
}

void dir_cache_collect(const DirCache* dc, std::string_view seg, u64 seg_hash, bool want_dir, CaseMatches* out) {
    out->count = 0;
    for (const DirCache::Entry& e : dc->entries) {
        if (e.lower_hash != seg_hash || e.is_dir != want_dir) continue;
        const char* real = dc->names.data() + e.offset;
        if (!name_matches(real, seg) || seg.size() >= kMaxNameBytes) continue;
        str_copy(out->names[out->count], kMaxNameBytes, real);
        if (++out->count == kMaxCaseVariants) break;
    }
}

void clear_dir_cache(FsState& s) {
    std::lock_guard<std::mutex> lock(s.cache_mutex);
    for (auto kv : s.dir_cache) mem_delete(kv.value);
    s.dir_cache.clear();
}

// Collects the real names in host directory `dir` that equal `seg` ignoring
// case (sorted). Scans the directory on first use and rescans when nothing
// matches and the directory's mtime changed. Returns false when `dir` cannot
// be read (then the caller's cached path is probably stale).
bool dir_cache_matches(const char* dir, std::string_view seg, bool want_dir, CaseMatches* out) {
    out->count = 0;
    FsState& s = state();
    std::lock_guard<std::mutex> lock(s.cache_mutex);
    const usize dir_len = std::strlen(dir);
    const u64 key = hash_bytes(dir, dir_len);
    DirCache** slot = s.dir_cache.find(key);
    DirCache* dc = slot ? *slot : nullptr;
    if (dc && std::strcmp(dc->path.data(), dir) != 0) {
        // 64-bit key collision between two directories: reuse the slot.
        dc->path.clear();
        dc->path.append(Span<const char>(dir, dir_len + 1));
        if (!dir_cache_scan(dc)) return false;
    }
    if (!dc) {
        dc = mem_new<DirCache>(MemTag::Core);
        dc->path.append(Span<const char>(dir, dir_len + 1));
        if (!dir_cache_scan(dc)) {
            mem_delete(dc);
            return false;
        }
        s.dir_cache.insert(key, dc);
    }
    const u64 seg_hash = lower_hash(seg);
    dir_cache_collect(dc, seg, seg_hash, want_dir, out);
    if (out->count == 0) {
        fs_os::FileStat st;
        if (!fs_os::stat(dir, &st) || !st.is_dir) return false;
        if (st.mtime_ns == dc->mtime_ns) return true;
        if (!dir_cache_scan(dc)) return false;
        dir_cache_collect(dc, seg, seg_hash, want_dir, out);
    }
    return true;
}

// Appends `name` to the real path in cur[0..cur_len). Returns the new length
// (0 if it does not fit).
usize append_segment(char* cur, usize cur_len, usize cap, const char* name) {
    const usize nlen = std::strlen(name);
    const bool sep = cur_len > 0 && cur[cur_len - 1] != '/';
    const usize new_len = cur_len + (sep ? 1 : 0) + nlen;
    if (new_len + 1 > cap) return 0;
    usize n = cur_len;
    if (sep) cur[n++] = '/';
    std::memcpy(cur + n, name, nlen);
    cur[new_len] = '\0';
    return new_len;
}

// Depth-first walk of the remaining virtual segments `rest` below the real
// directory in cur[0..cur_len), trying every case variant of each segment.
// On success cur holds the real path. *stale is set when a name from the
// cache no longer exists.
bool resolve_ci_walk(char* cur, usize cur_len, usize cap, const char* rest, bool want_dir, u32 depth,
                     fs_os::FileStat* st, bool* stale) {
    if (depth >= kMaxCiDepth) return false;
    const char* slash = std::strchr(rest, '/');
    const usize seg_len = slash ? static_cast<usize>(slash - rest) : std::strlen(rest);
    const bool last = slash == nullptr;
    CaseMatches m;
    if (!dir_cache_matches(cur, std::string_view(rest, seg_len), !last || want_dir, &m)) {
        *stale = true;
        return false;
    }
    for (u32 i = 0; i < m.count; ++i) {
        const usize new_len = append_segment(cur, cur_len, cap, m.names[i]);
        if (new_len == 0) continue;
        if (last) {
            fs_os::FileStat s;
            if (fs_os::stat(cur, &s) && (want_dir ? s.is_dir : s.is_file)) {
                if (st) *st = s;
                return true;
            }
            *stale = true;
        } else if (resolve_ci_walk(cur, new_len, cap, slash + 1, want_dir, depth + 1, st, stale)) {
            return true;
        }
        cur[cur_len] = '\0';
    }
    return false;
}

// Case-insensitive resolution of `vpath` below `root` through the cache.
bool resolve_case_insensitive(const char* root, const char* vpath, bool want_dir, char* real, usize cap,
                              fs_os::FileStat* st) {
    for (int attempt = 0; attempt < 2; ++attempt) {
        char cur[kFsMaxRealPath];
        if (str_copy(cur, sizeof(cur), root) >= sizeof(cur) - 1) return false;
        bool stale = false;
        if (resolve_ci_walk(cur, std::strlen(cur), sizeof(cur), vpath, want_dir, 0, st, &stale)) {
            return str_copy(real, cap, cur) < cap - 1;
        }
        if (!stale) return false;
        // A cached name went stale (renamed or deleted): rescan once.
        clear_dir_cache(state());
    }
    return false;
}

// Resolves a normalised virtual path ("" = the root itself) inside a loose
// directory mount.
bool resolve_loose(const char* root, const char* vpath, bool want_dir, char* real, usize cap, fs_os::FileStat* st) {
    if (!join_path(real, cap, root, vpath)) return false;
    fs_os::FileStat s;
    if (fs_os::stat(real, &s) && (want_dir ? s.is_dir : s.is_file)) {
        if (st) *st = s;
        return true;
    }
    if (!kCaseSensitiveHost || vpath[0] == '\0') return false;
    return resolve_case_insensitive(root, vpath, want_dir, real, cap, st);
}

// ---------------------------------------------------------------------------
// Mount table (callers hold mounts_mutex)
// ---------------------------------------------------------------------------

void rebuild_search_order(FsState& s) {
    s.search_count = 0;
    for (u32 i = s.mount_count; i-- > 0;) {
        if (s.mounts[i]->group == kUserGroup) s.search[s.search_count++] = i;
    }
    for (u32 g = s.group_count; g-- > 0;) {
        for (u32 i = s.mount_count; i-- > 0;) {
            if (s.mounts[i]->group == g && s.mounts[i]->kind == MountKind::Dir) s.search[s.search_count++] = i;
        }
        for (u32 i = s.mount_count; i-- > 0;) {
            if (s.mounts[i]->group == g && s.mounts[i]->kind == MountKind::Pack) s.search[s.search_count++] = i;
        }
    }
}

void free_mount(Mount* m) {
    if (!m) return;
    if (m->pack) mem_delete(m->pack);
    mem_delete(m);
}

void free_mounts_locked(FsState& s) {
    for (u32 i = 0; i < s.mount_count; ++i) free_mount(s.mounts[i]);
    s.mount_count = 0;
    s.search_count = 0;
    s.group_count = 0;
}

Status add_mount_locked(FsState& s, Mount* m) {
    if (s.mount_count >= kFsMaxMounts) {
        free_mount(m);
        return make_error(ErrorCode::LimitExceeded, "fs: mount table full (%u)", kFsMaxMounts);
    }
    m->serial = s.next_serial++;
    s.mounts[s.mount_count++] = m;
    rebuild_search_order(s);
    return {};
}

struct Location {
    const Mount* mount = nullptr;
    u32 search_index = 0;
    i32 entry = -1;             // pack entry
    fs_os::FileStat st;         // loose file
    char real[kFsMaxRealPath];  // loose file
};

// Finds the mount that serves a normalised path (shared lock held).
bool locate(FsState& s, const char* npath, usize len, u64 hash, Location* loc) {
    for (u32 k = 0; k < s.search_count; ++k) {
        const Mount* m = s.mounts[s.search[k]];
        if (m->kind == MountKind::Dir) {
            if (resolve_loose(m->root, npath, false, loc->real, sizeof(loc->real), &loc->st)) {
                loc->mount = m;
                loc->search_index = k;
                loc->entry = -1;
                return true;
            }
        } else {
            const i32 e = m->pack->find(std::string_view(npath, len), hash);
            if (e >= 0) {
                loc->mount = m;
                loc->search_index = k;
                loc->entry = e;
                return true;
            }
        }
    }
    return false;
}

Result<Blob> read_loose(const char* real, MemTag tag, bool text) {
    fs_os::File file;
    u64 size = 0;
    if (!fs_os::open_read(real, &file, &size)) return make_error(ErrorCode::Io, "fs: cannot open '%s'", real);
    if (size > kFsMaxFileSize) {
        fs_os::close(&file);
        return make_error(ErrorCode::LimitExceeded, "fs: '%s' is too large (%llu bytes)", real,
                          static_cast<unsigned long long>(size));
    }
    Blob blob = Blob::allocate(static_cast<usize>(size), tag, text);
    if (!blob.valid()) {
        fs_os::close(&file);
        return make_error(ErrorCode::OutOfMemory, "fs: no memory for '%s' (%llu bytes)", real,
                          static_cast<unsigned long long>(size));
    }
    const bool ok = fs_os::read_exact(file, blob.data(), blob.size());
    fs_os::close(&file);
    if (!ok) return make_error(ErrorCode::Io, "fs: read error in '%s'", real);
    return blob;
}

Result<Blob> read_impl(std::string_view path, MemTag tag, bool text) {
    char npath[kFsMaxPath];
    const usize len = normalize_virtual(path, npath, sizeof(npath));
    if (len == 0) {
        return make_error(ErrorCode::InvalidArgument, "fs: invalid path '%.*s'",
                          static_cast<int>(path.size() > 120 ? 120 : path.size()), path.data());
    }
    const u64 hash = hash_bytes(npath, len);
    FsState& s = state();
    std::shared_lock<std::shared_mutex> lock(s.mounts_mutex);
    Location loc;
    if (!locate(s, npath, len, hash, &loc)) return make_error(ErrorCode::NotFound, "fs: '%s' not found", npath);
    if (loc.mount->kind == MountKind::Pack) {
        Result<Blob> r = loc.mount->pack->read(static_cast<u32>(loc.entry), tag, fs_verify_packs.b(), text);
        if (!r) return error_with_context(r.error(), loc.mount->root);
        return r;
    }
    return read_loose(loc.real, tag, text);
}

// ---------------------------------------------------------------------------
// Listing
// ---------------------------------------------------------------------------

struct ListCollector {
    Array<char> storage{MemTag::Temp};
    Array<u32> offsets{MemTag::Temp};
    HashMap<u64, u32> seen{MemTag::Temp};  // path hash -> first offset

    void add(const char* path, usize len) {
        const u64 h = hash_bytes(path, len);
        if (const u32* off = seen.find(h)) {
            if (std::strcmp(storage.data() + *off, path) == 0) return;
            // Genuine 64-bit collision: fall back to a full scan.
            for (u32 o : offsets) {
                if (std::strcmp(storage.data() + o, path) == 0) return;
            }
        } else {
            seen.insert(h, static_cast<u32>(storage.size()));
        }
        offsets.push_back(static_cast<u32>(storage.size()));
        storage.append(Span<const char>(path, len + 1));
    }
};

struct ListQuery {
    const char* dir;  // normalised, "" = root
    usize dir_len;
    char ext[64];  // lower-case, without '.', "" = any
    usize ext_len;
    bool recursive;
    ListCollector* out;
};

bool ext_matches(const ListQuery& q, const char* name, usize len) {
    if (q.ext_len == 0) return true;
    if (len < q.ext_len + 1) return false;
    const char* tail = name + len - q.ext_len;
    return tail[-1] == '.' && str_iequal(std::string_view(tail, q.ext_len), std::string_view(q.ext, q.ext_len));
}

void list_pack(const GpkReader& pack, const ListQuery& q) {
    for (u32 i = 0; i < pack.file_count(); ++i) {
        const char* name = pack.name(i);
        const char* rest = name;
        if (q.dir_len > 0) {
            if (std::strncmp(name, q.dir, q.dir_len) != 0 || name[q.dir_len] != '/') continue;
            rest = name + q.dir_len + 1;
        }
        if (!q.recursive && std::strchr(rest, '/')) continue;
        const usize len = std::strlen(name);
        if (ext_matches(q, name, len)) q.out->add(name, len);
    }
}

struct LooseWalk {
    const ListQuery* q;
    const char* real_dir;
    const char* vdir;  // virtual directory of real_dir ("" = root)
    u32 depth;
};

bool list_loose_entry(const char* name, bool is_dir, void* user);

void list_loose_dir(const ListQuery& q, const char* real_dir, const char* vdir, u32 depth) {
    LooseWalk walk{&q, real_dir, vdir, depth};
    fs_os::list_dir(real_dir, &list_loose_entry, &walk);
}

bool list_loose_entry(const char* name, bool is_dir, void* user) {
    const LooseWalk& w = *static_cast<const LooseWalk*>(user);
    if (name[0] == '.') return true;  // hidden files, editor/VCS droppings
    char vpath[kFsMaxPath];
    const usize vdir_len = std::strlen(w.vdir);
    const usize name_len = std::strlen(name);
    if (vdir_len + 1 + name_len + 1 > sizeof(vpath)) return true;
    usize n = 0;
    if (vdir_len > 0) {
        std::memcpy(vpath, w.vdir, vdir_len);
        n = vdir_len;
        vpath[n++] = '/';
    }
    for (usize i = 0; i < name_len; ++i) vpath[n++] = to_lower_ascii(name[i]);
    vpath[n] = '\0';
    // Skip names the VFS cannot address (':' or control characters).
    char check[kFsMaxPath];
    if (!normalize_path(vpath, check, sizeof(check)) || std::strcmp(check, vpath) != 0) return true;
    if (is_dir) {
        if (w.q->recursive && w.depth + 1 < kMaxListDepth) {
            char child[kFsMaxRealPath];
            if (join_path(child, sizeof(child), w.real_dir, name)) list_loose_dir(*w.q, child, vpath, w.depth + 1);
        }
        return true;
    }
    if (ext_matches(*w.q, vpath, n)) w.q->out->add(vpath, n);
    return true;
}

struct SubdirMatch {
    std::string_view seg;
    CaseMatches* out;
};

bool collect_subdir_match(const char* name, bool is_dir, void* user) {
    auto* m = static_cast<SubdirMatch*>(user);
    if (!is_dir || m->seg.size() >= kMaxNameBytes || !name_matches(name, m->seg)) return true;
    if (m->out->count < kMaxCaseVariants) str_copy(m->out->names[m->out->count++], kMaxNameBytes, name);
    return true;
}

// Lists every real directory below cur[0..cur_len) that spells the remaining
// virtual directory `rest` in any case (all variants are merged).
void list_loose_variants(const ListQuery& q, char* cur, usize cur_len, usize cap, const char* rest, u32 depth) {
    if (*rest == '\0') {
        list_loose_dir(q, cur, q.dir, 0);
        return;
    }
    if (depth >= kMaxCiDepth) return;
    const char* slash = std::strchr(rest, '/');
    const usize seg_len = slash ? static_cast<usize>(slash - rest) : std::strlen(rest);
    const char* next_rest = slash ? slash + 1 : rest + seg_len;
    CaseMatches m;
    SubdirMatch sm{std::string_view(rest, seg_len), &m};
    fs_os::list_dir(cur, &collect_subdir_match, &sm);
    for (u32 i = 0; i < m.count; ++i) {
        const usize new_len = append_segment(cur, cur_len, cap, m.names[i]);
        if (new_len == 0) continue;
        list_loose_variants(q, cur, new_len, cap, next_rest, depth + 1);
        cur[cur_len] = '\0';
    }
}

// ---------------------------------------------------------------------------
// Watches
// ---------------------------------------------------------------------------

Signature compute_signature(const char* npath) {
    Signature sig;
    FsState& s = state();
    const usize len = std::strlen(npath);
    std::shared_lock<std::shared_mutex> lock(s.mounts_mutex);
    Location loc;
    if (!locate(s, npath, len, hash_bytes(npath, len), &loc)) return sig;
    sig.exists = true;
    sig.serial = loc.mount->serial;
    if (loc.mount->kind == MountKind::Pack) {
        const gpk::TocEntry& e = loc.mount->pack->entry(static_cast<u32>(loc.entry));
        sig.size = e.size;
        sig.content_hash = e.content_hash;
    } else {
        sig.size = loc.st.size;
        sig.mtime_ns = loc.st.mtime_ns;
    }
    return sig;
}

void compact_watches(FsState& s) {
    usize w = 0;
    for (usize r = 0; r < s.watches.size(); ++r) {
        if (s.watches[r].id == 0) continue;
        if (w != r) s.watches[w] = s.watches[r];
        ++w;
    }
    s.watches.resize(w);
}

// ---------------------------------------------------------------------------
// Exec reader
// ---------------------------------------------------------------------------

bool exec_file_reader(const char* path, Array<char>& out, void*) {
    char name[kFsMaxPath];
    if (str_copy(name, sizeof(name), path) >= sizeof(name) - 5) return false;
    const char* slash = std::strrchr(name, '/');
    const char* bslash = std::strrchr(name, '\\');
    if (bslash && (!slash || bslash > slash)) slash = bslash;
    const char* last = slash ? slash + 1 : name;
    if (!std::strchr(last, '.')) str_append(name, sizeof(name), ".cfg");

    Result<Blob> r = fs_read(name, MemTag::Console);
    if (!r && r.code() == ErrorCode::NotFound) {
        char alt[kFsMaxPath];
        if (str_format(alt, sizeof(alt), "cfg/%s", name) < sizeof(alt) - 1) r = fs_read(alt, MemTag::Console);
    }
    if (!r) {
        if (r.code() != ErrorCode::NotFound) log_warn("exec %s: %s", name, r.error().message);
        return false;
    }
    const Blob& blob = r.value();
    out.clear();
    out.resize_uninitialized(blob.size());
    if (!blob.empty()) std::memcpy(out.data(), blob.data(), blob.size());
    return true;
}

// ---------------------------------------------------------------------------
// Console commands
// ---------------------------------------------------------------------------

void cmd_path(const CmdArgs&) {
    FsState& s = state();
    std::shared_lock<std::shared_mutex> lock(s.mounts_mutex);
    log_info("Search path (highest priority first):");
    if (s.search_count == 0) log_info("  (nothing mounted)");
    for (u32 k = 0; k < s.search_count; ++k) {
        const Mount* m = s.mounts[s.search[k]];
        char group[16];
        if (m->group == kUserGroup) {
            str_copy(group, sizeof(group), "user");
        } else {
            str_format(group, sizeof(group), "game%u", m->group);
        }
        if (m->kind == MountKind::Dir) {
            log_info("  %2u  %-6s dir   %s", k, group, m->root);
        } else {
            log_info("  %2u  %-6s pack  %s (%u files, manifest %016llx%s)", k, group, m->root, m->pack->file_count(),
                     static_cast<unsigned long long>(m->pack->manifest_checksum()),
                     m->pack->is_mapped() ? "" : ", in memory");
        }
    }
    lock.unlock();
    log_info("Pure checksum: %016llx", static_cast<unsigned long long>(fs_pure_checksum()));
}

void cmd_dir_print(const char* path, void*) { log_info("  %s", path); }

void cmd_dir(const CmdArgs& args) {
    if (args.argc() < 2) {
        log_info("usage: dir <dir> [ext]   (e.g. dir textures gtex; dir / for everything)");
        return;
    }
    const usize n = fs_list(args.argv(1), args.argv(2), &cmd_dir_print, nullptr, FS_LIST_RECURSIVE);
    log_info("%zu file(s)", n);
}

void cmd_fs_stat(const CmdArgs& args) {
    if (args.argc() < 2) {
        log_info("usage: fs_stat <file>");
        return;
    }
    FsFileInfo info;
    Status st = fs_stat(args.argv(1), &info);
    if (!st) {
        log_info("%s", st.error().message);
        return;
    }
    if (info.in_pack) {
        log_info("%s: pack '%s' (search path #%u), %llu bytes, stored %llu (%s), content hash %016llx", args.argv(1),
                 info.source, info.mount_index, static_cast<unsigned long long>(info.size),
                 static_cast<unsigned long long>(info.stored_size), info.compressed ? "lz4" : "uncompressed",
                 static_cast<unsigned long long>(info.content_hash));
    } else {
        log_info("%s: loose file '%s' (search path #%u), %llu bytes", args.argv(1), info.source, info.mount_index,
                 static_cast<unsigned long long>(info.size));
    }
}

ConCommand g_path_cmd("path", cmd_path, "Prints the virtual filesystem search path and pure checksum");
ConCommand g_dir_cmd("dir", cmd_dir, "Lists files in a virtual directory: dir <dir> [ext]");
ConCommand g_fs_stat_cmd("fs_stat", cmd_fs_stat, "Shows which mount serves a file: fs_stat <file>");

bool collect_pack_name(const char* name, bool is_dir, void* user) {
    if (is_dir || name[0] == '.' || !str_iends_with(name, ".gpk")) return true;
    auto* storage = static_cast<Array<char>*>(user);
    storage->append(Span<const char>(name, std::strlen(name) + 1));
    return true;
}

}  // namespace

// ===========================================================================
// Public API
// ===========================================================================

bool fs_executable_dir(char* out, usize cap) {
    char exe[kFsMaxRealPath];
    if (!fs_os::executable_path(exe, sizeof(exe))) return false;
    char* slash = std::strrchr(exe, '/');
    if (!slash) return false;
    if (slash == exe) {
        slash[1] = '\0';  // executable in "/"
    } else {
        *slash = '\0';
    }
    return clean_real_path(exe, out, cap);
}

bool fs_base_dir_candidate(const char* exe_dir, u32 index, char* out, usize cap) {
    static constexpr const char* kRelative[kFsBaseDirCandidates] = {"base", "../base"};
    if (!exe_dir || index >= kFsBaseDirCandidates) return false;
    char joined[kFsMaxRealPath];
    char cleaned[kFsMaxRealPath];
    if (!join_path(joined, sizeof(joined), exe_dir, kRelative[index]) ||
        !clean_real_path(joined, cleaned, sizeof(cleaned))) {
        return false;
    }
    return str_copy(out, cap, cleaned) < cap - 1;
}

bool fs_find_base_dir(const char* exe_dir, char* out, usize cap) {
    for (u32 i = 0; i < kFsBaseDirCandidates; ++i) {
        if (!fs_base_dir_candidate(exe_dir, i, out, cap)) return false;
        fs_os::FileStat st;
        if (fs_os::stat(out, &st) && st.is_dir) return true;
    }
    return true;  // out holds the last candidate
}

bool fs_default_base_dir(char* out, usize cap) {
    char exe_dir[kFsMaxRealPath];
    if (!fs_executable_dir(exe_dir, sizeof(exe_dir))) return false;
    return fs_find_base_dir(exe_dir, out, cap);
}

Status fs_mount_dir(const char* real_dir) {
    if (!real_dir || real_dir[0] == '\0') return make_error(ErrorCode::InvalidArgument, "fs: empty directory path");
    Mount* m = mem_new<Mount>(MemTag::Core);
    m->kind = MountKind::Dir;
    if (!clean_real_path(real_dir, m->root, sizeof(m->root))) {
        free_mount(m);
        return make_error(ErrorCode::InvalidArgument, "fs: directory path too long");
    }
    fs_os::FileStat st;
    if (!fs_os::stat(m->root, &st) || !st.is_dir) {
        Error e = make_error(ErrorCode::NotFound, "fs: directory '%s' not found", m->root);
        free_mount(m);
        return e;
    }
    FsState& s = state();
    std::unique_lock<std::shared_mutex> lock(s.mounts_mutex);
    m->group = s.group_count;
    GRIM_TRY(add_mount_locked(s, m));
    ++s.group_count;
    rebuild_search_order(s);
    log_debug("fs: mounted directory '%s' (game dir %u)", m->root, m->group);
    return {};
}

Status fs_mount_pack(const char* real_path) {
    if (!real_path || real_path[0] == '\0') return make_error(ErrorCode::InvalidArgument, "fs: empty pack path");
    Mount* m = mem_new<Mount>(MemTag::Core);
    m->kind = MountKind::Pack;
    if (!clean_real_path(real_path, m->root, sizeof(m->root))) {
        free_mount(m);
        return make_error(ErrorCode::InvalidArgument, "fs: pack path too long");
    }
    m->pack = mem_new<GpkReader>(MemTag::Core);
    Status opened = m->pack->open(m->root);  // I/O and validation outside the lock
    if (!opened) {
        free_mount(m);
        return opened;
    }
    FsState& s = state();
    std::unique_lock<std::shared_mutex> lock(s.mounts_mutex);
    if (s.group_count == 0) s.group_count = 1;  // packs without a directory: start game dir 0
    m->group = s.group_count - 1;
    const u32 files = m->pack->file_count();
    const u64 manifest = m->pack->manifest_checksum();
    GRIM_TRY(add_mount_locked(s, m));
    log_debug("fs: mounted pack '%s' (%u files, manifest %016llx)", real_path, files,
              static_cast<unsigned long long>(manifest));
    return {};
}

Status fs_mount_game_dir(const char* real_dir) {
    GRIM_TRY(fs_mount_dir(real_dir));
    char root[kFsMaxRealPath];
    if (!clean_real_path(real_dir, root, sizeof(root))) return {};
    Array<char> names(MemTag::Temp);
    fs_os::list_dir(root, &collect_pack_name, &names);
    Array<u32> offsets(MemTag::Temp);
    for (usize off = 0; off < names.size(); off += std::strlen(names.data() + off) + 1) {
        offsets.push_back(static_cast<u32>(off));
    }
    const char* base = names.data();
    std::sort(offsets.begin(), offsets.end(), [base](u32 a, u32 b) {
        const int c = str_icompare(base + a, base + b);
        return c != 0 ? c < 0 : std::strcmp(base + a, base + b) < 0;
    });
    for (u32 off : offsets) {
        char pack_path[kFsMaxRealPath];
        if (!join_path(pack_path, sizeof(pack_path), root, base + off)) continue;
        Status st = fs_mount_pack(pack_path);
        if (!st) log_error("fs: skipping pack: %s", st.error().message);
    }
    return {};
}

Status fs_mount_user_dir(const char* real_dir) {
    if (!real_dir || real_dir[0] == '\0')
        return make_error(ErrorCode::InvalidArgument, "fs: empty user directory path");
    Mount* m = mem_new<Mount>(MemTag::Core);
    m->kind = MountKind::Dir;
    m->group = kUserGroup;
    if (!clean_real_path(real_dir, m->root, sizeof(m->root))) {
        free_mount(m);
        return make_error(ErrorCode::InvalidArgument, "fs: user directory path too long");
    }
    if (!make_dirs(m->root)) {
        Error e = make_error(ErrorCode::Io, "fs: cannot create user directory '%s'", m->root);
        free_mount(m);
        return e;
    }
    FsState& s = state();
    std::unique_lock<std::shared_mutex> lock(s.mounts_mutex);
    // Replace a previous user directory mount.
    for (u32 i = 0; i < s.mount_count; ++i) {
        if (s.mounts[i]->group != kUserGroup) continue;
        free_mount(s.mounts[i]);
        for (u32 j = i + 1; j < s.mount_count; ++j) s.mounts[j - 1] = s.mounts[j];
        --s.mount_count;
        break;
    }
    str_copy(s.user_dir, sizeof(s.user_dir), m->root);
    GRIM_TRY(add_mount_locked(s, m));
    log_debug("fs: mounted user directory '%s'", s.user_dir);
    return {};
}

void fs_unmount_all() {
    FsState& s = state();
    {
        std::unique_lock<std::shared_mutex> lock(s.mounts_mutex);
        free_mounts_locked(s);
    }
    clear_dir_cache(s);
}

u32 fs_mount_count() {
    FsState& s = state();
    std::shared_lock<std::shared_mutex> lock(s.mounts_mutex);
    return s.mount_count;
}

Status fs_init(const FsConfig& config) {
    FsState& s = state();
    if (s.initialized) {
        log_debug("fs: re-initialising");
        const bool reader = s.reader_installed;
        fs_shutdown();
        if (reader) fs_install_cmd_file_reader();
    }

    char base[kFsMaxRealPath];
    if (config.base_dir && config.base_dir[0] != '\0') {
        if (!clean_real_path(config.base_dir, base, sizeof(base))) {
            return make_error(ErrorCode::InvalidArgument, "fs: base directory path too long");
        }
    } else if (!fs_default_base_dir(base, sizeof(base))) {
        return make_error(ErrorCode::NotFound, "fs: cannot determine the base directory (pass -basedir)");
    }
    fs_os::FileStat st;
    if (!fs_os::stat(base, &st) || !st.is_dir) {
        return make_error(ErrorCode::NotFound, "fs: base directory '%s' not found", base);
    }

    {
        std::unique_lock<std::shared_mutex> lock(s.mounts_mutex);
        str_copy(s.base_dir, sizeof(s.base_dir), base);
        s.user_dir[0] = '\0';
    }
    s.dev_mode = config.dev_mode;

    Status mounted = fs_mount_game_dir(base);
    if (!mounted) {
        fs_unmount_all();
        return mounted;
    }
    if (config.user_dir && config.user_dir[0] != '\0') {
        Status user = fs_mount_user_dir(config.user_dir);
        if (!user) log_warn("fs: %s; continuing without a user directory", user.error().message);
    }
    s.initialized = true;
    s.last_poll = time_seconds();
    log_info("fs: base '%s', user '%s', %u pack(s), pure checksum %016llx", s.base_dir,
             s.user_dir[0] ? s.user_dir : "(none)", fs_pack_count(),
             static_cast<unsigned long long>(fs_pure_checksum()));
    return {};
}

void fs_shutdown() {
    FsState& s = state();
    fs_unmount_all();
    {
        std::unique_lock<std::shared_mutex> lock(s.mounts_mutex);
        s.base_dir[0] = '\0';
        s.user_dir[0] = '\0';
        s.next_serial = 1;
    }
    s.watches.reset();
    s.next_watch_id = 1;
    s.polling = false;
    s.initialized = false;
    s.dev_mode = false;
    if (s.reader_installed) {
        cmd_set_file_reader(nullptr, nullptr);
        s.reader_installed = false;
    }
}

bool fs_initialized() { return state().initialized; }
const char* fs_base_dir() { return state().base_dir; }
const char* fs_user_dir() { return state().user_dir; }
bool fs_dev_mode() { return state().dev_mode; }

Result<Blob> fs_read(std::string_view path, MemTag tag) { return read_impl(path, tag, false); }

Result<Blob> fs_read_text(std::string_view path, MemTag tag) { return read_impl(path, tag, true); }

bool fs_exists(std::string_view path) {
    char npath[kFsMaxPath];
    const usize len = normalize_virtual(path, npath, sizeof(npath));
    if (len == 0) return false;
    FsState& s = state();
    std::shared_lock<std::shared_mutex> lock(s.mounts_mutex);
    Location loc;
    return locate(s, npath, len, hash_bytes(npath, len), &loc);
}

Result<u64> fs_size(std::string_view path) {
    FsFileInfo info;
    Status st = fs_stat(path, &info);
    if (!st) return st.error();
    return info.size;
}

Status fs_stat(std::string_view path, FsFileInfo* out) {
    char npath[kFsMaxPath];
    const usize len = normalize_virtual(path, npath, sizeof(npath));
    if (len == 0) {
        return make_error(ErrorCode::InvalidArgument, "fs: invalid path '%.*s'",
                          static_cast<int>(path.size() > 120 ? 120 : path.size()), path.data());
    }
    FsState& s = state();
    std::shared_lock<std::shared_mutex> lock(s.mounts_mutex);
    Location loc;
    if (!locate(s, npath, len, hash_bytes(npath, len), &loc)) {
        return make_error(ErrorCode::NotFound, "fs: '%s' not found", npath);
    }
    if (!out) return {};
    *out = FsFileInfo{};
    out->mount_index = loc.search_index;
    if (loc.mount->kind == MountKind::Pack) {
        const gpk::TocEntry& e = loc.mount->pack->entry(static_cast<u32>(loc.entry));
        out->size = e.size;
        out->stored_size = e.stored_size;
        out->content_hash = e.content_hash;
        out->in_pack = true;
        out->compressed = (e.flags & gpk::kEntryLz4) != 0;
        str_copy(out->source, sizeof(out->source), loc.mount->root);
    } else {
        out->size = loc.st.size;
        out->stored_size = loc.st.size;
        out->mtime_ns = loc.st.mtime_ns;
        str_copy(out->source, sizeof(out->source), loc.real);
    }
    return {};
}

usize fs_list(std::string_view dir, std::string_view ext, FsListFn fn, void* user, u32 flags) {
    char vdir[kFsMaxPath];
    if (!normalize_dir(dir, vdir, sizeof(vdir))) return 0;
    ListCollector collector;
    ListQuery q{};
    q.dir = vdir;
    q.dir_len = std::strlen(vdir);
    q.recursive = (flags & FS_LIST_RECURSIVE) != 0;
    q.out = &collector;
    std::string_view e = trim(ext);
    if (!e.empty() && e[0] == '.') e.remove_prefix(1);
    if (e.size() >= sizeof(q.ext)) return 0;
    for (usize i = 0; i < e.size(); ++i) q.ext[i] = to_lower_ascii(e[i]);
    q.ext[e.size()] = '\0';
    q.ext_len = e.size();

    {
        FsState& s = state();
        std::shared_lock<std::shared_mutex> lock(s.mounts_mutex);
        for (u32 k = 0; k < s.search_count; ++k) {
            const Mount* m = s.mounts[s.search[k]];
            if (m->kind == MountKind::Pack) {
                list_pack(*m->pack, q);
                continue;
            }
            char cur[kFsMaxRealPath];
            if (str_copy(cur, sizeof(cur), m->root) >= sizeof(cur) - 1) continue;
            list_loose_variants(q, cur, std::strlen(cur), sizeof(cur), vdir, 0);
        }
    }

    const char* storage = collector.storage.data();
    std::sort(collector.offsets.begin(), collector.offsets.end(),
              [storage](u32 a, u32 b) { return std::strcmp(storage + a, storage + b) < 0; });
    if (fn) {
        for (u32 off : collector.offsets) fn(storage + off, user);
    }
    return collector.offsets.size();
}

bool fs_user_path(std::string_view rel_path, char* out, usize cap, bool create_dirs) {
    if (!out || cap == 0) return false;
    out[0] = '\0';
    char npath[kFsMaxPath];
    if (normalize_virtual(rel_path, npath, sizeof(npath)) == 0) return false;
    char user_dir[kFsMaxRealPath];
    {
        FsState& s = state();
        std::shared_lock<std::shared_mutex> lock(s.mounts_mutex);
        str_copy(user_dir, sizeof(user_dir), s.user_dir);
    }
    if (user_dir[0] == '\0') return false;
    char real[kFsMaxRealPath];
    if (!join_path(real, sizeof(real), user_dir, npath)) return false;
    if (create_dirs) {
        char parent[kFsMaxRealPath];
        str_copy(parent, sizeof(parent), real);
        char* slash = std::strrchr(parent, '/');
        if (slash) {
            *slash = '\0';
            if (!make_dirs(parent)) return false;
        }
    }
    if (std::strlen(real) >= cap) return false;
    str_copy(out, cap, real);
    return true;
}

Status fs_write_user(std::string_view rel_path, const void* data, usize size) {
    if (!data && size > 0) return make_error(ErrorCode::InvalidArgument, "fs: null data");
    char real[kFsMaxRealPath];
    if (!fs_user_path(rel_path, real, sizeof(real), true)) {
        if (fs_user_dir()[0] == '\0') return make_error(ErrorCode::NotFound, "fs: no user directory to write to");
        return make_error(ErrorCode::InvalidArgument, "fs: cannot write '%.*s' (invalid path or parent directory)",
                          static_cast<int>(rel_path.size() > 120 ? 120 : rel_path.size()), rel_path.data());
    }
    FsState& s = state();
    char temp[kFsMaxRealPath];
    const u32 counter = s.temp_counter.fetch_add(1, std::memory_order_relaxed);
    // Temporary sibling "<dir>/.<name>.tmp<pid>_<n>": same filesystem (atomic
    // rename) and hidden from fs_list while it exists.
    const char* slash = std::strrchr(real, '/');
    const int dir_len = slash ? static_cast<int>(slash - real + 1) : 0;
    if (str_format(temp, sizeof(temp), "%.*s.%s.tmp%u_%u", dir_len, real, real + dir_len, fs_os::process_id(),
                   counter) >= sizeof(temp) - 1) {
        return make_error(ErrorCode::InvalidArgument, "fs: path too long: '%s'", real);
    }
    fs_os::File file;
    if (!fs_os::open_write(temp, &file)) return make_error(ErrorCode::Io, "fs: cannot create '%s'", temp);
    bool ok = size == 0 || fs_os::write_all(file, data, size);
    ok = ok && fs_os::sync(file);
    fs_os::close(&file);
    if (!ok) {
        fs_os::remove_file(temp);
        return make_error(ErrorCode::Io, "fs: write error in '%s'", temp);
    }
    if (!fs_os::rename_replace(temp, real)) {
        fs_os::remove_file(temp);
        return make_error(ErrorCode::Io, "fs: cannot replace '%s'", real);
    }
    return {};
}

u32 fs_pack_count() {
    FsState& s = state();
    std::shared_lock<std::shared_mutex> lock(s.mounts_mutex);
    u32 n = 0;
    for (u32 i = 0; i < s.mount_count; ++i) n += s.mounts[i]->kind == MountKind::Pack ? 1u : 0u;
    return n;
}

bool fs_pack_info(u32 index, FsPackInfo* out) {
    FsState& s = state();
    std::shared_lock<std::shared_mutex> lock(s.mounts_mutex);
    u32 n = 0;
    for (u32 i = 0; i < s.mount_count; ++i) {
        const Mount* m = s.mounts[i];
        if (m->kind != MountKind::Pack) continue;
        if (n++ != index) continue;
        if (out) {
            *out = FsPackInfo{};
            str_copy(out->path, sizeof(out->path), m->root);
            out->manifest_checksum = m->pack->manifest_checksum();
            out->file_count = m->pack->file_count();
            out->mapped = m->pack->is_mapped();
        }
        return true;
    }
    return false;
}

u64 fs_pure_checksum() {
    FsState& s = state();
    std::shared_lock<std::shared_mutex> lock(s.mounts_mutex);
    Hasher64 h;
    u32 packs = 0;
    for (u32 i = 0; i < s.mount_count; ++i) {
        const Mount* m = s.mounts[i];
        if (m->kind != MountKind::Pack) continue;
        const u64 manifest = m->pack->manifest_checksum();  // little-endian host (gpk_reader.cpp)
        h.update(&manifest, sizeof(manifest));
        ++packs;
    }
    return packs > 0 ? h.digest() : 0;
}

void fs_install_cmd_file_reader() {
    cmd_set_file_reader(&exec_file_reader, nullptr);
    state().reader_installed = true;
}

FsWatchId fs_watch(std::string_view path, FsWatchFn fn, void* user) {
    if (!fn) return 0;
    Watch w;
    if (normalize_virtual(path, w.path, sizeof(w.path)) == 0) return 0;
    FsState& s = state();
    w.id = s.next_watch_id++;
    if (s.next_watch_id == 0) s.next_watch_id = 1;
    w.fn = fn;
    w.user = user;
    w.sig = compute_signature(w.path);
    s.watches.push_back(w);
    return w.id;
}

void fs_unwatch(FsWatchId id) {
    if (id == 0) return;
    FsState& s = state();
    for (Watch& w : s.watches) {
        if (w.id != id) continue;
        w.id = 0;
        w.pending = false;
    }
    if (!s.polling) compact_watches(s);
}

u32 fs_watch_count() {
    u32 n = 0;
    for (const Watch& w : state().watches) n += w.id != 0 ? 1u : 0u;
    return n;
}

void fs_poll_watches(bool force) {
    FsState& s = state();
    if (!s.dev_mode || !fs_hotreload.b() || s.polling || s.watches.empty()) return;
    const f64 now = time_seconds();
    if (!force && now - s.last_poll < kPollIntervalSeconds) return;
    s.last_poll = now;

    for (Watch& w : s.watches) {
        if (w.id == 0) continue;
        const Signature sig = compute_signature(w.path);
        if (!(sig == w.sig)) {
            w.sig = sig;
            w.pending = true;
        }
    }
    // Callbacks may add (the array may grow) or remove watches: index access
    // and a local copy of the path.
    s.polling = true;
    const usize count = s.watches.size();
    for (usize i = 0; i < count && i < s.watches.size(); ++i) {
        if (s.watches[i].id == 0 || !s.watches[i].pending) continue;
        s.watches[i].pending = false;
        char path[kFsMaxPath];
        str_copy(path, sizeof(path), s.watches[i].path);
        const FsWatchFn fn = s.watches[i].fn;
        void* user = s.watches[i].user;
        log_debug("fs: hot reload '%s'", path);
        fn(path, user);
    }
    s.polling = false;
    compact_watches(s);
}

}  // namespace grim
