// GbspWriter: assembles a .gbsp file in memory (engine/formats/gbsp.h).
//
// Used by tools/grimc and by tests. Load-time/tool code: it allocates. The
// writer stores spans, so every input must outlive write(). Inputs can come
// from grim::Array (span()) or std::vector (implicit std::span conversion).
//
//   grim::GbspWriter w;
//   w.set_entities(text);
//   w.set_planes(planes); w.set_faces(faces); ...
//   w.set_visibility_rows(num_clusters, decompressed_rows);   // compresses
//   grim::Array<u8> file(grim::MemTag::Tools);
//   GRIM_TRY(w.write(file));
//
// Layout: the header, then the lumps in LumpId order, each at a 16-byte
// aligned offset (zero padding in between). Empty lumps get size 0 and the
// current aligned offset. The Entities lump always ends with a NUL.
#pragma once

#include <string_view>

#include "engine/core/array.h"
#include "engine/core/result.h"
#include "engine/core/types.h"
#include "engine/formats/gbsp.h"

namespace grim {

class GbspWriter {
public:
    GbspWriter();

    void set_flags(u32 header_flags) { flags_ = header_flags; }
    void set_source(std::string_view name, u64 checksum);

    // Entity text; the writer appends the terminating NUL.
    void set_entities(std::string_view text) { entities_ = text; }
    void set_planes(Span<const gbsp::Plane> v) { set_raw(gbsp::kLumpPlanes, v.data(), v.size_bytes()); }
    void set_materials(Span<const gbsp::Material> v) { set_raw(gbsp::kLumpMaterials, v.data(), v.size_bytes()); }
    void set_vertices(Span<const gbsp::Vertex> v) { set_raw(gbsp::kLumpVertices, v.data(), v.size_bytes()); }
    void set_indices(Span<const u32> v) { set_raw(gbsp::kLumpIndices, v.data(), v.size_bytes()); }
    void set_faces(Span<const gbsp::Face> v) { set_raw(gbsp::kLumpFaces, v.data(), v.size_bytes()); }
    void set_nodes(Span<const gbsp::Node> v) { set_raw(gbsp::kLumpNodes, v.data(), v.size_bytes()); }
    void set_leafs(Span<const gbsp::Leaf> v) { set_raw(gbsp::kLumpLeafs, v.data(), v.size_bytes()); }
    void set_leaf_faces(Span<const u32> v) { set_raw(gbsp::kLumpLeafFaces, v.data(), v.size_bytes()); }
    void set_models(Span<const gbsp::Model> v) { set_raw(gbsp::kLumpModels, v.data(), v.size_bytes()); }
    void set_brushes(Span<const gbsp::Brush> v) { set_raw(gbsp::kLumpBrushes, v.data(), v.size_bytes()); }
    void set_brush_sides(Span<const gbsp::BrushSide> v) { set_raw(gbsp::kLumpBrushSides, v.data(), v.size_bytes()); }
    void set_lightmap_pages(Span<const gbsp::LightmapPage> v) {
        set_raw(gbsp::kLumpLightmapPages, v.data(), v.size_bytes());
    }
    void set_lightmaps(Span<const u8> v) { set_raw(gbsp::kLumpLightmaps, v.data(), v.size_bytes()); }

    // Builds the Visibility lump from decompressed rows (num_clusters rows of
    // (num_clusters + 7) / 8 bytes each). The compressed lump is owned by the
    // writer. Does not touch the header flags (set kHeaderHasVis yourself).
    void set_visibility_rows(u32 num_clusters, Span<const u8> rows);
    // Raw Visibility lump bytes (tests, pass-through).
    void set_visibility_lump(Span<const u8> lump) { set_raw(gbsp::kLumpVisibility, lump.data(), lump.size()); }

    // Light grid: header + cells (dims[0] * dims[1] * dims[2] cells, x fastest).
    void set_light_grid(const gbsp::LightGridHeader& header, Span<const gbsp::LightGridCell> cells);

    // The NavMesh lump bytes (gbsp::NavMeshHeader + tile; engine/nav).
    void set_nav_mesh(Span<const u8> v) { set_raw(gbsp::kLumpNavMesh, v.data(), v.size()); }

    // Any lump by id (the bytes are referenced, not copied).
    void set_raw(gbsp::LumpId id, const void* data, usize bytes);

    // Serialises everything into `out` (replacing its contents).
    Status write(Array<u8>& out) const;

private:
    struct RawLump {
        const void* data = nullptr;
        usize size = 0;
    };
    RawLump lumps_[gbsp::kLumpCount];
    std::string_view entities_;
    Array<u8> visibility_;
    Array<u8> light_grid_;
    u32 flags_ = 0;
    u64 checksum_ = 0;
    char name_[64] = {};
};

// Builds a Visibility lump (VisHeader + row offsets + RLE rows) from
// decompressed rows into `out` (replacing its contents).
void gbsp_build_visibility(u32 num_clusters, Span<const u8> rows, Array<u8>& out);

}  // namespace grim
