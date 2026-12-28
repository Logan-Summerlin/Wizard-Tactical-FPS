// modelc: glTF + .gqc -> .gmdl, checked through engine/anim. The synthetic model is a skinned bar along glTF +Z (engine
// +X) with three joints listed out of hierarchy order, a LINEAR, a STEP and a CUBICSPLINE clip, hit boxes, an attachment
// and an event.
#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "engine/anim/anim.h"
#include "engine/anim/model.h"
#include "test_support.h"
#include "tools/modelc/modelc.h"
#include "unit/tool_test_util.h"

using namespace grim;
using grim_test::contains;
using grim_test::TempDir;
using grim_test::write_file;

namespace {

std::string base64(std::string data) {
    static const char* const kDigits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const size_t padding = (3 - data.size() % 3) % 3;
    data.append(padding, '\0');
    std::string out;
    for (size_t i = 0; i < data.size(); i += 3) {
        u32 bits = 0;
        for (size_t k = 0; k < 3; ++k) bits = (bits << 8) | static_cast<u8>(data[i + k]);
        for (int shift = 18; shift >= 0; shift -= 6) out += kDigits[(bits >> shift) & 63];
    }
    return out.replace(out.size() - padding, padding, padding, '=');
}

// Collects the buffer and the accessors of a glTF file; the rest of its JSON is written by hand. Accessors are numbered
// in the order they are added.
struct GltfWriter {
    std::string buffer;
    std::string views;
    std::string accessors;

    template <typename T>
    void add(const std::vector<T>& values, size_t components, const char* type) {
        buffer.resize((buffer.size() + 3) / 4 * 4);
        const size_t size = values.size() * sizeof(T);
        const char* const comma = views.empty() ? "" : ",";
        views += comma + ("{\"buffer\":0,\"byteOffset\":" + std::to_string(buffer.size()) +
                          ",\"byteLength\":" + std::to_string(size) + "}");
        const size_t index = static_cast<size_t>(std::count(views.begin(), views.end(), '{')) - 1;
        const char* const component = sizeof(T) == 4 ? "5126" : sizeof(T) == 2 ? "5123" : "5121";  // f32, u16 or u8
        accessors +=
            comma + ("{\"bufferView\":" + std::to_string(index) + ",\"componentType\":" + component +
                     ",\"count\":" + std::to_string(values.size() / components) + ",\"type\":\"" + type + "\"}");
        buffer.append(reinterpret_cast<const char*>(values.data()), size);
    }

    // Writes models/<name>.gltf with its buffer in a file next to it or, `embedded`, in the JSON.
    void write(const TempDir& dir, const std::string& name, const std::string& scene, bool embedded = false) const {
        std::string uri = name + ".bin";
        if (embedded) {
            uri = "data:application/octet-stream;base64," + base64(buffer);
        } else {
            write_file(dir.sub("models/" + uri), buffer);
        }
        write_file(dir.sub("models/" + name + ".gltf"),
                   "{\"asset\":{\"version\":\"2.0\"}," + scene +
                       ",\"buffers\":[{\"byteLength\":" + std::to_string(buffer.size()) + ",\"uri\":\"" + uri +
                       "\"}],\"bufferViews\":[" + views + "],\"accessors\":[" + accessors + "]}");
    }
};

// ---- The skinned bar (glTF space, metres; the .gqc scales it by 10) ----
// The bar runs from z = 0 to 2 in 5 rings of 4 corners at +-0.1. Rings below z = 1 follow the root, those above it the
// tip; the middle ring blends root, tip and fin 0.5 / 0.3 / 0.2.

constexpr f32 kScale = 10.0f;
const Quat kTipRest = Quat::from_axis_angle(Vec3(1, 0, 0), 90.0f * kDegToRad);
const Quat kFinRest = Quat::from_axis_angle(Vec3(0, 1, 0), 45.0f * kDegToRad);
const Mat4 kTipWorld = Mat4::from_trs(Vec3(0, 0, 1), kTipRest, Vec3(1));
const Mat4 kFinWorld = Mat4::from_trs(Vec3(0, 0.5f, 0), kFinRest, Vec3(1));

Quat tip_key(f32 degrees) { return kTipRest * Quat::from_axis_angle(Vec3(1, 0, 0), degrees * kDegToRad); }

std::vector<Vec3> bar_positions() {
    std::vector<Vec3> out;
    for (int ring = 0; ring < 5; ++ring) {
        for (const Vec3 corner :
             {Vec3(0.1f, 0.1f, 0), Vec3(-0.1f, 0.1f, 0), Vec3(-0.1f, -0.1f, 0), Vec3(0.1f, -0.1f, 0)})
            out.push_back(corner + Vec3(0, 0, 0.5f * static_cast<f32>(ring)));
    }
    return out;
}

// Joints of the skin: 0 tip, 1 root, 2 fin. The numbers in the JSON are the accessors that write_bar adds.
const char* const kBarScene = R"("scene":0,"scenes":[{"nodes":[1,3]}],
"nodes":[{"name":"tip","translation":[0,0,1],"rotation":[0.70710678,0,0,0.70710678]},{"name":"root","children":[0,2]},
  {"name":"fin","translation":[0,0.5,0],"rotation":[0,0.38268343,0,0.92387953]},{"name":"bar","mesh":0,"skin":0}],
"meshes":[{"name":"bar","primitives":[{"material":0,"indices":5,
  "attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2,"JOINTS_0":3,"WEIGHTS_0":4}}]}],
"materials":[{"name":"models/bar"}],"skins":[{"joints":[0,1,2],"skeleton":1,"inverseBindMatrices":6}],
"animations":[
  {"name":"bend","samplers":[{"input":7,"output":8},{"input":9,"output":10}],
   "channels":[{"sampler":0,"target":{"node":0,"path":"rotation"}},{"sampler":1,"target":{"node":1,"path":"translation"}}]},
  {"name":"pose","samplers":[{"input":11,"output":12,"interpolation":"STEP"}],
   "channels":[{"sampler":0,"target":{"node":0,"path":"rotation"}}]},
  {"name":"slide","samplers":[{"input":9,"output":13,"interpolation":"CUBICSPLINE"}],
   "channels":[{"sampler":0,"target":{"node":1,"path":"translation"}}]}])";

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

void write_bar(const TempDir& dir, bool embedded = false) {
    GltfWriter g;
    std::vector<f32> positions, normals, uvs, weights;
    std::vector<u8> joints;
    std::vector<u16> indices;
    const std::vector<Vec3> bar = bar_positions();
    for (size_t i = 0; i < bar.size(); ++i) {
        const Vec3 p = bar[i];
        const Vec3 n = normalize(Vec3(p.x, p.y, 0));
        const size_t ring = i / 4;
        positions.insert(positions.end(), {p.x, p.y, p.z});
        normals.insert(normals.end(), {n.x, n.y, n.z});
        uvs.insert(uvs.end(), {static_cast<f32>(ring) / 4.0f, static_cast<f32>(i % 4) / 4.0f});
        if (ring == 2) {
            joints.insert(joints.end(), {1, 0, 2, 0});
            weights.insert(weights.end(), {0.5f, 0.3f, 0.2f, 0});
        } else {
            joints.insert(joints.end(), {static_cast<u8>(ring < 2 ? 1 : 0), 0, 0, 0});
            weights.insert(weights.end(), {1, 0, 0, 0});
        }
        if (ring == 4) continue;
        const u16 a = static_cast<u16>(i), b = static_cast<u16>(ring * 4 + (i + 1) % 4);
        for (const int index : {a + 0, b + 0, b + 4, a + 0, b + 4, a + 4}) indices.push_back(static_cast<u16>(index));
    }
    g.add(positions, 3, "VEC3");
    g.add(normals, 3, "VEC3");
    g.add(uvs, 2, "VEC2");
    g.add(joints, 4, "VEC4");
    g.add(weights, 4, "VEC4");
    g.add(indices, 1, "SCALAR");
    std::vector<f32> inverse_binds;
    for (const Mat4& m : {inverse_affine(kTipWorld), Mat4::identity(), inverse_affine(kFinWorld)}) {
        inverse_binds.insert(inverse_binds.end(), m.m, m.m + 16);
    }
    g.add(inverse_binds, 16, "MAT4");
    const auto tip_keys = [](std::initializer_list<f32> degrees) {
        std::vector<f32> out;
        for (const f32 d : degrees) {
            const Quat q = tip_key(d);
            out.insert(out.end(), {q.x, q.y, q.z, q.w});
        }
        return out;
    };
    // bend: the tip turns to 90 degrees in 1 s while the root slides 1 m along +Z.
    g.add<f32>({0.0f, 0.5f, 1.0f}, 1, "SCALAR");
    g.add(tip_keys({0, 45, 90}), 4, "VEC4");
    g.add<f32>({0.0f, 1.0f}, 1, "SCALAR");
    g.add<f32>({0, 0, 0, 0, 0, 1}, 3, "VEC3");
    // pose: the tip steps from 0 to 30 degrees at 0.5 s.
    g.add<f32>({0.0f, 0.5f}, 1, "SCALAR");
    g.add(tip_keys({0, 30}), 4, "VEC4");
    // slide: in-tangent, value and out-tangent of two keys; the tangents are zero.
    g.add<f32>({0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0}, 3, "VEC3");
    g.write(dir, "bar", kBarScene, embedded);
    write_file(dir.sub("models/bar.gqc"), kBarGqc);
}

struct Compiled {
    std::vector<uint8_t> bytes;
    modelc::CompileReport report;
    Model model;

    Compiled(const std::string& content, const std::string& gqc) {
        modelc::CompileOptions options;
        options.gqc_path = content + "/" + gqc;
        options.content_root = content;
        bytes = modelc::compile_model(options, &report);
        const Status st = model.load(std::span<const uint8_t>(bytes.data(), bytes.size()));
        REQUIRE_MESSAGE(st.ok(), (st.ok() ? "" : st.error().message));
    }
    bool warned(const char* text) const {
        return std::any_of(report.warnings.begin(), report.warnings.end(),
                           [&](const std::string& w) { return contains(w, text); });
    }
};

const Compiled& bar() {
    static const Compiled compiled = [] {
        const TempDir dir("modelc");
        write_bar(dir);
        return Compiled(dir.str(), "models/bar.gqc");
    }();
    return compiled;
}

Vec3 to_engine(Vec3 g) { return Vec3(g.z, g.x, g.y) * kScale; }

// True if `engine` is the glTF rotation `gltf`, to 0.02 degrees.
bool is_gltf_rotation(const Quat& engine, const Quat& gltf) {
    const f32 d = std::fabs(dot(normalize(engine), normalize(Quat(gltf.z, gltf.x, gltf.y, gltf.w))));
    return 2.0f * std::acos(clamp(d, 0.0f, 1.0f)) * kRadToDeg < 0.02f;
}

struct Skeleton {
    Mat4 bones[kMaxBones];
    std::vector<Vec3> vertices;  // skinned, model space

    Skeleton(const Model& m, const Pose& pose) {
        SkinMatrix skin[kMaxBones];
        compute_model_space(m, pose, bones);
        compute_skin_matrices(m, bones, skin);
        for (const gmdl::Vertex& v : m.vertices()) {
            const Vec3 p = m.vertex_position(v);
            const f32 w = v.weights[0] / 255.0f;
            vertices.push_back(skin_transform_point(skin[v.bones[0]], p) * w +
                               skin_transform_point(skin[v.bones[1]], p) * (1.0f - w));
        }
    }
};

Pose bind_pose(const Model& m) {
    Pose pose;
    pose_set_bind(m, pose);
    return pose;
}

void check_bind_pose_reproduces_mesh(const Model& m) {
    const Skeleton s(m, bind_pose(m));
    f32 worst = 0.0f;
    for (size_t i = 0; i < s.vertices.size(); ++i) {
        worst = max(worst, distance(s.vertices[i], m.vertex_position(m.vertices()[i])));
    }
    CHECK(worst < 2e-3f);
}

}  // namespace

TEST_CASE("modelc: skeleton order, axis conversion and quantisation") {
    const Compiled& c = bar();
    const Model& m = c.model;
    CHECK(c.report.warnings.size() == 1);
    CHECK(c.warned("grows by"));  // the hit box of the fin, a bone turned by 45 degrees
    CHECK(m.skinned());
    REQUIRE(m.bone_count() == 3);
    CHECK(std::string_view(m.bone_name(0)) == "root");  // parents precede their children
    CHECK(m.bone_parent(0) == -1);
    CHECK(m.bone_parent(1) == 0);
    CHECK(m.bone_parent(2) == 0);
    const u32 tip = static_cast<u32>(m.find_bone("tip"));
    CHECK(nearly_equal(m.bind_translation(tip), Vec3(10, 0, 0), 1e-5f));
    CHECK(is_gltf_rotation(m.bind_rotation(tip), kTipRest));

    const std::vector<Vec3> source = bar_positions();
    REQUIRE(m.vertex_count() == source.size());
    CHECK(c.report.max_position_error < 20.0 / 65535.0);
    int blended = 0;
    for (const gmdl::Vertex& v : m.vertices()) {
        const Vec3 p = m.vertex_position(v);
        CHECK(std::any_of(source.begin(), source.end(), [&](Vec3 s) { return distance(p, to_engine(s)) < 1e-3f; }));
        const Vec3 n = decode_oct_normal(v.normal_oct[0], v.normal_oct[1]);
        CHECK(nearly_equal(n, normalize(Vec3(0, p.y, p.z)), 1e-3f));
        CHECK(v.weights[0] + v.weights[1] == 255);
        if (v.weights[1] == 0) continue;
        ++blended;  // the two strongest weights, renormalised: 0.5 / 0.3
        CHECK(v.weights[0] == 159);
        CHECK(v.bones[0] == 0);
        CHECK(v.bones[1] == tip);
    }
    CHECK(blended == 4);
    const f32 expected_min[3] = {0, -1, -1}, expected_max[3] = {20, 1, 1};
    for (int k = 0; k < 3; ++k) {
        CHECK(c.report.bind_bounds_min[k] == doctest::Approx(expected_min[k]).epsilon(1e-4));
        CHECK(c.report.bind_bounds_max[k] == doctest::Approx(expected_max[k]).epsilon(1e-4));
    }
    CHECK(m.bounds().maxs.x >= 25.0f);  // the culling bounds cover the animations
    CHECK(m.lod_count() == 1);
    CHECK(std::string_view(m.mesh(0).material) == "models/bar");
    CHECK(m.index_size() == 2);
    CHECK(m.index_count() == 16 * 6);
    check_bind_pose_reproduces_mesh(m);

    const TempDir dir("modelc");  // the same model with its buffer in the .gltf
    write_bar(dir, true);
    CHECK((Compiled(dir.str(), "models/bar.gqc").bytes == c.bytes));
}

TEST_CASE("modelc: animation sampling matches the glTF clips") {
    const Model& m = bar().model;
    const u32 bend = static_cast<u32>(m.find_anim("bend"));
    const u32 tip = static_cast<u32>(m.find_bone("tip"));
    REQUIRE(m.anim_count() == 3);
    CHECK(m.anim(bend).num_frames == 31);
    CHECK(m.anim(bend).fps == doctest::Approx(30.0f));
    CHECK(m.anim_loops(bend));
    CHECK(m.anim(static_cast<u32>(m.find_anim("pose"))).num_frames == 16);

    const auto at_frame = [&](const char* clip, int frame) {
        Pose pose;
        sample_anim(m, static_cast<u32>(m.find_anim(clip)), static_cast<f32>(frame) / 30.0f, false, pose);
        return pose;
    };
    for (const int frame : {0, 7, 15, 30}) {  // LINEAR: at and between the keys
        const Pose pose = at_frame("bend", frame);
        const f32 t = static_cast<f32>(frame) / 30.0f;
        CHECK(is_gltf_rotation(pose.rotation[tip], tip_key(90.0f * t)));
        CHECK(nearly_equal(pose.translation[0], to_engine(Vec3(0, 0, t)), 1e-4f));
    }
    CHECK(is_gltf_rotation(at_frame("pose", 14).rotation[tip], tip_key(0.0f)));  // STEP
    CHECK(is_gltf_rotation(at_frame("pose", 15).rotation[tip], tip_key(30.0f)));
    const f32 u = 0.2f;  // CUBICSPLINE with zero tangents is 3u^2 - 2u^3
    CHECK(at_frame("slide", 6).translation[0].x == doctest::Approx((3 * u * u - 2 * u * u * u) * kScale).epsilon(1e-4));

    // Skinned positions at the end of the clip against a reference in glTF space.
    const Skeleton posed(m, at_frame("bend", 30));
    const Mat4 root_skin = Mat4::translation(Vec3(0, 0, 1));
    const Mat4 tip_skin =
        root_skin * Mat4::from_trs(Vec3(0, 0, 1), tip_key(90.0f), Vec3(1)) * inverse_affine(kTipWorld);
    for (size_t i = 0; i < posed.vertices.size(); ++i) {
        const gmdl::Vertex& v = m.vertices()[i];
        if (v.weights[0] != 255) continue;
        const Vec3 p = m.vertex_position(v);
        const Vec3 bind = Vec3(p.y, p.z, p.x) * (1.0f / kScale);
        CHECK(nearly_equal(posed.vertices[i],
                           to_engine(transform_point(v.bones[0] == tip ? tip_skin : root_skin, bind)), 2e-3f));
    }
}

TEST_CASE("modelc: hit boxes, attachments and events") {
    const Model& m = bar().model;
    const Skeleton bind(m, bind_pose(m));
    // The bone-space boxes give back the .gqc boxes (model space, relative to the bone's origin): exactly for bones at
    // right angles, the fin's (45 degrees) contains it.
    const Bounds boxes[3] = {{Vec3(-1, -2, -3), Vec3(1, 2, 3)}, {Vec3(-1, -1, 0), Vec3(1, 1, 10)}, {Vec3(-1), Vec3(1)}};
    REQUIRE(m.hitbox_count() == 3);
    for (u32 i = 0; i < 3; ++i) {
        CAPTURE(i);
        const gmdl::Hitbox& hb = m.hitbox(i);
        const Mat4& bone = bind.bones[hb.bone];
        Bounds back;
        for (int corner = 0; corner < 8; ++corner) {
            const Vec3 p((corner & 1) ? hb.maxs[0] : hb.mins[0], (corner & 2) ? hb.maxs[1] : hb.mins[1],
                         (corner & 4) ? hb.maxs[2] : hb.mins[2]);
            back.add_point(transform_point(bone, p) - bone.translation_part());
        }
        for (usize k = 0; k < 3; ++k) {
            CHECK(back.mins[k] <= boxes[i].mins[k] + 1e-4f);
            CHECK(back.maxs[k] >= boxes[i].maxs[k] - 1e-4f);
        }
        if (i < 2) CHECK(nearly_equal(back.size(), boxes[i].size(), 2e-4f));
    }
    CHECK(m.hitbox(0).group == gmdl::kHitHead);
    CHECK(m.hitbox(0).bone == static_cast<u32>(m.find_bone("tip")));

    // The attachment is 10 units in front of the tip, with the axes of the model.
    const i32 end = m.find_attachment("end");
    REQUIRE(end >= 0);
    const Mat4 at = attachment_transform(m, bind.bones, static_cast<u32>(end));
    CHECK(nearly_equal(at.translation_part(), Vec3(20, 0, 0), 1e-4f));
    CHECK(nearly_equal(transform_vector(at, Vec3(1, 2, 3)), Vec3(1, 2, 3), 1e-4f));

    REQUIRE(m.event_count() == 1);
    CHECK(std::string_view(m.event(0).name) == "mid");
    CHECK(m.event(0).anim == static_cast<u32>(m.find_anim("bend")));
    CHECK(m.event(0).frame == 15);
}

TEST_CASE("modelc: rigid props use node transforms and the model origin") {
    const TempDir dir("modelc");
    GltfWriter g;
    // A 1 m quad in the plane z = 0 facing +Z, on a node lifted by 0.5 m (+Y).
    g.add<f32>({-0.5f, 0, 0, 0.5f, 0, 0, 0.5f, 1, 0, -0.5f, 1, 0}, 3, "VEC3");
    g.add<u16>({0, 1, 2, 0, 2, 3}, 1, "SCALAR");
    g.write(dir, "panel",
            R"("scene":0,"scenes":[{"nodes":[1]}],
"nodes":[{"name":"panel","mesh":0,"translation":[0,0.5,0]},{"name":"root","children":[0]}],
"meshes":[{"name":"panel","primitives":[{"attributes":{"POSITION":0},"indices":1}]}])");
    write_file(dir.sub("models/panel.gqc"), R"(model panel {
    source "models/panel.gltf"
    scale 10
    attachment { name top  bone panel  offset 0 0 10 }
    attachment { name base  bone root  offset 1 2 3 }
    hitbox { bone root  group generic  mins -5 -5 0  maxs 5 5 15 }
}
)");
    const Compiled c(dir.str(), "models/panel.gqc");
    const Model& m = c.model;
    CHECK_FALSE(m.skinned());
    CHECK(m.bone_count() == 0);
    CHECK(c.report.bind_bounds_min[2] == doctest::Approx(5.0f).epsilon(1e-4));
    CHECK(c.report.bind_bounds_max[2] == doctest::Approx(15.0f).epsilon(1e-4));
    CHECK(c.report.bind_bounds_max[1] == doctest::Approx(5.0f).epsilon(1e-4));
    CHECK(c.warned("generated smooth normals"));
    for (const gmdl::Vertex& v : m.vertices()) {
        CHECK(nearly_equal(decode_oct_normal(v.normal_oct[0], v.normal_oct[1]), Vec3(1, 0, 0), 1e-4f));
        CHECK(v.weights[0] == 255);
        CHECK(v.bones[0] == 0);
    }
    const auto corner = [&](u32 i) { return m.vertex_position(m.vertices()[m.index(i)]); };
    CHECK(cross(corner(1) - corner(0), corner(2) - corner(0)).x > 0.0f);  // the winding faces +X too
    REQUIRE(m.attachment_count() == 2);
    CHECK(m.attachment(0).bone == kModelOriginBone);
    CHECK(nearly_equal(attachment_transform(m, {}, 0).translation_part(), Vec3(0, 0, 15), 1e-5f));
    CHECK(nearly_equal(attachment_transform(m, {}, 1).translation_part(), Vec3(1, 2, 3), 1e-5f));
    HitboxObb box;
    REQUIRE(hitbox_obbs(m, {}, Mat4::translation(Vec3(100, 0, 0)), std::span<HitboxObb>(&box, 1)) == 1);
    CHECK(nearly_equal(box.center, Vec3(100, 0, 7.5f), 1e-5f));
}

TEST_CASE("modelc: _OUTLINE marks the ink shell; its thickness is a share from 0 to 1") {
    const auto compile = [](const char* attributes, const std::vector<f32>& outline) {
        const TempDir dir("modelc");
        GltfWriter g;
        // Two quads in the plane z = 0: the surface and its shell.
        std::vector<f32> positions;
        for (int copy = 0; copy < 2; ++copy) positions.insert(positions.end(), {0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0});
        g.add(positions, 3, "VEC3");
        g.add<u16>({0, 1, 2, 0, 2, 3, 4, 6, 5, 4, 7, 6}, 1, "SCALAR");
        g.add(outline, 1, "SCALAR");
        g.write(dir, "sheet",
                std::string(R"("scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"name":"sheet","mesh":0}],)") +
                    R"("meshes":[{"name":"sheet","primitives":[{"attributes":{)" + attributes + R"(},"indices":1}]}])");
        write_file(dir.sub("models/sheet.gqc"), "model sheet { source \"models/sheet.gltf\" }");
        return Compiled(dir.str(), "models/sheet.gqc");
    };
    const Compiled inked = compile(R"("POSITION":0,"_OUTLINE":2)", {0, 0, 0, 0, 0.5f, 1, 1, 7});  // 7 is clamped
    REQUIRE(inked.model.vertices().size() == 8);  // the shell's vertices are not merged with the surface's
    std::vector<int> shares;
    for (const gmdl::Vertex& v : inked.model.vertices()) shares.push_back(v.outline);
    std::sort(shares.begin(), shares.end());
    CHECK(shares == std::vector<int>{0, 0, 0, 0, 32768, 65535, 65535, 65535});
    const Compiled plain = compile(R"("POSITION":0)", {0});
    for (const gmdl::Vertex& v : plain.model.vertices()) CHECK(v.outline == 0);
    CHECK_THROWS_AS(compile(R"("POSITION":0,"_OUTLINE":2)", {0, 1}), modelc::Error);  // one share per vertex
}

TEST_CASE("modelc: the .gqc is parsed, and errors are reported") {
    const modelc::GqcSpec spec = modelc::parse_gqc(kBarGqc, "bar.gqc");
    CHECK(spec.name == "bar");
    CHECK(spec.source == "models/bar.gltf");
    CHECK(spec.scale == doctest::Approx(10.0));
    CHECK(spec.lods.at(0).mesh == "bar");
    CHECK(spec.anims.at(0).loop);
    CHECK_FALSE(spec.anims.at(1).loop);
    CHECK(spec.hitboxes.at(0).group == gmdl::kHitHead);
    CHECK(modelc::hit_group_from_name("leg") == gmdl::kHitLeg);
    CHECK(modelc::hit_group_from_name("tail") == -1);
    for (const char* bad :
         {"model x { scale 2 }",                 // no source
          "model x { source \"a\" anim }",       // anim without a name
          "model x { source a\n lod 7 \"m\" }",  // no such LOD
          "model x { source a\n hitbox { bone b group nope mins 0 0 0 maxs 1 1 1 } }",
          "model x { source a\n hitbox { bone b mins 2 0 0 maxs 1 1 1 } }", "model x { source a"}) {  // unbalanced
        CHECK_THROWS_AS(modelc::parse_gqc(bad, "x.gqc"), modelc::Error);
    }

    const TempDir dir("modelc");
    write_bar(dir);
    write_file(dir.sub("models/broken.gltf"), "{\"asset\":{\"version\":\"2.0\"},\"meshes\":[");
    const struct {
        const char* body;
        const char* error;
    } cases[] = {
        {"source \"models/bar.gltf\"\n anim missing", "not found"},
        {"source \"models/bar.gltf\"\n lod 0 \"nomesh\"", "not found"},
        {"source \"models/none.gltf\"", "not found"},
        {"source \"models/broken.gltf\"", "cannot parse"},
        {"source \"models/bar.gltf\"\n hitbox { bone nobone mins 0 0 0 maxs 1 1 1 }", "unknown bone"},
        {"source \"models/bar.gltf\"\n anim bend\n event { anim bend frame 99 name x }", "beyond the end"},
        {"source \"models/bar.gltf\"\n event { anim walk frame 1 name x }", "not exported"},
    };
    const std::string out = dir.sub("out/bar.gmdl");
    const auto compile = [&](const char* gqc) {
        return grim_test::run_tool(modelc::run, {dir.sub(gqc), "-o", out, "--content", dir.str()});
    };
    for (const auto& c : cases) {
        write_file(dir.sub("models/e.gqc"), std::string("model e { ") + c.body + " }");
        const auto r = compile("models/e.gqc");
        CHECK(r.code == modelc::kExitError);
        CHECK_MESSAGE(contains(r.err, c.error), r.err);
    }
    CHECK(compile("models/nope.gqc").code == modelc::kExitError);
    CHECK_FALSE(grim_test::stdfs::exists(out));
    CHECK(grim_test::run_tool(modelc::run, {}).code == modelc::kExitUsage);
    CHECK(grim_test::run_tool(modelc::run, {"--bogus"}).code == modelc::kExitUsage);

    const auto ok = compile("models/bar.gqc");
    CHECK(ok.code == modelc::kExitOk);
    CHECK(contains(ok.out, "lod 0: 20 verts"));
    CHECK(contains(grim_test::run_tool(modelc::run, {"--dump", out}).out, "event mid on bend frame 15"));
}

TEST_CASE("modelc: the content's models compile without warnings, and the character keeps its contract") {
    const std::string content = grim_test::source_path("content");
    for (const char* gqc :
         {"models/viewmodels/v_fireball_staff.gqc", "models/world/w_fireball_staff.gqc", "models/props/crate.gqc",
          "models/props/torch.gqc", "models/props/ice_wall.gqc", "models/props/bulwark.gqc"}) {
        CAPTURE(gqc);
        CHECK(Compiled(content, gqc).report.warnings.empty());
    }
    const Compiled c(content, "models/characters/blockout.gqc");
    const Model& m = c.model;
    CHECK(c.report.warnings.empty());  // the inverse binds agree with the rest pose
    CHECK(m.bone_count() == 20);
    CHECK(m.anim_count() == 30);
    CHECK(m.hitbox_count() == 16);
    CHECK(m.attachment_count() == 6);
    CHECK(m.event_count() == 26);
    REQUIRE(m.lod_count() == 3);
    CHECK(c.report.lods[0].triangles == 2032);
    CHECK(c.report.lods[1].triangles == 1002);
    CHECK(c.report.lods[2].triangles == 466);
    CHECK(m.lod(1).screen_height == doctest::Approx(0.25f));
    // 72 units tall, standing on the origin, facing +X with its left hand on the left (+Y).
    CHECK(c.report.bind_bounds_min[2] >= -0.01f);
    CHECK(c.report.bind_bounds_max[2] == doctest::Approx(72.2f).epsilon(0.01));
    const Skeleton bind(m, bind_pose(m));
    CHECK(nearly_equal(bind.bones[m.find_bone("head")].translation_part(), Vec3(0, 0, 64), 1e-3f));
    CHECK(nearly_equal(bind.bones[m.find_bone("hand_l")].translation_part(), Vec3(0, 28.5f, 58), 1e-3f));
    const Mat4 eyes = attachment_transform(m, bind.bones, static_cast<u32>(m.find_attachment("eyes")));
    CHECK(nearly_equal(eyes.translation_part(), Vec3(3.9f, 0, 67.6f), 1e-3f));
    check_bind_pose_reproduces_mesh(m);
    // No clip sinks into the floor; kneeling presses a knee about 0.1 units into it.
    for (u32 a = 0; a < m.anim_count(); ++a) {
        const std::string name = m.anim_name(a);
        f32 lowest = 1e9f;
        for (u32 frame = 0; frame < m.anim(a).num_frames; ++frame) {
            Pose pose;
            sample_anim(m, a, static_cast<f32>(frame) / m.anim(a).fps, false, pose);
            for (const Vec3& p : Skeleton(m, pose).vertices) lowest = min(lowest, p.z);
        }
        CHECK_MESSAGE(lowest > (name.starts_with("death_") ? -1.3f : -0.15f), name);
    }
    std::vector<std::pair<u32, std::string>> steps;
    for (u32 i = 0; i < m.event_count(); ++i) {
        const gmdl::Event& e = m.event(i);
        if (std::string_view(m.anim_name(e.anim)) == "walk") steps.emplace_back(e.frame, e.name);
    }
    CHECK((steps == std::vector<std::pair<u32, std::string>>{{0, "footstep"}, {15, "footstep"}}));
}
