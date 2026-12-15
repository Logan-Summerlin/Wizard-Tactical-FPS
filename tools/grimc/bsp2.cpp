// Reads and validates an ericw-tools BSP2 file with its BSPX lumps (see
// bsp2.h).
#include "tools/grimc/bsp2.h"

#include <cstring>

#include "engine/core/hash.h"

namespace grimc {

namespace {

constexpr int kNumLumps = 15;
constexpr size_t kHeaderSize = 4 + kNumLumps * 8;  // the magic, then the lump directory
enum : int {
    kEntities = 0,
    kPlanes,
    kTextures,
    kVertexes,
    kVisibility,
    kNodes,
    kTexInfo,
    kFaces,
    kLighting,
    kClipNodes,
    kLeafs,
    kMarkSurfaces,
    kEdges,
    kSurfEdges,
    kModels
};

struct Lump {
    i32 offset;
    i32 length;
};

struct LumpDirectory {
    Lump lumps[kNumLumps];
    size_t end_of_lumps;  // where the last standard lump ends: the BSPX directory is looked for after it
};

i32 rd_i32(const std::vector<u8>& b, size_t at) {
    i32 v;
    std::memcpy(&v, b.data() + at, 4);
    return v;
}

template <typename T>
std::vector<T> lump_array(const std::vector<u8>& bytes, const Lump& l, const char* what, const std::string& name) {
    if (l.length % static_cast<i32>(sizeof(T)) != 0) {
        fail("%s: %s lump size %d is not a multiple of %zu", name.c_str(), what, l.length, sizeof(T));
    }
    std::vector<T> out(static_cast<size_t>(l.length) / sizeof(T));
    if (!out.empty()) std::memcpy(out.data(), bytes.data() + l.offset, static_cast<size_t>(l.length));
    return out;
}

// Checks that the file starts with a BSP2 header.
void check_header(const std::vector<u8>& bytes, const std::string& name) {
    if (bytes.size() < kHeaderSize) fail("%s: file too small for a BSP header", name.c_str());
    if (std::memcmp(bytes.data(), "BSP2", 4) != 0) {
        fail("%s: not a BSP2 file (magic '%.4s'); compile with qbsp -bsp2", name.c_str(),
             reinterpret_cast<const char*>(bytes.data()));
    }
    if (bytes.size() > 0x7FFFFFFF) fail("%s: file too large", name.c_str());
}

// Reads the lump directory of the header; every lump must lie inside the file.
LumpDirectory read_lump_directory(const std::vector<u8>& bytes, const std::string& name) {
    LumpDirectory dir{};
    Lump* lumps = dir.lumps;
    size_t end_of_lumps = kHeaderSize;
    for (int i = 0; i < kNumLumps; ++i) {
        lumps[i].offset = rd_i32(bytes, 4 + static_cast<size_t>(i) * 8);
        lumps[i].length = rd_i32(bytes, 8 + static_cast<size_t>(i) * 8);
        if (lumps[i].offset < 0 || lumps[i].length < 0 ||
            static_cast<u64>(lumps[i].offset) + static_cast<u64>(lumps[i].length) > bytes.size()) {
            fail("%s: lump %d (offset %d, length %d) outside the file", name.c_str(), i, lumps[i].offset,
                 lumps[i].length);
        }
        end_of_lumps =
            std::max(end_of_lumps, static_cast<size_t>(lumps[i].offset) + static_cast<size_t>(lumps[i].length));
    }
    dir.end_of_lumps = end_of_lumps;
    return dir;
}

// Entities: the text without the NULs that pad the end of the lump.
std::string read_entities(const std::vector<u8>& bytes, const Lump& l, const std::string& name) {
    const char* text = reinterpret_cast<const char*>(bytes.data() + l.offset);
    size_t len = static_cast<size_t>(l.length);
    while (len > 0 && text[len - 1] == '\0') --len;
    std::string entities;
    entities.assign(text, len);
    if (entities.find('\0') != std::string::npos) fail("%s: NUL inside the entity lump", name.c_str());
    return entities;
}

std::vector<DVec3> read_vertices(const std::vector<u8>& bytes, const Lump& l, const std::string& name) {
    const std::vector<f32> v = lump_array<f32>(bytes, l, "vertexes", name);
    if (v.size() % 3 != 0) fail("%s: vertex lump is not a multiple of 12 bytes", name.c_str());
    std::vector<DVec3> vertices;
    vertices.reserve(v.size() / 3);
    for (size_t i = 0; i < v.size(); i += 3) {
        if (!std::isfinite(v[i]) || !std::isfinite(v[i + 1]) || !std::isfinite(v[i + 2])) {
            fail("%s: vertex %zu is not finite", name.c_str(), i / 3);
        }
        vertices.emplace_back(v[i], v[i + 1], v[i + 2]);
    }
    return vertices;
}

// Textures (miptex directory): the name and size of every entry. An entry without data (offset -1)
// keeps an empty name.
std::vector<Bsp2Miptex> read_miptex(const std::vector<u8>& bytes, const Lump& l, const std::string& name) {
    std::vector<Bsp2Miptex> miptex;
    if (l.length >= 4) {
        const size_t base = static_cast<size_t>(l.offset);
        const i32 count = rd_i32(bytes, base);
        if (count < 0 || static_cast<u64>(count) * 4 + 4 > static_cast<u64>(l.length)) {
            fail("%s: miptex count %d invalid", name.c_str(), count);
        }
        for (i32 i = 0; i < count; ++i) {
            const i32 ofs = rd_i32(bytes, base + 4 + static_cast<size_t>(i) * 4);
            Bsp2Miptex mt;
            if (ofs >= 0) {
                if (static_cast<u64>(ofs) + 24 > static_cast<u64>(l.length)) {
                    fail("%s: miptex %d header outside the lump", name.c_str(), i);
                }
                const char* raw = reinterpret_cast<const char*>(bytes.data() + base + static_cast<size_t>(ofs));
                size_t len = 0;
                while (len < 16 && raw[len] != '\0') ++len;
                mt.name = to_lower(std::string_view(raw, len));
                std::memcpy(&mt.width, raw + 16, 4);
                std::memcpy(&mt.height, raw + 20, 4);
                if (mt.width > 65535 || mt.height > 65535)
                    fail("%s: miptex '%s' size invalid", name.c_str(), mt.name.c_str());
            }
            miptex.push_back(mt);
        }
    }
    return miptex;
}

// Edges must reference vertices, surfedges must reference edges.
void validate_edges(const Bsp2File& bsp, const std::string& name) {
    const size_t nv = bsp.vertices.size();
    for (size_t i = 0; i < bsp.edges.size(); ++i) {
        if (bsp.edges[i] >= nv) fail("%s: edge %zu references vertex %u", name.c_str(), i / 2, bsp.edges[i]);
    }
    const size_t num_edges = bsp.edges.size() / 2;
    for (size_t i = 0; i < bsp.surfedges.size(); ++i) {
        const i64 e = bsp.surfedges[i];
        if (e == INT32_MIN || static_cast<u64>(e < 0 ? -e : e) >= num_edges) {
            fail("%s: surfedge %zu references edge %lld", name.c_str(), i, static_cast<long long>(e));
        }
    }
}

void validate_planes(const Bsp2File& bsp, const std::string& name) {
    for (size_t i = 0; i < bsp.planes.size(); ++i) {
        const Bsp2Plane& p = bsp.planes[i];
        if (!std::isfinite(p.normal[0]) || !std::isfinite(p.normal[1]) || !std::isfinite(p.normal[2]) ||
            !std::isfinite(p.dist)) {
            fail("%s: plane %zu is not finite", name.c_str(), i);
        }
        // Normals are copied into the .gbsp, whose loader requires unit length within this tolerance.
        const f32 len_sq = p.normal[0] * p.normal[0] + p.normal[1] * p.normal[1] + p.normal[2] * p.normal[2];
        if (!(len_sq >= 0.98f && len_sq <= 1.02f)) fail("%s: plane %zu normal is not unit length", name.c_str(), i);
    }
}

void validate_texinfo(const Bsp2File& bsp, const std::string& name) {
    for (size_t i = 0; i < bsp.texinfo.size(); ++i) {
        for (const auto& row : bsp.texinfo[i].vecs) {
            for (f32 v : row) {
                if (!std::isfinite(v)) fail("%s: texinfo %zu is not finite", name.c_str(), i);
            }
        }
    }
}

void validate_faces(const Bsp2File& bsp, const std::string& name) {
    for (size_t i = 0; i < bsp.faces.size(); ++i) {
        const Bsp2Face& f = bsp.faces[i];
        if (f.plane < 0 || static_cast<size_t>(f.plane) >= bsp.planes.size())
            fail("%s: face %zu plane", name.c_str(), i);
        if (f.side != 0 && f.side != 1) fail("%s: face %zu side %d", name.c_str(), i, f.side);
        if (f.num_edges < 3 || f.num_edges > 4096 || f.first_edge < 0 ||
            static_cast<u64>(f.first_edge) + static_cast<u64>(f.num_edges) > bsp.surfedges.size()) {
            fail("%s: face %zu edge range invalid", name.c_str(), i);
        }
        if (f.texinfo < 0 || static_cast<size_t>(f.texinfo) >= bsp.texinfo.size()) {
            fail("%s: face %zu texinfo %d", name.c_str(), i, f.texinfo);
        }
    }
}

// Bounds and origins are copied into the .gbsp, whose loader rejects non-finite values.
bool finite3(const f32 v[3]) { return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]); }

void validate_nodes(const Bsp2File& bsp, const std::string& name) {
    for (size_t i = 0; i < bsp.nodes.size(); ++i) {
        const Bsp2Node& n = bsp.nodes[i];
        if (n.plane < 0 || static_cast<size_t>(n.plane) >= bsp.planes.size())
            fail("%s: node %zu plane", name.c_str(), i);
        if (!finite3(n.mins) || !finite3(n.maxs)) fail("%s: node %zu bounds are not finite", name.c_str(), i);
        for (const i64 child : n.children) {
            if (child >= 0 ? static_cast<size_t>(child) >= bsp.nodes.size()
                           : static_cast<u64>(-(child + 1)) >= bsp.leafs.size()) {
                fail("%s: node %zu child %lld out of range", name.c_str(), i, static_cast<long long>(child));
            }
        }
        if (static_cast<u64>(n.first_face) + n.num_faces > bsp.faces.size())
            fail("%s: node %zu faces", name.c_str(), i);
    }
}

// Leafs, and the marksurfaces (face indices) their ranges point into.
void validate_leafs(const Bsp2File& bsp, const std::string& name) {
    for (size_t i = 0; i < bsp.leafs.size(); ++i) {
        const Bsp2Leaf& l = bsp.leafs[i];
        if (!finite3(l.mins) || !finite3(l.maxs)) fail("%s: leaf %zu bounds are not finite", name.c_str(), i);
        if (static_cast<u64>(l.first_mark) + l.num_marks > bsp.marksurfaces.size()) {
            fail("%s: leaf %zu marksurface range", name.c_str(), i);
        }
    }
    for (size_t i = 0; i < bsp.marksurfaces.size(); ++i) {
        if (bsp.marksurfaces[i] >= bsp.faces.size()) fail("%s: marksurface %zu", name.c_str(), i);
    }
}

void validate_models(const Bsp2File& bsp, const std::string& name) {
    if (bsp.models.empty()) fail("%s: no models", name.c_str());
    for (size_t i = 0; i < bsp.models.size(); ++i) {
        const Bsp2Model& m = bsp.models[i];
        if (!finite3(m.mins) || !finite3(m.maxs) || !finite3(m.origin)) {
            fail("%s: model %zu bounds or origin are not finite", name.c_str(), i);
        }
        if (m.first_face < 0 || m.num_faces < 0 ||
            static_cast<u64>(m.first_face) + static_cast<u64>(m.num_faces) > bsp.faces.size()) {
            fail("%s: model %zu face range", name.c_str(), i);
        }
        const i64 head = m.headnode[0];
        if (head >= 0 ? static_cast<size_t>(head) >= bsp.nodes.size()
                      : static_cast<u64>(-(head + 1)) >= bsp.leafs.size()) {
            fail("%s: model %zu head node %lld", name.c_str(), i, static_cast<long long>(head));
        }
        if (m.visleafs < 0 || static_cast<size_t>(m.visleafs) >= bsp.leafs.size() + 1) {
            fail("%s: model %zu visleafs %d", name.c_str(), i, m.visleafs);
        }
    }
}

// Cross-index validation: every index, range and number the converter follows or copies.
void validate_cross_indices(const Bsp2File& bsp, const std::string& name) {
    validate_edges(bsp, name);
    validate_planes(bsp, name);
    validate_texinfo(bsp, name);
    validate_faces(bsp, name);
    validate_nodes(bsp, name);
    validate_leafs(bsp, name);
    validate_models(bsp, name);
}

// BSPX directory after the standard lumps: records the names of its lumps in *bsp and keeps the
// RGBLIGHTING data. A file without the directory is left as it is.
void read_bspx(const std::vector<u8>& bytes, size_t end_of_lumps, const std::string& name, Bsp2File* bsp) {
    size_t pos = (end_of_lumps + 3) & ~static_cast<size_t>(3);
    size_t bspx_at = std::string::npos;
    for (size_t p = pos; p + 8 <= bytes.size(); p += 4) {
        if (std::memcmp(bytes.data() + p, "BSPX", 4) == 0) {
            bspx_at = p;
            break;
        }
    }
    if (bspx_at != std::string::npos) {
        const i32 count = rd_i32(bytes, bspx_at + 4);
        if (count < 0 || count > 1024 || bspx_at + 8 + static_cast<size_t>(count) * 32 > bytes.size()) {
            fail("%s: BSPX directory invalid", name.c_str());
        }
        for (i32 i = 0; i < count; ++i) {
            const size_t e = bspx_at + 8 + static_cast<size_t>(i) * 32;
            const char* raw = reinterpret_cast<const char*>(bytes.data() + e);
            size_t len = 0;
            while (len < 24 && raw[len] != '\0') ++len;
            const std::string lump(raw, len);
            const i32 ofs = rd_i32(bytes, e + 24);
            const i32 size = rd_i32(bytes, e + 28);
            if (ofs < 0 || size < 0 || static_cast<u64>(ofs) + static_cast<u64>(size) > bytes.size()) {
                fail("%s: BSPX lump '%s' outside the file", name.c_str(), lump.c_str());
            }
            bsp->bspx_lumps.push_back(lump);
            if (lump == "RGBLIGHTING") {
                bsp->rgb_lighting.assign(bytes.begin() + ofs, bytes.begin() + ofs + size);
                bsp->has_rgb = true;
            }
        }
    }
}

}  // namespace

Bsp2File read_bsp2(const std::vector<u8>& bytes, const std::string& name) {
    Bsp2File bsp;
    check_header(bytes, name);
    bsp.checksum = grim::hash_bytes(bytes.data(), bytes.size());
    const LumpDirectory dir = read_lump_directory(bytes, name);
    const Lump* lumps = dir.lumps;

    bsp.entities = read_entities(bytes, lumps[kEntities], name);
    bsp.planes = lump_array<Bsp2Plane>(bytes, lumps[kPlanes], "planes", name);
    bsp.vertices = read_vertices(bytes, lumps[kVertexes], name);
    bsp.visibility.assign(bytes.begin() + lumps[kVisibility].offset,
                          bytes.begin() + lumps[kVisibility].offset + lumps[kVisibility].length);
    bsp.nodes = lump_array<Bsp2Node>(bytes, lumps[kNodes], "nodes", name);
    bsp.texinfo = lump_array<Bsp2TexInfo>(bytes, lumps[kTexInfo], "texinfo", name);
    bsp.faces = lump_array<Bsp2Face>(bytes, lumps[kFaces], "faces", name);
    bsp.lighting.assign(bytes.begin() + lumps[kLighting].offset,
                        bytes.begin() + lumps[kLighting].offset + lumps[kLighting].length);
    bsp.leafs = lump_array<Bsp2Leaf>(bytes, lumps[kLeafs], "leafs", name);
    bsp.marksurfaces = lump_array<u32>(bytes, lumps[kMarkSurfaces], "marksurfaces", name);
    bsp.edges = lump_array<u32>(bytes, lumps[kEdges], "edges", name);
    if (bsp.edges.size() % 2 != 0) fail("%s: edge lump is not a multiple of 8 bytes", name.c_str());
    bsp.surfedges = lump_array<i32>(bytes, lumps[kSurfEdges], "surfedges", name);
    bsp.models = lump_array<Bsp2Model>(bytes, lumps[kModels], "models", name);
    bsp.miptex = read_miptex(bytes, lumps[kTextures], name);

    validate_cross_indices(bsp, name);
    read_bspx(bytes, dir.end_of_lumps, name, &bsp);
    return bsp;
}

Bsp2File load_bsp2(const fs::path& path) { return read_bsp2(read_file(path), path.string()); }

void load_lit_file(Bsp2File& bsp, const fs::path& path) {
    const std::vector<u8> bytes = read_file(path);
    if (bytes.size() < 8 || std::memcmp(bytes.data(), "QLIT", 4) != 0)
        fail("%s: not a .lit file", path.string().c_str());
    const i32 version = rd_i32(bytes, 4);
    if (version != 1) fail("%s: unsupported .lit version %d", path.string().c_str(), version);
    bsp.rgb_lighting.assign(bytes.begin() + 8, bytes.end());
    bsp.has_rgb = true;
}

std::vector<u32> Bsp2File::face_vertices(const Bsp2Face& f) const {
    std::vector<u32> out;
    out.reserve(static_cast<size_t>(f.num_edges));
    for (i32 k = 0; k < f.num_edges; ++k) {
        const i32 se = surfedges[static_cast<size_t>(f.first_edge) + static_cast<size_t>(k)];
        const u32 v = se >= 0 ? edges[static_cast<size_t>(se) * 2] : edges[static_cast<size_t>(-se) * 2 + 1];
        out.push_back(v);
    }
    return out;
}

bool q1_decompress_vis(const std::vector<u8>& vis, size_t offset, u8* out, u32 row_bytes) {
    u32 o = 0;
    size_t i = offset;
    while (o < row_bytes) {
        if (i >= vis.size()) return false;
        const u8 b = vis[i++];
        if (b) {
            out[o++] = b;
            continue;
        }
        if (i >= vis.size()) return false;
        u32 run = vis[i++];
        if (run > row_bytes - o) run = row_bytes - o;
        std::memset(out + o, 0, run);
        o += run;
    }
    return true;
}

}  // namespace grimc
