// engine/core micro-benchmarks: bitstream, GDF parsing, string ids and
// hashing, pool / handle map / hash map, ring buffer. Inputs are seeded
// (grim::Rng) or committed files (content/defs/*.gdf).
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "bench.h"
#include "engine/core/bitstream.h"
#include "engine/core/gdf.h"
#include "engine/core/handle_map.h"
#include "engine/core/hash.h"
#include "engine/core/hash_map.h"
#include "engine/core/pool.h"
#include "engine/core/ring_buffer.h"
#include "engine/core/rng.h"
#include "engine/core/string_id.h"

using namespace grim;

namespace {

// ---------------------------------------------------------------------------
// Bitstream: a snapshot-sized payload
// ---------------------------------------------------------------------------
// Models one server -> client snapshot of a 5v5 round (docs/design/netcode.md
// 3; game/shared/net_fields.h encodings): a header, the local player's state
// delta and 32 relevant entity deltas (entity number var_u32 delta, last
// changed field index, per-field changed/nonzero bits, 18-bit fixed
// positions, 16-bit fixed velocities, 16-bit angles, small integers). About
// 900 bytes, i.e. inside one 1200-byte packet.
struct SnapEntity {
    u32 number;
    f32 origin[3];
    f32 velocity[3];
    f32 yaw, pitch;
    u32 model, frame, flags, effects;
    bool moving;
};

constexpr u32 kSnapEntities = 32;
constexpr usize kSnapCapacity = 2048;

struct SnapshotInput {
    SnapEntity ents[kSnapEntities];
    u32 tick = 0;
};

SnapshotInput make_snapshot_input() {
    SnapshotInput in;
    Rng rng(0x5EED0001u);
    u32 number = 0;
    for (SnapEntity& e : in.ents) {
        number += 1u + rng.next_below(6);
        e.number = number;
        for (f32& v : e.origin) v = rng.range_f32(-4000.0f, 4000.0f);
        e.moving = rng.next_below(4) != 0;
        for (f32& v : e.velocity) v = e.moving ? rng.range_f32(-320.0f, 320.0f) : 0.0f;
        e.yaw = rng.range_f32(0.0f, 360.0f);
        e.pitch = rng.range_f32(-89.0f, 89.0f);
        e.model = rng.next_below(512);
        e.frame = rng.next_below(200);
        e.flags = rng.next_u32() & 0xFFFFu;
        e.effects = rng.next_below(3) == 0 ? rng.next_below(64) : 0;
    }
    in.tick = 123456;
    return in;
}

inline void write_fixed(BitWriter& w, f32 v, f32 scale, u32 bits) {
    const f32 lim = static_cast<f32>(1u << (bits - 1)) - 1.0f;
    f32 q = v * scale;
    q = q > lim ? lim : (q < -lim ? -lim : q);
    w.write_signed(static_cast<i32>(q), bits);
}

usize write_snapshot(const SnapshotInput& in, u8* buf, usize cap) {
    BitWriter w(buf, cap);
    w.write_var_u32(in.tick);
    w.write_var_u32(in.tick - 3);  // acknowledged command
    w.write_bits(0x5, 4);          // flags
    // Player state delta: 12 fields (origin, velocity, view angles, health, ...).
    w.write_bits(12, 6);
    for (u32 i = 0; i < 12; ++i) {
        w.write_bool(true);
        w.write_bool(true);
        write_fixed(w, static_cast<f32>(i) * 37.5f + 3.0f, 8.0f, 18);
    }
    u32 prev = 0;
    w.write_var_u32(kSnapEntities);
    for (const SnapEntity& e : in.ents) {
        w.write_var_u32(e.number - prev);
        prev = e.number;
        w.write_bits(11, 5);  // last changed field + 1
        for (const f32 o : e.origin) {
            w.write_bool(true);
            w.write_bool(o != 0.0f);
            write_fixed(w, o, 8.0f, 18);
        }
        for (const f32 v : e.velocity) {
            w.write_bool(e.moving);
            if (e.moving) {
                w.write_bool(v != 0.0f);
                write_fixed(w, v, 8.0f, 16);
            }
        }
        w.write_bool(true);
        w.write_angle16(e.yaw);
        w.write_bool(true);
        w.write_angle16(e.pitch);
        w.write_bool(true);
        w.write_bits(e.model, 10);
        w.write_bool(true);
        w.write_bits(e.frame, 8);
        w.write_bool(e.effects != 0);
        if (e.effects != 0) w.write_var_u32(e.effects);
        w.write_bits(e.flags, 16);
    }
    w.align_to_byte();
    return w.overflowed() ? 0 : w.bytes_written();
}

// Reads the payload back; returns a checksum (0 on a decode error).
u64 read_snapshot(const u8* buf, usize size) {
    BitReader r(buf, size);
    u64 sum = r.read_var_u32();
    sum += r.read_var_u32();
    sum += r.read_bits(4);
    const u32 ps_fields = r.read_bits(6);
    for (u32 i = 0; i < ps_fields; ++i) {
        if (r.read_bool() && r.read_bool()) sum += static_cast<u64>(static_cast<u32>(r.read_signed(18)));
    }
    const u32 count = r.read_var_u32();
    u32 number = 0;
    for (u32 n = 0; n < count && !r.has_error(); ++n) {
        number += r.read_var_u32();
        sum = sum * 31 + number;
        const u32 lc = r.read_bits(5);
        (void)lc;
        for (int k = 0; k < 3; ++k) {
            if (r.read_bool() && r.read_bool()) sum += static_cast<u32>(r.read_signed(18));
        }
        for (int k = 0; k < 3; ++k) {
            if (r.read_bool() && r.read_bool()) sum += static_cast<u32>(r.read_signed(16));
        }
        if (r.read_bool()) sum += static_cast<u64>(r.read_angle16() * 100.0f);
        if (r.read_bool()) sum += static_cast<u64>(r.read_angle16() * 100.0f);
        if (r.read_bool()) sum += r.read_bits(10);
        if (r.read_bool()) sum += r.read_bits(8);
        if (r.read_bool()) sum += r.read_var_u32();
        sum += r.read_bits(16);
    }
    return r.has_error() ? 0 : sum;
}

const SnapshotInput& snapshot_input() {
    static const SnapshotInput in = make_snapshot_input();
    return in;
}

// ---------------------------------------------------------------------------
// GDF
// ---------------------------------------------------------------------------
std::string read_file(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return {};
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

struct GdfFile {
    std::string name;
    std::string text;
};

// Every committed definition file (the game loads all of them at startup and
// on map change).
const std::vector<GdfFile>& gdf_files() {
    static const std::vector<GdfFile> files = [] {
        std::vector<GdfFile> out;
        const char* names[] = {"archetypes", "economy", "fx", "items", "lightstyles", "materials", "modes", "surfaces"};
        for (const char* n : names) {
            GdfFile f;
            f.name = n;
            f.text = read_file(std::string(GRIM_SOURCE_DIR) + "/content/defs/" + n + ".gdf");
            out.push_back(std::move(f));
        }
        return out;
    }();
    return files;
}

void bench_gdf(grim_bench::State& state, const char* only) {
    const std::vector<GdfFile>& files = gdf_files();
    double bytes = 0.0;
    for (const GdfFile& f : files) {
        if (only && f.name != only) continue;
        if (f.text.empty()) {
            state.error("content/defs/" + f.name + ".gdf is missing or empty");
            return;
        }
        bytes += static_cast<double>(f.text.size());
    }
    GdfDocument doc(MemTag::Game);
    u64 nodes = 0;
    for (auto _ : state) {
        for (const GdfFile& f : files) {
            if (only && f.name != only) continue;
            if (!gdf_parse(f.text, f.name.c_str(), doc).ok()) {
                state.error("gdf_parse failed on " + f.name);
                return;
            }
            nodes += doc.node_count();
            grim_bench::do_not_optimize(nodes);
        }
    }
    state.set_bytes_per_op(bytes);
}

// ---------------------------------------------------------------------------
// Identifiers
// ---------------------------------------------------------------------------
// Typical identifiers hashed at runtime: spell, item, fx, sound and material
// names, 6..32 characters.
const std::vector<std::string>& identifiers() {
    static const std::vector<std::string> ids = [] {
        std::vector<std::string> out;
        Rng rng(0x1D5EEDu);
        const char* stems[] = {"fireball",
                               "chain_lightning",
                               "frost_impact",
                               "stormcaller_staff",
                               "gale_blast",
                               "weapons/staff/cast",
                               "textures/castle/stone_wall_03",
                               "fx/explosion_fire",
                               "player/footstep_stone",
                               "ember_ward"};
        for (u32 i = 0; i < 256; ++i) {
            std::string s = stems[rng.next_below(10)];
            s += "_";
            s += std::to_string(rng.next_below(1000));
            out.push_back(s);
        }
        return out;
    }();
    return ids;
}

}  // namespace

GRIM_BENCHMARK(bm_bitstream_write, "core/bitstream_write_snapshot",
               "encode one 32-entity snapshot (~900 bytes) with BitWriter: per-client per-tick server cost") {
    const SnapshotInput& in = snapshot_input();
    u8 buf[kSnapCapacity];
    usize bytes = 0;
    for (auto _ : state) {
        bytes = write_snapshot(in, buf, sizeof(buf));
        grim_bench::do_not_optimize(bytes);
        grim_bench::clobber_memory();
    }
    if (bytes == 0) state.error("snapshot payload overflowed its buffer");
    state.set_bytes_per_op(static_cast<double>(bytes));
}

GRIM_BENCHMARK(bm_bitstream_read, "core/bitstream_read_snapshot",
               "decode one 32-entity snapshot (~900 bytes) with BitReader: client per-snapshot cost") {
    u8 buf[kSnapCapacity];
    const usize bytes = write_snapshot(snapshot_input(), buf, sizeof(buf));
    if (bytes == 0) {
        state.error("snapshot payload overflowed its buffer");
        return;
    }
    u64 sum = 0;
    for (auto _ : state) {
        grim_bench::do_not_optimize(buf);
        sum = read_snapshot(buf, bytes);
        grim_bench::do_not_optimize(sum);
    }
    if (sum == 0) state.error("snapshot payload did not decode");
    state.set_bytes_per_op(static_cast<double>(bytes));
}

GRIM_BENCHMARK(bm_gdf_all, "core/gdf_parse_all_defs",
               "parse every content/defs/*.gdf (game start and map change definition load)") {
    bench_gdf(state, nullptr);
}

GRIM_BENCHMARK(bm_gdf_fx, "core/gdf_parse_fx", "parse content/defs/fx.gdf, the largest definition file") {
    bench_gdf(state, "fx");
}

GRIM_BENCHMARK(bm_string_id_hash, "core/string_id_hash",
               "make_string_id (FNV-1a 64) of a 6..32-character identifier: pure hash, no registry") {
    const std::vector<std::string>& ids = identifiers();
    usize i = 0;
    u64 acc = 0;
    for (auto _ : state) {
        acc += make_string_id(ids[i]).value;
        i = (i + 1) & 255u;
        grim_bench::do_not_optimize(acc);
    }
}

GRIM_BENCHMARK(bm_string_id_runtime, "core/string_id_runtime",
               "string_id(): hash + dev-build name registry lookup (mutex), e.g. a GDF key at load time") {
    const std::vector<std::string>& ids = identifiers();
    for (const std::string& s : ids) string_id_register(s);
    usize i = 0;
    u64 acc = 0;
    for (auto _ : state) {
        acc += string_id(ids[i]).value;
        i = (i + 1) & 255u;
        grim_bench::do_not_optimize(acc);
    }
}

GRIM_BENCHMARK(bm_hash_string, "core/hash_string_xxh64",
               "hash_string (xxHash64) of a 6..32-character name: pack/VFS lookups, sound and texture caches") {
    const std::vector<std::string>& ids = identifiers();
    usize i = 0;
    u64 acc = 0;
    for (auto _ : state) {
        acc += hash_string(ids[i]);
        i = (i + 1) & 255u;
        grim_bench::do_not_optimize(acc);
    }
}

GRIM_BENCHMARK(bm_hash_map_find, "core/hash_map_find_string_id",
               "HashMap<StringId, u32> lookup in a 1024-entry table, 50% hits: definition lookups by id") {
    HashMap<StringId, u32> map(MemTag::Core);
    Rng rng(0xAB5Eu);
    StringId keys[2048];
    for (u32 i = 0; i < 2048; ++i) keys[i] = StringId{rng.next_u64() | 1u};
    for (u32 i = 0; i < 1024; ++i) map.insert(keys[i * 2], i);
    u32 i = 0;
    u64 acc = 0;
    for (auto _ : state) {
        acc += map.find_or(keys[i], 0u);
        i = (i + 1) & 2047u;
        grim_bench::do_not_optimize(acc);
    }
}

namespace {
struct PoolObject {
    f32 data[12];
    u32 id;
};
}  // namespace

GRIM_BENCHMARK(bm_pool, "core/pool_alloc_free",
               "Pool<48-byte object> alloc + free in shuffled order, 256 live of 4096: decal/projectile churn") {
    Pool<PoolObject> pool;
    if (!pool.init(4096, MemTag::Core)) {
        state.error("pool init failed");
        return;
    }
    PoolObject* live[256] = {};
    for (u32 k = 0; k < 256; ++k) live[k] = pool.alloc();
    Rng rng(77);
    u32 order[256];
    for (u32& o : order) o = rng.next_below(256);
    u32 i = 0;
    for (auto _ : state) {
        const u32 slot = order[i];
        pool.free(live[slot]);
        live[slot] = pool.alloc();
        grim_bench::do_not_optimize(live[slot]);
        i = (i + 1) & 255u;
    }
    pool.shutdown();
}

GRIM_BENCHMARK(bm_handle_map, "core/handle_map_add_get_remove",
               "HandleMap add + 4 get + remove, 512 live of 2048: entity handle churn with lookups") {
    HandleMap<PoolObject> map;
    if (!map.init(2048, MemTag::Core)) {
        state.error("handle map init failed");
        return;
    }
    Handle live[512];
    for (Handle& h : live) h = map.add(PoolObject{});
    Rng rng(91);
    u32 order[512];
    for (u32& o : order) o = rng.next_below(512);
    u32 i = 0;
    u64 acc = 0;
    for (auto _ : state) {
        const u32 slot = order[i];
        for (u32 k = 0; k < 4; ++k) {
            const PoolObject* o = map.get(live[(slot + k * 97u) & 511u]);
            acc += o ? o->id : 1u;
        }
        map.remove(live[slot]);
        live[slot] = map.add(PoolObject{});
        i = (i + 1) & 511u;
        grim_bench::do_not_optimize(acc);
    }
    map.shutdown();
}

namespace {
struct CmdLike {
    u32 number;
    u32 tick;
    u16 pitch, yaw;
    i8 fwd, side, up;
    u8 frac;
    u16 buttons;
    u8 item, interp;
};
}  // namespace

GRIM_BENCHMARK(bm_ring_buffer, "core/ring_buffer_push_pop",
               "RingBuffer<20-byte command, 64> push_back_overwrite + indexed read + pop: command history") {
    RingBuffer<CmdLike, 64> ring;
    for (u32 k = 0; k < 48; ++k) ring.push_back(CmdLike{k, k, 0, 0, 0, 0, 0, 0, 0, 0, 0});
    u32 n = 48;
    u64 acc = 0;
    for (auto _ : state) {
        ring.push_back_overwrite(CmdLike{n, n, 1, 2, 3, 4, 5, 6, 7, 8, 9});
        acc += ring[ring.size() / 2].number;
        CmdLike out{};
        if (ring.size() > 48) ring.pop_front(&out);
        acc += out.tick;
        ++n;
        grim_bench::do_not_optimize(acc);
    }
}
