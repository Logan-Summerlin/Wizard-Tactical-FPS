// modelc: glTF + .gqc -> .gmdl compilation (see modelc.h).
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

#include "cgltf.h"
#include "engine/anim/anim.h"
#include "engine/anim/model.h"
#include "engine/core/math.h"
#include "engine/formats/gmdl.h"
#include "meshoptimizer.h"
#include "tools/modelc/modelc.h"

namespace modelc {

namespace fsys = std::filesystem;

namespace {

// ---------------------------------------------------------------------------
// glTF access
// ---------------------------------------------------------------------------

struct GltfFile {
    cgltf_data* data = nullptr;
    GltfFile() = default;
    GltfFile(const GltfFile&) = delete;
    GltfFile& operator=(const GltfFile&) = delete;
    ~GltfFile() {
        if (data) cgltf_free(data);
    }
};

const char* cgltf_result_text(cgltf_result r) {
    switch (r) {
        case cgltf_result_success: return "success";
        case cgltf_result_data_too_short: return "data too short";
        case cgltf_result_unknown_format: return "unknown format";
        case cgltf_result_invalid_json: return "invalid JSON";
        case cgltf_result_invalid_gltf: return "invalid glTF";
        case cgltf_result_invalid_options: return "invalid options";
        case cgltf_result_file_not_found: return "file not found";
        case cgltf_result_io_error: return "I/O error";
        case cgltf_result_out_of_memory: return "out of memory";
        case cgltf_result_legacy_gltf: return "legacy glTF 1.0";
        default: return "error";
    }
}

void load_gltf(const std::string& path, GltfFile& out) {
    cgltf_options options{};
    cgltf_result r = cgltf_parse_file(&options, path.c_str(), &out.data);
    if (r != cgltf_result_success) throw Error(path + ": cannot parse glTF (" + cgltf_result_text(r) + ")");
    r = cgltf_load_buffers(&options, out.data, path.c_str());
    if (r != cgltf_result_success) throw Error(path + ": cannot load buffers (" + cgltf_result_text(r) + ")");
    r = cgltf_validate(out.data);
    if (r != cgltf_result_success) throw Error(path + ": glTF validation failed (" + cgltf_result_text(r) + ")");
}

std::string name_of(const char* name) { return name ? std::string(name) : std::string(); }

// Reads an accessor as doubles (normalised integers are converted, sparse
// accessors resolved by cgltf). Every value must be finite.
std::vector<double> read_floats(const cgltf_accessor* a, size_t components, const std::string& what) {
    if (!a) throw Error(what + ": missing accessor");
    const size_t comps = cgltf_num_components(a->type);
    if (comps != components) {
        throw Error(what + ": expected " + std::to_string(components) + " components, got " + std::to_string(comps));
    }
    std::vector<float> tmp(a->count * comps);
    if (!tmp.empty() && cgltf_accessor_unpack_floats(a, tmp.data(), tmp.size()) != tmp.size()) {
        throw Error(what + ": cannot read accessor data");
    }
    std::vector<double> out(tmp.size());
    for (size_t i = 0; i < tmp.size(); ++i) {
        if (!std::isfinite(tmp[i])) throw Error(what + ": non-finite value");
        out[i] = tmp[i];
    }
    return out;
}

DAffine node_local(const cgltf_node* n) {
    if (n->has_matrix) return DAffine::from_gltf_matrix(n->matrix);
    const DVec3 t = n->has_translation ? DVec3(n->translation[0], n->translation[1], n->translation[2]) : DVec3();
    const DQuat r = n->has_rotation ? DQuat(n->rotation[0], n->rotation[1], n->rotation[2], n->rotation[3]) : DQuat();
    const DVec3 s = n->has_scale ? DVec3(n->scale[0], n->scale[1], n->scale[2]) : DVec3(1, 1, 1);
    return DAffine::from_trs(t, r, s);
}

DAffine node_world(const cgltf_node* n) {
    DAffine m = node_local(n);
    for (const cgltf_node* p = n->parent; p; p = p->parent) m = node_local(p) * m;
    return m;
}

// Rest TRS of a node (matrices are decomposed).
void node_rest_trs(const cgltf_node* n, DVec3* t, DQuat* r, DVec3* s) {
    if (n->has_matrix) {
        decompose(node_local(n), t, r, s);
        return;
    }
    *t = n->has_translation ? DVec3(n->translation[0], n->translation[1], n->translation[2]) : DVec3();
    *r = n->has_rotation ? normalize(DQuat(n->rotation[0], n->rotation[1], n->rotation[2], n->rotation[3])) : DQuat();
    *s = n->has_scale ? DVec3(n->scale[0], n->scale[1], n->scale[2]) : DVec3(1, 1, 1);
}

bool is_identity(const DAffine& m, double eps = 1e-9) { return max_abs_diff(m, DAffine(), false) <= eps &&
                                                               max_abs_diff(m, DAffine(), true) <= eps; }

// ---------------------------------------------------------------------------
// Axis conversion glTF (+Y up, +Z forward, +X left; metres) -> engine
// (+X forward, +Y left, +Z up; inches): engine = scale * C * gltf with
// C = [[0,0,1],[1,0,0],[0,1,0]], a proper rotation (det +1).
// ---------------------------------------------------------------------------

struct AxisConv {
    double s = 1.0;
    DVec3 point(DVec3 g) const { return {g.z * s, g.x * s, g.y * s}; }
    DVec3 dir(DVec3 g) const { return {g.z, g.x, g.y}; }
    DVec3 scale3(DVec3 g) const { return {g.z, g.x, g.y}; }
    DQuat quat(const DQuat& q) const { return {q.z, q.x, q.y, q.w}; }
    // A * M * A^-1 for A = s * C.
    DAffine affine(const DAffine& g) const {
        static const int p[3] = {2, 0, 1};
        DAffine r;
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) r.m[i][j] = g.m[p[i]][p[j]];
        }
        const DVec3 t = point(g.translation_part());
        r.m[0][3] = t.x;
        r.m[1][3] = t.y;
        r.m[2][3] = t.z;
        return r;
    }
};

// ---------------------------------------------------------------------------
// Skeleton
// ---------------------------------------------------------------------------

struct BoneInfo {
    std::string name;
    int parent = -1;
    const cgltf_node* node = nullptr;
    size_t joint = 0;               // index in skin->joints
    DAffine prefix;                 // glTF transforms of non-joint nodes between the parent joint and this node
    bool prefix_identity = true;
    DVec3 t, s{1, 1, 1};            // engine local bind
    DQuat r;
    DAffine model_bind;             // engine model space at bind
    DAffine inv_bind;
};

struct Skeleton {
    const cgltf_skin* skin = nullptr;
    std::vector<BoneInfo> bones;
    std::vector<int> joint_to_bone;            // skin joint index -> bone
    std::map<const cgltf_node*, int> node_to_bone;

    int bone_of_node(const cgltf_node* n) const {
        auto it = node_to_bone.find(n);
        return it == node_to_bone.end() ? -1 : it->second;
    }
    int find(const std::string& name) const {
        for (size_t i = 0; i < bones.size(); ++i) {
            if (bones[i].name == name) return static_cast<int>(i);
        }
        return -1;
    }
    // Nearest ancestor (or self) of `n` that is a bone, or -1.
    int nearest_bone(const cgltf_node* n) const {
        for (; n; n = n->parent) {
            const int b = bone_of_node(n);
            if (b >= 0) return b;
        }
        return -1;
    }
};

// Engine-space local transform of a bone for glTF local TRS (t, r, s).
void bone_local_engine(const BoneInfo& b, const AxisConv& conv, DVec3 t, DQuat r, DVec3 s, DVec3* et, DQuat* er,
                       DVec3* es) {
    if (b.prefix_identity) {
        *et = conv.point(t);
        *er = normalize(conv.quat(r));
        *es = conv.scale3(s);
        return;
    }
    decompose(conv.affine(b.prefix * DAffine::from_trs(t, r, s)), et, er, es);
}

void compute_model_binds(Skeleton& sk) {
    for (BoneInfo& b : sk.bones) {
        const DAffine local = DAffine::from_trs(b.t, b.r, b.s);
        b.model_bind = b.parent >= 0 ? sk.bones[static_cast<size_t>(b.parent)].model_bind * local : local;
        if (!inverse(b.model_bind, &b.inv_bind)) throw Error("bone '" + b.name + "' has a singular bind transform");
    }
}

Skeleton build_skeleton(const cgltf_skin* skin, const AxisConv& conv, std::vector<std::string>& warnings) {
    Skeleton sk;
    sk.skin = skin;
    const size_t n = skin->joints_count;
    if (n == 0) throw Error("skin '" + name_of(skin->name) + "' has no joints");
    if (n > grim::gmdl::kMaxBones) {
        throw Error("skin has " + std::to_string(n) + " joints (max " + std::to_string(grim::gmdl::kMaxBones) + ")");
    }
    std::map<const cgltf_node*, size_t> joint_index;
    for (size_t j = 0; j < n; ++j) {
        if (!joint_index.emplace(skin->joints[j], j).second) throw Error("skin lists a joint twice");
    }
    // Parent joint and prefix transform of each joint.
    std::vector<int> parent_joint(n, -1);
    std::vector<DAffine> prefix(n);
    for (size_t j = 0; j < n; ++j) {
        DAffine pre;
        const cgltf_node* p = skin->joints[j]->parent;
        while (p && joint_index.find(p) == joint_index.end()) {
            pre = node_local(p) * pre;
            p = p->parent;
        }
        if (p) parent_joint[j] = static_cast<int>(joint_index[p]);
        prefix[j] = pre;
    }
    // Order: parents precede children, otherwise keep the skin order.
    std::vector<int> order;
    std::vector<bool> placed(n, false);
    while (order.size() < n) {
        bool progress = false;
        for (size_t j = 0; j < n; ++j) {
            if (placed[j]) continue;
            if (parent_joint[j] < 0 || placed[static_cast<size_t>(parent_joint[j])]) {
                placed[j] = true;
                order.push_back(static_cast<int>(j));
                progress = true;
            }
        }
        if (!progress) throw Error("skin joint hierarchy has a cycle");
    }
    sk.joint_to_bone.assign(n, -1);
    for (size_t b = 0; b < n; ++b) sk.joint_to_bone[static_cast<size_t>(order[b])] = static_cast<int>(b);
    sk.bones.resize(n);
    for (size_t b = 0; b < n; ++b) {
        const size_t j = static_cast<size_t>(order[b]);
        BoneInfo& bone = sk.bones[b];
        bone.node = skin->joints[j];
        bone.joint = j;
        bone.name = name_of(bone.node->name);
        if (bone.name.empty()) bone.name = "joint" + std::to_string(j);
        if (bone.name.size() >= sizeof(grim::gmdl::Bone::name)) {
            throw Error("joint name '" + bone.name + "' is longer than 31 characters");
        }
        bone.parent = parent_joint[j] >= 0 ? sk.joint_to_bone[static_cast<size_t>(parent_joint[j])] : -1;
        bone.prefix = prefix[j];
        bone.prefix_identity = is_identity(prefix[j]);
        sk.node_to_bone[bone.node] = static_cast<int>(b);
        DVec3 t, s;
        DQuat r;
        node_rest_trs(bone.node, &t, &r, &s);
        bone_local_engine(bone, conv, t, r, s, &bone.t, &bone.r, &bone.s);
    }
    for (size_t a = 0; a < n; ++a) {
        for (size_t b = a + 1; b < n; ++b) {
            if (sk.bones[a].name == sk.bones[b].name) warnings.push_back("duplicate joint name '" + sk.bones[a].name + "'");
        }
    }
    compute_model_binds(sk);

    // Verify the glTF inverse bind matrices against the rest pose.
    if (skin->inverse_bind_matrices) {
        const std::vector<double> ibm = read_floats(skin->inverse_bind_matrices, 16, "inverseBindMatrices");
        if (ibm.size() != n * 16) throw Error("inverseBindMatrices count does not match the joint count");
        bool mismatch = false;
        std::vector<DAffine> gltf_ibm(sk.bones.size());
        for (size_t b = 0; b < sk.bones.size(); ++b) {
            float m16[16];
            for (int k = 0; k < 16; ++k) m16[k] = static_cast<float>(ibm[sk.bones[b].joint * 16 + static_cast<size_t>(k)]);
            gltf_ibm[b] = conv.affine(DAffine::from_gltf_matrix(m16));
            const double rot_err = max_abs_diff(gltf_ibm[b], sk.bones[b].inv_bind, false);
            const double trans_tol = 1e-3 + 1e-5 * length(sk.bones[b].inv_bind.translation_part());
            const double trans_err = max_abs_diff(gltf_ibm[b], sk.bones[b].inv_bind, true);
            if (rot_err > 1e-4 || trans_err > trans_tol) {
                std::ostringstream w;
                w << "joint '" << sk.bones[b].name << "': glTF inverse bind matrix differs from the rest pose (rotation "
                  << rot_err << ", translation " << trans_err << " units)";
                warnings.push_back(w.str());
                mismatch = true;
            }
        }
        if (mismatch) {
            // The vertices were bound with the glTF matrices: derive the bind
            // pose from them so the bind pose reproduces the mesh.
            warnings.push_back("using the glTF inverse bind matrices as the bind pose");
            std::vector<DAffine> model_bind(sk.bones.size());
            for (size_t b = 0; b < sk.bones.size(); ++b) {
                if (!inverse(gltf_ibm[b], &model_bind[b])) throw Error("singular inverse bind matrix");
            }
            for (size_t b = 0; b < sk.bones.size(); ++b) {
                BoneInfo& bone = sk.bones[b];
                DAffine local = model_bind[b];
                if (bone.parent >= 0) {
                    DAffine parent_inv;
                    inverse(model_bind[static_cast<size_t>(bone.parent)], &parent_inv);
                    local = parent_inv * model_bind[b];
                }
                if (decompose(local, &bone.t, &bone.r, &bone.s) > 1e-4) {
                    warnings.push_back("joint '" + bone.name + "': bind matrix has shear (removed)");
                }
            }
            compute_model_binds(sk);
        }
    }
    return sk;
}

// ---------------------------------------------------------------------------
// Geometry
// ---------------------------------------------------------------------------

struct SrcVertex {
    DVec3 pos;      // engine model space
    DVec3 normal;
    double uv[2] = {0, 0};
    uint8_t bones[2] = {0, 0};
    uint8_t weights[2] = {255, 0};
};

struct Group {
    std::string material;
    std::vector<SrcVertex> vertices;
    std::vector<uint32_t> indices;
};

struct LodBuild {
    std::vector<Group> groups;
    double screen_height = 0.0;
};

struct MeshInstance {
    const cgltf_mesh* mesh = nullptr;
    const cgltf_node* node = nullptr;   // may be null (mesh not placed in the scene)
};

Group& group_for(LodBuild& lod, const std::string& material) {
    for (Group& g : lod.groups) {
        if (g.material == material) return g;
    }
    lod.groups.push_back(Group{});
    lod.groups.back().material = material;
    return lod.groups.back();
}

// Triangle list indices of a primitive (strips and fans are converted).
std::vector<uint32_t> primitive_triangles(const cgltf_primitive& prim, size_t vertex_count, const std::string& what) {
    std::vector<uint32_t> raw;
    if (prim.indices) {
        raw.resize(prim.indices->count);
        if (!raw.empty() &&
            cgltf_accessor_unpack_indices(prim.indices, raw.data(), sizeof(uint32_t), raw.size()) != raw.size()) {
            throw Error(what + ": cannot read indices");
        }
        for (uint32_t i : raw) {
            if (i >= vertex_count) throw Error(what + ": index " + std::to_string(i) + " out of range");
        }
    } else {
        raw.resize(vertex_count);
        for (size_t i = 0; i < vertex_count; ++i) raw[i] = static_cast<uint32_t>(i);
    }
    std::vector<uint32_t> tri;
    switch (prim.type) {
        case cgltf_primitive_type_triangles:
            if (raw.size() % 3 != 0) throw Error(what + ": index count is not a multiple of 3");
            return raw;
        case cgltf_primitive_type_triangle_strip:
            for (size_t i = 2; i < raw.size(); ++i) {
                if (i % 2 == 0) {
                    tri.insert(tri.end(), {raw[i - 2], raw[i - 1], raw[i]});
                } else {
                    tri.insert(tri.end(), {raw[i - 1], raw[i - 2], raw[i]});
                }
            }
            return tri;
        case cgltf_primitive_type_triangle_fan:
            for (size_t i = 2; i < raw.size(); ++i) tri.insert(tri.end(), {raw[i - 1], raw[i], raw[0]});
            return tri;
        default:
            return {};
    }
}

// Appends one primitive instance to its material group.
void add_primitive(const cgltf_primitive& prim, const MeshInstance& inst, const Skeleton* sk, const AxisConv& conv,
                   LodBuild& lod, std::vector<std::string>& warnings, const std::string& what) {
    if (prim.type != cgltf_primitive_type_triangles && prim.type != cgltf_primitive_type_triangle_strip &&
        prim.type != cgltf_primitive_type_triangle_fan) {
        warnings.push_back(what + ": non-triangle primitive skipped");
        return;
    }
    const cgltf_accessor* pos = nullptr;
    const cgltf_accessor* nrm = nullptr;
    const cgltf_accessor* uv = nullptr;
    const cgltf_accessor* joints[2] = {nullptr, nullptr};
    const cgltf_accessor* weights[2] = {nullptr, nullptr};
    for (size_t i = 0; i < prim.attributes_count; ++i) {
        const cgltf_attribute& a = prim.attributes[i];
        switch (a.type) {
            case cgltf_attribute_type_position: pos = a.data; break;
            case cgltf_attribute_type_normal: nrm = a.data; break;
            case cgltf_attribute_type_texcoord:
                if (a.index == 0) uv = a.data;
                break;
            case cgltf_attribute_type_joints:
                if (a.index >= 0 && a.index < 2) joints[a.index] = a.data;
                break;
            case cgltf_attribute_type_weights:
                if (a.index >= 0 && a.index < 2) weights[a.index] = a.data;
                break;
            default: break;
        }
    }
    if (!pos) throw Error(what + ": primitive has no POSITION");
    const size_t count = pos->count;
    const std::vector<double> p = read_floats(pos, 3, what + " POSITION");
    std::vector<double> n, t;
    if (nrm) {
        if (nrm->count != count) throw Error(what + ": NORMAL count mismatch");
        n = read_floats(nrm, 3, what + " NORMAL");
    }
    if (uv) {
        if (uv->count != count) throw Error(what + ": TEXCOORD_0 count mismatch");
        t = read_floats(uv, 2, what + " TEXCOORD_0");
    }
    std::vector<uint32_t> tris = primitive_triangles(prim, count, what);
    if (tris.empty()) return;

    const bool skinned_prim = sk && inst.node && inst.node->skin == sk->skin && joints[0] && weights[0];
    // Rigid geometry is placed by its node's world transform.
    DAffine world;
    if (!skinned_prim && inst.node) world = node_world(inst.node);
    DAffine normal_matrix;  // inverse transpose of world's 3x3
    {
        DAffine inv;
        if (!inverse(world, &inv)) throw Error(what + ": singular node transform");
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 3; ++c) normal_matrix.m[r][c] = inv.m[c][r];
        }
    }
    const bool flip = world.det3() < 0.0;

    // Rigid parts of a skinned model follow their nearest ancestor joint.
    int rigid_bone = 0;
    if (sk && !skinned_prim) {
        rigid_bone = inst.node ? sk->nearest_bone(inst.node) : -1;
        if (rigid_bone < 0) {
            warnings.push_back(what + ": rigid mesh in a skinned model has no joint ancestor; bound to bone 0");
            rigid_bone = 0;
        }
    }

    std::vector<double> jv[2], wv[2];
    if (skinned_prim) {
        for (int s = 0; s < 2; ++s) {
            if (!joints[s] || !weights[s]) continue;
            if (joints[s]->count != count || weights[s]->count != count) throw Error(what + ": skin attribute count mismatch");
            jv[s] = read_floats(joints[s], 4, what + " JOINTS");
            wv[s] = read_floats(weights[s], 4, what + " WEIGHTS");
        }
    }

    const std::string material = prim.material && prim.material->name && prim.material->name[0]
                                     ? std::string(prim.material->name)
                                     : std::string("default");
    Group& g = group_for(lod, material);
    const uint32_t base = static_cast<uint32_t>(g.vertices.size());
    bool warned_weights = false;
    for (size_t i = 0; i < count; ++i) {
        SrcVertex v;
        const DVec3 gp(p[i * 3], p[i * 3 + 1], p[i * 3 + 2]);
        v.pos = conv.point(skinned_prim ? gp : world.transform_point(gp));
        if (nrm) {
            const DVec3 gn(n[i * 3], n[i * 3 + 1], n[i * 3 + 2]);
            v.normal = normalize(conv.dir(skinned_prim ? gn : normal_matrix.transform_vector(gn)));
        }
        if (uv) {
            v.uv[0] = t[i * 2];
            v.uv[1] = t[i * 2 + 1];
        }
        if (skinned_prim) {
            // Up to 8 influences; keep the two strongest.
            std::pair<double, int> inf[8];
            int ninf = 0;
            for (int s = 0; s < 2; ++s) {
                if (jv[s].empty()) continue;
                for (int k = 0; k < 4; ++k) {
                    const double w = wv[s][i * 4 + static_cast<size_t>(k)];
                    const double jf = jv[s][i * 4 + static_cast<size_t>(k)];
                    if (!(w > 0.0)) continue;
                    if (jf < 0.0 || jf >= static_cast<double>(sk->joint_to_bone.size()) || jf != std::floor(jf)) {
                        throw Error(what + ": joint index out of range");
                    }
                    inf[ninf++] = {w, sk->joint_to_bone[static_cast<size_t>(jf)]};
                }
            }
            // Strongest first (ties: lower bone first); insertion sort of <= 8 items.
            for (int a = 1; a < ninf; ++a) {
                const std::pair<double, int> item = inf[a];
                int b = a - 1;
                while (b >= 0 && (item.first > inf[b].first || (item.first == inf[b].first && item.second < inf[b].second))) {
                    inf[b + 1] = inf[b];
                    --b;
                }
                inf[b + 1] = item;
            }
            if (ninf == 0) {
                if (!warned_weights) warnings.push_back(what + ": vertices without skin weights bound to bone 0");
                warned_weights = true;
                v.bones[0] = v.bones[1] = 0;
                v.weights[0] = 255;
                v.weights[1] = 0;
            } else if (ninf == 1 || inf[0].second == inf[1].second) {
                v.bones[0] = v.bones[1] = static_cast<uint8_t>(inf[0].second);
                v.weights[0] = 255;
                v.weights[1] = 0;
            } else {
                const double w0 = inf[0].first / (inf[0].first + inf[1].first);
                const long q0 = std::lround(w0 * 255.0);
                v.bones[0] = static_cast<uint8_t>(inf[0].second);
                v.bones[1] = static_cast<uint8_t>(q0 >= 255 ? inf[0].second : inf[1].second);
                v.weights[0] = static_cast<uint8_t>(std::min(255L, q0));
                v.weights[1] = static_cast<uint8_t>(255 - v.weights[0]);
            }
        } else {
            v.bones[0] = v.bones[1] = static_cast<uint8_t>(rigid_bone);
        }
        g.vertices.push_back(v);
    }
    if (!nrm) {
        // Area-weighted smooth normals over this primitive.
        std::vector<DVec3> acc(count);
        for (size_t k = 0; k + 2 < tris.size(); k += 3) {
            const DVec3 a = g.vertices[base + tris[k]].pos, b = g.vertices[base + tris[k + 1]].pos,
                        c = g.vertices[base + tris[k + 2]].pos;
            DVec3 fn = cross(b - a, c - a);
            if (flip) fn = -fn;
            for (int e = 0; e < 3; ++e) acc[tris[k + static_cast<size_t>(e)]] = acc[tris[k + static_cast<size_t>(e)]] + fn;
        }
        for (size_t i = 0; i < count; ++i) g.vertices[base + i].normal = normalize(acc[i]);
        warnings.push_back(what + ": no NORMAL attribute; generated smooth normals");
    }
    for (size_t k = 0; k + 2 < tris.size(); k += 3) {
        if (flip) {
            g.indices.insert(g.indices.end(), {base + tris[k], base + tris[k + 2], base + tris[k + 1]});
        } else {
            g.indices.insert(g.indices.end(), {base + tris[k], base + tris[k + 1], base + tris[k + 2]});
        }
    }
}

// Octahedral encoding with the best of the four snorm16 roundings.
void encode_oct(DVec3 n, int16_t out[2]) {
    n = normalize(n);
    const double l1 = std::fabs(n.x) + std::fabs(n.y) + std::fabs(n.z);
    double ox = n.x / l1, oy = n.y / l1;
    if (n.z < 0.0) {
        const double x = ox;
        ox = (1.0 - std::fabs(oy)) * (x >= 0.0 ? 1.0 : -1.0);
        oy = (1.0 - std::fabs(x)) * (oy >= 0.0 ? 1.0 : -1.0);
    }
    const double fx = std::clamp(ox, -1.0, 1.0) * 32767.0, fy = std::clamp(oy, -1.0, 1.0) * 32767.0;
    double best = -2.0;
    for (int cx = 0; cx < 2; ++cx) {
        for (int cy = 0; cy < 2; ++cy) {
            const double qx = std::clamp(cx ? std::ceil(fx) : std::floor(fx), -32767.0, 32767.0);
            const double qy = std::clamp(cy ? std::ceil(fy) : std::floor(fy), -32767.0, 32767.0);
            const grim::Vec3 d = grim::decode_oct_normal(static_cast<int16_t>(qx), static_cast<int16_t>(qy));
            const double score = d.x * n.x + d.y * n.y + d.z * n.z;
            if (score > best) {
                best = score;
                out[0] = static_cast<int16_t>(qx);
                out[1] = static_cast<int16_t>(qy);
            }
        }
    }
}

uint16_t quantize_u16(double v, float offset, float scale) {
    if (!(scale > 0.0f)) return 0;
    const double f = (v - static_cast<double>(offset)) / static_cast<double>(scale);
    return static_cast<uint16_t>(std::lround(std::clamp(f, 0.0, 1.0) * 65535.0));
}

int16_t snorm16(double v) { return static_cast<int16_t>(std::lround(std::clamp(v, -1.0, 1.0) * 32767.0)); }

void copy_name(char* dst, size_t cap, const std::string& src) {
    std::memset(dst, 0, cap);
    std::copy_n(src.data(), std::min(src.size(), cap - 1), dst);  // the memset leaves a terminator
}

// ---------------------------------------------------------------------------
// Animation channels
// ---------------------------------------------------------------------------

struct Channel {
    int bone = -1;
    cgltf_animation_path_type path = cgltf_animation_path_type_invalid;
    cgltf_interpolation_type interp = cgltf_interpolation_type_linear;
    int comps = 3;
    std::vector<double> times;
    std::vector<double> values;   // CUBICSPLINE: in-tangent, value, out-tangent per key

    // Samples the channel at time t into out[comps].
    void sample(double t, double* out) const {
        const size_t keys = times.size();
        const size_t stride = interp == cgltf_interpolation_type_cubic_spline ? 3 : 1;
        auto value = [&](size_t k, size_t part, int c) {
            return values[(k * stride + part) * static_cast<size_t>(comps) + static_cast<size_t>(c)];
        };
        const size_t vpart = stride == 3 ? 1 : 0;
        if (keys == 1 || t <= times.front()) {
            for (int c = 0; c < comps; ++c) out[c] = value(0, vpart, c);
        } else if (t >= times.back()) {
            for (int c = 0; c < comps; ++c) out[c] = value(keys - 1, vpart, c);
        } else {
            const size_t k1 = static_cast<size_t>(std::upper_bound(times.begin(), times.end(), t) - times.begin());
            const size_t k0 = k1 - 1;
            const double dt = times[k1] - times[k0];
            const double u = dt > 0.0 ? (t - times[k0]) / dt : 0.0;
            if (interp == cgltf_interpolation_type_step) {
                for (int c = 0; c < comps; ++c) out[c] = value(k0, vpart, c);
            } else if (interp == cgltf_interpolation_type_cubic_spline) {
                const double u2 = u * u, u3 = u2 * u;
                const double h00 = 2 * u3 - 3 * u2 + 1, h10 = u3 - 2 * u2 + u, h01 = -2 * u3 + 3 * u2, h11 = u3 - u2;
                for (int c = 0; c < comps; ++c) {
                    out[c] = h00 * value(k0, 1, c) + h10 * dt * value(k0, 2, c) + h01 * value(k1, 1, c) +
                             h11 * dt * value(k1, 0, c);
                }
            } else if (path == cgltf_animation_path_type_rotation) {
                const DQuat a(value(k0, 0, 0), value(k0, 0, 1), value(k0, 0, 2), value(k0, 0, 3));
                const DQuat b(value(k1, 0, 0), value(k1, 0, 1), value(k1, 0, 2), value(k1, 0, 3));
                const DQuat q = slerp(normalize(a), normalize(b), u);
                out[0] = q.x;
                out[1] = q.y;
                out[2] = q.z;
                out[3] = q.w;
            } else {
                for (int c = 0; c < comps; ++c) out[c] = value(k0, 0, c) + (value(k1, 0, c) - value(k0, 0, c)) * u;
            }
        }
    }
};

const cgltf_animation* find_animation(const cgltf_data* data, const std::string& name) {
    for (size_t i = 0; i < data->animations_count; ++i) {
        if (name_of(data->animations[i].name) == name) return &data->animations[i];
    }
    return nullptr;
}

// ---------------------------------------------------------------------------
// Output assembly
// ---------------------------------------------------------------------------

struct Output {
    grim::gmdl::Header header{};
    std::vector<grim::gmdl::Vertex> vertices;
    std::vector<uint32_t> indices;   // mesh-local
    std::vector<grim::gmdl::Mesh> meshes;
    std::vector<grim::gmdl::Lod> lods;
    std::vector<grim::gmdl::Bone> bones;
    std::vector<grim::gmdl::Anim> anims;
    std::vector<grim::gmdl::AnimKey> keys;
    std::vector<grim::gmdl::Hitbox> hitboxes;
    std::vector<grim::gmdl::Attachment> attachments;
    std::vector<grim::gmdl::Event> events;
};

template <typename T>
uint32_t append_section(std::vector<uint8_t>& out, const T* items, size_t count) {
    while (out.size() % 16 != 0) out.push_back(0);
    const uint32_t ofs = static_cast<uint32_t>(out.size());
    if (count) {
        const uint8_t* p = reinterpret_cast<const uint8_t*>(items);
        out.insert(out.end(), p, p + count * sizeof(T));
    }
    return ofs;
}

std::vector<uint8_t> serialize(Output& o) {
    grim::gmdl::Header& h = o.header;
    h.magic = grim::gmdl::kMagic;
    h.version = grim::gmdl::kVersion;
    h.num_vertices = static_cast<uint32_t>(o.vertices.size());
    h.num_indices = static_cast<uint32_t>(o.indices.size());
    h.index_size = h.num_vertices <= 65535 ? 2u : 4u;
    h.num_meshes = static_cast<uint32_t>(o.meshes.size());
    h.num_lods = static_cast<uint32_t>(o.lods.size());
    h.num_bones = static_cast<uint32_t>(o.bones.size());
    h.num_anims = static_cast<uint32_t>(o.anims.size());
    h.num_hitboxes = static_cast<uint32_t>(o.hitboxes.size());
    h.num_attachments = static_cast<uint32_t>(o.attachments.size());
    h.num_events = static_cast<uint32_t>(o.events.size());

    std::vector<uint8_t> out(sizeof(grim::gmdl::Header), 0);
    h.ofs_vertices = append_section(out, o.vertices.data(), o.vertices.size());
    if (h.index_size == 2) {
        std::vector<uint16_t> idx16(o.indices.begin(), o.indices.end());
        h.ofs_indices = append_section(out, idx16.data(), idx16.size());
    } else {
        h.ofs_indices = append_section(out, o.indices.data(), o.indices.size());
    }
    h.ofs_meshes = append_section(out, o.meshes.data(), o.meshes.size());
    h.ofs_lods = append_section(out, o.lods.data(), o.lods.size());
    h.ofs_bones = append_section(out, o.bones.data(), o.bones.size());
    h.ofs_anims = append_section(out, o.anims.data(), o.anims.size());
    h.ofs_anim_data = append_section(out, o.keys.data(), o.keys.size());
    h.anim_data_size = static_cast<uint32_t>(o.keys.size() * sizeof(grim::gmdl::AnimKey));
    h.ofs_hitboxes = append_section(out, o.hitboxes.data(), o.hitboxes.size());
    h.ofs_attachments = append_section(out, o.attachments.data(), o.attachments.size());
    h.ofs_events = append_section(out, o.events.data(), o.events.size());
    while (out.size() % 16 != 0) out.push_back(0);
    std::memcpy(out.data(), &h, sizeof(h));
    return out;
}

std::string read_text_file(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw Error(path + ": cannot open");
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

std::string resolve_source(const CompileOptions& options, const GqcSpec& spec) {
    std::vector<fsys::path> candidates;
    if (!options.content_root.empty()) candidates.push_back(fsys::path(options.content_root) / spec.source);
    const fsys::path gqc(options.gqc_path);
    candidates.push_back(gqc.parent_path() / fsys::path(spec.source).filename());
    candidates.push_back(fsys::path(gqc).replace_extension(".gltf"));
    for (const fsys::path& p : candidates) {
        std::error_code ec;
        if (fsys::is_regular_file(p, ec)) return p.string();
    }
    throw Error(options.gqc_path + ": source '" + spec.source + "' not found (content root '" + options.content_root + "')");
}

}  // namespace

// ---------------------------------------------------------------------------
// compile_model
// ---------------------------------------------------------------------------

std::vector<uint8_t> compile_model(const CompileOptions& options, CompileReport* report_out) {
    CompileReport report;
    const GqcSpec spec = parse_gqc(read_text_file(options.gqc_path), options.gqc_path);
    report.warnings = spec.warnings;
    report.model_name = spec.name.empty() ? fsys::path(options.gqc_path).stem().string() : spec.name;
    const std::string gltf_path = resolve_source(options, spec);
    report.gltf_path = gltf_path;

    GltfFile gltf;
    load_gltf(gltf_path, gltf);
    const cgltf_data* data = gltf.data;
    const AxisConv conv{spec.scale};
    const double fps = spec.fps;

    // -- Mesh instances per LOD ----------------------------------------------
    std::vector<std::vector<MeshInstance>> lod_instances;
    std::vector<double> lod_heights;
    auto instances_of = [&](const cgltf_mesh* mesh) {
        std::vector<MeshInstance> list;
        for (size_t i = 0; i < data->nodes_count; ++i) {
            if (data->nodes[i].mesh == mesh) list.push_back({mesh, &data->nodes[i]});
        }
        if (list.empty()) list.push_back({mesh, nullptr});
        return list;
    };
    if (spec.lods.empty()) {
        lod_instances.resize(1);
        lod_heights.push_back(0.0);
        for (size_t i = 0; i < data->nodes_count; ++i) {
            if (data->nodes[i].mesh) lod_instances[0].push_back({data->nodes[i].mesh, &data->nodes[i]});
        }
        if (lod_instances[0].empty()) {
            for (size_t m = 0; m < data->meshes_count; ++m) lod_instances[0].push_back({&data->meshes[m], nullptr});
        }
    } else {
        int max_index = -1;
        for (const GqcLod& l : spec.lods) max_index = std::max(max_index, l.index);
        const int lod_count = max_index + 1;
        lod_instances.resize(static_cast<size_t>(lod_count));
        lod_heights.assign(static_cast<size_t>(lod_count), -1.0);
        for (const GqcLod& l : spec.lods) {
            const cgltf_mesh* found = nullptr;
            for (size_t m = 0; m < data->meshes_count && !found; ++m) {
                if (name_of(data->meshes[m].name) == l.mesh) found = &data->meshes[m];
            }
            std::vector<MeshInstance> list;
            if (found) {
                list = instances_of(found);
            } else {
                for (size_t i = 0; i < data->nodes_count; ++i) {
                    if (name_of(data->nodes[i].name) == l.mesh && data->nodes[i].mesh) {
                        list.push_back({data->nodes[i].mesh, &data->nodes[i]});
                    }
                }
            }
            if (list.empty()) {
                std::string names;
                for (size_t m = 0; m < data->meshes_count; ++m) names += " '" + name_of(data->meshes[m].name) + "'";
                throw Error(options.gqc_path + ": LOD " + std::to_string(l.index) + " mesh '" + l.mesh +
                            "' not found in " + gltf_path + " (meshes:" + names + ")");
            }
            auto& dst = lod_instances[static_cast<size_t>(l.index)];
            dst.insert(dst.end(), list.begin(), list.end());
            if (l.screen_height >= 0.0) lod_heights[static_cast<size_t>(l.index)] = l.screen_height;
        }
        for (size_t i = 0; i < lod_instances.size(); ++i) {
            if (lod_instances[i].empty()) throw Error(options.gqc_path + ": LOD " + std::to_string(i) + " has no mesh");
        }
        static const double kDefaultHeights[grim::gmdl::kMaxLods] = {0.0, 0.25, 0.1};
        for (size_t i = 0; i < lod_heights.size(); ++i) {
            if (i == 0) {
                if (lod_heights[0] > 0.0) report.warnings.push_back("LOD 0 screen height is ignored (always eligible)");
                lod_heights[0] = 0.0;
            } else if (lod_heights[i] < 0.0) {
                lod_heights[i] = kDefaultHeights[i];
            }
        }
    }

    // -- Skeleton --------------------------------------------------------------
    const cgltf_skin* skin = nullptr;
    for (const auto& lod : lod_instances) {
        for (const MeshInstance& inst : lod) {
            if (!inst.node || !inst.node->skin) continue;
            if (skin && skin != inst.node->skin) throw Error(gltf_path + ": meshes use more than one skin");
            skin = inst.node->skin;
        }
    }
    Skeleton skeleton;
    const bool skinned = skin != nullptr;
    if (skinned) skeleton = build_skeleton(skin, conv, report.warnings);
    const Skeleton* sk = skinned ? &skeleton : nullptr;

    // -- Geometry ----------------------------------------------------------------
    std::vector<LodBuild> lods(lod_instances.size());
    for (size_t l = 0; l < lods.size(); ++l) {
        lods[l].screen_height = lod_heights[l];
        for (const MeshInstance& inst : lod_instances[l]) {
            for (size_t p = 0; p < inst.mesh->primitives_count; ++p) {
                const std::string what = "mesh '" + name_of(inst.mesh->name) + "' primitive " + std::to_string(p);
                add_primitive(inst.mesh->primitives[p], inst, sk, conv, lods[l], report.warnings, what);
            }
        }
        size_t tris = 0;
        for (const Group& g : lods[l].groups) tris += g.indices.size() / 3;
        if (tris == 0) throw Error("LOD " + std::to_string(l) + " has no triangles");
    }

    // Quantisation ranges over every vertex of every LOD.
    DVec3 pmin(1e300, 1e300, 1e300), pmax(-1e300, -1e300, -1e300);
    double uvmin[2] = {1e300, 1e300}, uvmax[2] = {-1e300, -1e300};
    for (const LodBuild& lod : lods) {
        for (const Group& g : lod.groups) {
            for (const SrcVertex& v : g.vertices) {
                for (int c = 0; c < 3; ++c) {
                    pmin[c] = std::min(pmin[c], v.pos[c]);
                    pmax[c] = std::max(pmax[c], v.pos[c]);
                }
                for (int c = 0; c < 2; ++c) {
                    uvmin[c] = std::min(uvmin[c], v.uv[c]);
                    uvmax[c] = std::max(uvmax[c], v.uv[c]);
                }
            }
        }
    }
    Output out;
    grim::gmdl::Header& h = out.header;
    h.flags = skinned ? grim::gmdl::kFlagSkinned : 0u;
    for (int c = 0; c < 3; ++c) {
        h.pos_offset[c] = static_cast<float>(pmin[c]);
        // Round the range up so the float constants still cover the maximum.
        float scale = static_cast<float>(pmax[c] - static_cast<double>(h.pos_offset[c]));
        while (static_cast<double>(h.pos_offset[c]) + static_cast<double>(scale) < pmax[c]) {
            scale = std::nextafter(scale, 1e30f);
        }
        h.pos_scale[c] = scale;
        h.bounds_min[c] = static_cast<float>(pmin[c]);
        h.bounds_max[c] = static_cast<float>(pmax[c]);
    }
    for (int c = 0; c < 2; ++c) {
        h.uv_offset[c] = static_cast<float>(uvmin[c]);
        float scale = static_cast<float>(uvmax[c] - static_cast<double>(h.uv_offset[c]));
        while (static_cast<double>(h.uv_offset[c]) + static_cast<double>(scale) < uvmax[c]) {
            scale = std::nextafter(scale, 1e30f);
        }
        h.uv_scale[c] = scale;
    }

    // Quantise, deduplicate and optimise each (LOD, material) group.
    double max_err = 0.0;
    for (size_t l = 0; l < lods.size(); ++l) {
        grim::gmdl::Lod lod{};
        lod.first_mesh = static_cast<uint32_t>(out.meshes.size());
        lod.screen_height = static_cast<float>(lods[l].screen_height);
        LodReport lr;
        lr.screen_height = lods[l].screen_height;
        for (const Group& g : lods[l].groups) {
            std::vector<grim::gmdl::Vertex> qv(g.vertices.size());
            for (size_t i = 0; i < g.vertices.size(); ++i) {
                const SrcVertex& s = g.vertices[i];
                grim::gmdl::Vertex& q = qv[i];
                std::memset(&q, 0, sizeof(q));
                for (int c = 0; c < 3; ++c) {
                    q.pos[c] = quantize_u16(s.pos[c], h.pos_offset[c], h.pos_scale[c]);
                    const double deq = static_cast<double>(static_cast<float>(q.pos[c]) * (1.0f / 65535.0f) *
                                                               h.pos_scale[c] +
                                                           h.pos_offset[c]);
                    max_err = std::max(max_err, std::fabs(deq - s.pos[c]));
                }
                encode_oct(s.normal, q.normal_oct);
                q.uv[0] = quantize_u16(s.uv[0], h.uv_offset[0], h.uv_scale[0]);
                q.uv[1] = quantize_u16(s.uv[1], h.uv_offset[1], h.uv_scale[1]);
                q.bones[0] = s.bones[0];
                q.bones[1] = s.bones[1];
                q.weights[0] = s.weights[0];
                q.weights[1] = s.weights[1];
            }
            std::vector<unsigned int> remap(qv.size());
            const size_t unique = meshopt_generateVertexRemap(remap.data(), g.indices.data(), g.indices.size(), qv.data(),
                                                              qv.size(), sizeof(grim::gmdl::Vertex));
            std::vector<grim::gmdl::Vertex> verts(unique);
            std::vector<unsigned int> idx(g.indices.size());
            meshopt_remapVertexBuffer(verts.data(), qv.data(), qv.size(), sizeof(grim::gmdl::Vertex), remap.data());
            meshopt_remapIndexBuffer(idx.data(), g.indices.data(), g.indices.size(), remap.data());
            // Drop triangles that quantisation made degenerate.
            std::vector<unsigned int> clean;
            clean.reserve(idx.size());
            for (size_t k = 0; k + 2 < idx.size(); k += 3) {
                if (idx[k] == idx[k + 1] || idx[k + 1] == idx[k + 2] || idx[k] == idx[k + 2]) continue;
                clean.insert(clean.end(), {idx[k], idx[k + 1], idx[k + 2]});
            }
            if (clean.empty()) continue;
            meshopt_optimizeVertexCache(clean.data(), clean.data(), clean.size(), verts.size());
            const size_t used = meshopt_optimizeVertexFetch(verts.data(), clean.data(), clean.size(), verts.data(),
                                                            verts.size(), sizeof(grim::gmdl::Vertex));
            verts.resize(used);

            grim::gmdl::Mesh mesh{};
            mesh.first_index = static_cast<uint32_t>(out.indices.size());
            mesh.num_indices = static_cast<uint32_t>(clean.size());
            mesh.base_vertex = static_cast<uint32_t>(out.vertices.size());
            mesh.num_vertices = static_cast<uint32_t>(verts.size());
            if (g.material.size() >= sizeof(mesh.material)) {
                report.warnings.push_back("material name '" + g.material + "' truncated to 63 characters");
            }
            copy_name(mesh.material, sizeof(mesh.material), g.material);
            out.meshes.push_back(mesh);
            out.vertices.insert(out.vertices.end(), verts.begin(), verts.end());
            out.indices.insert(out.indices.end(), clean.begin(), clean.end());
            lr.meshes++;
            lr.vertices += mesh.num_vertices;
            lr.triangles += mesh.num_indices / 3;
        }
        lod.num_meshes = static_cast<uint32_t>(out.meshes.size()) - lod.first_mesh;
        out.lods.push_back(lod);
        report.lods.push_back(lr);
    }
    report.max_position_error = max_err;

    // -- Bones -----------------------------------------------------------------
    for (const BoneInfo& b : skeleton.bones) {
        grim::gmdl::Bone gb{};
        copy_name(gb.name, sizeof(gb.name), b.name);
        gb.parent = b.parent;
        for (int c = 0; c < 3; ++c) {
            gb.bind_translation[c] = static_cast<float>(b.t[c]);
            gb.bind_scale[c] = static_cast<float>(b.s[c]);
        }
        const DQuat r = normalize(b.r);
        gb.bind_rotation[0] = static_cast<float>(r.x);
        gb.bind_rotation[1] = static_cast<float>(r.y);
        gb.bind_rotation[2] = static_cast<float>(r.z);
        gb.bind_rotation[3] = static_cast<float>(r.w);
        for (int row = 0; row < 3; ++row) {
            for (int col = 0; col < 4; ++col) gb.inverse_bind[row * 4 + col] = static_cast<float>(b.inv_bind.m[row][col]);
        }
        out.bones.push_back(gb);
    }

    // -- Animations ---------------------------------------------------------------
    if (!spec.anims.empty() && !skinned) throw Error(options.gqc_path + ": animations need a skinned model");
    for (const GqcAnim& ga : spec.anims) {
        if (ga.name.size() >= sizeof(grim::gmdl::Anim::name)) throw Error("animation name '" + ga.name + "' too long");
        const cgltf_animation* anim = find_animation(data, ga.name);
        if (!anim) {
            std::string names;
            for (size_t i = 0; i < data->animations_count; ++i) names += " '" + name_of(data->animations[i].name) + "'";
            throw Error(options.gqc_path + ": animation '" + ga.name + "' not found in " + gltf_path + " (have:" + names + ")");
        }
        std::vector<Channel> channels;
        double duration = 0.0;
        bool warned_node = false;
        for (size_t c = 0; c < anim->channels_count; ++c) {
            const cgltf_animation_channel& ch = anim->channels[c];
            if (!ch.target_node || !ch.sampler) continue;
            const int bone = skeleton.bone_of_node(ch.target_node);
            if (ch.target_path == cgltf_animation_path_type_weights) continue;  // morph targets unsupported
            if (bone < 0) {
                if (!warned_node) {
                    report.warnings.push_back("animation '" + ga.name + "': channels on non-joint node '" +
                                              name_of(ch.target_node->name) + "' ignored");
                }
                warned_node = true;
                continue;
            }
            Channel channel;
            channel.bone = bone;
            channel.path = ch.target_path;
            channel.interp = ch.sampler->interpolation;
            channel.comps = ch.target_path == cgltf_animation_path_type_rotation ? 4 : 3;
            const std::string what = "animation '" + ga.name + "' channel " + std::to_string(c);
            channel.times = read_floats(ch.sampler->input, 1, what + " input");
            channel.values = read_floats(ch.sampler->output, static_cast<size_t>(channel.comps), what + " output");
            if (channel.times.empty()) continue;
            for (size_t k = 1; k < channel.times.size(); ++k) {
                if (channel.times[k] < channel.times[k - 1]) throw Error(what + ": key times are not increasing");
            }
            const size_t stride = channel.interp == cgltf_interpolation_type_cubic_spline ? 3 : 1;
            if (channel.values.size() != channel.times.size() * stride * static_cast<size_t>(channel.comps)) {
                throw Error(what + ": output count does not match its input");
            }
            duration = std::max(duration, channel.times.back());
            channels.push_back(std::move(channel));
        }
        const double steps = std::ceil(duration * fps - 1e-3);  // float key times: tolerate 1/1000 frame
        if (steps > 100000.0) throw Error("animation '" + ga.name + "' is too long");
        const uint32_t frames = duration > 0.0 ? static_cast<uint32_t>(std::max(1.0, steps)) + 1u : 1u;

        grim::gmdl::Anim ganim{};
        copy_name(ganim.name, sizeof(ganim.name), ga.name);
        ganim.num_frames = frames;
        ganim.fps = static_cast<float>(fps);
        ganim.flags = ga.loop ? grim::gmdl::kAnimLoop : 0u;
        ganim.data_offset = static_cast<uint32_t>(out.keys.size() * sizeof(grim::gmdl::AnimKey));
        bool warned_scale = false;
        for (uint32_t f = 0; f < frames; ++f) {
            const double t = std::min(static_cast<double>(f) / fps, duration);
            for (size_t b = 0; b < skeleton.bones.size(); ++b) {
                const BoneInfo& bone = skeleton.bones[b];
                DVec3 tr, sc;
                DQuat rot;
                node_rest_trs(bone.node, &tr, &rot, &sc);
                for (const Channel& ch : channels) {
                    if (ch.bone != static_cast<int>(b)) continue;
                    double v[4] = {0, 0, 0, 1};
                    ch.sample(t, v);
                    if (ch.path == cgltf_animation_path_type_translation) {
                        tr = DVec3(v[0], v[1], v[2]);
                    } else if (ch.path == cgltf_animation_path_type_rotation) {
                        rot = normalize(DQuat(v[0], v[1], v[2], v[3]));
                    } else if (ch.path == cgltf_animation_path_type_scale) {
                        sc = DVec3(v[0], v[1], v[2]);
                    }
                }
                DVec3 et, es;
                DQuat er;
                bone_local_engine(bone, conv, tr, rot, sc, &et, &er, &es);
                if (!warned_scale && length(es - bone.s) > 1e-3 * std::max(1.0, length(bone.s))) {
                    report.warnings.push_back("animation '" + ga.name + "': animated scale on '" + bone.name +
                                              "' is not supported (bind scale used)");
                    warned_scale = true;
                }
                er = normalize(er);
                if (er.w < 0.0) er = DQuat(-er.x, -er.y, -er.z, -er.w);  // sign-normalise
                grim::gmdl::AnimKey key{};
                key.translation[0] = static_cast<float>(et.x);
                key.translation[1] = static_cast<float>(et.y);
                key.translation[2] = static_cast<float>(et.z);
                key.rotation[0] = snorm16(er.x);
                key.rotation[1] = snorm16(er.y);
                key.rotation[2] = snorm16(er.z);
                key.rotation[3] = snorm16(er.w);
                out.keys.push_back(key);
            }
        }
        out.anims.push_back(ganim);
        AnimReport ar;
        ar.name = ga.name;
        ar.frames = frames;
        ar.duration = frames > 1 ? static_cast<double>(frames - 1) / fps : 0.0;
        ar.source_duration = duration;
        ar.loop = ga.loop;
        report.anims.push_back(ar);
    }

    // -- Hit boxes and attachments -----------------------------------------------
    // Resolves a bone name to (bone index or kModelOriginBone, model-space
    // bind origin, model-space bind rotation, inverse bind).
    struct BoneRef {
        uint32_t index = grim::kModelOriginBone;
        DVec3 origin;
        DQuat rotation;
        DAffine inv_bind;   // model -> bone space (identity for the origin)
    };
    auto resolve_bone = [&](const std::string& name, int line) -> BoneRef {
        BoneRef ref;
        if (skinned) {
            const int b = skeleton.find(name);
            if (b < 0) {
                throw Error(options.gqc_path + ":" + std::to_string(line) + ": unknown bone '" + name + "'");
            }
            const BoneInfo& bone = skeleton.bones[static_cast<size_t>(b)];
            ref.index = static_cast<uint32_t>(b);
            ref.origin = bone.model_bind.translation_part();
            DVec3 t, s;
            decompose(bone.model_bind, &t, &ref.rotation, &s);
            ref.inv_bind = bone.inv_bind;
            return ref;
        }
        // Rigid model: a node name places the reference at that node's origin.
        for (size_t i = 0; i < data->nodes_count; ++i) {
            if (name_of(data->nodes[i].name) == name) {
                ref.origin = conv.point(node_world(&data->nodes[i]).translation_part());
                return ref;
            }
        }
        if (name == "root" || name == "origin") return ref;
        throw Error(options.gqc_path + ":" + std::to_string(line) + ": unknown node '" + name + "'");
    };

    for (const GqcHitbox& hb : spec.hitboxes) {
        const BoneRef ref = resolve_bone(hb.bone, hb.line);
        DVec3 lo(1e300, 1e300, 1e300), hi(-1e300, -1e300, -1e300);
        for (int corner = 0; corner < 8; ++corner) {
            const DVec3 c((corner & 1) ? hb.maxs.x : hb.mins.x, (corner & 2) ? hb.maxs.y : hb.mins.y,
                          (corner & 4) ? hb.maxs.z : hb.mins.z);
            const DVec3 bs = ref.inv_bind.transform_point(ref.origin + c);
            for (int k = 0; k < 3; ++k) {
                lo[k] = std::min(lo[k], bs[k]);
                hi[k] = std::max(hi[k], bs[k]);
            }
        }
        const double vol_in = (hb.maxs.x - hb.mins.x) * (hb.maxs.y - hb.mins.y) * (hb.maxs.z - hb.mins.z);
        const double vol_out = (hi.x - lo.x) * (hi.y - lo.y) * (hi.z - lo.z);
        // Bone space may be scaled; compare in model-space volume units.
        const double det = std::fabs(ref.inv_bind.det3());
        if (vol_in > 0.0 && det > 0.0 && vol_out / det > vol_in * 1.3) {
            std::ostringstream w;
            w << options.gqc_path << ":" << hb.line << ": hitbox on '" << hb.bone
              << "' grows by " << static_cast<int>((vol_out / det / vol_in - 1.0) * 100.0)
              << "% when converted to bone space (bone is rotated at bind)";
            report.warnings.push_back(w.str());
        }
        grim::gmdl::Hitbox g{};
        g.bone = ref.index;
        g.group = hb.group;
        for (int k = 0; k < 3; ++k) {
            g.mins[k] = static_cast<float>(lo[k]);
            g.maxs[k] = static_cast<float>(hi[k]);
        }
        out.hitboxes.push_back(g);
    }

    for (const GqcAttachment& at : spec.attachments) {
        const BoneRef ref = resolve_bone(at.bone, at.line);
        DQuat model_rot;
        if (at.has_angles) {
            const grim::Quat q = grim::angles_to_quat(grim::Angles{static_cast<float>(at.angles.x),
                                                                   static_cast<float>(at.angles.y),
                                                                   static_cast<float>(at.angles.z)});
            model_rot = DQuat(q.x, q.y, q.z, q.w);
        }
        const DVec3 p = ref.inv_bind.transform_point(ref.origin + at.offset);
        const DQuat r = normalize(conjugate(ref.rotation) * model_rot);
        grim::gmdl::Attachment g{};
        copy_name(g.name, sizeof(g.name), at.name);
        g.bone = ref.index;
        g.translation[0] = static_cast<float>(p.x);
        g.translation[1] = static_cast<float>(p.y);
        g.translation[2] = static_cast<float>(p.z);
        g.rotation[0] = static_cast<float>(r.x);
        g.rotation[1] = static_cast<float>(r.y);
        g.rotation[2] = static_cast<float>(r.z);
        g.rotation[3] = static_cast<float>(r.w);
        out.attachments.push_back(g);
    }

    // -- Events ---------------------------------------------------------------------
    for (const GqcEvent& ev : spec.events) {
        int anim = -1;
        for (size_t i = 0; i < spec.anims.size(); ++i) {
            if (spec.anims[i].name == ev.anim) anim = static_cast<int>(i);
        }
        if (anim < 0) {
            throw Error(options.gqc_path + ":" + std::to_string(ev.line) + ": event on animation '" + ev.anim +
                        "' which is not exported");
        }
        if (ev.frame >= out.anims[static_cast<size_t>(anim)].num_frames) {
            throw Error(options.gqc_path + ":" + std::to_string(ev.line) + ": event frame " + std::to_string(ev.frame) +
                        " beyond the end of '" + ev.anim + "' (" +
                        std::to_string(out.anims[static_cast<size_t>(anim)].num_frames) + " frames)");
        }
        grim::gmdl::Event g{};
        g.anim = static_cast<uint32_t>(anim);
        g.frame = ev.frame;
        copy_name(g.name, sizeof(g.name), ev.name);
        out.events.push_back(g);
    }
    std::stable_sort(out.events.begin(), out.events.end(), [](const grim::gmdl::Event& a, const grim::gmdl::Event& b) {
        return a.anim < b.anim || (a.anim == b.anim && a.frame < b.frame);
    });

    // -- Serialise, validate with the runtime, compute animated bounds -----------
    std::vector<uint8_t> bytes = serialize(out);
    grim::Model model;
    if (grim::Status st = model.load(std::span<const uint8_t>(bytes.data(), bytes.size()), grim::MemTag::Tools); !st) {
        throw Error(std::string("internal error: output fails validation: ") + st.error().message);
    }
    grim::Bounds bind_bounds;
    for (const grim::gmdl::Vertex& v : model.vertices()) bind_bounds.add_point(model.vertex_position(v));
    grim::Bounds bounds = bind_bounds;
    if (skinned && model.anim_count() > 0) {
        grim::Pose pose;
        grim::Mat4 bone_m[grim::kMaxBones];
        grim::SkinMatrix skin_m[grim::kMaxBones];
        for (uint32_t a = 0; a < model.anim_count(); ++a) {
            const grim::gmdl::Anim& anim = model.anim(a);
            for (uint32_t f = 0; f < anim.num_frames; ++f) {
                grim::sample_anim(model, a, static_cast<float>(f) / anim.fps, false, pose);
                grim::compute_model_space(model, pose, bone_m);
                grim::compute_skin_matrices(model, bone_m, skin_m);
                for (const grim::gmdl::Vertex& v : model.vertices()) {
                    const grim::Vec3 p = model.vertex_position(v);
                    const grim::Vec3 p0 = grim::skin_transform_point(skin_m[v.bones[0]], p);
                    const grim::Vec3 p1 = grim::skin_transform_point(skin_m[v.bones[1]], p);
                    const float w0 = static_cast<float>(v.weights[0]) / 255.0f;
                    bounds.add_point(p0 * w0 + p1 * (1.0f - w0));
                }
            }
        }
    }
    grim::gmdl::Header& hh = out.header;
    for (int c = 0; c < 3; ++c) {
        hh.bounds_min[c] = bounds.mins[static_cast<size_t>(c)];
        hh.bounds_max[c] = bounds.maxs[static_cast<size_t>(c)];
        report.bounds_min[c] = hh.bounds_min[c];
        report.bounds_max[c] = hh.bounds_max[c];
        report.bind_bounds_min[c] = bind_bounds.mins[static_cast<size_t>(c)];
        report.bind_bounds_max[c] = bind_bounds.maxs[static_cast<size_t>(c)];
    }
    std::memcpy(bytes.data(), &hh, sizeof(hh));
    if (grim::Status st = model.load(std::span<const uint8_t>(bytes.data(), bytes.size()), grim::MemTag::Tools); !st) {
        throw Error(std::string("internal error: output fails validation: ") + st.error().message);
    }

    report.bones = static_cast<uint32_t>(out.bones.size());
    report.vertices = hh.num_vertices;
    report.indices = hh.num_indices;
    report.index_size = hh.index_size;
    report.hitboxes = static_cast<uint32_t>(out.hitboxes.size());
    report.attachments = static_cast<uint32_t>(out.attachments.size());
    report.events = static_cast<uint32_t>(out.events.size());
    report.file_bytes = bytes.size();
    if (report_out) *report_out = std::move(report);
    return bytes;
}

}  // namespace modelc
