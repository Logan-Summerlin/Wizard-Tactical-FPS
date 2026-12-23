// engine/bsp: damaged .gbsp files must fail to load, never crash (grim_fuzz_gbsp searches further).
#include <doctest.h>

#include <cmath>
#include <cstring>
#include <functional>

#include "engine/bsp/bsp_map.h"
#include "test_map_builder.h"

using namespace grim;

namespace {

// A copy of a valid file with typed access to its header and lumps.
struct MapFile {
    Array<u8> bytes{MemTag::Tools};

    MapFile() { bsp_test::write_test_map(bsp_test::make_test_map_data(), bytes); }
    gbsp::Header& header() { return *reinterpret_cast<gbsp::Header*>(bytes.data()); }
    template <typename T>
    T* lump(gbsp::LumpId id) {
        return reinterpret_cast<T*>(bytes.data() + header().lumps[id].offset);
    }
    gbsp::Face* faces() { return lump<gbsp::Face>(gbsp::kLumpFaces); }
    gbsp::Leaf* leafs() { return lump<gbsp::Leaf>(gbsp::kLumpLeafs); }
    gbsp::Node* nodes() { return lump<gbsp::Node>(gbsp::kLumpNodes); }
    gbsp::Model* models() { return lump<gbsp::Model>(gbsp::kLumpModels); }
    gbsp::Brush* brushes() { return lump<gbsp::Brush>(gbsp::kLumpBrushes); }
    gbsp::Plane* planes() { return lump<gbsp::Plane>(gbsp::kLumpPlanes); }
    gbsp::LightGridHeader* grid() { return lump<gbsp::LightGridHeader>(gbsp::kLumpLightGrid); }
    u32* indices() { return lump<u32>(gbsp::kLumpIndices); }
    u32* vis() { return lump<u32>(gbsp::kLumpVisibility); }  // cluster count, row size, row offsets
};

struct Damage {
    const char* what;
    std::function<void(MapFile&)> apply;
};

void check_refused(std::initializer_list<Damage> damages) {
    for (const Damage& d : damages) {
        MapFile file;
        d.apply(file);
        BspMap map;
        CHECK_MESSAGE(!map.load(file.bytes.span()).ok(), d.what);
        CHECK_FALSE(map.loaded());
    }
}

}  // namespace

TEST_CASE("bsp corrupt: header, lump table and truncation") {
    MapFile good;
    std::memset(good.header().source_name, 'a', sizeof(good.header().source_name));  // unterminated: tolerated
    BspMap map;
    CHECK(map.load(good.bytes.span()).ok());
    for (usize cut = 0; cut < good.bytes.size(); cut += 37) {  // the last lump ends at the end of the file
        CHECK_FALSE(map.load(good.bytes.span().subspan(0, cut)).ok());
    }
    for (const gbsp::LumpId id : {gbsp::kLumpPlanes, gbsp::kLumpFaces, gbsp::kLumpNodes, gbsp::kLumpLeafs,
                                  gbsp::kLumpModels, gbsp::kLumpBrushes, gbsp::kLumpVertices}) {
        check_refused({{"size is no multiple of the element", [id](MapFile& f) { f.header().lumps[id].size -= 1; }}});
    }
    check_refused({
        {"magic", [](MapFile& f) { f.header().magic ^= 0xFF; }},
        {"version 1 (no NavMesh lump)", [](MapFile& f) { f.header().version = 1; }},
        {"newer version", [](MapFile& f) { f.header().version = 3; }},
        {"lump count", [](MapFile& f) { f.header().lump_count = 3; }},
        {"misaligned lump", [](MapFile& f) { f.header().lumps[gbsp::kLumpFaces].offset += 4; }},
        {"lump past the end", [](MapFile& f) { f.header().lumps[gbsp::kLumpLightmaps].size = 0xFFFFFFF0u; }},
        {"lump over the header", [](MapFile& f) { f.header().lumps[gbsp::kLumpPlanes].offset = 0; }},
        {"lightmaps shorter than the faces need", [](MapFile& f) { f.header().lumps[gbsp::kLumpLightmaps].size = 16; }},
        {"visibility row table cut", [](MapFile& f) { f.header().lumps[gbsp::kLumpVisibility].size = 12; }},
        {"light grid smaller than its dims", [](MapFile& f) { f.header().lumps[gbsp::kLumpLightGrid].size -= 8; }},
        {"entity text without terminator",
         [](MapFile& f) { f.lump<char>(gbsp::kLumpEntities)[f.header().lumps[gbsp::kLumpEntities].size - 1] = 'x'; }},
    });
}

TEST_CASE("bsp corrupt: indices and values of the geometry lumps") {
    check_refused({
        {"index count is no multiple of 3", [](MapFile& f) { f.header().lumps[gbsp::kLumpIndices].size -= 4; }},
        {"index out of range", [](MapFile& f) { f.indices()[3] = 9999; }},
        {"index of another face's vertex", [](MapFile& f) { f.indices()[0] = 5; }},
        {"face index count", [](MapFile& f) { f.faces()[1].num_indices = 4; }},
        {"face first index overflow", [](MapFile& f) { f.faces()[1].first_index = 0xFFFFFFFE; }},
        {"face vertex count", [](MapFile& f) { f.faces()[0].num_vertices = 0xFFFFFFFF; }},
        {"face bounds", [](MapFile& f) { f.faces()[0].mins[0] = 1e9f; }},
        {"face plane", [](MapFile& f) { f.faces()[0].plane = 50; }},
        {"face material", [](MapFile& f) { f.faces()[0].material = 1; }},
        {"face page above the last", [](MapFile& f) { f.faces()[0].lm_page = 2; }},
        {"face page below -1", [](MapFile& f) { f.faces()[0].lm_page = -2; }},
        {"face rectangle outside its page", [](MapFile& f) { f.faces()[0].lm_x = 60; }},
        {"more layers than lightmap data", [](MapFile& f) { f.faces()[1].styles[2] = 3; }},
        {"lit face without layers", [](MapFile& f) { f.faces()[0].styles[0] = gbsp::kStyleUnused; }},
        {"styles are not a prefix", [](MapFile& f) { f.faces()[0].styles[2] = 4; }},
        {"leaf face", [](MapFile& f) { f.lump<u32>(gbsp::kLumpLeafFaces)[1] = 2; }},
        {"leaf face count", [](MapFile& f) { f.leafs()[2].num_leaf_faces = 5; }},
        {"leaf cluster above the last", [](MapFile& f) { f.leafs()[1].cluster = 3; }},
        {"leaf cluster below -1", [](MapFile& f) { f.leafs()[1].cluster = -7; }},
        {"child node", [](MapFile& f) { f.nodes()[0].children[0] = 2; }},
        {"child leaf", [](MapFile& f) { f.nodes()[0].children[1] = -5; }},
        {"node plane", [](MapFile& f) { f.nodes()[1].plane = 99; }},
        {"node cycle", [](MapFile& f) { f.nodes()[1].children[0] = 0; }},
        {"node is its own child", [](MapFile& f) { f.nodes()[1].children[1] = 1; }},
        {"shared subtree", [](MapFile& f) { f.nodes()[0].children[1] = 1; }},
        {"world head node", [](MapFile& f) { f.models()[0].head_node = 2; }},
        {"world without a tree", [](MapFile& f) { f.models()[0].head_node = -1; }},
        {"brush model with a tree", [](MapFile& f) { f.models()[1].head_node = 0; }},
        {"model bounds NaN", [](MapFile& f) { f.models()[1].mins[0] = std::nanf(""); }},
        {"model origin infinite", [](MapFile& f) { f.models()[1].origin[2] = INFINITY; }},
        {"model brushes", [](MapFile& f) { f.models()[1].first_brush = 2; }},
        {"model faces", [](MapFile& f) { f.models()[0].num_faces = 3; }},
        {"brush sides past the end", [](MapFile& f) { f.brushes()[1].num_sides = 7; }},
        {"brush with two sides", [](MapFile& f) { f.brushes()[0].num_sides = 2; }},
        {"brush bounds", [](MapFile& f) { f.brushes()[0].mins[0] = 1e9f; }},
        {"brush side plane", [](MapFile& f) { f.lump<gbsp::BrushSide>(gbsp::kLumpBrushSides)[3].plane = 8; }},
        {"plane normal length", [](MapFile& f) { f.planes()[0].normal[2] = 0.5f; }},
        {"plane distance NaN", [](MapFile& f) { f.planes()[0].dist = std::nanf(""); }},
        {"plane type", [](MapFile& f) { f.planes()[0].type = 9; }},
        {"vertex uv infinite", [](MapFile& f) { f.lump<gbsp::Vertex>(gbsp::kLumpVertices)[2].uv[1] = INFINITY; }},
        {"material size", [](MapFile& f) { f.lump<gbsp::Material>(gbsp::kLumpMaterials)[0].width = 0; }},
        {"material name unterminated",
         [](MapFile& f) { std::memset(f.lump<gbsp::Material>(gbsp::kLumpMaterials)[0].name, 'x', 64); }},
        {"lightmap page size", [](MapFile& f) { f.lump<gbsp::LightmapPage>(gbsp::kLumpLightmapPages)[0].width = 0; }},
    });
}

TEST_CASE("bsp corrupt: visibility and light grid") {
    check_refused({
        {"row offset inside the table", [](MapFile& f) { f.vis()[2] = 4; }},
        {"row offset past the lump", [](MapFile& f) { f.vis()[2] = 4000; }},
        {"row size", [](MapFile& f) { f.vis()[1] = 2; }},
        {"fewer clusters than the leafs use", [](MapFile& f) { f.vis()[0] = 2; }},
        {"huge cluster count",
         [](MapFile& f) {
             f.vis()[0] = 0x7FFFFFF8u;
             f.vis()[1] = 0x0FFFFFFFu;
         }},
        {"zero byte without its run length",
         [](MapFile& f) {
             const u32 last_row = f.vis()[4];
             reinterpret_cast<u8*>(f.vis())[last_row] = 0;
             f.header().lumps[gbsp::kLumpVisibility].size = last_row + 1;
         }},
        {"grid dimension 0", [](MapFile& f) { f.grid()->dims[0] = 0; }},
        {"grid dimensions overflow", [](MapFile& f) { f.grid()->dims[0] = f.grid()->dims[1] = 0x10000; }},
        {"grid cell size", [](MapFile& f) { f.grid()->cell_size[1] = 0.0f; }},
        {"grid origin", [](MapFile& f) { f.grid()->origin[2] = std::nanf(""); }},
    });
}
