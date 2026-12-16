// BspMap: a loaded, fully validated .gbsp (engine/formats/gbsp.h).
//
//   grim::BspMap map;
//   if (auto st = map.load(file_bytes); !st) log_error("%s", st.error().message);
//   i32 leaf = map.leaf_for_point(eye);
//   const u8* row = map.pvs_row(map.leafs()[leaf].cluster);
//
// load() copies the file into one block of tagged memory (MemTag::Map by
// default) and validates EVERYTHING before any accessor can be used: header,
// lump bounds/alignment/element sizes, every cross-lump index, face index and
// vertex ranges (indices of a face stay inside the face's own vertex range),
// node children (in range, a real tree: no cycles, no shared subtrees, depth
// bounded), leaf face ranges, model/brush ranges, lightmap blocks and layer
// data, PVS row offsets and run-length decoding, light grid dimensions and the
// NUL-terminated entity text. Corrupt input returns an Error; it never
// crashes and never reads outside the copied file.
//
// Queries never allocate. Thread safety: every const query may be called from
// any number of threads, except pvs_row()/cluster_visible()/
// bounds_visible_from() on maps whose decompressed PVS would exceed
// kPvsMatrixMaxBytes; those decompress rows on demand into a small cache and
// must be called from one thread at a time (see pvs_row()).
//
// Light grid sampling is described in docs/design/grimc.md ("Light grid").
#pragma once

#include <string_view>
#include <type_traits>

#include "engine/core/array.h"
#include "engine/core/math.h"
#include "engine/core/result.h"
#include "engine/core/types.h"
#include "engine/formats/gbsp.h"

namespace grim {

// Light at a point from the light grid (linear light: 1.0 == gbsp::kLuxelOne).
struct LightSample {
    Vec3 ambient;    // omnidirectional part
    Vec3 directed;   // colour of the dominant directional part
    Vec3 direction;  // unit vector TOWARD the dominant light
};

// Returned by sample_light_grid() when the map has no grid (or the point is
// surrounded by solid cells): a soft neutral light from above.
inline constexpr LightSample kNeutralLightSample = {Vec3(0.5f, 0.5f, 0.5f), Vec3(0.5f, 0.5f, 0.5f),
                                                    Vec3(0.0f, 0.0f, 1.0f)};

class BspMap {
public:
    // Hard limits enforced by load() (corrupt or hostile files beyond these
    // are rejected).
    static constexpr u32 kMaxTreeDepth = 1024;
    static constexpr usize kMaxFileBytes = 1024 * kMiB;
    static constexpr u32 kMaxClusters = 1u << 20;
    static constexpr u32 kMaxBrushSides = 1024;  // per brush
    static constexpr u32 kMaxLightmapPageSize = 8192;
    static constexpr u32 kMaxLightGridCells = 16u * 1024u * 1024u;
    // The PVS is fully decompressed at load when num_clusters * row_bytes is
    // at most this; otherwise rows are decoded on demand into a cache.
    static constexpr usize kPvsMatrixMaxBytes = 16 * kMiB;
    static constexpr u32 kPvsCacheRows = 64;

    BspMap() = default;
    ~BspMap() { unload(); }
    BspMap(const BspMap&) = delete;
    BspMap& operator=(const BspMap&) = delete;
    BspMap(BspMap&& other) noexcept;
    BspMap& operator=(BspMap&& other) noexcept;

    // Copies and validates `bytes`. On failure the map is left unloaded.
    // `name` overrides the header's source_name for name().
    Status load(Span<const u8> bytes, MemTag tag = MemTag::Map, std::string_view name = {});
    void unload();
    bool loaded() const { return data_ != nullptr; }

    // ---- Raw data ------------------------------------------------------------
    const gbsp::Header& header() const { return header_; }
    std::string_view name() const { return std::string_view(name_); }
    // Entity text without the terminator (EntityList parses it).
    std::string_view entities_text() const { return entities_; }
    // Size of the loaded copy of the file in bytes.
    usize file_size() const { return size_; }
    // Bytes held by the map (file copy + PVS matrix/cache).
    usize memory_bytes() const;

    Span<const gbsp::Plane> planes() const { return planes_; }
    Span<const gbsp::Material> materials() const { return materials_; }
    Span<const gbsp::Vertex> vertices() const { return vertices_; }
    Span<const u32> indices() const { return indices_; }
    Span<const gbsp::Face> faces() const { return faces_; }
    Span<const gbsp::Node> nodes() const { return nodes_; }
    Span<const gbsp::Leaf> leafs() const { return leafs_; }
    Span<const u32> leaf_faces() const { return leaf_faces_; }
    Span<const gbsp::Model> models() const { return models_; }
    Span<const gbsp::Brush> brushes() const { return brushes_; }
    Span<const gbsp::BrushSide> brush_sides() const { return brush_sides_; }
    Span<const gbsp::LightmapPage> lightmap_pages() const { return lightmap_pages_; }
    Span<const u8> lightmap_data() const { return lightmaps_; }
    Span<const u8> visibility_data() const { return visibility_; }
    // The raw bytes of any lump (bounds checked at load; empty for an empty
    // lump, an unknown id or no map). For lumps other modules interpret, such
    // as the NavMesh lump (engine/nav validates it).
    Span<const u8> lump_bytes(u32 lump) const;
    // nullptr when the map has no light grid.
    const gbsp::LightGridHeader* light_grid_header() const { return has_light_grid_ ? &light_grid_header_ : nullptr; }
    Span<const gbsp::LightGridCell> light_grid_cells() const { return light_grid_cells_; }

    // ---- Faces ---------------------------------------------------------------
    // Number of lightmap layers of a face (used entries of styles[]; validated
    // to be a prefix).
    static u32 face_layer_count(const gbsp::Face& face);
    // RGB samples of one layer (lm_w * lm_h * 3 bytes, row-major, top row
    // first); empty when the face has no such layer.
    Span<const u8> face_lightmap_layer(u32 face, u32 layer) const;
    bool material_flag(u32 material, u32 flag) const {
        return material < materials_.size() && (materials_[material].flags & flag) != 0;
    }

    // ---- BSP tree (model 0) ----------------------------------------------------
    // Leaf containing `p` (points exactly on a plane go to the front child);
    // -1 if the map has no tree.
    i32 leaf_for_point(Vec3 p) const;
    // PVS cluster of the leaf containing `p`; -1 for solid/outside or no tree.
    i32 cluster_for_point(Vec3 p) const;
    // Contents bits of the leaf containing `p` (kContentsSolid without a tree).
    u32 leaf_contents_for_point(Vec3 p) const;

    using LeafCallback = void (*)(i32 leaf, void* user);
    // Calls `fn` for every leaf whose region of the tree intersects `b`
    // (touching counts). Order: depth-first, front child first.
    void leafs_in_bounds(const Bounds& b, LeafCallback fn, void* user) const;
    template <typename Fn>
    void for_each_leaf_in_bounds(const Bounds& b, Fn&& fn) const {
        using F = std::remove_reference_t<Fn>;
        leafs_in_bounds(
            b, [](i32 leaf, void* user) { (*static_cast<F*>(user))(leaf); },
            const_cast<void*>(static_cast<const void*>(&fn)));
    }
    // Writes up to out.size() leaf indices; returns the total number found
    // (may be larger than out.size()).
    u32 leafs_in_bounds(const Bounds& b, Span<i32> out) const;

    // ---- PVS ----------------------------------------------------------------
    // True when the Visibility lump holds real PVS data (vis was run). Without
    // it every cluster sees every other one.
    bool has_vis() const { return has_vis_; }
    u32 num_clusters() const { return num_clusters_; }
    u32 pvs_row_bytes() const { return row_bytes_; }
    // Decompressed PVS row of `cluster` (pvs_row_bytes() bytes). Clusters out
    // of range (including -1: solid/outside) and maps without vis get an
    // all-visible row, so callers never need a null check. With the matrix
    // the pointer stays valid until unload(); with the on-demand cache it is
    // valid until kPvsCacheRows further cache misses (do not hold it across
    // frames).
    const u8* pvs_row(i32 cluster) const;
    // Conservative: true if either cluster is invalid (-1 or out of range).
    bool cluster_visible(i32 from, i32 to) const;
    // True if any leaf touching `b` is in a cluster visible from `cluster`
    // (also true when `cluster` is invalid or the map has no vis).
    bool bounds_visible_from(i32 cluster, const Bounds& b) const;
    // Number of clusters visible from `cluster` (PVS statistics).
    u32 visible_cluster_count(i32 cluster) const;
    // True when the whole PVS was decompressed at load.
    bool pvs_is_matrix() const { return !pvs_matrix_.empty() || !has_vis_; }

    // ---- Models ---------------------------------------------------------------
    u32 model_count() const { return static_cast<u32>(models_.size()); }
    Bounds model_bounds(u32 model) const;
    Vec3 model_origin(u32 model) const;
    Bounds world_bounds() const { return model_bounds(0); }
    // Brushes of a model (empty span for an invalid index).
    Span<const gbsp::Brush> model_brushes(u32 model) const;

    // ---- Light grid -------------------------------------------------------------
    bool has_light_grid() const { return has_light_grid_; }
    // Trilinear interpolation between the 8 surrounding cell centres, clamped
    // at the grid borders. Cells whose 8 bytes are all zero mark solid space
    // and are skipped (the remaining weights are renormalised).
    LightSample sample_light_grid(Vec3 p) const;
    // Decodes a cell (exposed for tools/tests).
    static Vec3 decode_grid_direction(u8 dir_lat, u8 dir_lon);

private:
    Status validate_and_bind();
    // The steps of validate_and_bind(), in the order they run (the two
    // validate_face_* functions check one face for validate_faces()). The
    // bind_* steps set what the accessors return.
    Status bind_entity_text();
    Status bind_lumps();
    Status validate_planes() const;
    Status validate_materials() const;
    Status validate_vertices_and_indices() const;
    Status validate_lightmap_pages() const;
    Status validate_faces() const;
    Status validate_face_geometry(usize i, const gbsp::Face& f) const;
    Status validate_face_lightmap(usize i, const gbsp::Face& f) const;
    Status validate_leafs() const;
    Status validate_nodes() const;
    Status validate_models();
    Status validate_tree_shape() const;
    Status validate_brushes() const;
    Status bind_light_grid();
    Status build_pvs();
    const u8* decompress_cached_row(u32 cluster) const;
    void move_from(BspMap& other);

    u8* data_ = nullptr;
    usize size_ = 0;
    MemTag tag_ = MemTag::Map;
    gbsp::Header header_{};
    char name_[64] = {};

    std::string_view entities_;
    Span<const gbsp::Plane> planes_;
    Span<const gbsp::Material> materials_;
    Span<const gbsp::Vertex> vertices_;
    Span<const u32> indices_;
    Span<const gbsp::Face> faces_;
    Span<const gbsp::Node> nodes_;
    Span<const gbsp::Leaf> leafs_;
    Span<const u32> leaf_faces_;
    Span<const u8> visibility_;
    Span<const gbsp::Model> models_;
    Span<const gbsp::Brush> brushes_;
    Span<const gbsp::BrushSide> brush_sides_;
    Span<const gbsp::LightmapPage> lightmap_pages_;
    Span<const u8> lightmaps_;
    gbsp::LightGridHeader light_grid_header_{};
    Span<const gbsp::LightGridCell> light_grid_cells_;
    bool has_light_grid_ = false;
    i32 head_node_ = -1;

    // PVS
    bool has_vis_ = false;
    u32 num_clusters_ = 0;
    u32 row_bytes_ = 0;
    Span<const u32> row_offsets_;
    Array<u8> pvs_matrix_;          // num_clusters * row_bytes when small enough
    Array<u8> all_visible_row_;     // row_bytes of 0xFF (tail bits clear)
    mutable Array<u8> cache_rows_;  // kPvsCacheRows * row_bytes (on-demand mode)
    mutable i32 cache_cluster_[kPvsCacheRows] = {};
    mutable u32 cache_next_ = 0;
};

}  // namespace grim
