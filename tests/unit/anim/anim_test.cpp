// engine/anim: .gmdl validation, sampling, blending, matrices, attachments and hit boxes, on a small model that the test
// writes itself (independent of modelc).
#include <doctest.h>

#include <cmath>
#include <cstddef>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include "engine/anim/anim.h"
#include "engine/anim/model.h"
#include "engine/core/rng.h"
#include "unit/fs/fs_test_util.h"

using namespace grim;

namespace {

Quat turn(Vec3 axis, f32 degrees) { return Quat::from_axis_angle(axis, degrees * kDegToRad); }
const Vec3 kX(1, 0, 0), kY(0, 1, 0), kZ(0, 0, 1);

template <size_t N>
void set3(float (&out)[N], Vec3 v) {
    out[0] = v.x;
    out[1] = v.y;
    out[2] = v.z;
}

// Four bones: 0 root, 1 spine (0,0,10), 2 head (0,0,10 from the spine), 3 arm (0,5,8 from the spine, turned 90 degrees
// about +Z). Clip 0 "wave" loops 3 frames at 10 fps; its frame 1 turns the spine 90 degrees about +X and moves the root
// 4 units along +X. Clip 1 "nod" turns the head 90 degrees about +Y at frame 1 of 2.
struct TestModel {
    gmdl::Header header{};
    std::vector<gmdl::Bone> bones;
    std::vector<gmdl::Vertex> vertices;
    std::vector<u16> indices = {0, 1, 2, 0, 2, 3, 0, 1, 2};
    std::vector<gmdl::Mesh> meshes = {{0, 6, 0, 4, "models/test"}, {6, 3, 3, 3, "models/test_lod1"}};
    std::vector<gmdl::Lod> lods = {{0, 1, 0.0f, 0}, {1, 1, 0.25f, 0}};
    std::vector<gmdl::Anim> anims = {{"wave", 3, 10.0f, gmdl::kAnimLoop, 0},
                                     {"nod", 2, 10.0f, 0, 3 * 4 * sizeof(gmdl::AnimKey)}};
    std::vector<gmdl::AnimKey> keys;
    std::vector<gmdl::Hitbox> hitboxes = {{2, gmdl::kHitHead, {-2, -3, -1}, {2, 3, 5}},
                                          {3, gmdl::kHitArm, {0, -1, -1}, {6, 1, 1}}};
    std::vector<gmdl::Attachment> attachments = {{"eyes", 2, {3, 0, 2}, {0, 0, 0, 1}},
                                                 {"base", kModelOriginBone, {0, 0, -1}, {0, 0, 0, 1}}};
    std::vector<gmdl::Event> events = {{0, 1, "step"}, {0, 2, "cycle"}, {1, 1, "nod_done"}};

    TestModel() {
        const char* const names[4] = {"root", "spine", "head", "arm"};
        const i32 parents[4] = {-1, 0, 1, 1};
        const Vec3 offsets[4] = {Vec3(0, 0, 0), Vec3(0, 0, 10), Vec3(0, 0, 10), Vec3(0, 5, 8)};
        const Quat arm = turn(kZ, 90.0f);
        Mat4 bind[4];
        for (size_t b = 0; b < 4; ++b) {
            gmdl::Bone& bone = bones.emplace_back();
            std::strncpy(bone.name, names[b], sizeof(bone.name) - 1);
            bone.parent = parents[b];
            const Quat r = b == 3 ? arm : Quat();
            set3(bone.bind_translation, offsets[b]);
            set3(bone.bind_rotation, Vec3(r.x, r.y, r.z));
            bone.bind_rotation[3] = r.w;
            set3(bone.bind_scale, Vec3(1.0f));
            const Mat4 local = Mat4::from_trs(offsets[b], r, Vec3(1.0f));
            bind[b] = b == 0 ? local : bind[parents[b]] * local;
            const Mat4 inverse = inverse_affine(bind[b]);
            for (int i = 0; i < 12; ++i) bone.inverse_bind[i] = inverse.at(i / 4, i % 4);
        }
        // A quad on the spine, its last vertex half on the head, and a triangle on the head.
        const Vec3 at[6] = {{-2, 0, 5}, {2, 0, 5}, {2, 0, 15}, {-2, 0, 15}, {0, 0, 22}, {0, 2, 24}};
        for (size_t i = 0; i < 6; ++i) {
            gmdl::Vertex& v = vertices.emplace_back();
            for (usize k = 0; k < 3; ++k) {
                v.pos[k] = static_cast<u16>(std::lround((at[i][k] + 10.0f) / 40.0f * 65535.0f));
            }
            v.normal_oct[1] = 32767;
            v.bones[0] = i < 4 ? 1 : 2;
            v.bones[1] = i < 3 ? 1 : 2;
            v.weights[0] = i == 3 ? 128 : 255;
            v.weights[1] = static_cast<u8>(255 - v.weights[0]);
        }
        for (int frame = 0; frame < 5; ++frame) {
            for (size_t b = 0; b < 4; ++b) {
                Quat r = b == 3 ? arm : Quat();
                if (frame == 1 && b == 1) r = turn(kX, 90.0f);
                if (frame == 4 && b == 2) r = turn(kY, 90.0f);
                gmdl::AnimKey& key = keys.emplace_back();
                set3(key.translation, frame == 1 && b == 0 ? Vec3(4, 0, 0) : offsets[b]);
                const f32 q[4] = {r.x, r.y, r.z, r.w};
                for (int i = 0; i < 4; ++i) key.rotation[i] = static_cast<i16>(std::lround(q[i] * 32767.0f));
            }
        }
        header.magic = gmdl::kMagic;
        header.version = gmdl::kVersion;
        header.flags = gmdl::kFlagSkinned;
        header.index_size = 2;
        set3(header.bounds_min, Vec3(-10.0f));
        set3(header.bounds_max, Vec3(30.0f));
        set3(header.pos_offset, Vec3(-10.0f));
        set3(header.pos_scale, Vec3(40.0f));
        header.uv_scale[0] = header.uv_scale[1] = 1.0f;
    }

    // The .gmdl image; `edit_header` damages the finished header.
    std::vector<u8> bytes(void (*edit_header)(gmdl::Header&) = nullptr) const {
        gmdl::Header h = header;
        std::vector<u8> out(sizeof(h));
        const auto append = [&](const auto& items, u32& count, u32& offset) {
            out.resize((out.size() + 15) / 16 * 16);
            count = static_cast<u32>(items.size());
            offset = static_cast<u32>(out.size());
            const u8* p = reinterpret_cast<const u8*>(items.data());
            out.insert(out.end(), p, p + items.size() * sizeof(items[0]));
        };
        append(vertices, h.num_vertices, h.ofs_vertices);
        append(indices, h.num_indices, h.ofs_indices);
        append(meshes, h.num_meshes, h.ofs_meshes);
        append(lods, h.num_lods, h.ofs_lods);
        append(bones, h.num_bones, h.ofs_bones);
        append(anims, h.num_anims, h.ofs_anims);
        u32 key_count = 0;
        append(keys, key_count, h.ofs_anim_data);
        h.anim_data_size = key_count * static_cast<u32>(sizeof(gmdl::AnimKey));
        append(hitboxes, h.num_hitboxes, h.ofs_hitboxes);
        append(attachments, h.num_attachments, h.ofs_attachments);
        append(events, h.num_events, h.ofs_events);
        if (edit_header) edit_header(h);
        std::memcpy(out.data(), &h, sizeof(h));
        return out;
    }
};

Status load(Model& m, const std::vector<u8>& bytes, u32 flags = MODEL_LOAD_DEFAULT) {
    return m.load(std::span<const u8>(bytes.data(), bytes.size()), MemTag::Models, flags);
}

Model load_test_model() {
    Model m;
    const Status st = load(m, TestModel().bytes());
    REQUIRE_MESSAGE(st.ok(), (st.ok() ? "" : st.error().message));
    return m;
}

// True if the rotations differ by less than `degrees`.
bool same_rotation(const Quat& a, const Quat& b, f32 degrees = 0.05f) {
    return 2.0f * std::acos(clamp(std::fabs(dot(normalize(a), normalize(b))), 0.0f, 1.0f)) * kRadToDeg < degrees;
}

Pose sampled(const Model& m, u32 anim, f32 time, bool loop) {
    Pose pose;
    sample_anim(m, anim, time, loop, pose);
    return pose;
}

}  // namespace

TEST_CASE("anim: model loads and exposes its data") {
    Model m = load_test_model();
    CHECK(m.loaded());
    CHECK(m.skinned());
    CHECK(m.bone_count() == 4);
    CHECK(m.find_bone("head") == 2);
    CHECK(m.find_bone("nope") == -1);
    CHECK(m.bone_parent(3) == 1);
    CHECK(m.find_anim("nod") == 1);
    CHECK(m.anim_loops(0));
    CHECK_FALSE(m.anim_loops(1));
    CHECK(m.anim_duration(0) == doctest::Approx(0.2f));
    CHECK(m.mesh_count() == 2);
    REQUIRE(m.lod_meshes(1).size() == 1);
    CHECK(std::string_view(m.lod_meshes(1)[0].material) == "models/test_lod1");
    CHECK(m.index(7) == 1);
    CHECK(m.find_attachment("eyes") == 0);
    REQUIRE(m.event_count() == 3);
    CHECK(std::string_view(m.event(0).name) == "step");
    CHECK(nearly_equal(m.vertex_position(m.vertices()[2]), Vec3(2, 0, 15), 1e-3f));
    CHECK(m.select_lod(0.5f) == 0);
    CHECK(m.select_lod(0.2f) == 1);
    CHECK(m.memory_bytes() > 0);

    m.release_geometry();
    CHECK(m.vertices().empty());
    CHECK(m.hitbox_count() == 2);
    Model server;  // the server needs no geometry
    REQUIRE(load(server, TestModel().bytes(), MODEL_LOAD_NO_GEOMETRY).ok());
    CHECK_FALSE(server.has_geometry());
    CHECK(server.vertices().empty());
    CHECK(sampled(server, 0, 0.1f, true).translation[0].x == doctest::Approx(4.0f));
}

TEST_CASE("anim: octahedral normals round trip") {
    Rng rng(7);
    for (int i = 0; i < 1000; ++i) {
        const Vec3 n = normalize(Vec3(rng.range_f32(-1, 1), rng.range_f32(-1, 1), rng.range_f32(-1, 1)));
        const f32 l1 = std::fabs(n.x) + std::fabs(n.y) + std::fabs(n.z);
        f32 x = n.x / l1, y = n.y / l1;
        if (n.z < 0.0f) {
            const f32 folded = (1.0f - std::fabs(y)) * (x >= 0.0f ? 1.0f : -1.0f);
            y = (1.0f - std::fabs(x)) * (y >= 0.0f ? 1.0f : -1.0f);
            x = folded;
        }
        const Vec3 decoded =
            decode_oct_normal(static_cast<i16>(std::lround(x * 32767.0f)), static_cast<i16>(std::lround(y * 32767.0f)));
        CHECK(dot(decoded, n) > 0.99999f);
    }
}

TEST_CASE("anim: sampling interpolates, wraps loops and clamps other clips") {
    const Model m = load_test_model();
    struct Case {
        u32 anim;
        f32 time;
        bool loop;
        u32 bone;
        Quat rotation;
        f32 root_x;
    };
    const Case cases[] = {
        {0, 0.0f, true, 1, Quat(), 0.0f},         {0, 0.1f, true, 1, turn(kX, 90), 4.0f},
        {0, 0.05f, true, 1, turn(kX, 45), 2.0f},  // halfway between two keys
        {0, 0.25f, true, 1, turn(kX, 45), 2.0f},  // the loop is 0.2 s long
        {0, -0.15f, true, 1, turn(kX, 45), 2.0f}, {1, 5.0f, false, 2, turn(kY, 90), 0.0f},
        {1, -1.0f, false, 2, Quat(), 0.0f},
    };
    for (const Case& c : cases) {
        CAPTURE(c.anim);
        CAPTURE(c.time);
        const Pose pose = sampled(m, c.anim, c.time, c.loop);
        CHECK(pose.bone_count == 4);
        CHECK(same_rotation(pose.rotation[c.bone], c.rotation));
        CHECK(pose.translation[0].x == doctest::Approx(c.root_x));
    }
    CHECK(is_finite(sampled(m, 0, std::nanf(""), true).translation[0]));
    CHECK(same_rotation(sampled(m, 99, 0.0f, true).rotation[3], m.bind_rotation(3), 0.01f));  // no clip: the bind pose

    // A mask leaves the other bones alone.
    Pose masked;
    pose_set_bind(m, masked);
    masked.translation[0] = Vec3(99, 0, 0);
    BoneMask only_spine;
    only_spine.set(1);
    sample_anim(m, 0, 0.1f, true, masked, &only_spine);
    CHECK(masked.translation[0].x == 99.0f);
    CHECK(same_rotation(masked.rotation[1], turn(kX, 90)));
}

TEST_CASE("anim: model space, skin matrices, attachments and hit boxes") {
    const Model m = load_test_model();
    Pose pose;
    pose_set_bind(m, pose);
    Mat4 ms[kMaxBones];
    compute_model_space(m, pose, ms);
    CHECK(nearly_equal(ms[2].translation_part(), Vec3(0, 0, 20)));
    CHECK(nearly_equal(ms[3].translation_part(), Vec3(0, 5, 18)));
    SkinMatrix skin[kMaxBones];
    compute_skin_matrices(m, ms, skin);
    const Vec3 p(3, -4, 5);
    for (u32 b = 0; b < m.bone_count(); ++b) CHECK(nearly_equal(skin_transform_point(skin[b], p), p, 1e-4f));

    CHECK(nearly_equal(attachment_transform(m, ms, 0).translation_part(), Vec3(3, 0, 22)));
    CHECK(nearly_equal(attachment_transform(m, ms, 1).translation_part(), Vec3(0, 0, -1)));
    CHECK(nearly_equal(attachment_transform(m, {}, 1).translation_part(), Vec3(0, 0, -1)));
    CHECK(nearly_equal(attachment_transform(m, ms, 99).translation_part(), Vec3()));

    // An entity at (100, 0, 0) turned 90 degrees left: model +X is world +Y.
    const Mat4 entity = Mat4::translation(Vec3(100, 0, 0)) * Mat4::rotation(kZ, kHalfPi);
    HitboxObb boxes[4];
    REQUIRE(hitbox_obbs(m, ms, entity, boxes) == 2);
    CHECK(nearly_equal(boxes[0].center, Vec3(100, 0, 22), 1e-4f));
    CHECK(nearly_equal(boxes[0].half_extents, Vec3(2, 3, 3), 1e-5f));
    CHECK(nearly_equal(boxes[0].axes[0], Vec3(0, 1, 0), 1e-5f));
    CHECK(boxes[0].group == gmdl::kHitHead);
    CHECK(boxes[0].bone == 2);
    // The arm's box is centred at (3, 0, 0) of a bone turned 90 degrees: (0, 8, 18) in the model.
    CHECK(nearly_equal(boxes[1].center, Vec3(92, 0, 18), 1e-4f));
    CHECK(nearly_equal(boxes[1].axes[0], Vec3(-1, 0, 0), 1e-5f));
    CHECK(boxes[1].group == gmdl::kHitArm);
    CHECK(hitbox_obbs(m, ms, entity, std::span<HitboxObb>(boxes, 1)) == 1);
    CHECK(hitbox_obbs(m, {}, entity, boxes) == 0);  // boxes on bones need the bones
    // It starts like the Obb of engine/collision: center, axes, half_extents.
    static_assert(offsetof(HitboxObb, center) == 0);
    static_assert(offsetof(HitboxObb, axes) == sizeof(Vec3));
    static_assert(offsetof(HitboxObb, half_extents) == 4 * sizeof(Vec3));

    // Frame 1 of "wave" swings the head, 10 units up the spine, to -Y, and vertex 4 follows it.
    pose = sampled(m, 0, 0.1f, true);
    compute_model_space(m, pose, ms);
    CHECK(nearly_equal(ms[2].translation_part(), Vec3(4, -10, 10), 1e-2f));
    compute_skin_matrices(m, ms, skin);
    const gmdl::Vertex& v = m.vertices()[4];
    CHECK(nearly_equal(skin_transform_point(skin[v.bones[0]], m.vertex_position(v)), Vec3(4, -12, 10), 1e-2f));

    // Only the bones that a mask and its ancestors name.
    BoneMask head_only;
    head_only.set(2);
    const BoneMask with_parents = bone_mask_with_ancestors(m, head_only);
    CHECK(with_parents.bits == 0b111);
    Mat4 partial[kMaxBones];
    compute_model_space(m, pose, partial, &with_parents);
    CHECK(nearly_equal(partial[2].translation_part(), Vec3(4, -10, 10), 1e-2f));
}

TEST_CASE("anim: blending and masks") {
    const Model m = load_test_model();
    const Pose a = sampled(m, 0, 0.0f, true);
    const Pose b = sampled(m, 0, 0.1f, true);
    Pose out;
    blend_poses(a, b, 0.5f, out);
    CHECK(same_rotation(out.rotation[1], turn(kX, 45)));
    CHECK(out.translation[0].x == doctest::Approx(2.0f));
    out = a;
    blend_poses(out, b, 2.0f, out);  // the weight is clamped, and the output may be an input
    CHECK(same_rotation(out.rotation[1], b.rotation[1], 0.01f));

    CHECK(bone_mask_subtree(m, "spine").bits == 0b1110);
    CHECK(bone_mask_subtree(m, "head").bits == 0b100);
    CHECK(bone_mask_subtree(m, "missing").empty());
    CHECK(bone_mask_subtree(m, 77u).empty());

    // "nod" over "wave", on the head only.
    blend_masked(b, sampled(m, 1, 0.1f, false), bone_mask_subtree(m, "head"), 1.0f, out);
    CHECK(same_rotation(out.rotation[2], turn(kY, 90)));
    CHECK(same_rotation(out.rotation[1], turn(kX, 90)));
    CHECK(out.translation[0].x == doctest::Approx(4.0f));
}

TEST_CASE("anim: structural corruption is rejected") {
    using HeaderEdit = void (*)(gmdl::Header&);
    const HeaderEdit header_edits[] = {
        [](gmdl::Header& h) { h.magic = 0x12345678; },
        [](gmdl::Header& h) { h.version = gmdl::kVersion + 1; },
        [](gmdl::Header& h) { h.flags = 0x80; },
        [](gmdl::Header& h) { h.index_size = 3; },
        [](gmdl::Header& h) { h.num_bones = 0; },
        [](gmdl::Header& h) { h.num_bones = 49; },
        [](gmdl::Header& h) { h.num_vertices = 0x7FFFFFFF; },
        [](gmdl::Header& h) { h.ofs_bones = 0xFFFFFFF0u; },
        [](gmdl::Header& h) { h.num_lods = 0; },
        [](gmdl::Header& h) { h.num_lods = 4; },
        [](gmdl::Header& h) { h.anim_data_size = 20; },
        [](gmdl::Header& h) { h.bounds_min[0] = std::nanf(""); },
        [](gmdl::Header& h) { h.bounds_min[0] = 31.0f; },
        [](gmdl::Header& h) { h.num_indices = 8; },
    };
    Model m;
    for (size_t i = 0; i < std::size(header_edits); ++i) {
        CAPTURE(i);
        CHECK_FALSE(load(m, TestModel().bytes(header_edits[i])).ok());
        CHECK_FALSE(m.loaded());
    }

    using Edit = void (*)(TestModel&);
    const Edit edits[] = {
        [](TestModel& t) { t.bones[1].parent = 3; },  // parents precede their children
        [](TestModel& t) { std::memset(t.bones[0].name, 'x', sizeof(t.bones[0].name)); },
        [](TestModel& t) { t.bones[0].bind_scale[0] = std::nanf(""); },
        [](TestModel& t) { t.bones[0].bind_rotation[3] = 0.0f; },
        [](TestModel& t) { t.indices[1] = 9; },
        [](TestModel& t) { t.vertices[0].bones[0] = 7; },
        [](TestModel& t) { t.vertices[0].weights[0] = 3; },
        [](TestModel& t) { t.meshes[0].num_vertices = 1000; },
        [](TestModel& t) { std::memset(t.meshes[0].material, 'x', sizeof(t.meshes[0].material)); },
        [](TestModel& t) { t.lods[0].num_meshes = 1000; },
        [](TestModel& t) { t.anims[0].fps = 0.0f; },
        [](TestModel& t) { t.anims[0].flags = 0x80; },
        [](TestModel& t) { t.anims[1].data_offset += sizeof(gmdl::AnimKey); },
        [](TestModel& t) { t.keys[0].translation[0] = std::nanf(""); },
        [](TestModel& t) { t.hitboxes[0].bone = 4; },
        [](TestModel& t) { t.hitboxes[0].group = 9; },
        [](TestModel& t) { t.hitboxes[0].mins[0] = 3.0f; },
        [](TestModel& t) { t.attachments[0].bone = 4; },
        [](TestModel& t) { t.attachments[0].translation[0] = std::nanf(""); },
        [](TestModel& t) { t.events[0].frame = 3; },
    };
    for (size_t i = 0; i < std::size(edits); ++i) {
        CAPTURE(i);
        TestModel t;
        edits[i](t);
        CHECK_FALSE(load(m, t.bytes()).ok());
    }

    const std::vector<u8> good = TestModel().bytes();
    for (size_t size = 0; size < good.size(); size += 3) {
        CHECK_FALSE(load(m, std::vector<u8>(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(size))).ok());
    }
}

TEST_CASE("anim: load_file reads through the VFS") {
    fs_test::TempDir dir("anim");
    fs_test::FsGuard guard;
    fs_test::write_bytes(dir.sub("models/test.gmdl"), TestModel().bytes());
    fs_test::write_file(dir.sub("models/bad.gmdl"), "GMDL but not really");
    FsConfig config;
    const std::string base = dir.str();
    config.base_dir = base.c_str();
    REQUIRE(fs_init(config).ok());
    Model m;
    CHECK(m.load_file("models/test.gmdl").ok());
    CHECK(m.bone_count() == 4);
    CHECK_FALSE(m.load_file("models/missing.gmdl").ok());
    CHECK_FALSE(m.loaded());
    const Status bad = m.load_file("models/bad.gmdl");
    REQUIRE_FALSE(bad.ok());
    CHECK(std::string(bad.error().message).find("models/bad.gmdl") != std::string::npos);
}
