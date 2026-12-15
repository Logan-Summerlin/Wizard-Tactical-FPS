// engine/anim: .gmdl validation, sampling, blending, matrices, attachments,
// hit boxes, events and corrupt-input hardening. The test builds its own
// small .gmdl images (independent of modelc).
#include <doctest.h>

#include <cmath>
#include <cstddef>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include "engine/anim/anim.h"
#include "engine/anim/model.h"
#include "engine/core/rng.h"
#include "engine/fs/fs.h"

using namespace grim;

namespace {

// ---------------------------------------------------------------------------
// A hand-built test model
//
//   bones: 0 root (origin), 1 spine (0,0,10), 2 head (0,0,10 from spine),
//          3 arm (0,5,8 from spine, bind rotated 90 deg about +Z)
//   clip 0 "wave": 3 frames @ 10 fps, loop; frame 1 rotates the spine 90 deg
//                  about +X, frame 2 == frame 0. Root translates +X by frame.
//   clip 1 "nod":  2 frames @ 10 fps; head rotated 90 deg about +Y at frame 1.
// ---------------------------------------------------------------------------

struct TestModelSpec {
    bool skinned = true;
};

Quat axis_angle(Vec3 axis, f32 degrees) { return Quat::from_axis_angle(axis, degrees * kDegToRad); }

void put_name(char* dst, usize cap, const char* name) {
    std::memset(dst, 0, cap);
    std::strncpy(dst, name, cap - 1);
}

void to_snorm(const Quat& q, i16 out[4]) {
    const f32 c[4] = {q.x, q.y, q.z, q.w};
    for (int i = 0; i < 4; ++i) out[i] = static_cast<i16>(std::lround(clamp(c[i], -1.0f, 1.0f) * 32767.0f));
}

template <typename T>
u32 append(std::vector<u8>& out, const std::vector<T>& items) {
    while (out.size() % 16) out.push_back(0);
    const u32 ofs = static_cast<u32>(out.size());
    const u8* p = reinterpret_cast<const u8*>(items.data());
    out.insert(out.end(), p, p + items.size() * sizeof(T));
    return ofs;
}

struct BuiltModel {
    std::vector<u8> bytes;
    // Bind model-space matrices used to build the inverse binds.
    Mat4 bind_model[4];
};

// Local bind pose of the four bones: translation and rotation relative to the parent.
struct TestBindPose {
    Vec3 t[4] = {Vec3(0, 0, 0), Vec3(0, 0, 10), Vec3(0, 0, 10), Vec3(0, 5, 8)};
    Quat r[4] = {Quat(), Quat(), Quat(), axis_angle(Vec3(0, 0, 1), 90.0f)};
};

// The four bones. bind_model receives their bind model-space matrices, from
// which the inverse binds are built.
std::vector<gmdl::Bone> make_test_bones(const TestBindPose& bind, Mat4 bind_model[4]) {
    const char* names[4] = {"root", "spine", "head", "arm"};
    const i32 parents[4] = {-1, 0, 1, 1};
    std::vector<gmdl::Bone> bones(4);
    for (size_t b = 0; b < 4; ++b) {
        gmdl::Bone& gb = bones[b];
        std::memset(&gb, 0, sizeof(gb));
        put_name(gb.name, sizeof(gb.name), names[b]);
        gb.parent = parents[b];
        gb.bind_translation[0] = bind.t[b].x;
        gb.bind_translation[1] = bind.t[b].y;
        gb.bind_translation[2] = bind.t[b].z;
        gb.bind_rotation[0] = bind.r[b].x;
        gb.bind_rotation[1] = bind.r[b].y;
        gb.bind_rotation[2] = bind.r[b].z;
        gb.bind_rotation[3] = bind.r[b].w;
        gb.bind_scale[0] = gb.bind_scale[1] = gb.bind_scale[2] = 1.0f;
        const Mat4 local = Mat4::from_trs(bind.t[b], bind.r[b], Vec3(1.0f));
        bind_model[b] = parents[b] >= 0 ? bind_model[parents[b]] * local : local;
        const Mat4 inv = inverse_affine(bind_model[b]);
        for (int row = 0; row < 3; ++row) {
            for (int col = 0; col < 4; ++col) gb.inverse_bind[row * 4 + col] = inv.at(row, col);
        }
    }
    return bones;
}

// 6 vertices: a quad on the spine (its vertex 3 is weighted half to the head)
// and a triangle on the head. `q` quantises a coordinate over [-10, 30], the
// range the header declares.
std::vector<gmdl::Vertex> make_test_vertices() {
    auto q = [](f32 v) { return static_cast<u16>(std::lround((v + 10.0f) / 40.0f * 65535.0f)); };
    const Vec3 pos[6] = {Vec3(-2, 0, 5),  Vec3(2, 0, 5),  Vec3(2, 0, 15),
                         Vec3(-2, 0, 15), Vec3(0, 0, 22), Vec3(0, 2, 24)};
    const u8 vb[6] = {1, 1, 1, 1, 2, 2};
    std::vector<gmdl::Vertex> verts(6);
    for (size_t i = 0; i < 6; ++i) {
        gmdl::Vertex& v = verts[i];
        std::memset(&v, 0, sizeof(v));
        v.pos[0] = q(pos[i].x);
        v.pos[1] = q(pos[i].y);
        v.pos[2] = q(pos[i].z);
        v.normal_oct[0] = 0;
        v.normal_oct[1] = 32767;
        v.bones[0] = vb[i];
        v.bones[1] = (i == 3) ? 2 : vb[i];
        v.weights[0] = (i == 3) ? 128 : 255;
        v.weights[1] = static_cast<u8>(255 - v.weights[0]);
    }
    return verts;
}

// Mesh 0: 2 triangles (vertices 0-3); mesh 1: 1 triangle (base vertex 3).
std::vector<gmdl::Mesh> make_test_meshes() {
    std::vector<gmdl::Mesh> meshes(2);
    std::memset(meshes.data(), 0, sizeof(gmdl::Mesh) * 2);
    meshes[0].first_index = 0;
    meshes[0].num_indices = 6;
    meshes[0].base_vertex = 0;
    meshes[0].num_vertices = 4;
    put_name(meshes[0].material, sizeof(meshes[0].material), "models/test");
    meshes[1].first_index = 6;
    meshes[1].num_indices = 3;
    meshes[1].base_vertex = 3;
    meshes[1].num_vertices = 3;
    put_name(meshes[1].material, sizeof(meshes[1].material), "models/test_lod1");
    return meshes;
}

// The clip table: "wave" (3 frames, loop) and "nod" (2 frames), both at 10 fps.
std::vector<gmdl::Anim> make_test_anims() {
    std::vector<gmdl::Anim> anims(2);
    std::memset(anims.data(), 0, sizeof(gmdl::Anim) * 2);
    put_name(anims[0].name, sizeof(anims[0].name), "wave");
    anims[0].num_frames = 3;
    anims[0].fps = 10.0f;
    anims[0].flags = gmdl::kAnimLoop;
    anims[0].data_offset = 0;
    put_name(anims[1].name, sizeof(anims[1].name), "nod");
    anims[1].num_frames = 2;
    anims[1].fps = 10.0f;
    anims[1].data_offset = 3 * 4 * sizeof(gmdl::AnimKey);
    return anims;
}

// The keys of both clips: one per bone per frame, "wave" first.
std::vector<gmdl::AnimKey> make_test_keys(const TestBindPose& bind) {
    std::vector<gmdl::AnimKey> keys;
    auto key = [&](Vec3 tr, Quat rot) {
        gmdl::AnimKey k{};
        k.translation[0] = tr.x;
        k.translation[1] = tr.y;
        k.translation[2] = tr.z;
        to_snorm(rot, k.rotation);
        keys.push_back(k);
    };
    for (int f = 0; f < 3; ++f) {
        key(Vec3(f == 1 ? 4.0f : 0.0f, 0, 0), Quat());
        key(bind.t[1], f == 1 ? axis_angle(Vec3(1, 0, 0), 90.0f) : Quat());
        key(bind.t[2], Quat());
        key(bind.t[3], bind.r[3]);
    }
    for (int f = 0; f < 2; ++f) {
        key(bind.t[0], Quat());
        key(bind.t[1], Quat());
        key(bind.t[2], f == 1 ? axis_angle(Vec3(0, 1, 0), 90.0f) : Quat());
        key(bind.t[3], bind.r[3]);
    }
    return keys;
}

// "eyes" on the head bone and "base" on the model origin.
std::vector<gmdl::Attachment> make_test_attachments() {
    std::vector<gmdl::Attachment> atts(2);
    std::memset(atts.data(), 0, sizeof(gmdl::Attachment) * 2);
    put_name(atts[0].name, sizeof(atts[0].name), "eyes");
    atts[0].bone = 2;
    atts[0].translation[0] = 3.0f;
    atts[0].translation[2] = 2.0f;
    atts[0].rotation[3] = 1.0f;
    put_name(atts[1].name, sizeof(atts[1].name), "base");
    atts[1].bone = kModelOriginBone;
    atts[1].translation[2] = -1.0f;
    atts[1].rotation[3] = 1.0f;
    return atts;
}

// "step" and "cycle" on clip 0, "nod_done" on clip 1.
std::vector<gmdl::Event> make_test_events() {
    std::vector<gmdl::Event> events(3);
    std::memset(events.data(), 0, sizeof(gmdl::Event) * 3);
    events[0].anim = 0;
    events[0].frame = 1;
    put_name(events[0].name, sizeof(events[0].name), "step");
    events[1].anim = 0;
    events[1].frame = 2;  // loop's last frame == next cycle's frame 0
    put_name(events[1].name, sizeof(events[1].name), "cycle");
    events[2].anim = 1;
    events[2].frame = 1;
    put_name(events[2].name, sizeof(events[2].name), "nod_done");
    return events;
}

BuiltModel build_test_model() {
    BuiltModel bm;
    gmdl::Header h{};
    h.magic = gmdl::kMagic;
    h.version = gmdl::kVersion;
    h.flags = gmdl::kFlagSkinned;

    // Bones.
    const TestBindPose bind;
    const std::vector<gmdl::Bone> bones = make_test_bones(bind, bm.bind_model);

    // Geometry: 6 vertices (a quad on the spine, a triangle on the head),
    // positions quantised over [-10, 30].
    h.pos_offset[0] = h.pos_offset[1] = h.pos_offset[2] = -10.0f;
    h.pos_scale[0] = h.pos_scale[1] = h.pos_scale[2] = 40.0f;
    h.uv_scale[0] = h.uv_scale[1] = 1.0f;
    const std::vector<gmdl::Vertex> verts = make_test_vertices();
    const std::vector<u16> idx = {0, 1, 2, 0, 2, 3, 0, 1, 2};  // mesh 0: 2 tris (verts 0-3), mesh 1: 1 tri (base 3)
    const std::vector<gmdl::Mesh> meshes = make_test_meshes();
    std::vector<gmdl::Lod> lods(2);
    lods[0] = {0, 1, 0.0f, 0};
    lods[1] = {1, 1, 0.25f, 0};

    // Clips.
    const std::vector<gmdl::Anim> anims = make_test_anims();
    const std::vector<gmdl::AnimKey> keys = make_test_keys(bind);

    std::vector<gmdl::Hitbox> hitboxes(2);
    hitboxes[0] = {2, gmdl::kHitHead, {-2, -3, -1}, {2, 3, 5}};
    hitboxes[1] = {3, gmdl::kHitArm, {0, -1, -1}, {6, 1, 1}};
    const std::vector<gmdl::Attachment> atts = make_test_attachments();
    const std::vector<gmdl::Event> events = make_test_events();

    h.num_vertices = 6;
    h.num_indices = static_cast<u32>(idx.size());
    h.index_size = 2;
    h.num_meshes = 2;
    h.num_lods = 2;
    h.num_bones = 4;
    h.num_anims = 2;
    h.num_hitboxes = 2;
    h.num_attachments = 2;
    h.num_events = 3;
    h.bounds_min[0] = -10;
    h.bounds_min[1] = -10;
    h.bounds_min[2] = -10;
    h.bounds_max[0] = 30;
    h.bounds_max[1] = 30;
    h.bounds_max[2] = 30;

    std::vector<u8>& out = bm.bytes;
    out.resize(sizeof(gmdl::Header));
    h.ofs_vertices = append(out, verts);
    h.ofs_indices = append(out, idx);
    h.ofs_meshes = append(out, meshes);
    h.ofs_lods = append(out, lods);
    h.ofs_bones = append(out, bones);
    h.ofs_anims = append(out, anims);
    h.ofs_anim_data = append(out, keys);
    h.anim_data_size = static_cast<u32>(keys.size() * sizeof(gmdl::AnimKey));
    h.ofs_hitboxes = append(out, hitboxes);
    h.ofs_attachments = append(out, atts);
    h.ofs_events = append(out, events);
    std::memcpy(out.data(), &h, sizeof(h));
    return bm;
}

Model load_test_model() {
    static const BuiltModel bm = build_test_model();
    Model m;
    const Status st = m.load(std::span<const u8>(bm.bytes.data(), bm.bytes.size()));
    REQUIRE_MESSAGE(st.ok(), (st.ok() ? "" : st.error().message));
    return m;
}

f32 quat_angle_deg(const Quat& a, const Quat& b) {
    const f32 d = std::fabs(dot(normalize(a), normalize(b)));
    return 2.0f * std::acos(clamp(d, 0.0f, 1.0f)) * kRadToDeg;
}

gmdl::Header header_of(const std::vector<u8>& bytes) {
    gmdl::Header h;
    std::memcpy(&h, bytes.data(), sizeof(h));
    return h;
}

void patch_header(std::vector<u8>& bytes, const gmdl::Header& h) { std::memcpy(bytes.data(), &h, sizeof(h)); }

bool loads(const std::vector<u8>& bytes) {
    Model m;
    return m.load(std::span<const u8>(bytes.data(), bytes.size())).ok();
}

}  // namespace

TEST_CASE("anim: model loads and exposes its data") {
    const Model m = load_test_model();
    CHECK(m.loaded());
    CHECK(m.skinned());
    CHECK(m.bone_count() == 4);
    CHECK(m.find_bone("head") == 2);
    CHECK(m.find_bone("nope") == -1);
    CHECK(m.bone_parent(3) == 1);
    CHECK(m.anim_count() == 2);
    CHECK(m.find_anim("nod") == 1);
    CHECK(m.anim_loops(0));
    CHECK_FALSE(m.anim_loops(1));
    CHECK(m.anim_duration(0) == doctest::Approx(0.2f));
    CHECK(m.anim_duration(1) == doctest::Approx(0.1f));
    CHECK(m.mesh_count() == 2);
    CHECK(m.lod_count() == 2);
    CHECK(m.lod_meshes(1).size() == 1);
    CHECK(std::string_view(m.lod_meshes(1)[0].material) == "models/test_lod1");
    CHECK(m.index(7) == 1);
    CHECK(m.hitbox_count() == 2);
    CHECK(m.find_attachment("eyes") == 0);
    CHECK(m.event_count() == 3);
    CHECK(m.event_id(0) == "step"_sid);
    // Dequantisation.
    const Vec3 p = m.vertex_position(m.vertices()[2]);
    CHECK(p.x == doctest::Approx(2.0f).epsilon(1e-3));
    CHECK(p.z == doctest::Approx(15.0f).epsilon(1e-3));
    const Vec3 n = m.vertex_normal(m.vertices()[0]);
    CHECK(n.y == doctest::Approx(1.0f));
    // LOD selection: LOD1 below a quarter of the screen.
    CHECK(m.select_lod(0.5f) == 0);
    CHECK(m.select_lod(0.2f) == 1);
    CHECK(m.memory_bytes() > 0);
}

TEST_CASE("anim: octahedral normals round trip") {
    Rng rng(7);
    for (int i = 0; i < 1000; ++i) {
        const Vec3 n = normalize(Vec3(rng.range_f32(-1, 1), rng.range_f32(-1, 1), rng.range_f32(-1, 1)));
        if (length_sq(n) < 0.5f) continue;
        const f32 l1 = std::fabs(n.x) + std::fabs(n.y) + std::fabs(n.z);
        f32 ox = n.x / l1, oy = n.y / l1;
        if (n.z < 0.0f) {
            const f32 x = ox;
            ox = (1.0f - std::fabs(oy)) * (x >= 0.0f ? 1.0f : -1.0f);
            oy = (1.0f - std::fabs(x)) * (oy >= 0.0f ? 1.0f : -1.0f);
        }
        const Vec3 d = decode_oct_normal(static_cast<i16>(std::lround(ox * 32767.0f)),
                                         static_cast<i16>(std::lround(oy * 32767.0f)));
        CHECK(dot(d, n) > 0.99999f);
    }
}

TEST_CASE("anim: sampling at key times and between them") {
    const Model m = load_test_model();
    Pose pose;
    sample_anim(m, 0, 0.0f, true, pose);
    CHECK(pose.bone_count == 4);
    CHECK(quat_angle_deg(pose.rotation[1], Quat()) < 0.05f);
    sample_anim(m, 0, 0.1f, true, pose);  // frame 1
    CHECK(quat_angle_deg(pose.rotation[1], axis_angle(Vec3(1, 0, 0), 90.0f)) < 0.05f);
    CHECK(pose.translation[0].x == doctest::Approx(4.0f));
    sample_anim(m, 0, 0.05f, true, pose);  // halfway: nlerp of 0 and 90 deg
    CHECK(quat_angle_deg(pose.rotation[1], axis_angle(Vec3(1, 0, 0), 45.0f)) < 0.05f);
    CHECK(pose.translation[0].x == doctest::Approx(2.0f));
    // Loop wraps at the duration (0.2 s): 0.25 s == 0.05 s.
    sample_anim(m, 0, 0.25f, true, pose);
    CHECK(quat_angle_deg(pose.rotation[1], axis_angle(Vec3(1, 0, 0), 45.0f)) < 0.05f);
    sample_anim(m, 0, -0.15f, true, pose);  // negative time wraps too
    CHECK(quat_angle_deg(pose.rotation[1], axis_angle(Vec3(1, 0, 0), 45.0f)) < 0.05f);
    // Non-looping clips clamp.
    sample_anim(m, 1, 5.0f, false, pose);
    CHECK(quat_angle_deg(pose.rotation[2], axis_angle(Vec3(0, 1, 0), 90.0f)) < 0.05f);
    sample_anim(m, 1, -1.0f, false, pose);
    CHECK(quat_angle_deg(pose.rotation[2], Quat()) < 0.05f);
    // NaN time does not poison the pose.
    sample_anim(m, 0, std::nanf(""), true, pose);
    CHECK(is_finite(pose.translation[0]));
    // Out-of-range clip: bind pose.
    sample_anim(m, 99, 0.0f, true, pose);
    CHECK(quat_angle_deg(pose.rotation[3], m.bind_rotation(3)) < 0.01f);
    // Masked sampling leaves other bones alone.
    Pose masked;
    pose_set_bind(m, masked);
    masked.translation[0] = Vec3(99, 0, 0);
    BoneMask only_spine;
    only_spine.set(1);
    sample_anim(m, 0, 0.1f, true, masked, &only_spine);
    CHECK(masked.translation[0].x == 99.0f);
    CHECK(quat_angle_deg(masked.rotation[1], axis_angle(Vec3(1, 0, 0), 90.0f)) < 0.05f);
}

TEST_CASE("anim: model space, skin matrices and attachments") {
    const Model m = load_test_model();
    Pose pose;
    pose_set_bind(m, pose);
    Mat4 ms[kMaxBones];
    compute_model_space(m, pose, ms);
    CHECK(nearly_equal(ms[2].translation_part(), Vec3(0, 0, 20)));
    CHECK(nearly_equal(ms[3].translation_part(), Vec3(0, 5, 18)));
    SkinMatrix skin[kMaxBones];
    compute_skin_matrices(m, ms, skin);
    for (u32 b = 0; b < m.bone_count(); ++b) {
        // Bind pose: every skin matrix is the identity.
        const Vec3 p(3, -4, 5);
        CHECK(nearly_equal(skin_transform_point(skin[b], p), p, 1e-4f));
    }
    // Frame 1 of "wave": the spine turns 90 deg about +X, so the head (10
    // units up the spine) swings to -Y; the root moves +4 X.
    sample_anim(m, 0, 0.1f, true, pose);
    compute_model_space(m, pose, ms);
    CHECK(nearly_equal(ms[2].translation_part(), Vec3(4, -10, 10), 1e-2f));
    compute_skin_matrices(m, ms, skin);
    // Vertex 4 (head-bound, bind (0,0,22)) follows the head.
    const gmdl::Vertex& v = m.vertices()[4];
    const Vec3 bind = m.vertex_position(v);
    const Vec3 posed = skin_transform_point(skin[v.bones[0]], bind);
    CHECK(nearly_equal(posed, Vec3(4, -12, 10), 1e-2f));

    // Attachments: "eyes" is (3, 0, 2) in head space; "base" is model space.
    pose_set_bind(m, pose);
    compute_model_space(m, pose, ms);
    CHECK(nearly_equal(attachment_transform(m, ms, 0).translation_part(), Vec3(3, 0, 22)));
    CHECK(nearly_equal(attachment_transform(m, ms, 1).translation_part(), Vec3(0, 0, -1)));
    CHECK(nearly_equal(attachment_transform(m, {}, 1).translation_part(), Vec3(0, 0, -1)));
    CHECK(nearly_equal(attachment_transform(m, ms, 99).translation_part(), Vec3()));

    // Partial evaluation (server hit box bones).
    const BoneMask hb = bone_mask_hitboxes(m);
    CHECK(hb.test(0));
    CHECK(hb.test(1));
    CHECK(hb.test(2));
    CHECK(hb.test(3));
    BoneMask head_only;
    head_only.set(2);
    const BoneMask with_parents = bone_mask_with_ancestors(m, head_only);
    CHECK(with_parents.test(0));
    CHECK(with_parents.test(1));
    CHECK_FALSE(with_parents.test(3));
    Mat4 partial[kMaxBones];
    compute_model_space(m, pose, partial, &with_parents);
    CHECK(nearly_equal(partial[2].translation_part(), Vec3(0, 0, 20)));
}

TEST_CASE("anim: blending and masks") {
    const Model m = load_test_model();
    Pose a, b, out;
    sample_anim(m, 0, 0.0f, true, a);
    sample_anim(m, 0, 0.1f, true, b);
    blend_poses(a, b, 0.5f, out);
    CHECK(quat_angle_deg(out.rotation[1], axis_angle(Vec3(1, 0, 0), 45.0f)) < 0.05f);
    CHECK(out.translation[0].x == doctest::Approx(2.0f));
    blend_poses(a, b, 2.0f, out);  // weights clamp to [0, 1]
    CHECK(quat_angle_deg(out.rotation[1], axis_angle(Vec3(1, 0, 0), 90.0f)) < 0.05f);
    // Aliasing the output with an input works.
    Pose c = a;
    blend_poses(c, b, 1.0f, c);
    CHECK(quat_angle_deg(c.rotation[1], b.rotation[1]) < 0.01f);

    const BoneMask upper = bone_mask_subtree(m, "spine");
    CHECK_FALSE(upper.test(0));
    CHECK(upper.test(1));
    CHECK(upper.test(2));
    CHECK(upper.test(3));
    CHECK(bone_mask_subtree(m, "head").bits == (1ull << 2));
    CHECK(bone_mask_subtree(m, "missing").empty());
    CHECK(bone_mask_subtree(m, 77u).empty());

    // Layer "nod" (head turned) over "wave" frame 1, head only.
    Pose layer;
    sample_anim(m, 1, 0.1f, false, layer);
    Pose base = b;
    blend_masked(base, layer, bone_mask_subtree(m, "head"), 1.0f, base);
    CHECK(quat_angle_deg(base.rotation[2], axis_angle(Vec3(0, 1, 0), 90.0f)) < 0.05f);
    CHECK(quat_angle_deg(base.rotation[1], axis_angle(Vec3(1, 0, 0), 90.0f)) < 0.05f);  // untouched
    CHECK(base.translation[0].x == doctest::Approx(4.0f));
}

TEST_CASE("anim: hit box OBBs") {
    const Model m = load_test_model();
    Pose pose;
    pose_set_bind(m, pose);
    Mat4 ms[kMaxBones];
    compute_model_space(m, pose, ms);
    // Entity at (100, 0, 0) turned 90 deg left (yaw): model +X -> world +Y.
    const Mat4 entity = Mat4::translation(Vec3(100, 0, 0)) * Mat4::rotation(Vec3(0, 0, 1), kHalfPi);
    HitboxObb boxes[4];
    const u32 n = hitbox_obbs(m, ms, entity, boxes);
    REQUIRE(n == 2);
    // Head box: bone origin (0,0,20), box centre (0,0,2) in bone space.
    CHECK(nearly_equal(boxes[0].center, Vec3(100, 0, 22), 1e-4f));
    CHECK(nearly_equal(boxes[0].half_extents, Vec3(2, 3, 3), 1e-5f));
    CHECK(nearly_equal(boxes[0].axes[0], Vec3(0, 1, 0), 1e-5f));
    CHECK(boxes[0].group == gmdl::kHitHead);
    CHECK(boxes[0].bone == 2);
    // Arm box: bone at (0,5,18) rotated 90 deg about Z; box centre (3,0,0) in
    // bone space -> model (0, 8, 18) -> world (92, 0, 18).
    CHECK(nearly_equal(boxes[1].center, Vec3(92, 0, 18), 1e-4f));
    CHECK(nearly_equal(boxes[1].axes[0], Vec3(-1, 0, 0), 1e-5f));
    CHECK(boxes[1].group == gmdl::kHitArm);
    // Capacity is respected; missing bone matrices skip bone-relative boxes.
    CHECK(hitbox_obbs(m, ms, entity, std::span<HitboxObb>(boxes, 1)) == 1);
    CHECK(hitbox_obbs(m, {}, entity, boxes) == 0);
    // Layout compatibility with collision's Obb (center, axes[3], half_extents).
    static_assert(offsetof(HitboxObb, center) == 0);
    static_assert(offsetof(HitboxObb, axes) == sizeof(Vec3));
    static_assert(offsetof(HitboxObb, half_extents) == 4 * sizeof(Vec3));
}

TEST_CASE("anim: events crossed between two times") {
    const Model m = load_test_model();
    u32 ev[8];
    // "wave": step at 0.1 s, cycle at frame 2 == the next cycle's 0.0 s.
    CHECK(anim_events_crossed(m, 0, 0.0f, 0.05f, true, ev) == 1);
    CHECK(ev[0] == 1);  // the cycle event fires at the start
    CHECK(anim_events_crossed(m, 0, 0.05f, 0.15f, true, ev) == 1);
    CHECK(ev[0] == 0);
    CHECK(anim_events_crossed(m, 0, 0.15f, 0.19f, true, ev) == 0);
    // Across the wrap: [0.15, 0.25) contains 0.2 (cycle).
    CHECK(anim_events_crossed(m, 0, 0.15f, 0.25f, true, ev) == 1);
    CHECK(ev[0] == 1);
    // Several cycles in one step, in time order.
    REQUIRE(anim_events_crossed(m, 0, 0.05f, 0.45f, true, ev) == 4);
    CHECK(ev[0] == 0);  // 0.1
    CHECK(ev[1] == 1);  // 0.2
    CHECK(ev[2] == 0);  // 0.3
    CHECK(ev[3] == 1);  // 0.4
    // Half-open intervals: consecutive updates fire each event once.
    u32 fired = 0;
    for (int i = 0; i < 100; ++i)
        fired += anim_events_crossed(m, 0, static_cast<f32>(i) * 0.01f, static_cast<f32>(i + 1) * 0.01f, true, ev);
    CHECK(fired == 10);  // 5 cycles x 2 events in [0, 1)
    // Non-looping: the last-frame event fires once the time passes the end.
    CHECK(anim_events_crossed(m, 1, 0.0f, 0.09f, false, ev) == 0);
    CHECK(anim_events_crossed(m, 1, 0.09f, 0.2f, false, ev) == 1);
    CHECK(ev[0] == 2);
    CHECK(anim_events_crossed(m, 1, 0.2f, 5.0f, false, ev) == 0);
    // Degenerate input.
    CHECK(anim_events_crossed(m, 0, 0.3f, 0.1f, true, ev) == 0);
    CHECK(anim_events_crossed(m, 0, 0.0f, std::nanf(""), true, ev) == 0);
    CHECK(anim_events_crossed(m, 9, 0.0f, 1.0f, true, ev) == 0);
    CHECK(anim_events_crossed(m, 0, 0.0f, 1.0f, true, std::span<u32>(ev, 2)) == 2);
}

TEST_CASE("anim: geometry can be skipped or released") {
    const BuiltModel bm = build_test_model();
    Model m;
    REQUIRE(m.load(std::span<const u8>(bm.bytes.data(), bm.bytes.size()), MemTag::Models, MODEL_LOAD_NO_GEOMETRY).ok());
    CHECK_FALSE(m.has_geometry());
    CHECK(m.vertices().empty());
    CHECK(m.bone_count() == 4);
    Pose pose;
    sample_anim(m, 0, 0.1f, true, pose);
    CHECK(pose.translation[0].x == doctest::Approx(4.0f));
    Model g;
    REQUIRE(g.load(std::span<const u8>(bm.bytes.data(), bm.bytes.size())).ok());
    CHECK(g.has_geometry());
    g.release_geometry();
    CHECK(g.vertices().empty());
    CHECK(g.hitbox_count() == 2);
}

TEST_CASE("anim: structural corruption is rejected") {
    const BuiltModel bm = build_test_model();
    const gmdl::Header good = header_of(bm.bytes);
    CHECK(loads(bm.bytes));
    CHECK_FALSE(loads({}));

    auto with_header = [&](auto mutate) {
        std::vector<u8> bytes = bm.bytes;
        gmdl::Header h = good;
        mutate(h);
        patch_header(bytes, h);
        return loads(bytes);
    };
    CHECK_FALSE(with_header([](gmdl::Header& h) { h.magic = 0x12345678; }));
    CHECK_FALSE(with_header([](gmdl::Header& h) { h.version = 2; }));
    CHECK_FALSE(with_header([](gmdl::Header& h) { h.index_size = 3; }));
    CHECK_FALSE(with_header([](gmdl::Header& h) { h.num_bones = 49; }));
    CHECK_FALSE(with_header([](gmdl::Header& h) { h.num_vertices = 0x7FFFFFFF; }));
    CHECK_FALSE(with_header([](gmdl::Header& h) { h.ofs_bones = 0xFFFFFFF0u; }));
    CHECK_FALSE(with_header([](gmdl::Header& h) { h.num_lods = 4; }));
    CHECK_FALSE(with_header([](gmdl::Header& h) { h.anim_data_size = 20; }));
    CHECK_FALSE(with_header([](gmdl::Header& h) { h.bounds_min[0] = std::nanf(""); }));
    CHECK_FALSE(with_header([](gmdl::Header& h) { h.num_indices = 8; }));

    // Section-level corruption.
    auto with_bytes = [&](u32 offset, const void* data, usize size) {
        std::vector<u8> bytes = bm.bytes;
        std::memcpy(bytes.data() + offset, data, size);
        return loads(bytes);
    };
    const i32 forward_parent = 3;  // bone 1's parent must precede it
    CHECK_FALSE(with_bytes(good.ofs_bones + sizeof(gmdl::Bone) + offsetof(gmdl::Bone, parent), &forward_parent, 4));
    const u16 bad_index = 9;
    CHECK_FALSE(with_bytes(good.ofs_indices + 2, &bad_index, 2));
    const u8 bad_bone = 7;
    CHECK_FALSE(with_bytes(good.ofs_vertices + offsetof(gmdl::Vertex, bones), &bad_bone, 1));
    const u8 bad_weight = 3;
    CHECK_FALSE(with_bytes(good.ofs_vertices + offsetof(gmdl::Vertex, weights), &bad_weight, 1));
    const u32 bad_frame = 3;
    CHECK_FALSE(with_bytes(good.ofs_events + offsetof(gmdl::Event, frame), &bad_frame, 4));
    const u32 bad_group = 9;
    CHECK_FALSE(with_bytes(good.ofs_hitboxes + offsetof(gmdl::Hitbox, group), &bad_group, 4));
    const f32 nan = std::nanf("");
    CHECK_FALSE(with_bytes(good.ofs_anim_data, &nan, 4));
    char unterminated[32];
    std::memset(unterminated, 'x', sizeof(unterminated));
    CHECK_FALSE(with_bytes(good.ofs_bones, unterminated, sizeof(unterminated)));
    const u32 big = 1000;
    CHECK_FALSE(with_bytes(good.ofs_meshes + offsetof(gmdl::Mesh, num_vertices), &big, 4));
    CHECK_FALSE(with_bytes(good.ofs_lods + offsetof(gmdl::Lod, num_meshes), &big, 4));

    // Every truncation fails cleanly.
    for (usize len = 0; len < bm.bytes.size(); len += 3) {
        std::vector<u8> cut(bm.bytes.begin(), bm.bytes.begin() + static_cast<std::ptrdiff_t>(len));
        Model m;
        CHECK_FALSE(m.load(std::span<const u8>(cut.data(), cut.size())).ok());
        CHECK_FALSE(m.loaded());
    }
}

TEST_CASE("anim: random byte flips never crash") {
    const BuiltModel bm = build_test_model();
    Rng rng(1234);
    u32 accepted = 0;
    for (int trial = 0; trial < 3000; ++trial) {
        std::vector<u8> bytes = bm.bytes;
        const int flips = 1 + static_cast<int>(rng.next_u32() % 4);
        for (int f = 0; f < flips; ++f) {
            const usize at = rng.next_u32() % bytes.size();
            bytes[at] ^= static_cast<u8>(1u << (rng.next_u32() % 8));
        }
        Model m;
        if (!m.load(std::span<const u8>(bytes.data(), bytes.size())).ok()) {
            CHECK_FALSE(m.loaded());
            continue;
        }
        // Whatever loads must be safe to use everywhere.
        ++accepted;
        Pose pose;
        Mat4 ms[kMaxBones];
        SkinMatrix skin[kMaxBones];
        HitboxObb boxes[8];
        u32 ev[8];
        for (u32 a = 0; a < m.anim_count(); ++a) {
            sample_anim(m, a, 0.123f, m.anim_loops(a), pose);
            compute_model_space(m, pose, ms);
            compute_skin_matrices(m, ms, skin);
            hitbox_obbs(m, ms, Mat4::identity(), boxes);
            anim_events_crossed(m, a, 0.0f, 1.0f, true, ev);
        }
        for (u32 i = 0; i < m.attachment_count(); ++i) attachment_transform(m, ms, i);
        for (u32 l = 0; l < m.lod_count(); ++l) {
            for (const gmdl::Mesh& mesh : m.lod_meshes(l)) {
                for (u32 i = 0; i < mesh.num_indices; ++i) {
                    const u32 v = m.index(mesh.first_index + i) + mesh.base_vertex;
                    CHECK(v < m.vertex_count());
                }
            }
        }
    }
    MESSAGE("random flips accepted (harmless) in " << accepted << " of 3000 trials");
}

TEST_CASE("anim: load_file reads through the VFS") {
    namespace fsys = std::filesystem;
    const fsys::path base = fsys::temp_directory_path() / "grim_anim_test_vfs";
    fsys::remove_all(base);
    fsys::create_directories(base / "models");
    const BuiltModel bm = build_test_model();
    {
        std::ofstream f(base / "models" / "test.gmdl", std::ios::binary);
        f.write(reinterpret_cast<const char*>(bm.bytes.data()), static_cast<std::streamsize>(bm.bytes.size()));
        std::ofstream bad(base / "models" / "bad.gmdl", std::ios::binary);
        bad << "GMDL but not really";
    }
    FsConfig cfg;
    const std::string base_str = base.string();
    cfg.base_dir = base_str.c_str();
    REQUIRE(fs_init(cfg).ok());
    Model m;
    CHECK(m.load_file("models/test.gmdl").ok());
    CHECK(m.bone_count() == 4);
    const Status missing = m.load_file("models/missing.gmdl");
    CHECK_FALSE(missing.ok());
    CHECK_FALSE(m.loaded());
    const Status bad = m.load_file("models/bad.gmdl");
    REQUIRE_FALSE(bad.ok());
    CHECK(std::string(bad.error().message).find("models/bad.gmdl") != std::string::npos);
    fs_shutdown();
    std::error_code ec;
    fsys::remove_all(base, ec);
}
