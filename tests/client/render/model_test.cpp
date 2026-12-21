// Model renderer helpers on the CPU: LOD selection and screen fractions,
// dynamic light picking, the skinning reference (model_skin_vertex) against
// the animation module's skin matrices, the first-person viewmodel mapping,
// entity transforms, and light-grid sampling through the scene's map binding
// (render_scene_light_at, which models use at their bounds centre). No GPU.
#include <doctest.h>

#include <cmath>
#include <cstring>
#include <vector>

#include "engine/anim/anim.h"
#include "engine/anim/model.h"
#include "engine/bsp/bsp_map.h"
#include "engine/bsp/gbsp_writer.h"
#include "engine/core/cvar.h"
#include "engine/render/lights.h"
#include "engine/render/model.h"
#include "engine/render/presets.h"
#include "engine/render/scene.h"
#include "engine/render/view.h"

using namespace grim;

namespace {

template <typename T>
u32 put(std::vector<u8>& out, const T* items, size_t count) {
    while (out.size() % 16) out.push_back(0);
    const u32 ofs = static_cast<u32>(out.size());
    const u8* p = reinterpret_cast<const u8*>(items);
    out.insert(out.end(), p, p + count * sizeof(T));
    return ofs;
}

u16 quantise(f32 v) { return static_cast<u16>(std::lround((v + 32.0f) / 64.0f * 65535.0f)); }

// A two-bone "arm": bone 0 (root) at the origin, bone 1 at z = 10. Four
// vertices: on the root, on the arm, and two blended 50/50 (128/127). Three
// LODs that share the triangle list, switching at 30% and 10% of the screen.
std::vector<u8> build_arm_gmdl() {
    gmdl::Header h{};
    h.magic = gmdl::kMagic;
    h.version = gmdl::kVersion;
    h.flags = gmdl::kFlagSkinned;
    for (int i = 0; i < 3; ++i) {
        h.pos_offset[i] = -32.0f;
        h.pos_scale[i] = 64.0f;
        h.bounds_min[i] = -8.0f;
        h.bounds_max[i] = 24.0f;
    }
    h.uv_scale[0] = h.uv_scale[1] = 1.0f;

    gmdl::Vertex v[4];
    std::memset(v, 0, sizeof(v));
    const f32 pos[4][3] = {{0, 0, 0}, {0, 0, 20}, {4, 0, 10}, {-4, 2, 12}};
    const u8 bones[4][2] = {{0, 0}, {1, 1}, {0, 1}, {1, 0}};
    const u8 weights[4][2] = {{255, 0}, {255, 0}, {128, 127}, {128, 127}};
    for (int i = 0; i < 4; ++i) {
        for (int a = 0; a < 3; ++a) v[i].pos[a] = quantise(pos[i][a]);
        v[i].normal_oct[1] = 32767;
        v[i].bones[0] = bones[i][0];
        v[i].bones[1] = bones[i][1];
        v[i].weights[0] = weights[i][0];
        v[i].weights[1] = weights[i][1];
    }
    const u16 idx[9] = {0, 1, 2, 0, 2, 3, 1, 2, 3};
    gmdl::Mesh meshes[3];
    std::memset(meshes, 0, sizeof(meshes));
    for (u32 m = 0; m < 3; ++m) {
        meshes[m].first_index = m == 0 ? 0 : (m == 1 ? 3 : 6);
        meshes[m].num_indices = 3;
        meshes[m].num_vertices = 4;
        std::strncpy(meshes[m].material, "models/test_arm", sizeof(meshes[m].material) - 1);
    }
    gmdl::Lod lods[3] = {{0, 1, 0.0f, 0}, {1, 1, 0.3f, 0}, {2, 1, 0.1f, 0}};
    gmdl::Bone b[2];
    std::memset(b, 0, sizeof(b));
    std::strncpy(b[0].name, "root", sizeof(b[0].name) - 1);
    std::strncpy(b[1].name, "arm", sizeof(b[1].name) - 1);
    b[0].parent = -1;
    b[1].parent = 0;
    b[1].bind_translation[2] = 10.0f;
    for (gmdl::Bone& bone : b) {
        bone.bind_rotation[3] = 1.0f;
        bone.bind_scale[0] = bone.bind_scale[1] = bone.bind_scale[2] = 1.0f;
        bone.inverse_bind[0] = bone.inverse_bind[5] = bone.inverse_bind[10] = 1.0f;
    }
    b[1].inverse_bind[11] = -10.0f;  // model -> bone space: translate by -10 in z

    h.num_vertices = 4;
    h.num_indices = 9;
    h.index_size = 2;
    h.num_meshes = 3;
    h.num_lods = 3;
    h.num_bones = 2;
    std::vector<u8> out(sizeof(gmdl::Header));
    h.ofs_vertices = put(out, v, 4);
    h.ofs_indices = put(out, idx, 9);
    h.ofs_meshes = put(out, meshes, 3);
    h.ofs_lods = put(out, lods, 3);
    h.ofs_bones = put(out, b, 2);
    while (out.size() % 16) out.push_back(0);
    h.ofs_anims = h.ofs_anim_data = h.ofs_hitboxes = h.ofs_attachments = h.ofs_events = static_cast<u32>(out.size());
    std::memcpy(out.data(), &h, sizeof(h));
    return out;
}

const Model& arm_model() {
    static const std::vector<u8> bytes = build_arm_gmdl();
    static Model m;
    if (!m.loaded()) {
        const Status st = m.load(std::span<const u8>(bytes.data(), bytes.size()));
        REQUIRE_MESSAGE(st.ok(), (st.ok() ? "" : st.error().message));
    }
    return m;
}

bool near(Vec3 a, Vec3 b, f32 eps = 1e-3f) { return length(a - b) <= eps; }

DynamicLight light(Vec3 o, f32 radius, Vec3 color, u32 flags = kDLightNone) {
    DynamicLight l;
    l.origin = o;
    l.radius = radius;
    l.color = color;
    l.flags = flags;
    return l;
}

}  // namespace

TEST_CASE("model screen fraction and LOD selection") {
    const Model& m = arm_model();
    REQUIRE(m.lod_count() == 3);
    // 64 units tall, 64 units away, 90 degree vertical FOV: half the screen.
    CHECK(model_screen_fraction(64.0f, 64.0f, 1.0f) == doctest::Approx(0.5f));
    CHECK(model_screen_fraction(64.0f, 640.0f, 1.0f) == doctest::Approx(0.05f));
    CHECK(model_screen_fraction(0.0f, 64.0f, 1.0f) == 0.0f);
    CHECK(model_screen_fraction(64.0f, 0.5f, 1.0f) > 100.0f);  // inside the model: LOD0

    CHECK(model_select_lod(m, 0.5f, 0.0f) == 0);
    CHECK(model_select_lod(m, 0.2f, 0.0f) == 1);
    CHECK(model_select_lod(m, 0.05f, 0.0f) == 2);
    // The instance's bias: +1 halves the fraction (coarser sooner), -1 doubles it.
    CHECK(model_select_lod(m, 0.4f, 1.0f) == 1);
    CHECK(model_select_lod(m, 0.15f, -1.0f) == 0);
    CHECK(model_select_lod(m, 0.15f, 1.0f) == 2);
    CHECK(model_select_lod(m, std::nanf(""), 0.0f) == 2);  // garbage -> coarsest
    CHECK(model_select_lod(m, 0.5f, std::nanf("")) == 0);
}

TEST_CASE("model LOD: r_model_lod_scale multiplies the thresholds, r_model_lod_bias steps") {
    const Model& m = arm_model();
    REQUIRE(m.lod_count() == 3);
    // Thresholds x2: a fraction of 0.4 is now under LOD 1's doubled height.
    CHECK(model_select_lod(m, 0.4f, 0.0f, 1.0f, 0) == 0);
    CHECK(model_select_lod(m, 0.4f, 0.0f, 2.0f, 0) == 1);
    CHECK(model_select_lod(m, 0.2f, 0.0f, 0.5f, 0) == 0);  // halved thresholds: finer longer
    // Bad scales count as 1.
    CHECK(model_select_lod(m, 0.4f, 0.0f, 0.0f, 0) == 0);
    CHECK(model_select_lod(m, 0.4f, 0.0f, std::nanf(""), 0) == 0);
    // Steps after the choice, clamped to the model's LODs: the Low preset (1) never draws LOD 0.
    CHECK(model_select_lod(m, 0.9f, 0.0f, 1.0f, 1) == 1);
    CHECK(model_select_lod(m, 0.2f, 0.0f, 1.0f, 1) == 2);
    CHECK(model_select_lod(m, 0.01f, 0.0f, 1.0f, 1) == 2);
    CHECK(model_select_lod(m, 0.9f, 0.0f, 1.0f, 5) == 2);
    CHECK(model_select_lod(m, 0.01f, 0.0f, 1.0f, -5) == 0);
}

TEST_CASE("model rim exponent widens the edge of far characters") {
    CHECK(model_rim_exponent(2.0f, 100.0f) == doctest::Approx(2.0f));
    CHECK(model_rim_exponent(2.0f, 400.0f) == doctest::Approx(2.0f));
    CHECK(model_rim_exponent(2.0f, 800.0f) == doctest::Approx(1.0f));
    CHECK(model_rim_exponent(4.0f, 800.0f) == doctest::Approx(2.0f));
    CHECK(model_rim_exponent(4.0f, 3200.0f) == doctest::Approx(1.0f));  // never under 1
    CHECK(model_rim_exponent(0.5f, 3200.0f) == doctest::Approx(0.5f));  // nor raised above a smaller exponent
    CHECK(model_rim_exponent(2.0f, std::nanf("")) == doctest::Approx(2.0f));
}

TEST_CASE("dynamic light picking per model") {
    const Bounds box(Vec3(-16.0f, -16.0f, 0.0f), Vec3(16.0f, 16.0f, 56.0f));
    const DynamicLight lights[] = {
        light(Vec3(100.0f, 0.0f, 28.0f), 200.0f, Vec3(1.0f, 1.0f, 1.0f)),                 // 0: medium
        light(Vec3(20.0f, 0.0f, 28.0f), 200.0f, Vec3(1.0f, 1.0f, 1.0f)),                  // 1: strongest
        light(Vec3(1000.0f, 0.0f, 28.0f), 200.0f, Vec3(1.0f, 1.0f, 1.0f)),                // 2: out of range
        light(Vec3(0.0f, 0.0f, 28.0f), 200.0f, Vec3(1.0f, 1.0f, 1.0f), kDLightNoModels),  // 3: skipped
        light(Vec3(150.0f, 0.0f, 28.0f), 200.0f, Vec3(1.0f, 1.0f, 1.0f)),                 // 4: weak
        light(Vec3(20.0f, 0.0f, 28.0f), 200.0f, Vec3(0.0f, 0.0f, 0.0f)),                  // 5: black
        light(Vec3(100.0f, 0.0f, 28.0f), 200.0f, Vec3(1.0f, 1.0f, 1.0f)),                 // 6: tie with 0
    };
    u32 out[kMaxModelDlights];
    u32 n = model_pick_dlights(lights, 7, box, 8, false, Vec3(), out);
    REQUIRE(n == 4);
    CHECK(out[0] == 1);
    CHECK(out[1] == 0);  // ties keep the lower index first
    CHECK(out[2] == 6);
    CHECK(out[3] == 4);
    // Capped by the preset's count: the strongest survive.
    n = model_pick_dlights(lights, 7, box, 2, false, Vec3(), out);
    REQUIRE(n == 2);
    CHECK(out[0] == 1);
    CHECK(out[1] == 0);
    CHECK(model_pick_dlights(lights, 7, box, 0, false, Vec3(), out) == 0);
    CHECK(model_pick_dlights(lights, 7, Bounds(), 4, false, Vec3(), out) == 0);

    // Viewmodel: only lights flagged for it, or whose radius reaches the eye.
    const Vec3 eye(0.0f, 0.0f, 0.0f);
    const Bounds vm_box(Vec3(5.0f, -5.0f, -10.0f), Vec3(30.0f, 5.0f, 0.0f));
    const DynamicLight vm_lights[] = {
        light(Vec3(200.0f, 0.0f, 0.0f), 190.0f, Vec3(1.0f, 1.0f, 1.0f)),                    // misses the eye
        light(Vec3(200.0f, 0.0f, 0.0f), 190.0f, Vec3(1.0f, 1.0f, 1.0f), kDLightViewmodel),  // flagged
        light(Vec3(100.0f, 0.0f, 0.0f), 300.0f, Vec3(1.0f, 1.0f, 1.0f)),                    // reaches the eye
    };
    n = model_pick_dlights(vm_lights, 3, vm_box, 8, true, eye, out);
    REQUIRE(n == 2);
    CHECK(out[0] == 2);
    CHECK(out[1] == 1);
    // The same lights on a world model: all three.
    CHECK(model_pick_dlights(vm_lights, 3, vm_box, 8, false, eye, out) == 3);

    // With a line-of-sight test (a wall along x = 50): only the lights on the model's side,
    // and the viewmodel only the lights that reach the eye.
    const auto wall = [](Vec3 from, Vec3 to) { return (from.x < 50.0f) == (to.x < 50.0f); };
    n = model_pick_dlights(lights, 7, box, 8, false, Vec3(), out, wall);
    REQUIRE(n == 1);
    CHECK(out[0] == 1);
    CHECK(model_pick_dlights(vm_lights, 3, vm_box, 8, true, eye, out, wall) == 0);
    // A light inside something solid (it does not reach its own position) is not tested.
    const auto solid = [](Vec3, Vec3) { return false; };
    CHECK(model_pick_dlights(lights, 7, box, 8, false, Vec3(), out, solid) == 4);
}

TEST_CASE("CPU skinning reference matches the animation module") {
    const Model& m = arm_model();
    REQUIRE(m.skinned());
    REQUIRE(m.bone_count() == 2);
    const std::span<const gmdl::Vertex> verts = m.vertices();
    REQUIRE(verts.size() == 4);

    // Without skin matrices (or in the bind pose) vertices stay where they are.
    for (const gmdl::Vertex& v : verts) CHECK(near(model_skin_vertex(m, v, nullptr), m.vertex_position(v)));
    Pose pose;
    pose_set_bind(m, pose);
    Mat4 model_space[2];
    SkinMatrix skin[2];
    compute_model_space(m, pose, std::span<Mat4>(model_space, 2));
    compute_skin_matrices(m, std::span<const Mat4>(model_space, 2), std::span<SkinMatrix>(skin, 2));
    for (const gmdl::Vertex& v : verts) CHECK(near(model_skin_vertex(m, v, skin), m.vertex_position(v)));

    // Bend the arm 90 degrees about +X at its joint (z = 10).
    pose.rotation[1] = Quat::from_axis_angle(Vec3(1.0f, 0.0f, 0.0f), 90.0f * kDegToRad);
    compute_model_space(m, pose, std::span<Mat4>(model_space, 2));
    compute_skin_matrices(m, std::span<const Mat4>(model_space, 2), std::span<SkinMatrix>(skin, 2));
    // The tip (0,0,20) on bone 1 swings to (0,-10,10).
    CHECK(near(model_skin_vertex(m, verts[1], skin), Vec3(0.0f, -10.0f, 10.0f), 2e-3f));
    // The root vertex does not move.
    CHECK(near(model_skin_vertex(m, verts[0], skin), Vec3(0.0f, 0.0f, 0.0f), 2e-3f));
    // Blended vertices: the weighted sum of both bones' transforms (linear
    // blend skinning, as the vertex shader does).
    for (u32 i = 2; i < 4; ++i) {
        const gmdl::Vertex& v = verts[i];
        const Vec3 p = m.vertex_position(v);
        const f32 w0 = static_cast<f32>(v.weights[0]) / 255.0f;
        const f32 w1 = static_cast<f32>(v.weights[1]) / 255.0f;
        const Vec3 expected =
            skin_transform_point(skin[v.bones[0]], p) * w0 + skin_transform_point(skin[v.bones[1]], p) * w1;
        CHECK(near(model_skin_vertex(m, v, skin), expected, 2e-3f));
    }
}

TEST_CASE("entity transform") {
    const Mat4 t = model_transform(Vec3(100.0f, 50.0f, 0.0f), Angles(0.0f, 90.0f, 0.0f), 2.0f);
    // Yaw 90: model +X (forward) faces world +Y; scale 2.
    CHECK(near(transform_point(t, Vec3(10.0f, 0.0f, 0.0f)), Vec3(100.0f, 70.0f, 0.0f)));
    CHECK(near(transform_point(t, Vec3(0.0f, 0.0f, 5.0f)), Vec3(100.0f, 50.0f, 10.0f)));
    const Mat4 id = model_transform(Vec3(), Angles(), 1.0f);
    CHECK(near(transform_point(id, Vec3(1.0f, 2.0f, 3.0f)), Vec3(1.0f, 2.0f, 3.0f)));
}

TEST_CASE("viewmodel points map to the same pixel in the main view") {
    RenderView view;
    view.origin = Vec3(32.0f, -16.0f, 64.0f);
    view.angles = Angles(10.0f, 30.0f, 0.0f);
    view.fov_x_deg = 106.26f;
    render_view_compute(&view, 1280, 720, false);
    const Mat4 vm_vp = render_viewmodel_projection(view, 68.0f) * view.view;
    // A staff tip: 24 forward, 8 right, 6 down from the eye.
    const Vec3 tip = view.origin + view.forward * 24.0f + view.right * 8.0f - view.up * 6.0f;
    const Vec3 world = model_viewmodel_to_world(view, tip, 68.0f);
    const Vec4 a = vm_vp * Vec4(tip.x, tip.y, tip.z, 1.0f);
    const Vec4 b = view.view_proj * Vec4(world.x, world.y, world.z, 1.0f);
    REQUIRE(a.w > 0.0f);
    REQUIRE(b.w > 0.0f);
    CHECK(a.x / a.w == doctest::Approx(b.x / b.w).epsilon(1e-4));
    CHECK(a.y / a.w == doctest::Approx(b.y / b.w).epsilon(1e-4));
    // Same view depth.
    CHECK(transform_point(view.view, world).z == doctest::Approx(transform_point(view.view, tip).z).epsilon(1e-4));
    // A narrower viewmodel FOV pushes the point outwards in the wide main view.
    CHECK(length(world - (view.origin + view.forward * 24.0f)) > length(tip - (view.origin + view.forward * 24.0f)));
    // On the view axis nothing changes; behind the eye the point is returned as is.
    const Vec3 centre = view.origin + view.forward * 50.0f;
    CHECK(near(model_viewmodel_to_world(view, centre, 68.0f), centre, 1e-2f));
    const Vec3 behind = view.origin - view.forward * 10.0f;
    CHECK(near(model_viewmodel_to_world(view, behind, 68.0f), behind));
}

TEST_CASE("model lighting samples the bound map's light grid") {
    // No map: the neutral sample.
    render_scene_set_map(nullptr, nullptr);
    LightSample s = render_scene_light_at(Vec3(10.0f, 10.0f, 10.0f));
    CHECK(near(s.ambient, kNeutralLightSample.ambient));
    CHECK(near(s.direction, kNeutralLightSample.direction));
    // No collision: traces never hit.
    const SceneTrace tr = render_scene_trace(Vec3(), Vec3(100.0f, 0.0f, 0.0f));
    CHECK_FALSE(tr.hit);
    CHECK(near(tr.end_pos, Vec3(100.0f, 0.0f, 0.0f)));
    CHECK(render_scene_visible(Vec3(), Vec3(100.0f, 0.0f, 0.0f)));

    // A map with only a 2 x 2 x 2 light grid: dark at x = 0, bright at
    // x = 64, the dominant light straight above everywhere.
    gbsp::LightGridHeader gh{};
    gh.cell_size[0] = 64.0f;
    gh.cell_size[1] = 64.0f;
    gh.cell_size[2] = 128.0f;
    gh.dims[0] = gh.dims[1] = gh.dims[2] = 2;
    gbsp::LightGridCell cells[8];
    for (u32 i = 0; i < 8; ++i) {
        const u8 amb = (i & 1) ? 128 : 32;  // x fastest
        cells[i] = gbsp::LightGridCell{{amb, amb, amb}, {64, 32, 16}, 0, 0};
    }
    gbsp::Model world{};
    world.head_node = -1;
    const gbsp::Model models[1] = {world};
    GbspWriter w;
    w.set_entities("{\n\"classname\" \"worldspawn\"\n}\n");
    w.set_models(Span<const gbsp::Model>(models, 1));
    w.set_light_grid(gh, Span<const gbsp::LightGridCell>(cells, 8));
    Array<u8> file(MemTag::Temp);
    REQUIRE(w.write(file).ok());
    BspMap map;
    const Status st = map.load(file.span(), MemTag::Temp, "grid_test");
    REQUIRE_MESSAGE(st.ok(), (st.ok() ? "" : st.error().message));
    REQUIRE(map.has_light_grid());

    const u32 gen = render_scene_map_generation();
    render_scene_set_map(&map, nullptr);
    CHECK(render_scene_map() == &map);
    CHECK(render_scene_map_generation() == gen + 1);
    // At a cell centre: that cell (ambient 32/128 = 0.25, directed 0.5/0.25/0.125).
    s = render_scene_light_at(Vec3(0.0f, 0.0f, 0.0f));
    CHECK(s.ambient.x == doctest::Approx(0.25f));
    CHECK(s.directed.x == doctest::Approx(0.5f));
    CHECK(s.directed.z == doctest::Approx(0.125f));
    CHECK(near(s.direction, Vec3(0.0f, 0.0f, 1.0f)));
    // Between cells: trilinear.
    s = render_scene_light_at(Vec3(32.0f, 10.0f, 60.0f));
    CHECK(s.ambient.x == doctest::Approx(0.625f));
    s = render_scene_light_at(Vec3(64.0f, 64.0f, 128.0f));
    CHECK(s.ambient.y == doctest::Approx(1.0f));
    // Outside the grid: clamped to the border cells.
    s = render_scene_light_at(Vec3(500.0f, -500.0f, 900.0f));
    CHECK(s.ambient.z == doctest::Approx(1.0f));
    // Non-finite points fall back to neutral.
    s = render_scene_light_at(Vec3(std::nanf(""), 0.0f, 0.0f));
    CHECK(near(s.ambient, kNeutralLightSample.ambient));

    render_scene_set_map(nullptr, nullptr);
    CHECK(render_scene_map() == nullptr);
    CHECK(near(render_scene_light_at(Vec3()).ambient, kNeutralLightSample.ambient));
}

TEST_CASE("quality settings from the scene cvars") {
    REQUIRE(cvar_set("r_model_lighting", "0", CvarSource::Code));
    CHECK(render_scene_model_lighting() == ModelLighting::PerVertex);
    REQUIRE(cvar_set("r_model_lighting", "1", CvarSource::Code));
    CHECK(render_scene_model_lighting() == ModelLighting::PerPixel);
    REQUIRE(cvar_set("r_model_lighting", "2", CvarSource::Code));
    CHECK(render_scene_model_lighting() == ModelLighting::PerPixelSpecular);
    cvar_set("r_model_lighting", "-1", CvarSource::Code);

    REQUIRE(cvar_set("r_shadows", "0", CvarSource::Code));
    CHECK(render_scene_shadow_mode() == ShadowMode::Blob);
    REQUIRE(cvar_set("r_shadows", "1", CvarSource::Code));
    CHECK(render_scene_shadow_mode() == ShadowMode::Planar);
    REQUIRE(cvar_set("r_drawshadows", "0", CvarSource::Code));
    CHECK(render_scene_shadow_mode() == ShadowMode::Off);
    cvar_set("r_drawshadows", "1", CvarSource::Code);
    cvar_set("r_shadows", "-1", CvarSource::Code);

    REQUIRE(cvar_set("r_particle_density", "0.25", CvarSource::Code));
    CHECK(render_scene_particle_density() == doctest::Approx(0.25f));
    cvar_set("r_particle_density", "-1", CvarSource::Code);

    REQUIRE(cvar_set("r_decal_time", "7", CvarSource::Code));
    CHECK(render_scene_decal_lifetime() == doctest::Approx(7.0f));
    cvar_set("r_decal_time", "-1", CvarSource::Code);

    // Without an r_preset cvar (or with "auto") the preset is Medium: per
    // pixel lighting, planar shadows, 6 lights per model, full density.
    const Cvar* preset = cvar_find("r_preset");
    if (!preset) {
        CHECK(render_scene_preset() == ScenePreset::Medium);
        CHECK(render_scene_model_lighting() == ModelLighting::PerPixel);
        CHECK(render_scene_shadow_mode() == ShadowMode::Planar);
        CHECK(render_scene_particle_density() == doctest::Approx(1.0f));
        if (!cvar_find("r_dlights_max")) CHECK(render_scene_model_dlights() == 6);
    }
    if (!cvar_find("r_dlights_max")) {
        REQUIRE(cvar_set("r_model_dlights", "3", CvarSource::Code));
        CHECK(render_scene_model_dlights() == 3);
        cvar_set("r_model_dlights", "-1", CvarSource::Code);
    }
    CHECK(render_scene_model_dlights() <= kMaxModelDlights);
}

TEST_CASE("presets: Classic and Low never draw LOD 0 and load half-size skies") {
    const Cvar* lod = cvar_find("r_model_lod_bias");
    const Cvar* sky = cvar_find("r_sky_size");
    REQUIRE(lod != nullptr);
    REQUIRE(sky != nullptr);
    preset_apply(GraphicsPreset::Low);
    CHECK(lod->i() == 1);
    CHECK(sky->i() == 256);
    preset_apply(GraphicsPreset::Classic);
    CHECK(lod->i() == 1);
    CHECK(sky->i() == 256);
    preset_apply(GraphicsPreset::High);
    CHECK(lod->i() == 0);
    CHECK(sky->i() == 0);
    preset_apply(GraphicsPreset::Medium);
    CHECK(lod->i() == 0);
    CHECK(sky->i() == 0);
}
