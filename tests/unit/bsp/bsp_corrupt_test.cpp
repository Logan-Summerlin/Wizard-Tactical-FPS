// engine/bsp: corrupt and hostile .gbsp input must fail cleanly, never crash.
// Run these under ASan/UBSan (linux-asan preset) to catch out-of-bounds reads.
#include <doctest.h>

#include <cstring>
#include <functional>

#include "engine/bsp/bsp_map.h"
#include "engine/core/rng.h"
#include "test_map_builder.h"

using namespace grim;

namespace {

Array<u8> valid_file() {
    Array<u8> file(MemTag::Tools);
    bsp_test::write_test_map(bsp_test::make_test_map_data(), file);
    return file;
}

// Exercises every query on a loaded map (must not crash whatever the data).
void exercise(const BspMap& map, Rng& rng) {
    for (int i = 0; i < 32; ++i) {
        const Vec3 p(rng.range_f32(-300, 300), rng.range_f32(-300, 300), rng.range_f32(-300, 300));
        const i32 leaf = map.leaf_for_point(p);
        if (leaf >= 0) CHECK(static_cast<usize>(leaf) < map.leafs().size());
        const i32 cluster = map.cluster_for_point(p);
        const u8* row = map.pvs_row(cluster);
        CHECK(row != nullptr);
        (void)map.cluster_visible(cluster, rng.range_i32(-1, 5));
        const Bounds b(p - Vec3(40), p + Vec3(40));
        (void)map.bounds_visible_from(cluster, b);
        i32 leafs[16];
        (void)map.leafs_in_bounds(b, Span<i32>(leafs, 16));
        (void)map.sample_light_grid(p);
        (void)map.visible_cluster_count(cluster);
    }
    for (u32 f = 0; f < map.faces().size(); ++f) {
        for (u32 l = 0; l < 4; ++l) (void)map.face_lightmap_layer(f, l);
    }
}

// Applies `mutate` to a copy of the valid file; returns the load status.
bool load_mutated(const std::function<void(Array<u8>&)>& mutate) {
    Array<u8> file = valid_file();
    mutate(file);
    BspMap map;
    const Status st = map.load(file.span());
    if (st.ok()) {
        Rng rng(7);
        exercise(map, rng);
    }
    return st.ok();
}

gbsp::Header header_of(const Array<u8>& f) {
    gbsp::Header h;
    std::memcpy(&h, f.data(), sizeof(h));
    return h;
}

template <typename T>
T* lump_ptr(Array<u8>& f, gbsp::LumpId id) {
    const gbsp::Header h = header_of(f);
    return reinterpret_cast<T*>(f.data() + h.lumps[id].offset);
}

void set_lump_size(Array<u8>& f, gbsp::LumpId id, u32 size) {
    gbsp::Header h = header_of(f);
    h.lumps[id].size = size;
    std::memcpy(f.data(), &h, sizeof(h));
}

}  // namespace

TEST_CASE("bsp corrupt: the unmodified file loads") {
    CHECK(load_mutated([](Array<u8>&) {}));
}

TEST_CASE("bsp corrupt: header") {
    CHECK_FALSE(load_mutated([](Array<u8>& f) { f[0] ^= 0xFF; }));  // magic
    CHECK_FALSE(load_mutated([](Array<u8>& f) { f[4] = 1; }));      // version 1 (no NavMesh lump)
    CHECK_FALSE(load_mutated([](Array<u8>& f) { f[4] = 3; }));      // a newer version
    CHECK_FALSE(load_mutated([](Array<u8>& f) { f[12] = 3; }));     // lump count
    CHECK_FALSE(load_mutated([](Array<u8>& f) { f.resize(sizeof(gbsp::Header) - 1); }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) {
        gbsp::Header h = header_of(f);
        h.lumps[gbsp::kLumpFaces].offset += 4;  // misaligned
        std::memcpy(f.data(), &h, sizeof(h));
    }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) {
        gbsp::Header h = header_of(f);
        h.lumps[gbsp::kLumpLightmaps].size = 0xFFFFFFF0u;  // past the end (and overflow bait)
        std::memcpy(f.data(), &h, sizeof(h));
    }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) {
        gbsp::Header h = header_of(f);
        h.lumps[gbsp::kLumpPlanes].offset = 0;  // overlaps the header
        std::memcpy(f.data(), &h, sizeof(h));
    }));
    // Unterminated source name is tolerated (copied up to 63 chars).
    CHECK(load_mutated([](Array<u8>& f) {
        gbsp::Header h = header_of(f);
        std::memset(h.source_name, 'a', sizeof(h.source_name));
        std::memcpy(f.data(), &h, sizeof(h));
    }));
}

TEST_CASE("bsp corrupt: truncated lumps and sizes") {
    // Truncating the file anywhere must fail (the last lump ends at the end).
    const Array<u8> base = valid_file();
    for (usize cut = 0; cut < base.size(); cut += 37) {
        Array<u8> f(MemTag::Tools);
        f.copy_from(base.span().subspan(0, cut));
        BspMap map;
        CHECK_FALSE(map.load(f.span()).ok());
    }
    // Lump sizes that are not a multiple of the element size.
    for (u32 id : {gbsp::kLumpPlanes, gbsp::kLumpFaces, gbsp::kLumpNodes, gbsp::kLumpLeafs, gbsp::kLumpModels,
                   gbsp::kLumpBrushes, gbsp::kLumpVertices}) {
        CHECK_FALSE(load_mutated([id](Array<u8>& f) {
            const gbsp::Header h = header_of(f);
            set_lump_size(f, static_cast<gbsp::LumpId>(id), h.lumps[id].size - 1);
        }));
    }
    // Shrinking the lightmap lump leaves face data out of range.
    CHECK_FALSE(load_mutated([](Array<u8>& f) { set_lump_size(f, gbsp::kLumpLightmaps, 16); }));
    // Truncated visibility: row table cut short.
    CHECK_FALSE(load_mutated([](Array<u8>& f) { set_lump_size(f, gbsp::kLumpVisibility, 12); }));
    // Light grid size not matching dims.
    CHECK_FALSE(load_mutated([](Array<u8>& f) {
        const gbsp::Header h = header_of(f);
        set_lump_size(f, gbsp::kLumpLightGrid, h.lumps[gbsp::kLumpLightGrid].size - 8);
    }));
    // Entity text without its terminator.
    CHECK_FALSE(load_mutated([](Array<u8>& f) {
        const gbsp::Header h = header_of(f);
        f[h.lumps[gbsp::kLumpEntities].offset + h.lumps[gbsp::kLumpEntities].size - 1] = 'x';
    }));
}

TEST_CASE("bsp corrupt: bad indices") {
    using F = gbsp::Face;
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<u32>(f, gbsp::kLumpIndices)[3] = 9999; }));
    CHECK_FALSE(
        load_mutated([](Array<u8>& f) { lump_ptr<u32>(f, gbsp::kLumpIndices)[0] = 5; }));  // other face's vertex
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<F>(f, gbsp::kLumpFaces)[1].num_indices = 4; }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<F>(f, gbsp::kLumpFaces)[1].first_index = 0xFFFFFFFE; }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<F>(f, gbsp::kLumpFaces)[0].num_vertices = 0xFFFFFFFF; }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<F>(f, gbsp::kLumpFaces)[0].plane = 50; }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<F>(f, gbsp::kLumpFaces)[0].material = 1; }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<F>(f, gbsp::kLumpFaces)[0].lm_page = 2; }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<F>(f, gbsp::kLumpFaces)[0].lm_page = -2; }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<F>(f, gbsp::kLumpFaces)[0].lm_x = 60; }));
    CHECK_FALSE(
        load_mutated([](Array<u8>& f) { lump_ptr<F>(f, gbsp::kLumpFaces)[1].styles[2] = 3; }));  // fine: 3 layers?
    CHECK_FALSE(load_mutated([](Array<u8>& f) {
        F& face = lump_ptr<F>(f, gbsp::kLumpFaces)[0];
        face.styles[0] = gbsp::kStyleUnused;  // lit face without layers
    }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) {
        F& face = lump_ptr<F>(f, gbsp::kLumpFaces)[0];
        face.styles[1] = gbsp::kStyleUnused;
        face.styles[2] = 4;  // not a prefix
    }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<u32>(f, gbsp::kLumpLeafFaces)[1] = 2; }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<gbsp::Leaf>(f, gbsp::kLumpLeafs)[2].num_leaf_faces = 5; }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<gbsp::Leaf>(f, gbsp::kLumpLeafs)[1].cluster = 3; }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<gbsp::Leaf>(f, gbsp::kLumpLeafs)[1].cluster = -7; }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<gbsp::Node>(f, gbsp::kLumpNodes)[0].children[0] = 2; }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<gbsp::Node>(f, gbsp::kLumpNodes)[0].children[1] = -5; }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<gbsp::Node>(f, gbsp::kLumpNodes)[1].plane = 99; }));
    // Cycle: node 1's child points back to node 0.
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<gbsp::Node>(f, gbsp::kLumpNodes)[1].children[0] = 0; }));
    // Self loop.
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<gbsp::Node>(f, gbsp::kLumpNodes)[1].children[1] = 1; }));
    // Shared subtree: both children of node 0 point to node 1.
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<gbsp::Node>(f, gbsp::kLumpNodes)[0].children[1] = 1; }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<gbsp::Model>(f, gbsp::kLumpModels)[0].head_node = 2; }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<gbsp::Model>(f, gbsp::kLumpModels)[0].head_node = -1; }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<gbsp::Model>(f, gbsp::kLumpModels)[1].head_node = 0; }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<gbsp::Model>(f, gbsp::kLumpModels)[1].first_brush = 2; }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<gbsp::Model>(f, gbsp::kLumpModels)[0].num_faces = 3; }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<gbsp::Brush>(f, gbsp::kLumpBrushes)[1].num_sides = 7; }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<gbsp::Brush>(f, gbsp::kLumpBrushes)[0].num_sides = 2; }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<gbsp::Brush>(f, gbsp::kLumpBrushes)[0].mins[0] = 1e9f; }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<gbsp::BrushSide>(f, gbsp::kLumpBrushSides)[3].plane = 8; }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<gbsp::Plane>(f, gbsp::kLumpPlanes)[0].normal[2] = 0.5f; }));
    CHECK_FALSE(
        load_mutated([](Array<u8>& f) { lump_ptr<gbsp::Plane>(f, gbsp::kLumpPlanes)[0].dist = std::nanf(""); }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<gbsp::Plane>(f, gbsp::kLumpPlanes)[0].type = 9; }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<gbsp::Vertex>(f, gbsp::kLumpVertices)[2].uv[1] = INFINITY; }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<gbsp::Material>(f, gbsp::kLumpMaterials)[0].width = 0; }));
    CHECK_FALSE(load_mutated(
        [](Array<u8>& f) { std::memset(lump_ptr<gbsp::Material>(f, gbsp::kLumpMaterials)[0].name, 'x', 64); }));
    CHECK_FALSE(
        load_mutated([](Array<u8>& f) { lump_ptr<gbsp::LightmapPage>(f, gbsp::kLumpLightmapPages)[0].width = 0; }));
}

TEST_CASE("bsp corrupt: visibility and light grid") {
    // Row offset pointing into the table or past the lump.
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<u32>(f, gbsp::kLumpVisibility)[2] = 4; }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<u32>(f, gbsp::kLumpVisibility)[2] = 4000; }));
    // row_bytes inconsistent with num_clusters.
    CHECK_FALSE(load_mutated([](Array<u8>& f) { lump_ptr<u32>(f, gbsp::kLumpVisibility)[1] = 2; }));
    // num_clusters smaller than the leaf clusters.
    CHECK_FALSE(load_mutated([](Array<u8>& f) {
        u32* v = lump_ptr<u32>(f, gbsp::kLumpVisibility);
        v[0] = 2;
    }));
    // Huge num_clusters.
    CHECK_FALSE(load_mutated([](Array<u8>& f) {
        u32* v = lump_ptr<u32>(f, gbsp::kLumpVisibility);
        v[0] = 0x7FFFFFF8u;
        v[1] = 0x0FFFFFFFu;
    }));
    // RLE run past the end of a row: the last row is "0x04"; replace it by a zero run of 9.
    CHECK_FALSE(load_mutated([](Array<u8>& f) {
        const gbsp::Header h = header_of(f);
        u8* vis = f.data() + h.lumps[gbsp::kLumpVisibility].offset;
        const u32 row2 = reinterpret_cast<u32*>(vis)[4];
        vis[row2] = 0;
        set_lump_size(f, gbsp::kLumpVisibility, row2 + 1);  // zero byte with no count
    }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) {
        gbsp::LightGridHeader* g = lump_ptr<gbsp::LightGridHeader>(f, gbsp::kLumpLightGrid);
        g->dims[0] = 0;
    }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) {
        gbsp::LightGridHeader* g = lump_ptr<gbsp::LightGridHeader>(f, gbsp::kLumpLightGrid);
        g->dims[0] = 0x10000;
        g->dims[1] = 0x10000;
    }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) {
        gbsp::LightGridHeader* g = lump_ptr<gbsp::LightGridHeader>(f, gbsp::kLumpLightGrid);
        g->cell_size[1] = 0.0f;
    }));
    CHECK_FALSE(load_mutated([](Array<u8>& f) {
        gbsp::LightGridHeader* g = lump_ptr<gbsp::LightGridHeader>(f, gbsp::kLumpLightGrid);
        g->origin[2] = std::nanf("");
    }));
}

TEST_CASE("bsp corrupt: random byte flips never crash") {
    const Array<u8> base = valid_file();
    Rng rng(12345);
    u32 loaded = 0, rejected = 0;
    for (int iter = 0; iter < 4000; ++iter) {
        Array<u8> f(MemTag::Tools);
        f.copy_from(base.span());
        const int flips = 1 + static_cast<int>(rng.range_i32(0, 7));
        for (int k = 0; k < flips; ++k) {
            const usize at = static_cast<usize>(rng.range_i32(0, static_cast<i32>(f.size()) - 1));
            switch (rng.range_i32(0, 3)) {
                case 0: f[at] ^= static_cast<u8>(1u << rng.range_i32(0, 7)); break;
                case 1: f[at] = static_cast<u8>(rng.next_u32()); break;
                case 2: f[at] = 0xFF; break;
                default: f[at] = 0; break;
            }
        }
        BspMap map;
        if (map.load(f.span()).ok()) {
            ++loaded;
            exercise(map, rng);
        } else {
            ++rejected;
        }
    }
    CHECK(loaded + rejected == 4000);
    CHECK(rejected > 0);
    MESSAGE("random flips: " << loaded << " loaded, " << rejected << " rejected");
}

TEST_CASE("bsp corrupt: random garbage and random headers") {
    Rng rng(99);
    for (int iter = 0; iter < 500; ++iter) {
        Array<u8> f(MemTag::Tools);
        f.resize(static_cast<usize>(rng.range_i32(0, 2048)));
        for (auto& b : f) b = static_cast<u8>(rng.next_u32());
        if (f.size() >= sizeof(gbsp::Header) && (iter & 1)) {
            gbsp::Header h{};
            h.magic = gbsp::kMagic;
            h.version = gbsp::kVersion;
            h.lump_count = gbsp::kLumpCount;
            for (auto& l : h.lumps) {
                l.offset = static_cast<u32>(rng.range_i32(0, static_cast<i32>(f.size()))) & ~15u;
                l.size = static_cast<u32>(rng.range_i32(0, 512));
            }
            std::memcpy(f.data(), &h, sizeof(h));
        }
        BspMap map;
        if (map.load(f.span()).ok()) exercise(map, rng);
    }
}
