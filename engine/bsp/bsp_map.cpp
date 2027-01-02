// BspMap: loads a .gbsp and validates every lump before any query runs (see
// bsp_map.h).
#include "engine/bsp/bsp_map.h"

#include <cmath>
#include <cstring>

#include "engine/bsp/bsp_vis.h"
#include "engine/core/hash.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"

namespace grim {

namespace {

using namespace gbsp;

constexpr usize kLumpAlign = 16;

bool finite3(const float v[3]) { return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]); }

bool valid_bounds(const float mins[3], const float maxs[3]) {
    if (!finite3(mins) || !finite3(maxs)) return false;
    return mins[0] <= maxs[0] && mins[1] <= maxs[1] && mins[2] <= maxs[2];
}

// Bounds of an empty model may legitimately be "inverted" (no geometry), so
// models only require finite values.
bool finite_bounds(const float mins[3], const float maxs[3]) { return finite3(mins) && finite3(maxs); }

// a + b <= limit without overflow.
bool range_ok(u64 first, u64 count, u64 limit) { return first <= limit && count <= limit - first; }

template <typename T>
Status bind_lump(const u8* data, const Header& h, LumpId id, const char* what, Span<const T>* out) {
    const LumpEntry& e = h.lumps[id];
    if (e.size % sizeof(T) != 0) {
        return make_error(ErrorCode::Corrupt, "gbsp: %s lump size %u is not a multiple of %zu", what, e.size,
                          sizeof(T));
    }
    *out = Span<const T>(reinterpret_cast<const T*>(data + e.offset), e.size / sizeof(T));
    return {};
}

// The row table behind the header of the visibility lump.
Span<const u32> pvs_row_offsets(Span<const u8> visibility, u32 clusters) {
    return Span<const u32>(reinterpret_cast<const u32*>(visibility.data() + sizeof(VisHeader)), clusters);
}

}  // namespace

// ---- Lifetime ----

BspMap::BspMap(BspMap&& other) noexcept { move_from(other); }

BspMap& BspMap::operator=(BspMap&& other) noexcept {
    if (this != &other) {
        unload();
        move_from(other);
    }
    return *this;
}

void BspMap::move_from(BspMap& other) {
    data_ = other.data_;
    size_ = other.size_;
    tag_ = other.tag_;
    header_ = other.header_;
    simulation_hash_ = other.simulation_hash_;
    std::memcpy(name_, other.name_, sizeof(name_));
    entities_ = other.entities_;
    planes_ = other.planes_;
    materials_ = other.materials_;
    vertices_ = other.vertices_;
    indices_ = other.indices_;
    faces_ = other.faces_;
    nodes_ = other.nodes_;
    leafs_ = other.leafs_;
    leaf_faces_ = other.leaf_faces_;
    visibility_ = other.visibility_;
    models_ = other.models_;
    brushes_ = other.brushes_;
    brush_sides_ = other.brush_sides_;
    lightmap_pages_ = other.lightmap_pages_;
    lightmaps_ = other.lightmaps_;
    light_grid_header_ = other.light_grid_header_;
    light_grid_cells_ = other.light_grid_cells_;
    has_light_grid_ = other.has_light_grid_;
    head_node_ = other.head_node_;
    has_vis_ = other.has_vis_;
    num_clusters_ = other.num_clusters_;
    row_bytes_ = other.row_bytes_;
    row_offsets_ = other.row_offsets_;
    pvs_matrix_ = std::move(other.pvs_matrix_);
    all_visible_row_ = std::move(other.all_visible_row_);
    cache_rows_ = std::move(other.cache_rows_);
    std::memcpy(cache_cluster_, other.cache_cluster_, sizeof(cache_cluster_));
    cache_next_ = other.cache_next_;
    other.data_ = nullptr;
    other.unload();
}

void BspMap::unload() {
    if (data_) mem_free(data_);
    data_ = nullptr;
    size_ = 0;
    header_ = Header{};
    simulation_hash_ = 0;
    name_[0] = '\0';
    entities_ = {};
    planes_ = {};
    materials_ = {};
    vertices_ = {};
    indices_ = {};
    faces_ = {};
    nodes_ = {};
    leafs_ = {};
    leaf_faces_ = {};
    visibility_ = {};
    models_ = {};
    brushes_ = {};
    brush_sides_ = {};
    lightmap_pages_ = {};
    lightmaps_ = {};
    light_grid_header_ = LightGridHeader{};
    light_grid_cells_ = {};
    has_light_grid_ = false;
    head_node_ = -1;
    has_vis_ = false;
    num_clusters_ = 0;
    row_bytes_ = 0;
    row_offsets_ = {};
    pvs_matrix_.reset();
    all_visible_row_.reset();
    cache_rows_.reset();
    cache_next_ = 0;
}

Span<const u8> BspMap::lump_bytes(u32 lump) const {
    if (!data_ || lump >= kLumpCount || header_.lumps[lump].size == 0) return {};
    return Span<const u8>(data_ + header_.lumps[lump].offset, header_.lumps[lump].size);
}

usize BspMap::memory_bytes() const {
    return size_ + pvs_matrix_.capacity() + all_visible_row_.capacity() + cache_rows_.capacity();
}

// ---- Loading and validation ----

namespace {

u64 hash_simulation_data(const BspMap& bsp) {
    Hasher64 h(0x4D41505349484832ull);  // "MAPSIHH2"
    const auto add = [&h](const void* data, usize bytes) {
        const u64 n = bytes;
        h.update(&n, sizeof(n));
        if (bytes) h.update(data, bytes);
    };
    add(bsp.entities_text().data(), bsp.entities_text().size());
    add(bsp.planes().data(), bsp.planes().size_bytes());
    add(bsp.materials().data(), bsp.materials().size_bytes());
    add(bsp.models().data(), bsp.models().size_bytes());
    add(bsp.brushes().data(), bsp.brushes().size_bytes());
    add(bsp.brush_sides().data(), bsp.brush_sides().size_bytes());
    // Of the faces only what gives a brush side its surface material: the rest is light and texture mapping.
    const u64 faces = bsp.faces().size();
    h.update(&faces, sizeof(faces));
    for (const gbsp::Face& f : bsp.faces()) {
        h.update(&f.plane, sizeof(f.plane));
        h.update(&f.material, sizeof(f.material));
        h.update(&f.flags, sizeof(f.flags));
        h.update(f.mins, sizeof(f.mins));
        h.update(f.maxs, sizeof(f.maxs));
    }
    return h.digest();
}

}  // namespace

Status BspMap::load(Span<const u8> bytes, MemTag tag, std::string_view name) {
    unload();
    if (bytes.size() < sizeof(Header)) {
        return make_error(ErrorCode::Corrupt, "gbsp: file too small (%zu bytes)", bytes.size());
    }
    if (bytes.size() > kMaxFileBytes) {
        return make_error(ErrorCode::LimitExceeded, "gbsp: file too large (%zu bytes)", bytes.size());
    }
    Header h;
    std::memcpy(&h, bytes.data(), sizeof(Header));
    if (h.magic != kMagic) return make_error(ErrorCode::Corrupt, "gbsp: bad magic 0x%08x", h.magic);
    if (h.version != kVersion) {
        return make_error(ErrorCode::Unsupported, "gbsp: version %u (expected %u)", h.version, kVersion);
    }
    if (h.lump_count != kLumpCount) {
        return make_error(ErrorCode::Corrupt, "gbsp: lump count %u (expected %u)", h.lump_count,
                          static_cast<u32>(kLumpCount));
    }
    for (u32 i = 0; i < kLumpCount; ++i) {
        const LumpEntry& e = h.lumps[i];
        if (e.offset % kLumpAlign != 0) {
            return make_error(ErrorCode::Corrupt, "gbsp: lump %u offset %u is not 16-byte aligned", i, e.offset);
        }
        if (!range_ok(e.offset, e.size, bytes.size())) {
            return make_error(ErrorCode::Corrupt, "gbsp: lump %u (offset %u, size %u) exceeds the file (%zu bytes)", i,
                              e.offset, e.size, bytes.size());
        }
        if (e.size != 0 && e.offset < sizeof(Header)) {
            return make_error(ErrorCode::Corrupt, "gbsp: lump %u overlaps the header", i);
        }
    }

    data_ = static_cast<u8*>(mem_alloc(bytes.size(), kLumpAlign, tag));
    if (!data_) return make_error(ErrorCode::OutOfMemory, "gbsp: cannot allocate %zu bytes", bytes.size());
    std::memcpy(data_, bytes.data(), bytes.size());
    size_ = bytes.size();
    tag_ = tag;
    header_ = h;
    if (!name.empty()) {
        str_copy(name_, sizeof(name_), name);
    } else {
        // source_name may be unterminated in a corrupt file: copy at most 63 chars.
        usize len = 0;
        while (len < sizeof(h.source_name) - 1 && h.source_name[len] != '\0') ++len;
        str_copy(name_, sizeof(name_), std::string_view(h.source_name, len));
    }

    Status st = validate_and_bind();
    if (st) st = build_pvs();
    if (!st) {
        unload();
        return st;
    }
    simulation_hash_ = hash_simulation_data(*this);
    return {};
}

void BspMap::drop_render_data() {
    if (!loaded()) return;
    Header kept = header_;
    for (LumpEntry& e : kept.lumps) e = LumpEntry{};
    usize size = 0;
    const auto keep = [&](LumpId id) {
        kept.lumps[id] = LumpEntry{static_cast<u32>(size), header_.lumps[id].size};
        size = align_up(size + header_.lumps[id].size, kLumpAlign);
    };
    for (const LumpId id : {kLumpEntities, kLumpPlanes, kLumpMaterials, kLumpNodes, kLumpLeafs, kLumpModels,
                            kLumpBrushes, kLumpBrushSides}) {
        keep(id);
    }
    if (!cache_rows_.empty()) keep(kLumpVisibility);  // rows are still decoded on demand

    u8* const data = static_cast<u8*>(mem_alloc(size, kLumpAlign, tag_));
    if (!data) return;  // keeps everything
    for (u32 i = 0; i < kLumpCount; ++i) {
        if (kept.lumps[i].size) {
            std::memcpy(data + kept.lumps[i].offset, data_ + header_.lumps[i].offset, kept.lumps[i].size);
        }
    }
    mem_free(data_);
    data_ = data;
    size_ = size;
    header_ = kept;
    const Status text = bind_entity_text();
    const Status lumps = bind_lumps();
    GRIM_ASSERT(text.ok() && lumps.ok());  // the same bytes were checked by load()
    row_offsets_ = visibility_.empty() ? Span<const u32>() : pvs_row_offsets(visibility_, num_clusters_);
    light_grid_header_ = LightGridHeader{};
    light_grid_cells_ = {};
    has_light_grid_ = false;
}

// Runs the checks in a fixed order. A step may rely on the ones before it (the tree walk follows child indices that
// validate_nodes() has range-checked), and the first problem found in this order is the error load() reports.
Status BspMap::validate_and_bind() {
    GRIM_TRY(bind_entity_text());
    GRIM_TRY(bind_lumps());
    GRIM_TRY(validate_planes());
    GRIM_TRY(validate_materials());
    GRIM_TRY(validate_vertices_and_indices());
    GRIM_TRY(validate_lightmap_pages());
    GRIM_TRY(validate_faces());
    GRIM_TRY(validate_leafs());
    GRIM_TRY(validate_nodes());
    GRIM_TRY(validate_models());
    GRIM_TRY(validate_tree_shape());
    GRIM_TRY(validate_brushes());
    GRIM_TRY(bind_light_grid());
    return {};
}

Status BspMap::bind_entity_text() {
    const LumpEntry& e = header_.lumps[kLumpEntities];
    if (e.size == 0) return {};
    const char* text = reinterpret_cast<const char*>(data_ + e.offset);
    if (text[e.size - 1] != '\0') return make_error(ErrorCode::Corrupt, "gbsp: entity text is not NUL-terminated");
    entities_ = std::string_view(text, std::strlen(text));
    return {};
}

// Points the span of every array lump into the copied file. The element counts come from the lump sizes; what the lumps
// hold is checked by the steps that follow.
Status BspMap::bind_lumps() {
    const Header& h = header_;
    GRIM_TRY(bind_lump(data_, h, kLumpPlanes, "planes", &planes_));
    GRIM_TRY(bind_lump(data_, h, kLumpMaterials, "materials", &materials_));
    GRIM_TRY(bind_lump(data_, h, kLumpVertices, "vertices", &vertices_));
    GRIM_TRY(bind_lump(data_, h, kLumpIndices, "indices", &indices_));
    GRIM_TRY(bind_lump(data_, h, kLumpFaces, "faces", &faces_));
    GRIM_TRY(bind_lump(data_, h, kLumpNodes, "nodes", &nodes_));
    GRIM_TRY(bind_lump(data_, h, kLumpLeafs, "leafs", &leafs_));
    GRIM_TRY(bind_lump(data_, h, kLumpLeafFaces, "leaf faces", &leaf_faces_));
    GRIM_TRY(bind_lump(data_, h, kLumpVisibility, "visibility", &visibility_));
    GRIM_TRY(bind_lump(data_, h, kLumpModels, "models", &models_));
    GRIM_TRY(bind_lump(data_, h, kLumpBrushes, "brushes", &brushes_));
    GRIM_TRY(bind_lump(data_, h, kLumpBrushSides, "brush sides", &brush_sides_));
    GRIM_TRY(bind_lump(data_, h, kLumpLightmapPages, "lightmap pages", &lightmap_pages_));
    GRIM_TRY(bind_lump(data_, h, kLumpLightmaps, "lightmaps", &lightmaps_));

    // All counts must fit the u32/i32 index space used by the format.
    constexpr usize kMaxCount = 0x7FFFFFFFu;
    if (vertices_.size() > kMaxCount || indices_.size() > kMaxCount || faces_.size() > kMaxCount ||
        nodes_.size() > kMaxCount || leafs_.size() > kMaxCount || planes_.size() > kMaxCount) {
        return make_error(ErrorCode::LimitExceeded, "gbsp: element count exceeds the format limits");
    }
    return {};
}

Status BspMap::validate_planes() const {
    for (usize i = 0; i < planes_.size(); ++i) {
        const gbsp::Plane& p = planes_[i];
        if (!finite3(p.normal) || !std::isfinite(p.dist)) {
            return make_error(ErrorCode::Corrupt, "gbsp: plane %zu is not finite", i);
        }
        const f32 len_sq = p.normal[0] * p.normal[0] + p.normal[1] * p.normal[1] + p.normal[2] * p.normal[2];
        if (len_sq < 0.98f || len_sq > 1.02f) {
            return make_error(ErrorCode::Corrupt, "gbsp: plane %zu normal is not unit length", i);
        }
        if (p.type > 3) return make_error(ErrorCode::Corrupt, "gbsp: plane %zu has type %u", i, p.type);
    }
    return {};
}

Status BspMap::validate_materials() const {
    for (usize i = 0; i < materials_.size(); ++i) {
        const Material& m = materials_[i];
        if (std::memchr(m.name, '\0', sizeof(m.name)) == nullptr) {
            return make_error(ErrorCode::Corrupt, "gbsp: material %zu name is not NUL-terminated", i);
        }
        if (m.width == 0 || m.height == 0) {
            return make_error(ErrorCode::Corrupt, "gbsp: material %zu has a zero size", i);
        }
    }
    return {};
}

Status BspMap::validate_vertices_and_indices() const {
    for (usize i = 0; i < vertices_.size(); ++i) {
        const Vertex& v = vertices_[i];
        bool ok = finite3(v.pos) && finite3(v.normal);
        for (int k = 0; k < 2; ++k) ok = ok && std::isfinite(v.uv[k]) && std::isfinite(v.lm_uv[k]);
        if (!ok) return make_error(ErrorCode::Corrupt, "gbsp: vertex %zu is not finite", i);
    }
    if (indices_.size() % 3 != 0) {
        return make_error(ErrorCode::Corrupt, "gbsp: index count %zu is not a multiple of 3", indices_.size());
    }
    for (usize i = 0; i < indices_.size(); ++i) {
        if (indices_[i] >= vertices_.size()) {
            return make_error(ErrorCode::Corrupt, "gbsp: index %zu (%u) out of range", i, indices_[i]);
        }
    }
    return {};
}

Status BspMap::validate_lightmap_pages() const {
    for (usize i = 0; i < lightmap_pages_.size(); ++i) {
        const LightmapPage& p = lightmap_pages_[i];
        if (p.width == 0 || p.height == 0 || p.width > kMaxLightmapPageSize || p.height > kMaxLightmapPageSize) {
            return make_error(ErrorCode::Corrupt, "gbsp: lightmap page %zu has size %ux%u", i, p.width, p.height);
        }
    }
    return {};
}

Status BspMap::validate_faces() const {
    for (usize i = 0; i < faces_.size(); ++i) {
        const Face& f = faces_[i];
        GRIM_TRY(validate_face_geometry(i, f));
        GRIM_TRY(validate_face_lightmap(i, f));
    }
    return {};
}

// Face `i`: its index and vertex ranges, plane, material, bounds and texture
// vectors.
Status BspMap::validate_face_geometry(usize i, const Face& f) const {
    if (f.num_indices % 3 != 0 || !range_ok(f.first_index, f.num_indices, indices_.size())) {
        return make_error(ErrorCode::Corrupt, "gbsp: face %zu index range [%u, +%u) invalid", i, f.first_index,
                          f.num_indices);
    }
    if (!range_ok(f.first_vertex, f.num_vertices, vertices_.size())) {
        return make_error(ErrorCode::Corrupt, "gbsp: face %zu vertex range [%u, +%u) invalid", i, f.first_vertex,
                          f.num_vertices);
    }
    for (u32 k = 0; k < f.num_indices; ++k) {
        const u32 index = indices_[f.first_index + k];
        if (index < f.first_vertex || index - f.first_vertex >= f.num_vertices) {
            return make_error(ErrorCode::Corrupt, "gbsp: face %zu references vertex %u outside its range", i, index);
        }
    }
    if (f.plane >= planes_.size()) return make_error(ErrorCode::Corrupt, "gbsp: face %zu plane out of range", i);
    if (f.material >= materials_.size()) {
        return make_error(ErrorCode::Corrupt, "gbsp: face %zu material out of range", i);
    }
    if (!valid_bounds(f.mins, f.maxs) && f.num_vertices > 0) {
        return make_error(ErrorCode::Corrupt, "gbsp: face %zu has invalid bounds", i);
    }
    for (int r = 0; r < 2; ++r) {
        for (int c = 0; c < 4; ++c) {
            if (!std::isfinite(f.tex_vecs[r][c]) || !std::isfinite(f.lm_vecs[r][c])) {
                return make_error(ErrorCode::Corrupt, "gbsp: face %zu has non-finite texture vectors", i);
            }
        }
    }
    return {};
}

// Face `i`: its light styles and, when it is lit, its block in a lightmap
// page and its luxel data.
Status BspMap::validate_face_lightmap(usize i, const Face& f) const {
    // Styles must be a prefix: once a layer is absent, all later ones are.
    bool ended = false;
    for (const u8 style : f.styles) {
        if (style == kStyleUnused) {
            ended = true;
        } else if (ended) {
            return make_error(ErrorCode::Corrupt, "gbsp: face %zu light styles are not a prefix", i);
        }
    }
    if (f.lm_page >= 0) {
        if (static_cast<usize>(f.lm_page) >= lightmap_pages_.size()) {
            return make_error(ErrorCode::Corrupt, "gbsp: face %zu lightmap page %d out of range", i, f.lm_page);
        }
        const LightmapPage& page = lightmap_pages_[static_cast<usize>(f.lm_page)];
        if (f.lm_w == 0 || f.lm_h == 0 || static_cast<u32>(f.lm_x) + f.lm_w > page.width ||
            static_cast<u32>(f.lm_y) + f.lm_h > page.height) {
            return make_error(ErrorCode::Corrupt, "gbsp: face %zu lightmap block outside its page", i);
        }
        const u32 layers = face_layer_count(f);
        if (layers == 0) return make_error(ErrorCode::Corrupt, "gbsp: face %zu is lit but has no styles", i);
        const u64 bytes = static_cast<u64>(f.lm_w) * f.lm_h * 3u * layers;
        if (f.lm_offset == kNone || !range_ok(f.lm_offset, bytes, lightmaps_.size())) {
            return make_error(ErrorCode::Corrupt, "gbsp: face %zu lightmap data out of range", i);
        }
    } else if (f.lm_page != -1) {
        return make_error(ErrorCode::Corrupt, "gbsp: face %zu lightmap page %d invalid", i, f.lm_page);
    }
    return {};
}

// The leaf faces lump (face indices), then the leafs that reference it.
Status BspMap::validate_leafs() const {
    for (usize i = 0; i < leaf_faces_.size(); ++i) {
        if (leaf_faces_[i] >= faces_.size()) {
            return make_error(ErrorCode::Corrupt, "gbsp: leaf face %zu (%u) out of range", i, leaf_faces_[i]);
        }
    }
    for (usize i = 0; i < leafs_.size(); ++i) {
        const Leaf& l = leafs_[i];
        if (!range_ok(l.first_leaf_face, l.num_leaf_faces, leaf_faces_.size())) {
            return make_error(ErrorCode::Corrupt, "gbsp: leaf %zu face range invalid", i);
        }
        if (l.cluster < -1 || l.cluster >= static_cast<i32>(kMaxClusters)) {
            return make_error(ErrorCode::Corrupt, "gbsp: leaf %zu cluster %d invalid", i, l.cluster);
        }
        if (!finite_bounds(l.mins, l.maxs)) return make_error(ErrorCode::Corrupt, "gbsp: leaf %zu bounds", i);
    }
    return {};
}

Status BspMap::validate_nodes() const {
    for (usize i = 0; i < nodes_.size(); ++i) {
        const Node& n = nodes_[i];
        if (n.plane >= planes_.size()) return make_error(ErrorCode::Corrupt, "gbsp: node %zu plane out of range", i);
        for (const i32 child : n.children) {
            if (child >= 0) {
                if (static_cast<usize>(child) >= nodes_.size()) {
                    return make_error(ErrorCode::Corrupt, "gbsp: node %zu child %d out of range", i, child);
                }
            } else {
                const i64 leaf = -(static_cast<i64>(child) + 1);
                if (static_cast<u64>(leaf) >= leafs_.size()) {
                    return make_error(ErrorCode::Corrupt, "gbsp: node %zu leaf child %lld out of range", i,
                                      static_cast<long long>(leaf));
                }
            }
        }
        if (!finite_bounds(n.mins, n.maxs)) return make_error(ErrorCode::Corrupt, "gbsp: node %zu bounds", i);
    }
    return {};
}

// Checks every model and binds head_node_, the root of the world's BSP tree
// (model 0; -1 when the map has no tree).
Status BspMap::validate_models() {
    if (models_.empty()) return make_error(ErrorCode::Corrupt, "gbsp: no models (model 0 is the world)");
    for (usize i = 0; i < models_.size(); ++i) {
        const Model& m = models_[i];
        if (!range_ok(m.first_face, m.num_faces, faces_.size())) {
            return make_error(ErrorCode::Corrupt, "gbsp: model %zu face range invalid", i);
        }
        if (!range_ok(m.first_brush, m.num_brushes, brushes_.size())) {
            return make_error(ErrorCode::Corrupt, "gbsp: model %zu brush range invalid", i);
        }
        if (!finite_bounds(m.mins, m.maxs) || !finite3(m.origin)) {
            return make_error(ErrorCode::Corrupt, "gbsp: model %zu bounds/origin not finite", i);
        }
        if (i > 0 && m.head_node != -1) {
            return make_error(ErrorCode::Corrupt, "gbsp: model %zu has a head node (only the world may)", i);
        }
    }
    head_node_ = models_[0].head_node;
    if (head_node_ >= 0 && static_cast<usize>(head_node_) >= nodes_.size()) {
        return make_error(ErrorCode::Corrupt, "gbsp: world head node %d out of range", head_node_);
    }
    if (head_node_ < -1) return make_error(ErrorCode::Corrupt, "gbsp: world head node %d invalid", head_node_);
    if (!nodes_.empty() && head_node_ < 0) return make_error(ErrorCode::Corrupt, "gbsp: nodes without a head node");
    return {};
}

// Tree shape: every node reached once, bounded depth. Expects the nodes and
// head_node_ to be range-checked.
Status BspMap::validate_tree_shape() const {
    if (head_node_ < 0) return {};
    Array<u8> visited(MemTag::Temp);
    visited.resize(nodes_.size(), 0);
    struct Item {
        i32 node;
        u32 depth;
    };
    Array<Item> stack(MemTag::Temp);
    stack.reserve(256);
    stack.push_back(Item{head_node_, 1});
    while (!stack.empty()) {
        const Item it = stack.back();
        stack.pop_back();
        if (it.depth > kMaxTreeDepth) {
            return make_error(ErrorCode::Corrupt, "gbsp: BSP tree deeper than %u", kMaxTreeDepth);
        }
        if (visited[static_cast<usize>(it.node)]) {
            return make_error(ErrorCode::Corrupt, "gbsp: node %d reached twice (cycle or shared subtree)", it.node);
        }
        visited[static_cast<usize>(it.node)] = 1;
        const Node& n = nodes_[static_cast<usize>(it.node)];
        for (const i32 child : n.children) {
            if (child >= 0) stack.push_back(Item{child, it.depth + 1});
        }
    }
    return {};
}

// The brush sides lump, then the brushes that reference it.
Status BspMap::validate_brushes() const {
    for (usize i = 0; i < brush_sides_.size(); ++i) {
        if (brush_sides_[i].plane >= planes_.size()) {
            return make_error(ErrorCode::Corrupt, "gbsp: brush side %zu plane out of range", i);
        }
    }
    for (usize i = 0; i < brushes_.size(); ++i) {
        const Brush& b = brushes_[i];
        if (b.num_sides < 4 || b.num_sides > kMaxBrushSides ||
            !range_ok(b.first_side, b.num_sides, brush_sides_.size())) {
            return make_error(ErrorCode::Corrupt, "gbsp: brush %zu side range [%u, +%u) invalid", i, b.first_side,
                              b.num_sides);
        }
        if (!valid_bounds(b.mins, b.maxs)) return make_error(ErrorCode::Corrupt, "gbsp: brush %zu bounds invalid", i);
    }
    return {};
}

// The light grid is optional: an empty lump leaves the map without one.
Status BspMap::bind_light_grid() {
    const LumpEntry& e = header_.lumps[kLumpLightGrid];
    if (e.size == 0) return {};
    if (e.size < sizeof(LightGridHeader)) return make_error(ErrorCode::Corrupt, "gbsp: light grid lump too small");
    std::memcpy(&light_grid_header_, data_ + e.offset, sizeof(LightGridHeader));
    const LightGridHeader& g = light_grid_header_;
    u64 cells = 1;
    for (int k = 0; k < 3; ++k) {
        if (g.dims[k] == 0 || g.dims[k] > kMaxLightGridCells) {
            return make_error(ErrorCode::Corrupt, "gbsp: light grid dims %u %u %u invalid", g.dims[0], g.dims[1],
                              g.dims[2]);
        }
        if (!std::isfinite(g.origin[k]) || !std::isfinite(g.cell_size[k]) || !(g.cell_size[k] > 0.0f)) {
            return make_error(ErrorCode::Corrupt, "gbsp: light grid origin/cell size invalid");
        }
        cells *= g.dims[k];
        if (cells > kMaxLightGridCells) return make_error(ErrorCode::LimitExceeded, "gbsp: light grid too large");
    }
    if (e.size - sizeof(LightGridHeader) != cells * sizeof(LightGridCell)) {
        return make_error(ErrorCode::Corrupt, "gbsp: light grid size %u does not match dims %u x %u x %u", e.size,
                          g.dims[0], g.dims[1], g.dims[2]);
    }
    static_assert(sizeof(LightGridHeader) % alignof(LightGridCell) == 0, "cell alignment");
    light_grid_cells_ = Span<const LightGridCell>(
        reinterpret_cast<const LightGridCell*>(data_ + e.offset + sizeof(LightGridHeader)), static_cast<usize>(cells));
    has_light_grid_ = true;
    return {};
}

Status BspMap::build_pvs() {
    // Clusters referenced by leafs.
    i32 max_cluster = -1;
    for (const Leaf& l : leafs_) max_cluster = l.cluster > max_cluster ? l.cluster : max_cluster;

    if (visibility_.empty()) {
        has_vis_ = false;
        num_clusters_ = static_cast<u32>(max_cluster + 1);
    } else {
        if (visibility_.size() < sizeof(VisHeader))
            return make_error(ErrorCode::Corrupt, "gbsp: visibility lump too small");
        VisHeader vh;
        std::memcpy(&vh, visibility_.data(), sizeof(vh));
        if (vh.num_clusters > kMaxClusters) return make_error(ErrorCode::LimitExceeded, "gbsp: too many clusters");
        if (vh.row_bytes != (vh.num_clusters + 7) / 8) {
            return make_error(ErrorCode::Corrupt, "gbsp: PVS row_bytes %u does not match %u clusters", vh.row_bytes,
                              vh.num_clusters);
        }
        const u64 table_end = sizeof(VisHeader) + static_cast<u64>(vh.num_clusters) * 4u;
        if (table_end > visibility_.size()) return make_error(ErrorCode::Corrupt, "gbsp: PVS row table truncated");
        if (max_cluster >= static_cast<i32>(vh.num_clusters)) {
            return make_error(ErrorCode::Corrupt, "gbsp: leaf cluster %d >= num_clusters %u", max_cluster,
                              vh.num_clusters);
        }
        num_clusters_ = vh.num_clusters;
        row_offsets_ = pvs_row_offsets(visibility_, vh.num_clusters);
        has_vis_ = (header_.flags & kHeaderHasVis) != 0;
    }
    row_bytes_ = (num_clusters_ + 7) / 8;

    all_visible_row_ = Array<u8>(tag_);
    all_visible_row_.resize(row_bytes_ > 0 ? row_bytes_ : 1, 0xFF);
    if (num_clusters_ & 7u) all_visible_row_[row_bytes_ - 1] = static_cast<u8>((1u << (num_clusters_ & 7u)) - 1u);
    if (!has_vis_ || num_clusters_ == 0) return {};

    // Validate every row (decoding them) and keep the matrix when it is small.
    const u64 table_end = sizeof(VisHeader) + static_cast<u64>(num_clusters_) * 4u;
    const u64 matrix_bytes = static_cast<u64>(num_clusters_) * row_bytes_;
    const bool keep_matrix = matrix_bytes <= kPvsMatrixMaxBytes;
    Array<u8> scratch(MemTag::Temp);
    if (keep_matrix) {
        pvs_matrix_ = Array<u8>(tag_);
        pvs_matrix_.resize(static_cast<usize>(matrix_bytes));
    } else {
        scratch.resize(row_bytes_);
    }
    for (u32 c = 0; c < num_clusters_; ++c) {
        const u32 offset = row_offsets_[c];
        if (offset < table_end || offset >= visibility_.size()) {
            return make_error(ErrorCode::Corrupt, "gbsp: PVS row %u offset %u out of range", c, offset);
        }
        u8* out = keep_matrix ? pvs_matrix_.data() + static_cast<usize>(c) * row_bytes_ : scratch.data();
        if (!vis_decompress_row(visibility_, offset, out, row_bytes_)) {
            return make_error(ErrorCode::Corrupt, "gbsp: PVS row %u does not decode", c);
        }
        // Bits past num_clusters must be clear; clear them in the matrix so
        // popcounts and comparisons are exact.
        if (num_clusters_ & 7u) out[row_bytes_ - 1] &= static_cast<u8>((1u << (num_clusters_ & 7u)) - 1u);
    }
    if (!keep_matrix) {
        cache_rows_ = Array<u8>(tag_);
        cache_rows_.resize(static_cast<usize>(kPvsCacheRows) * row_bytes_);
        for (i32& cluster : cache_cluster_) cluster = -1;
        cache_next_ = 0;
    }
    return {};
}

// ---- Faces ----

u32 BspMap::face_layer_count(const Face& face) {
    u32 n = 0;
    while (n < kMaxLightStyles && face.styles[n] != kStyleUnused) ++n;
    return n;
}

Span<const u8> BspMap::face_lightmap_layer(u32 face, u32 layer) const {
    if (face >= faces_.size()) return {};
    const Face& f = faces_[face];
    if (f.lm_page < 0 || layer >= face_layer_count(f)) return {};
    const usize layer_bytes = static_cast<usize>(f.lm_w) * f.lm_h * 3u;
    return lightmaps_.subspan(f.lm_offset + layer * layer_bytes, layer_bytes);
}

// ---- Tree queries ----

i32 BspMap::leaf_for_point(Vec3 p) const {
    if (head_node_ < 0) return leafs_.empty() ? -1 : 0;
    i32 node = head_node_;
    // The tree was validated (no cycles, depth <= kMaxTreeDepth), so this loop
    // terminates; the counter is a second line of defence.
    for (u32 guard = 0; node >= 0 && guard <= kMaxTreeDepth; ++guard) {
        const Node& n = nodes_[static_cast<usize>(node)];
        const gbsp::Plane& pl = planes_[n.plane];
        const f32 d = pl.normal[0] * p.x + pl.normal[1] * p.y + pl.normal[2] * p.z - pl.dist;
        node = n.children[d >= 0.0f ? 0 : 1];
    }
    if (node >= 0) return -1;
    return -(node + 1);
}

i32 BspMap::cluster_for_point(Vec3 p) const {
    const i32 leaf = leaf_for_point(p);
    return leaf >= 0 ? leafs_[static_cast<usize>(leaf)].cluster : -1;
}

u32 BspMap::leaf_contents_for_point(Vec3 p) const {
    const i32 leaf = leaf_for_point(p);
    return leaf >= 0 ? leafs_[static_cast<usize>(leaf)].contents : kContentsSolid;
}

void BspMap::leafs_in_bounds(const Bounds& b, LeafCallback fn, void* user) const {
    if (head_node_ < 0) {
        if (!leafs_.empty()) fn(0, user);
        return;
    }
    // Depth-first with an explicit stack. Each level pushes at most one
    // deferred child, so depth + 1 entries suffice.
    i32 stack[kMaxTreeDepth + 2];
    u32 top = 0;
    stack[top++] = head_node_;
    while (top > 0) {
        i32 node = stack[--top];
        while (node >= 0) {
            const Node& n = nodes_[static_cast<usize>(node)];
            const gbsp::Plane& pl = planes_[n.plane];
            // Distance range of the box along the plane normal: the distances of its nearest and farthest corners,
            // summed in exactly the order leaf_for_point() uses.
            Vec3 lo, hi;
            for (usize k = 0; k < 3; ++k) {
                const bool positive = pl.normal[k] >= 0.0f;
                lo[k] = positive ? b.mins[k] : b.maxs[k];
                hi[k] = positive ? b.maxs[k] : b.mins[k];
            }
            const f32 dmin = pl.normal[0] * lo.x + pl.normal[1] * lo.y + pl.normal[2] * lo.z - pl.dist;
            const f32 dmax = pl.normal[0] * hi.x + pl.normal[1] * hi.y + pl.normal[2] * hi.z - pl.dist;
            if (dmin >= 0.0f) {
                node = n.children[0];
            } else if (dmax < 0.0f) {
                node = n.children[1];
            } else {
                if (top < kMaxTreeDepth + 2) stack[top++] = n.children[1];
                node = n.children[0];
            }
        }
        fn(-(node + 1), user);
    }
}

u32 BspMap::leafs_in_bounds(const Bounds& b, Span<i32> out) const {
    struct Ctx {
        Span<i32> out;
        u32 count;
    } ctx{out, 0};
    leafs_in_bounds(
        b,
        [](i32 leaf, void* user) {
            Ctx& c = *static_cast<Ctx*>(user);
            if (c.count < c.out.size()) c.out[c.count] = leaf;
            ++c.count;
        },
        &ctx);
    return ctx.count;
}

// ---- PVS ----

const u8* BspMap::decompress_cached_row(u32 cluster) const {
    for (u32 i = 0; i < kPvsCacheRows; ++i) {
        if (cache_cluster_[i] == static_cast<i32>(cluster))
            return cache_rows_.data() + static_cast<usize>(i) * row_bytes_;
    }
    const u32 slot = cache_next_;
    cache_next_ = (cache_next_ + 1) % kPvsCacheRows;
    u8* out = cache_rows_.data() + static_cast<usize>(slot) * row_bytes_;
    // Rows were validated at load, so decoding cannot fail here.
    if (!vis_decompress_row(visibility_, row_offsets_[cluster], out, row_bytes_)) {
        std::memcpy(out, all_visible_row_.data(), row_bytes_);
    }
    if (num_clusters_ & 7u) out[row_bytes_ - 1] &= static_cast<u8>((1u << (num_clusters_ & 7u)) - 1u);
    cache_cluster_[slot] = static_cast<i32>(cluster);
    return out;
}

const u8* BspMap::pvs_row(i32 cluster) const {
    static const u8 kEmptyRow[1] = {0};  // unloaded map: zero clusters
    if (all_visible_row_.empty()) return kEmptyRow;
    if (!has_vis_ || cluster < 0 || static_cast<u32>(cluster) >= num_clusters_) return all_visible_row_.data();
    if (!pvs_matrix_.empty()) return pvs_matrix_.data() + static_cast<usize>(cluster) * row_bytes_;
    return decompress_cached_row(static_cast<u32>(cluster));
}

bool BspMap::cluster_visible(i32 from, i32 to) const {
    if (!has_vis_) return true;
    if (from < 0 || to < 0 || static_cast<u32>(from) >= num_clusters_ || static_cast<u32>(to) >= num_clusters_)
        return true;
    const u8* row = pvs_row(from);
    return ((static_cast<u32>(row[static_cast<u32>(to) >> 3]) >> (static_cast<u32>(to) & 7u)) & 1u) != 0;
}

bool BspMap::bounds_visible_from(i32 cluster, const Bounds& b) const {
    if (!has_vis_ || cluster < 0 || static_cast<u32>(cluster) >= num_clusters_) return true;
    struct Ctx {
        const BspMap* map;
        const u8* row;
        bool visible;
    } ctx{this, pvs_row(cluster), false};
    leafs_in_bounds(
        b,
        [](i32 leaf, void* user) {
            Ctx& c = *static_cast<Ctx*>(user);
            if (c.visible) return;
            const i32 cl = c.map->leafs_[static_cast<usize>(leaf)].cluster;
            if (cl < 0) return;
            if ((c.row[static_cast<u32>(cl) >> 3] >> (static_cast<u32>(cl) & 7u)) & 1u) c.visible = true;
        },
        &ctx);
    return ctx.visible;
}

u32 BspMap::visible_cluster_count(i32 cluster) const {
    if (num_clusters_ == 0) return 0;
    return vis_count_bits(pvs_row(cluster), num_clusters_);
}

// ---- Models ----

Bounds BspMap::model_bounds(u32 model) const {
    if (model >= models_.size()) return Bounds();
    const Model& m = models_[model];
    return Bounds(Vec3(m.mins[0], m.mins[1], m.mins[2]), Vec3(m.maxs[0], m.maxs[1], m.maxs[2]));
}

Vec3 BspMap::model_origin(u32 model) const {
    if (model >= models_.size()) return Vec3();
    const Model& m = models_[model];
    return Vec3(m.origin[0], m.origin[1], m.origin[2]);
}

Span<const gbsp::Brush> BspMap::model_brushes(u32 model) const {
    if (model >= models_.size()) return {};
    return brushes_.subspan(models_[model].first_brush, models_[model].num_brushes);
}

}  // namespace grim
