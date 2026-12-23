// modelc: glTF + .gqc -> .gmdl, checked through engine/anim.
//
// The synthetic model is a skinned bar along glTF +Z (engine +X) with three
// joints listed out of hierarchy order, a LINEAR rotation clip, a STEP clip
// and a CUBICSPLINE clip, plus hit boxes, an attachment and an event. Rigid
// props, external .bin buffers, error paths and the real content models are
// covered too.
#include <doctest.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "engine/anim/anim.h"
#include "engine/anim/model.h"
#include "engine/core/rng.h"
#include "test_support.h"
#include "tools/modelc/modelc.h"

using namespace grim;
namespace fsys = std::filesystem;

namespace {

// ---------------------------------------------------------------------------
// Minimal glTF writer
// ---------------------------------------------------------------------------

std::string base64(const std::vector<uint8_t>& data) {
    static const char* const kAlphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    size_t i = 0;
    for (; i + 2 < data.size(); i += 3) {
        const uint32_t v = (uint32_t(data[i]) << 16) | (uint32_t(data[i + 1]) << 8) | data[i + 2];
        out += kAlphabet[(v >> 18) & 63];
        out += kAlphabet[(v >> 12) & 63];
        out += kAlphabet[(v >> 6) & 63];
        out += kAlphabet[v & 63];
    }
    if (i + 1 == data.size()) {
        const uint32_t v = uint32_t(data[i]) << 16;
        out += kAlphabet[(v >> 18) & 63];
        out += kAlphabet[(v >> 12) & 63];
        out += "==";
    } else if (i + 2 == data.size()) {
        const uint32_t v = (uint32_t(data[i]) << 16) | (uint32_t(data[i + 1]) << 8);
        out += kAlphabet[(v >> 18) & 63];
        out += kAlphabet[(v >> 12) & 63];
        out += kAlphabet[(v >> 6) & 63];
        out += '=';
    }
    return out;
}

struct GltfWriter {
    std::vector<uint8_t> buffer;
    std::vector<std::string> views;
    std::vector<std::string> accessors;

    int view(const void* data, size_t size, int target) {
        while (buffer.size() % 4) buffer.push_back(0);
        const size_t ofs = buffer.size();
        const uint8_t* p = static_cast<const uint8_t*>(data);
        buffer.insert(buffer.end(), p, p + size);
        std::ostringstream s;
        s << "{\"buffer\":0,\"byteOffset\":" << ofs << ",\"byteLength\":" << size;
        if (target) s << ",\"target\":" << target;
        s << "}";
        views.push_back(s.str());
        return static_cast<int>(views.size() - 1);
    }
    // Float accessor of `comps` components (type VEC2/VEC3/VEC4/SCALAR/MAT4) with min/max.
    int floats(const std::vector<float>& v, int comps, const char* type, int target = 0) {
        const int vw = view(v.data(), v.size() * 4, target);
        const size_t count = v.size() / static_cast<size_t>(comps);
        std::ostringstream s;
        s << "{\"bufferView\":" << vw << ",\"componentType\":5126,\"count\":" << count << ",\"type\":\"" << type
          << "\"";
        if (comps <= 4) {
            std::vector<float> lo(static_cast<size_t>(comps), 1e30f), hi(static_cast<size_t>(comps), -1e30f);
            for (size_t i = 0; i < v.size(); ++i) {
                lo[i % static_cast<size_t>(comps)] = std::min(lo[i % static_cast<size_t>(comps)], v[i]);
                hi[i % static_cast<size_t>(comps)] = std::max(hi[i % static_cast<size_t>(comps)], v[i]);
            }
            s << ",\"min\":[";
            for (int c = 0; c < comps; ++c) s << (c ? "," : "") << lo[static_cast<size_t>(c)];
            s << "],\"max\":[";
            for (int c = 0; c < comps; ++c) s << (c ? "," : "") << hi[static_cast<size_t>(c)];
            s << "]";
        }
        s << "}";
        accessors.push_back(s.str());
        return static_cast<int>(accessors.size() - 1);
    }
    int u8vec4(const std::vector<uint8_t>& v) {
        const int vw = view(v.data(), v.size(), 34962);
        accessors.push_back("{\"bufferView\":" + std::to_string(vw) + ",\"componentType\":5121,\"count\":" +
                            std::to_string(v.size() / 4) + ",\"type\":\"VEC4\"}");
        return static_cast<int>(accessors.size() - 1);
    }
    int u16indices(const std::vector<uint16_t>& v) {
        const int vw = view(v.data(), v.size() * 2, 34963);
        accessors.push_back("{\"bufferView\":" + std::to_string(vw) +
                            ",\"componentType\":5123,\"count\":" + std::to_string(v.size()) + ",\"type\":\"SCALAR\"}");
        return static_cast<int>(accessors.size() - 1);
    }
    // Writes <dir>/<name>.gltf (embedded buffer, or <name>.bin when external).
    void write(const fsys::path& dir, const std::string& name, const std::string& body, bool external) const {
        fsys::create_directories(dir);
        std::string uri;
        if (external) {
            std::ofstream bin(dir / (name + ".bin"), std::ios::binary);
            bin.write(reinterpret_cast<const char*>(buffer.data()), static_cast<std::streamsize>(buffer.size()));
            uri = name + ".bin";
        } else {
            uri = "data:application/octet-stream;base64," + base64(buffer);
        }
        std::ofstream f(dir / (name + ".gltf"));
        f << "{\"asset\":{\"version\":\"2.0\"}," << body << ",\"buffers\":[{\"byteLength\":" << buffer.size()
          << ",\"uri\":\"" << uri << "\"}],\"bufferViews\":[";
        for (size_t i = 0; i < views.size(); ++i) f << (i ? "," : "") << views[i];
        f << "],\"accessors\":[";
        for (size_t i = 0; i < accessors.size(); ++i) f << (i ? "," : "") << accessors[i];
        f << "]}";
    }
};

std::string json_floats(std::initializer_list<float> v) {
    std::ostringstream s;
    s << "[";
    bool first = true;
    for (float f : v) {
        s << (first ? "" : ",") << f;
        first = false;
    }
    s << "]";
    return s.str();
}

// ---------------------------------------------------------------------------
// The skinned bar (glTF space, metres)
//
//   joints in skin order: 0 tip, 1 root, 2 fin (so modelc must reorder)
//   root: origin; tip: (0,0,1) rest-rotated 90 deg about +X; fin: (0,0.5,0)
//   rest-rotated 45 deg about +Y. The bar runs from z = 0 to 2 (rings of 4
//   corners at +-0.1); rings below z = 1 follow root, above follow tip, the
//   middle ring blends root/tip/fin 0.5/0.3/0.2.
// ---------------------------------------------------------------------------

constexpr float kScale = 10.0f;

Quat gquat(Vec3 axis, float deg) { return Quat::from_axis_angle(axis, deg * kDegToRad); }

const Quat kTipRest = gquat(Vec3(1, 0, 0), 90.0f);
const Quat kFinRest = gquat(Vec3(0, 1, 0), 45.0f);

Quat tip_key(float deg) { return kTipRest * gquat(Vec3(1, 0, 0), deg); }

struct BarVertex {
    Vec3 pos;
    Vec3 normal;
    float uv[2];
    uint8_t joints[4];
    float weights[4];
};

std::vector<BarVertex> bar_vertices() {
    std::vector<BarVertex> v;
    const float zs[5] = {0.0f, 0.5f, 1.0f, 1.5f, 2.0f};
    const float cx[4] = {0.1f, -0.1f, -0.1f, 0.1f};
    const float cy[4] = {0.1f, 0.1f, -0.1f, -0.1f};
    for (int r = 0; r < 5; ++r) {
        for (int c = 0; c < 4; ++c) {
            BarVertex bv{};
            bv.pos = Vec3(cx[c], cy[c], zs[r]);
            bv.normal = normalize(Vec3(cx[c], cy[c], 0));
            bv.uv[0] = static_cast<float>(r) / 4.0f;
            bv.uv[1] = static_cast<float>(c) / 4.0f;
            if (r < 2) {
                bv.joints[0] = 1;
                bv.weights[0] = 1.0f;
            } else if (r == 2) {
                bv.joints[0] = 1;
                bv.joints[1] = 0;
                bv.joints[2] = 2;
                bv.weights[0] = 0.5f;
                bv.weights[1] = 0.3f;
                bv.weights[2] = 0.2f;
            } else {
                bv.joints[0] = 0;
                bv.weights[0] = 1.0f;
            }
            v.push_back(bv);
        }
    }
    return v;
}

Mat4 tip_world_rest() { return Mat4::from_trs(Vec3(0, 0, 1), kTipRest, Vec3(1)); }
Mat4 fin_world_rest() { return Mat4::from_trs(Vec3(0, 0.5f, 0), kFinRest, Vec3(1)); }

void write_bar(const fsys::path& dir, bool external) {
    GltfWriter g;
    const std::vector<BarVertex> verts = bar_vertices();
    std::vector<float> pos, nrm, uv, wts;
    std::vector<uint8_t> jnt;
    for (const BarVertex& v : verts) {
        pos.insert(pos.end(), {v.pos.x, v.pos.y, v.pos.z});
        nrm.insert(nrm.end(), {v.normal.x, v.normal.y, v.normal.z});
        uv.insert(uv.end(), {v.uv[0], v.uv[1]});
        jnt.insert(jnt.end(), v.joints, v.joints + 4);
        wts.insert(wts.end(), v.weights, v.weights + 4);
    }
    std::vector<uint16_t> idx;
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            const uint16_t a = static_cast<uint16_t>(r * 4 + c), b = static_cast<uint16_t>(r * 4 + (c + 1) % 4);
            idx.insert(idx.end(), {a, b, static_cast<uint16_t>(b + 4), a, static_cast<uint16_t>(b + 4),
                                   static_cast<uint16_t>(a + 4)});
        }
    }
    const int a_pos = g.floats(pos, 3, "VEC3", 34962);
    const int a_nrm = g.floats(nrm, 3, "VEC3", 34962);
    const int a_uv = g.floats(uv, 2, "VEC2", 34962);
    const int a_jnt = g.u8vec4(jnt);
    const int a_wts = g.floats(wts, 4, "VEC4", 34962);
    const int a_idx = g.u16indices(idx);
    // Inverse bind matrices in skin order (tip, root, fin).
    std::vector<float> ibm;
    for (const Mat4& m : {inverse_affine(tip_world_rest()), Mat4::identity(), inverse_affine(fin_world_rest())}) {
        ibm.insert(ibm.end(), m.m, m.m + 16);
    }
    const int a_ibm = g.floats(ibm, 16, "MAT4");
    // bend: LINEAR rotation of tip 0 -> 45 -> 90 deg, root slides +Z 1 m.
    const int a_t3 = g.floats({0.0f, 0.5f, 1.0f}, 1, "SCALAR");
    std::vector<float> rot;
    for (float deg : {0.0f, 45.0f, 90.0f}) {
        const Quat q = tip_key(deg);
        rot.insert(rot.end(), {q.x, q.y, q.z, q.w});
    }
    const int a_rot = g.floats(rot, 4, "VEC4");
    const int a_t2 = g.floats({0.0f, 1.0f}, 1, "SCALAR");
    const int a_slide = g.floats({0, 0, 0, 0, 0, 1}, 3, "VEC3");
    // pose: STEP rotation of tip, 0 deg until 0.5 s, then 30 deg.
    const int a_tstep = g.floats({0.0f, 0.5f}, 1, "SCALAR");
    std::vector<float> rot_step;
    for (float deg : {0.0f, 30.0f}) {
        const Quat q = tip_key(deg);
        rot_step.insert(rot_step.end(), {q.x, q.y, q.z, q.w});
    }
    const int a_rstep = g.floats(rot_step, 4, "VEC4");
    // slide: CUBICSPLINE translation of root (in-tangent, value, out-tangent per key; zero tangents).
    const int a_cubic = g.floats({0, 0, 0, 0, 0, 0, 0, 0, 0, /**/ 0, 0, 0, 0, 0, 1, 0, 0, 0}, 3, "VEC3");

    std::ostringstream body;
    body << "\"scene\":0,\"scenes\":[{\"nodes\":[1,3]}],\"nodes\":["
         << "{\"name\":\"tip\",\"translation\":[0,0,1],\"rotation\":"
         << json_floats({kTipRest.x, kTipRest.y, kTipRest.z, kTipRest.w}) << "},"
         << "{\"name\":\"root\",\"children\":[0,2]}," << "{\"name\":\"fin\",\"translation\":[0,0.5,0],\"rotation\":"
         << json_floats({kFinRest.x, kFinRest.y, kFinRest.z, kFinRest.w}) << "},"
         << "{\"name\":\"bar\",\"mesh\":0,\"skin\":0}],"
         << "\"meshes\":[{\"name\":\"bar\",\"primitives\":[{\"attributes\":{\"POSITION\":" << a_pos
         << ",\"NORMAL\":" << a_nrm << ",\"TEXCOORD_0\":" << a_uv << ",\"JOINTS_0\":" << a_jnt
         << ",\"WEIGHTS_0\":" << a_wts << "},\"indices\":" << a_idx << ",\"material\":0}]}],"
         << "\"materials\":[{\"name\":\"models/bar\"}],"
         << "\"skins\":[{\"joints\":[0,1,2],\"skeleton\":1,\"inverseBindMatrices\":" << a_ibm << "}],"
         << "\"animations\":[" << "{\"name\":\"bend\",\"samplers\":[{\"input\":" << a_t3 << ",\"output\":" << a_rot
         << "},{\"input\":" << a_t2 << ",\"output\":" << a_slide << "}],\"channels\":["
         << "{\"sampler\":0,\"target\":{\"node\":0,\"path\":\"rotation\"}},"
         << "{\"sampler\":1,\"target\":{\"node\":1,\"path\":\"translation\"}}]},"
         << "{\"name\":\"pose\",\"samplers\":[{\"input\":" << a_tstep << ",\"output\":" << a_rstep
         << ",\"interpolation\":\"STEP\"}],\"channels\":[{\"sampler\":0,\"target\":{\"node\":0,\"path\":\"rotation\"}}]"
            "},"
         << "{\"name\":\"slide\",\"samplers\":[{\"input\":" << a_t2 << ",\"output\":" << a_cubic
         << ",\"interpolation\":\"CUBICSPLINE\"}],\"channels\":[{\"sampler\":0,\"target\":{\"node\":1,\"path\":"
            "\"translation\"}}]}]";
    g.write(dir, "bar", body.str(), external);
}

const char* const kBarGqc = R"(// test model
model bar {
    source "models/bar.gltf"
    scale 10
    lod 0 "bar"
    anim bend loop
    anim pose
    anim slide
    hitbox { bone tip  group head  mins -1 -2 -3  maxs 1 2 3 }
    hitbox { bone root  group chest  mins -1 -1 0  maxs 1 1 10 }
    hitbox { bone fin  group arm  mins -1 -1 -1  maxs 1 1 1 }
    attachment { name end  bone tip  offset 10 0 0 }
    event { anim bend  frame 15  name mid }
}
)";

// A unique scratch directory per test run.
fsys::path scratch_dir(const char* tag) {
    static std::atomic<int> counter{0};
    static const long long stamp = static_cast<long long>(std::chrono::steady_clock::now().time_since_epoch().count());
    const fsys::path p = fsys::temp_directory_path() /
                         ("grim_modelc_test_" + std::to_string(stamp) + "_" + tag + "_" + std::to_string(counter++));
    fsys::remove_all(p);
    fsys::create_directories(p);
    // Removed when the test binary exits.
    struct Cleanup {
        std::vector<fsys::path> dirs;
        Cleanup() = default;
        Cleanup(const Cleanup&) = delete;
        Cleanup& operator=(const Cleanup&) = delete;
        ~Cleanup() {
            std::error_code ec;
            for (const fsys::path& d : dirs) fsys::remove_all(d, ec);
        }
    };
    static Cleanup cleanup;
    cleanup.dirs.push_back(p);
    return p;
}

struct Compiled {
    std::vector<uint8_t> bytes;
    modelc::CompileReport report;
    Model model;
};

Compiled compile(const fsys::path& content, const std::string& gqc_rel) {
    Compiled c;
    modelc::CompileOptions opt;
    opt.gqc_path = (content / gqc_rel).string();
    opt.content_root = content.string();
    c.bytes = modelc::compile_model(opt, &c.report);
    const Status st = c.model.load(std::span<const uint8_t>(c.bytes.data(), c.bytes.size()));
    REQUIRE_MESSAGE(st.ok(), (st.ok() ? "" : st.error().message));
    return c;
}

Compiled compile_bar(bool external = false) {
    const fsys::path dir = scratch_dir(external ? "bar_ext" : "bar");
    write_bar(dir / "models", external);
    std::ofstream(dir / "models" / "bar.gqc") << kBarGqc;
    return compile(dir, "models/bar.gqc");
}

// glTF -> engine: engine = 10 * (g.z, g.x, g.y).
Vec3 to_engine(Vec3 g) { return Vec3(g.z, g.x, g.y) * kScale; }

f32 quat_angle_deg(const Quat& a, const Quat& b) {
    const f32 d = std::fabs(dot(normalize(a), normalize(b)));
    return 2.0f * std::acos(clamp(d, 0.0f, 1.0f)) * kRadToDeg;
}

Quat to_engine(const Quat& q) { return Quat(q.z, q.x, q.y, q.w); }

bool contains_text(const std::vector<std::string>& lines, const char* needle) {
    for (const std::string& l : lines) {
        if (l.find(needle) != std::string::npos) return true;
    }
    return false;
}

// Skins every vertex of `m` with `pose`; returns model-space positions.
std::vector<Vec3> skin_all(const Model& m, const Pose& pose) {
    Mat4 ms[kMaxBones];
    SkinMatrix skin[kMaxBones];
    compute_model_space(m, pose, ms);
    compute_skin_matrices(m, ms, skin);
    std::vector<Vec3> out;
    for (const gmdl::Vertex& v : m.vertices()) {
        const Vec3 p = m.vertex_position(v);
        const f32 w0 = v.weights[0] / 255.0f;
        out.push_back(skin_transform_point(skin[v.bones[0]], p) * w0 +
                      skin_transform_point(skin[v.bones[1]], p) * (1.0f - w0));
    }
    return out;
}

// The lowest height any vertex reaches in a clip, over all its frames.
f32 lowest_point(const Model& m, u32 anim) {
    f32 lowest = 1e9f;
    for (u32 f = 0; f < m.anim(anim).num_frames; ++f) {
        Pose pose;
        sample_anim(m, anim, static_cast<f32>(f) / m.anim(anim).fps, false, pose);
        for (const Vec3& p : skin_all(m, pose)) lowest = std::fmin(lowest, p.z);
    }
    return lowest;
}

int run_cli(std::vector<std::string> args, std::string* out_text = nullptr, std::string* err_text = nullptr) {
    args.insert(args.begin(), "modelc");
    std::vector<const char*> argv;
    for (const std::string& a : args) argv.push_back(a.c_str());
    std::ostringstream out, err;
    const int code = modelc::run(static_cast<int>(argv.size()), argv.data(), out, err);
    if (out_text) *out_text = out.str();
    if (err_text) *err_text = err.str();
    return code;
}

}  // namespace

TEST_CASE("modelc: gqc parsing") {
    const modelc::GqcSpec spec = modelc::parse_gqc(kBarGqc, "bar.gqc");
    CHECK(spec.name == "bar");
    CHECK(spec.source == "models/bar.gltf");
    CHECK(spec.scale == doctest::Approx(10.0));
    REQUIRE(spec.lods.size() == 1);
    CHECK(spec.lods[0].mesh == "bar");
    REQUIRE(spec.anims.size() == 3);
    CHECK(spec.anims[0].loop);
    CHECK_FALSE(spec.anims[1].loop);
    REQUIRE(spec.hitboxes.size() == 3);
    CHECK(spec.hitboxes[0].group == gmdl::kHitHead);
    CHECK(spec.hitboxes[0].mins.z == doctest::Approx(-3.0));
    REQUIRE(spec.attachments.size() == 1);
    CHECK(spec.attachments[0].offset.x == doctest::Approx(10.0));
    REQUIRE(spec.events.size() == 1);
    CHECK(spec.events[0].frame == 15);
    CHECK(modelc::hit_group_from_name("leg") == gmdl::kHitLeg);
    CHECK(modelc::hit_group_from_name("tail") == -1);
    CHECK_THROWS_AS(modelc::parse_gqc("model x { scale 2 }", "x.gqc"), modelc::Error);            // no source
    CHECK_THROWS_AS(modelc::parse_gqc("model x { source \"a\" anim }", "x.gqc"), modelc::Error);  // anim without name
    CHECK_THROWS_AS(
        modelc::parse_gqc("model x { source a\n hitbox { bone b group nope mins 0 0 0 maxs 1 1 1 } }", "x.gqc"),
        modelc::Error);
    CHECK_THROWS_AS(modelc::parse_gqc("model x { source a\n lod 7 \"m\" }", "x.gqc"), modelc::Error);
    CHECK_THROWS_AS(modelc::parse_gqc("model x { source a\n hitbox { bone b mins 2 0 0 maxs 1 1 1 } }", "x.gqc"),
                    modelc::Error);
    CHECK_THROWS_AS(modelc::parse_gqc("model x { source a", "x.gqc"), modelc::Error);  // unbalanced
}

TEST_CASE("modelc: skeleton order, axis conversion and quantisation") {
    const Compiled c = compile_bar();
    const Model& m = c.model;
    CHECK(c.report.warnings.size() == 1);  // only the fin hit box inflation
    CHECK(contains_text(c.report.warnings, "grows by"));
    CHECK(m.skinned());
    REQUIRE(m.bone_count() == 3);
    // Parents precede children; skin order (tip, root, fin) was reordered.
    CHECK(std::strcmp(m.bone_name(0), "root") == 0);
    CHECK(m.bone_parent(0) == -1);
    for (u32 b = 1; b < m.bone_count(); ++b) CHECK(m.bone_parent(b) == 0);
    const i32 tip = m.find_bone("tip");
    REQUIRE(tip > 0);
    // Bind translation of tip: glTF (0,0,1) m -> engine (10,0,0) in.
    CHECK(nearly_equal(m.bind_translation(static_cast<u32>(tip)), Vec3(10, 0, 0), 1e-5f));
    CHECK(quat_angle_deg(m.bind_rotation(static_cast<u32>(tip)), to_engine(kTipRest)) < 0.01f);

    // Every output vertex is a converted input vertex (and vice versa) within
    // the quantisation step.
    const std::vector<BarVertex> src = bar_vertices();
    REQUIRE(m.vertex_count() == src.size());
    CHECK(c.report.max_position_error < 20.0 / 65535.0);
    for (const gmdl::Vertex& v : m.vertices()) {
        const Vec3 p = m.vertex_position(v);
        f32 best = 1e9f;
        for (const BarVertex& s : src) best = min(best, distance(p, to_engine(s.pos)));
        CHECK(best < 1e-3f);
    }
    // glTF +Z (the bar's far end at z = 2 m) is engine +X = 20; glTF +X is engine +Y.
    const Bounds b = m.bounds();
    CHECK(b.maxs.x >= 20.0f - 1e-3f);
    CHECK(c.report.bind_bounds_max[0] == doctest::Approx(20.0f).epsilon(1e-4));
    CHECK(c.report.bind_bounds_min[0] == doctest::Approx(0.0f).epsilon(1e-4));
    CHECK(c.report.bind_bounds_max[1] == doctest::Approx(1.0f).epsilon(1e-4));
    CHECK(c.report.bind_bounds_max[2] == doctest::Approx(1.0f).epsilon(1e-4));
    // Normals: glTF (+0.707, +0.707, 0) -> engine (0, 0.707, 0.707).
    bool found = false;
    for (const gmdl::Vertex& v : m.vertices()) {
        const Vec3 p = m.vertex_position(v);
        if (p.y > 0.5f && p.z > 0.5f) {
            CHECK(nearly_equal(m.vertex_normal(v), normalize(Vec3(0, 1, 1)), 1e-4f));
            found = true;
        }
    }
    CHECK(found);
    // Weights: two strongest kept and renormalised to 255 (0.5/0.3 -> 159/96).
    bool blended = false;
    for (const gmdl::Vertex& v : m.vertices()) {
        CHECK(v.weights[0] + v.weights[1] == 255);
        if (v.weights[1] > 0) {
            CHECK(v.weights[0] == 159);
            CHECK(v.bones[0] == 0);
            CHECK(v.bones[1] == static_cast<u8>(tip));
            blended = true;
        }
    }
    CHECK(blended);
    CHECK(m.lod_count() == 1);
    CHECK(std::strcmp(m.mesh(0).material, "models/bar") == 0);
    CHECK(m.index_size() == 2);
    CHECK(m.index_count() == 16 * 6);
}

TEST_CASE("modelc: bind pose skinning reproduces the mesh") {
    const Compiled c = compile_bar();
    Pose pose;
    pose_set_bind(c.model, pose);
    const std::vector<Vec3> skinned = skin_all(c.model, pose);
    for (size_t i = 0; i < skinned.size(); ++i) {
        CHECK(nearly_equal(skinned[i], c.model.vertex_position(c.model.vertices()[i]), 1e-3f));
    }
}

TEST_CASE("modelc: animation sampling matches the glTF clips") {
    const Compiled c = compile_bar();
    const Model& m = c.model;
    const i32 bend = m.find_anim("bend");
    const i32 pose_clip = m.find_anim("pose");
    const i32 slide = m.find_anim("slide");
    REQUIRE(bend >= 0);
    REQUIRE(pose_clip >= 0);
    REQUIRE(slide >= 0);
    const u32 tip = static_cast<u32>(m.find_bone("tip"));
    CHECK(m.anim(static_cast<u32>(bend)).num_frames == 31);
    CHECK(m.anim(static_cast<u32>(bend)).fps == doctest::Approx(30.0f));
    CHECK(m.anim_loops(static_cast<u32>(bend)));
    CHECK(m.anim_duration(static_cast<u32>(bend)) == doctest::Approx(1.0f));
    CHECK(m.anim(static_cast<u32>(pose_clip)).num_frames == 16);

    Pose pose;
    // LINEAR: key times and a frame between keys (glTF slerp).
    for (int frame : {0, 7, 15, 30}) {
        const f32 t = static_cast<f32>(frame) / 30.0f;
        sample_anim(m, static_cast<u32>(bend), t, false, pose);
        const f32 deg = 90.0f * t;
        CHECK(quat_angle_deg(pose.rotation[tip], to_engine(tip_key(deg))) < 0.02f);
        CHECK(nearly_equal(pose.translation[0], to_engine(Vec3(0, 0, t)), 1e-4f));
    }
    // STEP: 0 deg before 0.5 s, 30 deg from 0.5 s.
    sample_anim(m, static_cast<u32>(pose_clip), 14 / 30.0f, false, pose);
    CHECK(quat_angle_deg(pose.rotation[tip], to_engine(tip_key(0.0f))) < 0.02f);
    sample_anim(m, static_cast<u32>(pose_clip), 15 / 30.0f, false, pose);
    CHECK(quat_angle_deg(pose.rotation[tip], to_engine(tip_key(30.0f))) < 0.02f);
    // CUBICSPLINE with zero tangents: smoothstep 3t^2 - 2t^3 of 1 m.
    sample_anim(m, static_cast<u32>(slide), 6 / 30.0f, false, pose);
    const f32 u = 0.2f;
    CHECK(pose.translation[0].x == doctest::Approx((3 * u * u - 2 * u * u * u) * kScale).epsilon(1e-4));

    // Skinned positions at t = 1 s against a glTF-space reference.
    sample_anim(m, static_cast<u32>(bend), 1.0f, false, pose);
    const std::vector<Vec3> skinned = skin_all(m, pose);
    const Mat4 root_world = Mat4::translation(Vec3(0, 0, 1));
    const Mat4 tip_world = root_world * Mat4::from_trs(Vec3(0, 0, 1), tip_key(90.0f), Vec3(1));
    const Mat4 tip_skin = tip_world * inverse_affine(tip_world_rest());
    for (size_t i = 0; i < skinned.size(); ++i) {
        const gmdl::Vertex& v = m.vertices()[i];
        if (v.weights[0] != 255) continue;
        const Vec3 bind_engine = m.vertex_position(v);
        const Vec3 bind_gltf = Vec3(bind_engine.y, bind_engine.z, bind_engine.x) * (1.0f / kScale);
        const Mat4& sk = v.bones[0] == tip ? tip_skin : root_world;
        const Vec3 expected = to_engine(transform_point(sk, bind_gltf));
        CHECK(nearly_equal(skinned[i], expected, 2e-3f));
    }
    // Culling bounds cover the animation (the root slides 10 units forward).
    CHECK(m.bounds().maxs.x >= 25.0f);
}

TEST_CASE("modelc: hit boxes, attachments and events") {
    const Compiled c = compile_bar();
    const Model& m = c.model;
    REQUIRE(m.hitbox_count() == 3);
    Pose pose;
    pose_set_bind(m, pose);
    Mat4 ms[kMaxBones];
    compute_model_space(m, pose, ms);
    // Round trip: bone-space boxes transformed by the bind pose give back the
    // .gqc boxes (model space, relative to the bone origin) for 90 degree binds.
    const Vec3 gqc_min[2] = {Vec3(-1, -2, -3), Vec3(-1, -1, 0)};
    const Vec3 gqc_max[2] = {Vec3(1, 2, 3), Vec3(1, 1, 10)};
    for (u32 i = 0; i < 2; ++i) {
        const gmdl::Hitbox& hb = m.hitbox(i);
        Bounds back;
        for (int corner = 0; corner < 8; ++corner) {
            const Vec3 p((corner & 1) ? hb.maxs[0] : hb.mins[0], (corner & 2) ? hb.maxs[1] : hb.mins[1],
                         (corner & 4) ? hb.maxs[2] : hb.mins[2]);
            back.add_point(transform_point(ms[hb.bone], p));
        }
        const Vec3 origin = ms[hb.bone].translation_part();
        CHECK(nearly_equal(back.mins - origin, gqc_min[i], 1e-4f));
        CHECK(nearly_equal(back.maxs - origin, gqc_max[i], 1e-4f));
    }
    CHECK(m.hitbox(0).group == gmdl::kHitHead);
    CHECK(m.hitbox(0).bone == static_cast<u32>(m.find_bone("tip")));
    // The tip bone is turned 90 deg about engine +Y: the box's long z extent
    // becomes bone x.
    CHECK(m.hitbox(0).maxs[0] == doctest::Approx(3.0f).epsilon(1e-4));
    // The fin box (45 deg bind) is conservative: it contains the original.
    {
        const gmdl::Hitbox& hb = m.hitbox(2);
        const Mat4 inv = m.inverse_bind(hb.bone);
        const Vec3 origin = ms[hb.bone].translation_part();
        for (int corner = 0; corner < 8; ++corner) {
            const Vec3 p =
                origin + Vec3((corner & 1) ? 1.0f : -1.0f, (corner & 2) ? 1.0f : -1.0f, (corner & 4) ? 1.0f : -1.0f);
            const Vec3 q = transform_point(inv, p);
            for (int k = 0; k < 3; ++k) {
                CHECK(q[static_cast<usize>(k)] >= hb.mins[k] - 1e-4f);
                CHECK(q[static_cast<usize>(k)] <= hb.maxs[k] + 1e-4f);
            }
        }
    }
    // OBBs at the bind pose: the tip box is centred on the tip bone.
    HitboxObb boxes[4];
    REQUIRE(hitbox_obbs(m, ms, Mat4::identity(), boxes) == 3);
    CHECK(nearly_equal(boxes[0].center, Vec3(10, 0, 0), 1e-4f));

    // Attachment 'end': 10 units in front of the tip in model space, model axes.
    const i32 end = m.find_attachment("end");
    REQUIRE(end >= 0);
    const Mat4 at = attachment_transform(m, ms, static_cast<u32>(end));
    CHECK(nearly_equal(at.translation_part(), Vec3(20, 0, 0), 1e-4f));
    CHECK(nearly_equal(transform_vector(at, Vec3(1, 0, 0)), Vec3(1, 0, 0), 1e-4f));
    CHECK(nearly_equal(transform_vector(at, Vec3(0, 0, 1)), Vec3(0, 0, 1), 1e-4f));

    // Event 'mid' at bend frame 15 = 0.5 s.
    REQUIRE(m.event_count() == 1);
    CHECK(m.event_id(0) == "mid"_sid);
    u32 ev[4];
    CHECK(anim_events_crossed(m, static_cast<u32>(m.find_anim("bend")), 0.4f, 0.6f, true, ev) == 1);
    CHECK(anim_events_crossed(m, static_cast<u32>(m.find_anim("bend")), 0.6f, 0.9f, true, ev) == 0);
}

TEST_CASE("modelc: external .bin buffers give identical output") {
    const Compiled embedded = compile_bar(false);
    const Compiled external = compile_bar(true);
    CHECK(embedded.bytes == external.bytes);
}

TEST_CASE("modelc: rigid props use node transforms and the model origin") {
    const fsys::path dir = scratch_dir("rigid");
    GltfWriter g;
    // A unit quad in glTF z = 0 facing +Z, on a node lifted 0.5 m up (+Y).
    const int a_pos = g.floats({-0.5f, 0, 0, 0.5f, 0, 0, 0.5f, 1, 0, -0.5f, 1, 0}, 3, "VEC3", 34962);
    const int a_idx = g.u16indices({0, 1, 2, 0, 2, 3});
    std::ostringstream body;
    body << "\"scene\":0,\"scenes\":[{\"nodes\":[1]}],\"nodes\":[{\"name\":\"panel\",\"mesh\":0,\"translation\":[0,0.5,"
            "0]},"
         << "{\"name\":\"root\",\"children\":[0]}],\"meshes\":[{\"name\":\"panel\",\"primitives\":[{\"attributes\":"
         << "{\"POSITION\":" << a_pos << "},\"indices\":" << a_idx << "}]}]";
    g.write(dir / "models", "panel", body.str(), false);
    std::ofstream(dir / "models" / "panel.gqc")
        << "model panel {\n source \"models/panel.gltf\"\n scale 10\n"
           " attachment { name top  bone panel  offset 0 0 10 }\n"
           " attachment { name base  bone root  offset 1 2 3 }\n"
           " hitbox { bone root  group generic  mins -5 -5 0  maxs 5 5 15 }\n}\n";
    const Compiled c = compile(dir, "models/panel.gqc");
    const Model& m = c.model;
    CHECK_FALSE(m.skinned());
    CHECK(m.bone_count() == 0);
    CHECK(m.lod_count() == 1);
    // Node lift (glTF +Y 0.5 m) -> engine +Z 5; glTF x -> engine y.
    CHECK(c.report.bind_bounds_min[2] == doctest::Approx(5.0f).epsilon(1e-4));
    CHECK(c.report.bind_bounds_max[2] == doctest::Approx(15.0f).epsilon(1e-4));
    CHECK(c.report.bind_bounds_max[1] == doctest::Approx(5.0f).epsilon(1e-4));
    CHECK(contains_text(c.report.warnings, "generated smooth normals"));
    // Generated normals face glTF +Z = engine +X.
    CHECK(nearly_equal(m.vertex_normal(m.vertices()[0]), Vec3(1, 0, 0), 1e-4f));
    for (const gmdl::Vertex& v : m.vertices()) {
        CHECK(v.weights[0] == 255);
        CHECK(v.bones[0] == 0);
    }
    REQUIRE(m.attachment_count() == 2);
    CHECK(m.attachment(0).bone == kModelOriginBone);
    CHECK(nearly_equal(attachment_transform(m, {}, 0).translation_part(), Vec3(0, 0, 15), 1e-5f));
    CHECK(nearly_equal(attachment_transform(m, {}, 1).translation_part(), Vec3(1, 2, 3), 1e-5f));
    HitboxObb box;
    REQUIRE(hitbox_obbs(m, {}, Mat4::translation(Vec3(100, 0, 0)), std::span<HitboxObb>(&box, 1)) == 1);
    CHECK(nearly_equal(box.center, Vec3(100, 0, 7.5f), 1e-5f));
    // Winding: the quad faces engine +X; (b - a) x (c - a) of the first triangle points that way.
    const Vec3 a = m.vertex_position(m.vertices()[m.index(0)]);
    const Vec3 b = m.vertex_position(m.vertices()[m.index(1)]);
    const Vec3 cc = m.vertex_position(m.vertices()[m.index(2)]);
    CHECK(cross(b - a, cc - a).x > 0.0f);
}

TEST_CASE("modelc: errors are reported, not crashed on") {
    const fsys::path dir = scratch_dir("errors");
    write_bar(dir / "models", false);
    auto try_gqc = [&](const std::string& text) {
        std::ofstream(dir / "models" / "e.gqc") << text;
        modelc::CompileOptions opt;
        opt.gqc_path = (dir / "models" / "e.gqc").string();
        opt.content_root = dir.string();
        try {
            modelc::compile_model(opt, nullptr);
        } catch (const modelc::Error& e) {
            return std::string(e.what());
        }
        return std::string();
    };
    CHECK(try_gqc("model e { source \"models/bar.gltf\"\n anim missing }").find("not found") != std::string::npos);
    CHECK(try_gqc("model e { source \"models/bar.gltf\"\n lod 0 \"nomesh\" }").find("not found") != std::string::npos);
    CHECK(try_gqc("model e { source \"models/none.gltf\" }").find("not found") != std::string::npos);
    CHECK(try_gqc("model e { source \"models/bar.gltf\"\n hitbox { bone nobone mins 0 0 0 maxs 1 1 1 } }")
              .find("unknown bone") != std::string::npos);
    CHECK(try_gqc("model e { source \"models/bar.gltf\"\n anim bend\n event { anim bend frame 99 name x } }")
              .find("beyond the end") != std::string::npos);
    CHECK(try_gqc("model e { source \"models/bar.gltf\"\n event { anim walk frame 1 name x } }").find("not exported") !=
          std::string::npos);
    // A broken glTF file.
    std::ofstream(dir / "models" / "broken.gltf") << "{\"asset\":{\"version\":\"2.0\"},\"meshes\":[";
    CHECK(try_gqc("model e { source \"models/broken.gltf\" }").find("cannot parse") != std::string::npos);

    // CLI exit codes.
    std::string out, err;
    CHECK(run_cli({}, &out, &err) == modelc::kExitUsage);
    CHECK(run_cli({"--bogus"}) == modelc::kExitUsage);
    CHECK(run_cli({(dir / "models" / "nope.gqc").string(), "-o", (dir / "x.gmdl").string()}) == modelc::kExitError);
    std::ofstream(dir / "models" / "bar.gqc") << kBarGqc;
    const std::string out_path = (dir / "out" / "bar.gmdl").string();
    CHECK(run_cli({(dir / "models" / "bar.gqc").string(), "-o", out_path, "--content", dir.string()}, &out, &err) ==
          modelc::kExitOk);
    CHECK(fsys::exists(out_path));
    CHECK(out.find("lod 0: 20 verts") != std::string::npos);
    CHECK(run_cli({"--dump", out_path}, &out) == modelc::kExitOk);
    CHECK(out.find("event mid on bend frame 15") != std::string::npos);
}

TEST_CASE("modelc: content models compile and validate") {
    const fsys::path content = fsys::path(grim_test::source_path("content"));
    if (!fsys::exists(content / "models" / "characters" / "blockout.gqc")) {
        MESSAGE("content/models not present; skipped");
        return;
    }
    const Compiled c = compile(content, "models/characters/blockout.gqc");
    const Model& m = c.model;
    CHECK(c.report.warnings.empty());  // glTF inverse binds agree with the rest pose
    CHECK(m.skinned());
    CHECK(m.bone_count() == 20);
    // The character clip contract (tools/content_gen/assets/clips.py ANIMS, EVENTS): the 7 blockout
    // clips and 23 more; 6 blockout events, 10 footsteps of the new gaits and 10 cast and death events.
    CHECK(m.anim_count() == 30);
    CHECK(m.hitbox_count() == 16);
    CHECK(m.attachment_count() == 6);
    CHECK(m.event_count() == 26);
    REQUIRE(m.lod_count() == 3);
    CHECK(c.report.lods[0].triangles == 2032);
    CHECK(c.report.lods[1].triangles == 1002);
    CHECK(c.report.lods[2].triangles == 466);
    CHECK(m.lod(1).screen_height == doctest::Approx(0.25f));
    // 72 in tall, standing on the origin, facing +X.
    CHECK(c.report.bind_bounds_min[2] >= -0.01f);
    CHECK(c.report.bind_bounds_max[2] == doctest::Approx(72.2f).epsilon(0.01));
    // Ground-clamped animations stay above the floor; the kneeling clips (clips.py KNEELING) press a
    // knee about 0.1 u into it. The clips are clamped with the bare hand the hit boxes are measured on,
    // so the padded glove of a corpse lying on its side (death_left, death_right) sinks in a little more.
    for (u32 a = 0; a < m.anim_count(); ++a) {
        const bool on_its_side = std::string_view(m.anim_name(a)).starts_with("death_");
        CHECK_MESSAGE(lowest_point(m, a) > (on_its_side ? -1.3f : -0.15f), std::string(m.anim_name(a)));
    }
    const i32 head = m.find_bone("head");
    REQUIRE(head >= 0);
    Pose pose;
    pose_set_bind(m, pose);
    Mat4 ms[kMaxBones];
    compute_model_space(m, pose, ms);
    CHECK(nearly_equal(ms[head].translation_part(), Vec3(0, 0, 64), 1e-3f));
    const i32 hand_l = m.find_bone("hand_l");
    CHECK(nearly_equal(ms[hand_l].translation_part(), Vec3(0, 28.5f, 58), 1e-3f));  // _l = +Y = left
    const std::vector<Vec3> skinned = skin_all(m, pose);
    for (size_t i = 0; i < skinned.size(); i += 7) {
        CHECK(nearly_equal(skinned[i], m.vertex_position(m.vertices()[i]), 2e-3f));
    }
    // Eyes attachment: head origin (0,0,64) + (3.9, 0, 3.6).
    const Mat4 eyes = attachment_transform(m, ms, static_cast<u32>(m.find_attachment("eyes")));
    CHECK(nearly_equal(eyes.translation_part(), Vec3(3.9f, 0, 67.6f), 1e-3f));
    // Walk footsteps at frames 0 and 15 (0.5 s).
    const u32 walk = static_cast<u32>(m.find_anim("walk"));
    u32 ev[4];
    REQUIRE(anim_events_crossed(m, walk, 0.45f, 0.55f, true, ev) == 1);
    CHECK(m.event_id(ev[0]) == "footstep"_sid);

    for (const char* rel : {"models/viewmodels/v_staff.gqc", "models/props/crate.gqc", "models/props/torch.gqc",
                            "models/props/ice_wall.gqc", "models/props/bulwark.gqc"}) {
        const Compiled other = compile(content, rel);
        CHECK(other.report.warnings.empty());
    }

    // Random corruption of a real model never crashes the loader.
    Rng rng(99);
    for (int trial = 0; trial < 400; ++trial) {
        std::vector<uint8_t> bytes = c.bytes;
        for (int f = 0; f < 3; ++f)
            bytes[rng.next_u32() % bytes.size()] ^= static_cast<uint8_t>(1u << (rng.next_u32() % 8));
        if (trial % 4 == 0) bytes.resize(rng.next_u32() % bytes.size());
        Model broken;
        if (!broken.load(std::span<const uint8_t>(bytes.data(), bytes.size())).ok()) continue;
        for (u32 a = 0; a < broken.anim_count(); ++a) {
            sample_anim(broken, a, 0.37f, true, pose);
            compute_model_space(broken, pose, ms);
        }
    }
}
